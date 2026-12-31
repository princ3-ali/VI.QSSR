/* GTA VI 01.003.001 menu storage and lifetime checks from Leonida Enhanced 3.3.0. */
#include "ownload.h"
#define OWN_RVA   0xE800000u
#define OWN_SZ    0x40000u
#define OWN_TEST  0xE83F000u                  /* exec test stub (13 B), its counter at +0x100 (last page of the block) */
#define OWN_MARK  0xE83F200u                  /* u64 OWN_MAGIC: written only after a passed exec test in this game */
#define OWN_MAGIC 0x4b4f4b434f4c424full       /* "OBLOCKOK" */
#define OWN_OURS  0xE83F208u                  /* u64 OWN_OURS_MAGIC: written with the first writes, whether or not the block can run code yet */
#define OWN_OURS_MAGIC 0x41444e4f454c4b42ull   /* "BKLEONDA" */
static const uint8_t OL_ORIG[7] = { 0x83, 0xbb, 0xb0, 0x05, 0x00, 0x00, 0x00 };   /* cmp dword [rbx+0x5b0], 0 */
static int g_own;                             /* 1 = the block is in this game process */
     /* corresponding group confirmed in this game */
static int g_own_mapped;                      /* 1 = our loader mapped the block in this game: the steps after the mmap are left */
static int g_own_claimed;                     /* 1 = the pad thread took the last mmap call but had not finished it in 5 s */
#define OWN_TRIES 6                           /* the first try and 5 more, 1, 2, 4, 8 and 16 s apart: about 30 s */
#define OWN_LATER (-1)                        /* own_load / own_ensure: not now, try again */
#define OWN_NEVER (-2)                        /* own_load: the site or the loader cave is not ours to use */
#define OWN_HUNG  (-3)                        /* own_load: the pad thread took the call and had not returned after 5 s */
/* own_ensure can wait for seconds (loader calls, mprotect tries) while game_loop's 50 ms check does not run: before
   every write and in every wait it checks that the game is still the same process, so it never writes through the
   page tables of a game that closed (review 2b S2). game_loop sees g_own_gone and resets. */
static int g_own_gone;
static int g_ol_taken;   /* another mod's code is in the loader's place (cleared with g_own) */
static int own_gone(pid_t pid) {
    if (!g_own_gone && proc_cr3(pid) != g_cr3) { g_own_gone = 1; lg("GTA VI is gone: QSSR stops its work in it"); }
    return g_own_gone;
}
/* the CPad::Update site is code the pad thread runs every frame: written only with the game's threads stopped */
static int own_site_write(pid_t pid, uint64_t a, const void *b, size_t n) {
    if (own_gone(pid) || kill(pid, SIGSTOP)) return -1;
    usleep(10000);                                             /* a moment for every thread to reach the stop */
    int r = own_gone(pid) ? -1 : phys_rw(a, (void *)b, n, 1);
    kill(pid, SIGCONT);                                        /* always after a stop, also when the game is gone */
    return r;
}
/* one call fn(OWN, OWN_SZ, prot, flags, -1, 0) through the loader on the pad thread (fn = mmap, or the exec test);
   0 = the game ran it (*res = rax), else OWN_LATER / OWN_NEVER / OWN_HUNG */
static int own_load(pid_t pid, uint64_t base, uint64_t mm, uint32_t prot, uint64_t *res) {
    uint8_t cave[sizeof OL_HEX / 2], cur[sizeof cave], site[7];
    int n = ol_code(cave);
    uint8_t jmp[7] = { 0xe9, 0, 0, 0, 0, 0x90, 0x90 }; int32_t rel = (int32_t)(ol_cave - (OL_SITE + 5)); memcpy(jmp + 1, &rel, 4);
    if (phys_rw(base + OL_SITE, site, 7, 0)) { lg("Own block: pad site %x not readable", OL_SITE); return OWN_LATER; }
    if (memcmp(site, OL_ORIG, 7) && memcmp(site, jmp, 7)) {   /* our jump: an earlier try could not put the site back */
        lg("Own block: pad site %x is not original (Gyro aim or another tool is there): the loader cannot go in", OL_SITE); return OWN_NEVER;
    }
    if (phys_rw(base + ol_cave, cur, (size_t)n, 0)) { lg("Own block: loader cave %x not readable", ol_cave); return OWN_LATER; }
    for (int i = 0; i < n; i++) if (cur[i] && cur[i] != cave[i]) { lg("Own block: loader cave %x not free", ol_cave); g_ol_taken = 1; return OWN_NEVER; }
    struct { uint64_t fn; uint32_t req, prot; uint64_t res; } st = { mm, 0, prot, 0 };
    uint32_t req = 1;
    if (own_gone(pid)) return OWN_LATER;
    if (phys_rw(base + ol_cave, cave, (size_t)n, 1) || phys_rw(base + ol_s, &st, sizeof st, 1) ||
        phys_rw(base + ol_s + 8, &req, 4, 1)) { lg("Own block: loader write failed"); return OWN_LATER; }
    if (own_site_write(pid, base + OL_SITE, jmp, 7)) {
        int e = errno;                                         /* the failed write's, not the restore's */
        if (own_gone(pid)) return OWN_LATER;
        own_site_write(pid, base + OL_SITE, OL_ORIG, 7); lg("Own block: pad site write failed (errno %d)", e); return OWN_LATER;
    }
    int64_t t0 = now_ms();
    while (now_ms() - t0 < 5000 && !own_gone(pid) && !phys_rw(base + ol_s + 8, &req, 4, 0) && req != 2) usleep(10000);
    if (own_gone(pid)) return OWN_LATER;
    if (own_site_write(pid, base + OL_SITE, OL_ORIG, 7)) lg("Own block: pad site not put back (the loader stays idle there)");
    usleep(100000);                                            /* let threads already inside get out */
    if (own_gone(pid) || phys_rw(base + ol_s + 8, &req, 4, 0)) return OWN_LATER;
    if (req == 1) { uint32_t z = 0; phys_rw(base + ol_s + 8, &z, 4, 1); }
    if (req != 2) {
        lg("Own block: the pad thread did not run the loader (state %u, %lld ms)", req, (long long)(now_ms() - t0));
        return req == 3 ? OWN_HUNG : OWN_LATER;               /* 3 = taken, not finished: its result may still come */
    }
    phys_rw(base + ol_s + 16, res, 8, 0);
    lg("Own block: pad thread called %llx (prot %u) -> %llx (%lld ms)", (unsigned long long)mm, prot, (unsigned long long)*res, (long long)(now_ms() - t0));
    return 0;
}
/* kernel_mprotect walks the game's map entry tree without the map lock (SDK crt/kernel.c, kernel_get_vmem_entry), and
   the game reshapes that tree whenever it maps or unmaps memory: a walk that meets a change in progress fails (console
   test 2, L3: once in 13 launches, while the game set up its save data). A moment later it finds the entry. */
static int own_protect(pid_t pid, uint64_t blk) {
    for (int i = 0, wait = 20; ; i++, wait *= 2) {
        if (own_gone(pid)) return -1;
        errno = 0;
        lg_step("Own block: kernel_mprotect now");
        int mp = kernel_mprotect(pid, (intptr_t)blk, OWN_SZ, PROT_READ | PROT_WRITE | PROT_EXEC);
        if (!mp) { if (i) lg("Own block: kernel_mprotect worked on try %d", i + 1); return 0; }
        lg("Own block: kernel_mprotect try %d of 5 failed (rc %d, errno %d)", i + 1, mp, errno);
        if (i == 4) return -1;
        usleep((useconds_t)wait * 1000);
    }
}
static uint64_t own_mmap(pid_t pid) {              /* libkernel's mmap in the game; 0 = not found (yet) */
    static const char *const kl[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    uint64_t mm = 0; uint32_t h;
    for (int i = 0; i < 3 && !mm; i++) if (!kernel_dynlib_handle(pid, kl[i], &h) && h) mm = (uint64_t)kernel_dynlib_dlsym(pid, h, "mmap");
    return (int64_t)mm < 0 ? 0 : mm;
}
/* The block's first writes: every page becomes present, the last one says whose block it is. */
static int own_touch(pid_t pid, uint64_t blk) {
    static uint8_t page[0x4000];
    static const uint64_t ours = OWN_OURS_MAGIC;
    int wr = 0;
    lg_step("Own block: first writes now");
    memset(page, 0, sizeof page);
    for (uint64_t o = 0; o < OWN_SZ; o += sizeof page) {
        if (o == OWN_SZ - sizeof page) memcpy(page + (OWN_OURS - OWN_RVA - o), &ours, 8);
        wr |= proc_rw(pid, blk + o, page, sizeof page, 1);
    }
    return wr;
}
#ifdef FG_PAD
/* 1 = no page of the block is there yet, whoever's it would be. */
static int own_absent(void) {
    uint8_t b;
    for (uint32_t o = 0; o < OWN_SZ; o += 0x4000) if (!qs_read(g_base + OWN_RVA + o, &b, 1)) return 0;
    return 1;
}
/* A block the game just mapped for us, while it waits: 1 = code can go in. */
static int own_take(void) {
    const uint64_t blk = g_base + OWN_RVA;
    return !own_protect(g_pid, blk) && !own_gone(g_pid) && !own_touch(g_pid, blk);
}
/* Code in the block has run: the menu needs no loader and no test of its own. */
static int own_proven(void) {
    static const uint64_t mark = OWN_MAGIC;
    return qs_put(g_base + OWN_MARK, &mark, sizeof mark);
}
#endif
/* 1 = block ready, 0 = not (mods in it are skipped), OWN_LATER = not now: own_tick tries again with a backoff */
static int own_ensure(pid_t pid, uint64_t base) {
    enum { PAGE = 0x4000 };
    uint64_t blk = base + OWN_RVA, mm = 0, r = (uint64_t)-1;
    int touch = 1;                                /* 0 = an earlier run's block: its pages are present, its content kept */
    g_own = 0; g_own_gone = 0; g_ol_taken = 0;
    if (!g_own_mapped) {
        /* an earlier payload run made it: every page of the block is present (written once at creation). Checked with
           the page walk: kernel_proc_copyout also "succeeds" on an unmapped address (console, 2026-12-02). */
        int present = 1; uint8_t b;
        for (uint64_t o = 0; o < OWN_SZ && present; o += PAGE) present = !phys_rw(blk + o, &b, 1, 0);
        if (present) {
            /* Present is not proof that it is ours: at another load address something else can lie there. OWN_OURS is written
               with the first writes; a block of 2.1.1 or older has only OWN_MARK. Without either nothing is written there and
               nothing is made executable. Nor is it proof that it runs code: the earlier run may have touched it after every
               mprotect failed (review 2b S1), so without OWN_MARK mprotect and exec test are done again. */
            uint64_t mk = 0, ours = 0;
            if (phys_rw(base + OWN_MARK, &mk, 8, 0) || phys_rw(base + OWN_OURS, &ours, 8, 0)) return OWN_LATER;
            if (mk == OWN_MAGIC) {                /* it ran code in this game: no need for another kernel_mprotect */
                lg("Own block: already in the game at %llx, exec test passed in an earlier run", (unsigned long long)blk);
                return g_own = 1;
            }
            if (ours != OWN_OURS_MAGIC) {
                lg("Own block: the memory at %llx is in use and does not carry Leonida's mark: left alone, mods in the block are off."
                   " Starting GTA VI again can help", (unsigned long long)blk);
                return 0;
            }
            lg("Own block: already in the game at %llx, never proven executable: mprotect and exec test again", (unsigned long long)blk);
            touch = 0;
        } else {
            if (g_own_claimed) {                      /* the last try's mmap call was still running: its result now */
                uint32_t req = 0;
                if (phys_rw(base + ol_s + 8, &req, 4, 0)) return OWN_LATER;
                if (req == 3) { lg("Own block: the pad thread is still in the earlier mmap call"); return OWN_LATER; }
                g_own_claimed = 0;
                if (req == 2) { phys_rw(base + ol_s + 16, &r, 8, 0); lg("Own block: the earlier mmap call returned %llx", (unsigned long long)r); }
            }
            if (r != blk) {
                if (!(mm = own_mmap(pid))) { lg("Own block: libkernel's mmap not found yet"); return OWN_LATER; }
                lg_step("Own block: mmap by the pad thread now");
                int lr = own_load(pid, base, mm, PROT_READ | PROT_WRITE | PROT_EXEC, &r);
                if (lr == OWN_HUNG) g_own_claimed = 1;
                if (lr) return lr == OWN_NEVER ? 0 : OWN_LATER;
                if (r != blk) {                       /* RWX refused: RW, then kernel_mprotect */
                    lg("Own block: RWX mmap refused (%llx): RW + kernel_mprotect", (unsigned long long)r);
                    lr = own_load(pid, base, mm, PROT_READ | PROT_WRITE, &r);
                    if (lr == OWN_HUNG) g_own_claimed = 1;
                    if (lr) return lr == OWN_NEVER ? 0 : OWN_LATER;
                }
            }
            if (r != blk) { lg("Own block: mmap at %llx gave %llx: mods in the block are off", (unsigned long long)blk, (unsigned long long)r); return 0; }
            g_own_mapped = 1;                     /* from here a retry starts at the mprotect: a second mmap would fail */
        }
    }
    int mp = own_protect(pid, blk);               /* always: RWX from mmap may not be executable */
    if (own_gone(pid)) return OWN_LATER;
    int wr = 0, pr = 0;
    uint32_t chk = 0;
    if (touch) {
        wr = own_touch(pid, blk);
        chk = 1;                                  /* touched even when mprotect failed: a payload restart then finds the block */
        pr = phys_rw(blk + OWN_SZ - 4, &chk, 4, 0);
    }
    lg("Own block: %llx..%llx (RVA %x), mprotect %d, touch %d, phys_rw %d", (unsigned long long)blk,
       (unsigned long long)(blk + OWN_SZ), OWN_RVA, mp, wr, pr);
    if (mp || wr || pr || chk) return OWN_LATER;
    /* exec test: the pad thread runs a stub from the block (mov eax, MAGIC; lock inc dword [counter]; ret) before any
       mod is put there. A crash right after "exec test" in the log = the block's pages are not executable. Only a
       passed test writes the proof mark that a payload restart in this game trusts. */
    static const uint8_t T[] = { 0xb8, 0x32, 0x50, 0x49, 0x56, 0xf0, 0xff, 0x05, 0xf4, 0x00, 0x00, 0x00, 0xc3 };
    uint64_t ta = base + OWN_TEST, tr = 0; uint32_t cnt = 0;
    if (own_gone(pid) || phys_rw(ta, (void *)T, sizeof T, 1) || phys_rw(ta + 0x100, &cnt, 4, 1)) return OWN_LATER;
    lg_step("Own block: exec test now");
    int lr = own_load(pid, base, ta, 0, &tr);
    if (lr == OWN_LATER) return OWN_LATER;                   /* the stub did not run: nothing learned, again */
    if (lr || phys_rw(ta + 0x100, &cnt, 4, 0) || (uint32_t)tr != 0x56495032u || cnt != 1) {
        lg("Own block: exec test FAILED (rc %d, rax %llx, counter %u): mods in the block are off", lr, (unsigned long long)tr, cnt); return 0;
    }
    uint64_t mk = OWN_MAGIC;
    if (own_gone(pid)) return OWN_LATER;
    if (phys_rw(base + OWN_MARK, &mk, 8, 1)) lg("Own block: proof mark not written (a payload restart will test the block again)");
    lg_step("Own block: exec test OK (code in the block runs on the pad thread)");
    return g_own = 1;
}

static int game_stop(void) {                       /* the game's threads stopped for a code write; 0 = stopped */
    if (own_gone(g_pid) || kill(g_pid, SIGSTOP)) return -1;
    usleep(10000);                                 /* a moment for every thread to reach the stop */
    if (own_gone(g_pid)) { kill(g_pid, SIGCONT); return -1; }   /* closed meanwhile: no write through its page tables */
    return 0;
}
static void game_cont(void) { kill(g_pid, SIGCONT); }   /* after every stop, also when the game is gone */
