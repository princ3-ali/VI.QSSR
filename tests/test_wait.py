"""Run the compiled waiting code: the block is mapped once, the game waits for its
next address, and goes on by itself when none comes. Run after qssr/build.py."""
import re
import struct
import sys
from pathlib import Path
import unicorn as uc
from unicorn import x86_const as x

src=Path(__file__).resolve().parents[1]/'src'
ver='01.002.001' if '01.002.001' in sys.argv else '01.003.001'
header=(src/'obj'/ver/'qssr_code.h').read_text()
def values(name): return list(map(int,header.split(name+'[] = {')[1].split('};')[0].split(',')))
code=bytes(values('qs_wait_code'))
home=int(re.search(r'QS_PM4==(\d+)u',header)[1])
base=0x400000
STATE,END,PAD=(0xe7c6d00,0xe7c6f00,0x8f69300) if ver=='01.002.001' else (0xe6e2d00,0xe6e2f00,0x8ec9300)
FAR,SLEEP=END+0x30,None
before=[l for l in header.split('qs_routes[] = {')[1].split('};')[0].splitlines() if l.strip()][-1]
n=re.findall(r'0x[0-9a-f]+|\d+',before)
site=int(n[0],16); cont=site+5+struct.unpack('<i',bytes(map(int,n[3:7])))[0]
MAP,USLEEP,STACK,BACK=0x800012000,0x800013000,0x7000000000,0x7100000000
sleep_at=0x180                                  # offsetof(struct qs_state, sleep_us)

def run(at,maps,go_after,go):
    u=uc.Uc(uc.UC_ARCH_X86,uc.UC_MODE_64)
    u.mem_map(base,0xec40000); u.mem_map(MAP&~0xfff,0x4000); u.mem_map(STACK,0x10000); u.mem_map(BACK,0x1000)
    out=bytearray(code)
    for o in values('qs_wait_fixups'):
        v,=struct.unpack_from('<i',out,o); struct.pack_into('<i',out,o,v+home-at)
    u.mem_write(base+at,bytes(out))
    u.mem_write(base+FAR,struct.pack('<QQQII',MAP,0,0,0,0))
    u.mem_write(base+STATE+sleep_at,struct.pack('<Q',USLEEP))
    for a in (MAP,USLEEP,BACK): u.mem_write(a,b'\xc3')
    for a in (cont,0xe830800): u.mem_write(base+a,b'\xc3')
    calls=[]; sleeps=[0]; ended=[]
    keep={r:0x1111*(i+1) for i,r in enumerate((x.UC_X86_REG_RBX,x.UC_X86_REG_RBP,x.UC_X86_REG_R12,x.UC_X86_REG_R13,x.UC_X86_REG_R14,x.UC_X86_REG_R15))}
    for r,v in keep.items(): u.reg_write(r,v)
    def hook(u,a,size,_):
        rsp=u.reg_read(x.UC_X86_REG_RSP)
        if a in (MAP,USLEEP):
            assert rsp%16==8                    # aligned as the ABI wants at a call
            if a==MAP:
                calls.append([u.reg_read(r)&m for r,m in ((x.UC_X86_REG_RDI,-1),(x.UC_X86_REG_RSI,-1),(x.UC_X86_REG_RDX,0xffffffff),
                              (x.UC_X86_REG_RCX,0xffffffff),(x.UC_X86_REG_R8,0xffffffff),(x.UC_X86_REG_R9,-1))])
                u.reg_write(x.UC_X86_REG_RAX,maps[len(calls)-1]&(2**64-1))
            else:
                assert u.reg_read(x.UC_X86_REG_RDI)==1000
                sleeps[0]+=1
                if sleeps[0]==go_after: u.mem_write(base+FAR+16,struct.pack('<Q',go))
            for r in (x.UC_X86_REG_RCX,x.UC_X86_REG_RDX,x.UC_X86_REG_RSI,x.UC_X86_REG_RDI,x.UC_X86_REG_R8,x.UC_X86_REG_R9,x.UC_X86_REG_R10,x.UC_X86_REG_R11):
                u.reg_write(r,0xdead)           # a call may change these
            if a!=MAP: u.reg_write(x.UC_X86_REG_RAX,0)
        if a in (base+cont,base+0xe830800):
            assert rsp==STACK+0x8008            # as if the game had called it itself
            for r,v in keep.items(): assert u.reg_read(r)==v
            ended.append(a-base)
    u.hook_add(uc.UC_HOOK_CODE,hook)
    u.reg_write(x.UC_X86_REG_RSP,STACK+0x8008)
    u.mem_write(STACK+0x8008,struct.pack('<Q',BACK))
    u.emu_start(base+at,BACK,count=200000)
    assert u.reg_read(x.UC_X86_REG_RIP)==BACK and u.reg_read(x.UC_X86_REG_RSP)==STACK+0x8010
    _,mapped,_,left,_=struct.unpack('<QQQII',u.mem_read(base+FAR,32))
    return calls,sleeps[0],ended,mapped,left

block=base+0xe800000
arg=lambda p:[block,0x40000,p,0x5012,0xffffffff,0]
for at in (home,PAD,PAD+0x16e0,PAD+0x2c80):
    assert run(at,[block],3,base+0xe830800)==([arg(7)],3,[0xe830800],block,0)
    assert run(at,[-1,block],1,base+0xe830800)==([arg(7),arg(3)],1,[0xe830800],block,0)
    assert run(at,[-1,-1],2,base+cont)==([arg(7),arg(3)],2,[cont],2**64-1,0)
    calls,slept,ended,mapped,left=run(at,[block],0,0)
    assert (calls,ended,mapped,left)==([arg(7)],[cont],block,1) and 4990<=slept<=5000
print(f'Waiting code ({len(code)} bytes): maps the block once, waits, goes on by itself after {slept} ms. Registers and stack kept')
