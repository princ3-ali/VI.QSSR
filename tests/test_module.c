/* Public table fixtures contain only mock metadata. No PRX needed. */
#define _DEFAULT_SOURCE
#include <assert.h>
#define QS_MATCH_DIR "src/obj/matched"
#include "qssr/verify.h"
#include "qssr/matched.h"
#include "qssr/access.h"
#include "fakelib.h"
struct qs_route { uint32_t site; uint8_t size,before[19],after[19]; };
#include "qssr_code.h"

struct fixture {
    struct qs_dyn tags[8];
    struct qs_sym symbols[QS_EXPORT_COUNT];
    char name[32],ids[QS_EXPORT_COUNT][16];
};
enum { META_VA=0x2000 };

/* Wrap the mock table in a container with a zero-filled code segment. */
static int read_fixture(uint32_t magic,const struct fixture *data,struct qs_offsets *out) {
    struct container {
        struct qs_self_header self;
        struct qs_self_segment segments[2];
        struct qs_elf_header elf;
        struct qs_phdr ph[3];
        uint8_t code[0x1000];
        struct fixture meta;
    } file={
        .self={.magic=magic,.size=sizeof file,.count=2},
        .segments={
            {0x800,offsetof(struct container,code),sizeof file.code,sizeof file.code},
            {0x100800,offsetof(struct container,meta),sizeof file.meta,sizeof file.meta}
        },
        .elf={.ident="\177ELF\2\1",.type=0xfe18,.machine=62,.phoff=sizeof file.elf,
              .phsize=sizeof file.ph[0],.count=3},
        .ph={{.type=1,.flags=1,.filesz=sizeof file.code},
             {.type=1,.va=META_VA,.filesz=sizeof file.meta},
             {.type=2,.va=META_VA,.filesz=sizeof data->tags}},
        .meta=*data
    };
    FILE *f=tmpfile();
    assert(f && fwrite(&file,sizeof file,1,f)==1);
    int valid=qs_prx_offsets(f,sizeof file,out);
    fclose(f);
    return valid;
}

static void check_symbols(void) {
    struct fixture data={.name=QS_MODULE_NAME};
    const uint64_t va=META_VA;
    struct qs_phdr code={.filesz=0x1000};
    struct qs_phdr meta={.va=va,.filesz=sizeof data};
    struct qs_phdr dyn={.va=va,.filesz=sizeof data.tags};
    struct qs_dyn tags[]={
        {5,va+offsetof(struct fixture,name)}, {10,sizeof data.name+sizeof data.ids},
        {6,va+offsetof(struct fixture,symbols)}, {11,sizeof(struct qs_sym)},
        {0x6100003f,sizeof data.symbols}, {0x61000043,0x020100000000ull},
        {0x61000047,0x3000100000000ull}, {0,0}
    };
    memcpy(data.tags,tags,sizeof tags);
#define QS_ID(field,nid,offset) nid "#D#A",
    const char ids[][16]={QS_PSML_EXPORTS(QS_ID)};
#undef QS_ID
    memcpy(data.ids,ids,sizeof ids);
    for (unsigned i=0;i<QS_EXPORT_COUNT;i++)
        data.symbols[i]=(struct qs_sym){sizeof data.name+i*16,0x12,3,3,0x500+i*32,16};
    struct qs_offsets got={0};
    const uint32_t formats[]={0xeef51454u,0x1d3d154fu};
    assert(!read_fixture(0,&data,&got));
    for (unsigned j=0;j<sizeof formats/sizeof *formats;j++) {
        memset(&got,0,sizeof got);
        assert(read_fixture(formats[j],&data,&got));
        for (unsigned i=0;i<QS_EXPORT_COUNT;i++) {
            assert(got.rva[i]==0x500+i*32);
            data.symbols[i].section=0;
            assert(!read_fixture(formats[j],&data,&got));
            data.symbols[i].section=3;
        }
    }
    puts("Both SELF formats require all eight exports. Unknown headers rejected.");
#define VALID() qs_psml_symbols((const uint8_t *)&data,&meta,&dyn,&code,&got)
    assert(VALID());
    for (unsigned i=0;i<QS_EXPORT_COUNT;i++) {
        assert(got.rva[i]==0x500+i*32);
        data.ids[i][12]='E'; /* only an alias from another library */
        assert(!VALID());
        data.ids[i][12]='D';
    }
    data.name[0]='X'; assert(!VALID()); data.name[0]='l';
    data.symbols[1].section=0; assert(!VALID()); data.symbols[1].section=3;
    data.symbols[1].value=data.symbols[0].value; assert(!VALID());
    data.symbols[1].value=code.filesz-1; assert(!VALID());
    data.symbols[1].value=0x520;
    for (unsigned i=0;i<5;i++) {
        data.tags[i].value=UINT64_MAX;
        assert(!VALID());
        data.tags[i]=tags[i];
    }
    dyn.filesz-=sizeof(struct qs_dyn); assert(!VALID());
#undef VALID
}

static void check_hash(void) {
    static const uint8_t expected[32]={
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    uint8_t digest[32];
    FILE *f=tmpfile();
    assert(f && fwrite("abc",1,3,f)==3);
    assert(qs_file_sha256(f,3,digest) && !memcmp(digest,expected,sizeof digest));
    assert(!qs_file_sha256(f,4,digest));
    fclose(f);
}

static void check_label(void) {
    struct container {
        struct qs_self_header self;
        struct qs_self_segment segments[1];
        struct qs_elf_header elf;
        struct qs_phdr ph[2];
        uint32_t meta[16];
    } file={
        .self={.magic=0xeef51454u,.size=sizeof file,.count=1},
        .segments={{0x800,offsetof(struct container,meta),sizeof file.meta,sizeof file.meta}},
        .elf={.ident="\177ELF\2\1",.count=2},
        .ph={{.type=1,.va=META_VA,.filesz=sizeof file.meta},{.type=0x61000002,.va=META_VA+16,.filesz=32}},
        .meta={[4]=32,[6]=0x3c13f4bf,[8]=0x13090001,[9]=0x12000064}
    };
    for (int i=0;i<5;i++) {
        struct container bad=file;
        uint32_t sdk[2]={0};
        if (i==1) bad.meta[6]=0;
        if (i==2) bad.ph[1].va=META_VA+48;
        if (i==3) bad.segments[0].offset=UINT64_MAX-8;
        if (i==4) bad.ph[1].type=0;
        FILE *f=tmpfile();
        assert(f && fwrite(&bad,sizeof bad,1,f)==1);
        assert(qs_prx_label(f,sdk)==(i ? 0 : offsetof(struct container,meta)+32) && sdk[1]==(i ? 0u : 0x12000064u) && sdk[0]==(i ? 0u : 0x13090001u));
        fclose(f);
    }
}

static void write_file(const char *path,const uint8_t *data,size_t n) {
    FILE *f=fopen(path,"wb");
    assert(f && fwrite(data,1,n,f)==n && !fclose(f));
}
/* Files of sizes around the buffer, the label inside it and across its edge. */
static void check_matched(void) {
    static const char own[]="src/obj/own.bin";
    static uint8_t data[20000],back[20000];
    const uint32_t want[2]={0x08050001,0x02000009};
    const struct { size_t n; uint64_t at; } cases[]={{20000,100},{20000,4092},{8192,4096},{4097,4089},{12288,12280}};
    for (size_t i=0;i<sizeof data;i++) data[i]=(uint8_t)(i*31+(i>>8));
    for (size_t c=0;c<sizeof cases/sizeof *cases;c++) {
        const size_t n=cases[c].n; const uint64_t at=cases[c].at;
        uint32_t label[2]={0};
        remove(QS_MATCH_PATH); rmdir(QS_MATCH_DIR);
        write_file(own,data,n);
        assert(!qs_same_but_label(own,QS_MATCH_PATH,at,label));
        assert(qs_make_matched(own,at,want) && qs_same_but_label(own,QS_MATCH_PATH,at,label) && !memcmp(label,want,8));
        FILE *f=fopen(QS_MATCH_PATH,"rb");
        assert(f && fread(back,1,sizeof back,f)==n && !fclose(f));
        assert(!memcmp(back+at,want,8) && !memcmp(back,data,at) && !memcmp(back+at+8,data+at+8,n-at-8));
        struct stat st; assert(!stat(QS_MATCH_PATH,&st) && (st.st_mode&0777)==0777 && !stat(QS_MATCH_DIR,&st) && (st.st_mode&0777)==0777);
        assert(access(QS_MATCH_PATH ".tmp",F_OK));
        f=fopen(own,"rb"); assert(f && fread(back,1,sizeof back,f)==n && !memcmp(back,data,n) && !fclose(f));
        data[at-1]^=1; write_file(own,data,n); assert(!qs_same_but_label(own,QS_MATCH_PATH,at,label)); data[at-1]^=1;
        write_file(own,data,n-1); assert(!qs_same_but_label(own,QS_MATCH_PATH,at,label));
        assert(!qs_make_matched(own,0,want) && !qs_make_matched("src/obj/none",at,want));
        write_file(own,data,at+4); assert(!qs_make_matched(own,at,want) && access(QS_MATCH_PATH ".tmp",F_OK));
    }
    remove(own); remove(QS_MATCH_PATH); rmdir(QS_MATCH_DIR);
    puts("Matched copy: only the label differs, own file untouched, cut and changed files refused");
}

/* On real files. What is inside has to stay the same. */
static void check_access(void) {
    static const unsigned modes[]={0644,0600,0666,0444,0000,0711,0755,0555,0777};
    const char *const dir="src/obj/open", *const file="src/obj/open/module";
    unsigned was;
    struct stat st;
    char text[8]={0};
    mkdir(dir,0777);
    FILE *f=fopen(file,"wb"); assert(f && fwrite("QSSR",4,1,f)==1 && !fclose(f));
    for (unsigned i=0;i<sizeof modes/sizeof *modes;i++) for (int folder=0;folder<2;folder++) {
        const char *path=folder ? dir : file;
        const int fine=(modes[i]&0555)==0555;
        assert(!chmod(path,modes[i]));
        assert(qs_open_up(path,&was)==(fine ? QS_ACCESS_FINE : QS_ACCESS_FIXED) && was==modes[i]);
        assert(!stat(path,&st) && (st.st_mode&0777)==(fine ? modes[i] : 0777u));
        assert(!chmod(path,0777));
    }
    f=fopen(file,"rb"); assert(f && fread(text,1,sizeof text,f)==4 && !strcmp(text,"QSSR")); fclose(f);
    remove(file);
    assert(qs_open_up(file,&was)==QS_ACCESS_UNKNOWN && !was);
    rmdir(dir);
    puts("Permissions: only changed when something is missing, and only the permissions");
}
static void check_fakelib(void) {
    char names[64],few[12];
    const char *const dir="src/obj/fakelib";
    assert(fakelib_list(dir,names,sizeof names)==-1 && !names[0]);
    mkdir(dir,0777);
    assert(!fakelib_list(dir,names,sizeof names) && !names[0]);
    static const char *const files[]={"src/obj/fakelib/libSceAgc.sprx","src/obj/fakelib/libSceAgcDriver.sprx","src/obj/fakelib/._hidden"};
    for (int i=0;i<3;i++) { FILE *f=fopen(files[i],"wb"); assert(f); fclose(f); }
    assert(fakelib_list(dir,names,sizeof names)==2 && strstr(names," libSceAgc.sprx") && strstr(names," libSceAgcDriver.sprx") && !strstr(names,"hidden"));
    assert(fakelib_list(dir,few,sizeof few)==2 && strlen(few)<sizeof few);
    for (int i=0;i<3;i++) remove(files[i]);
    rmdir(dir);
    puts("Backport folder: missing, empty and filled passed");
}
int main(int argc,char **argv) {
    check_matched();
    check_access();
    check_fakelib();
    check_symbols();
    check_label();
    check_hash();
    struct qs_module_info file;
    assert(qs_verify_module("README.md",QS_MODULE_BYTES,qs_module_sha256,&file)==QS_FILE_INVALID);
    assert(qs_verify_module("src/obj/nonexistent.prx",QS_MODULE_BYTES,qs_module_sha256,&file)==QS_FILE_MISSING);
    puts("Moved exports, missing functions, wrong library, invalid ranges and malformed metadata passed");
    if (argc==2) {
        const char *path=argv[1];
        assert(qs_verify_module(path,QS_MODULE_BYTES,qs_module_sha256,&file)==QS_FILE_OK);
        assert(!memcmp(file.sha256,qs_module_sha256,sizeof file.sha256));
        /* Exercise the untested path using this same file and a different
           reference. Never modify the module, even in a temporary copy. */
        uint8_t other[32]={0};
        assert(qs_verify_module(path,QS_MODULE_BYTES,other,&file)==QS_FILE_UNTESTED);
        assert(!memcmp(&file.offsets,&qs_reference,sizeof file.offsets));
        assert(!memcmp(file.sha256,qs_module_sha256,sizeof file.sha256));
        assert(qs_verify_module(path,QS_MODULE_BYTES+1,qs_module_sha256,&file)==QS_FILE_UNTESTED);
        assert(!memcmp(&file.offsets,&qs_reference,sizeof file.offsets));
        assert(!memcmp(file.sha256,qs_module_sha256,sizeof file.sha256));
        assert(file.sdk[0]==0x13090001 && file.sdk[1]==0x12000064);
        puts("Reference PRX fingerprint and public table agree on all eight exports");
    }
}
