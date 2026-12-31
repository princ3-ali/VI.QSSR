"""Visit Display twice with the actual Settings visitor. Mock only GTA's callbacks.
Run test_menu first to serialize the PS5 menu block(s).
"""
import re
import struct
import sys
from pathlib import Path
import unicorn as uc
from unicorn import x86_const as x

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'src/qssr'))
import menu

base=0x400000
stack=0x6000000000
ver='01.002.001' if '--version' in sys.argv and sys.argv[sys.argv.index('--version')+1]=='01.002.001' else '01.003.001'
abi=(root/'src/game'/ver/'menu_abi.h').read_text()
VERSIONS={
    '01.003.001': dict(state=0xe6e0000, pad=0x8ec9300, full=0x8badd50, add=0x519f100, start=0x519e170, lookup=0x1e19c40, f_loc=0xe6b5a80, f_title=0xe6b5aa0),
    '01.002.001': dict(state=0xe7c4000, pad=0x8f69300, full=0x8c42a40, add=0x52c0010, start=0x52bf070, lookup=0x1f6b340, f_loc=0xe799360, f_title=0xe799380),
}
V=VERSIONS[ver]

def sequence(name):
    body=abi.split(' '+name+'[] = {')[1].split('};')[0]
    return [int(n,16) for n in re.findall('0x[0-9a-f]+',body)]

def verify(shared,fgng=False):
    u=uc.Uc(uc.UC_ARCH_X86,uc.UC_MODE_64)
    u.mem_map(base,0xe840000)
    u.mem_map(stack,0x10000)
    name='both' if shared else 'fgng' if fgng else 'solo'
    dump=(root/'src/obj'/(name+'.bin')).read_bytes()
    u.mem_write(base+0xe800000,dump[:0x40000])
    u.mem_write(base+V['state'],dump[0x40000:0x44000])
    def read(addr,fmt):
        return struct.unpack('<'+fmt,u.mem_read(addr,struct.calcsize('<'+fmt)))[0]
    def q(addr): return read(addr,'Q')
    def d(addr): return read(addr,'I')
    def put(addr,fmt,v): u.mem_write(addr,struct.pack('<'+fmt,v))
    def call(addr):
        u.reg_write(x.UC_X86_REG_RSP,stack+0xf008)
        put(stack+0xf008,'Q',stack+0xb000)
        u.emu_start(addr,stack+0xb000,count=5000)
        assert u.reg_read(x.UC_X86_REG_RIP)==stack+0xb000
        return u.reg_read(x.UC_X86_REG_RAX)
    for i in range(17): put(q(base+0xe806090+16*i),'I',0x500+i)
    full=base+V['full']
    add=base+V['add']
    start=base+V['start']
    u.mem_write(full,b'\xc3')
    u.mem_write(add,b'\xc3')
    if fgng:
        # FGNG's hooks and code. The game goes on after the lookup's first 8 bytes:
        # its answer here is 0x7777, its page call's 0x5555.
        u.mem_write(base+V['pad'],dump[0x44000:0x46d00])
        u.mem_write(base+V['lookup'],dump[0x46d00:0x46d08])
        u.mem_write(start,dump[0x46d08:0x46d0d])
        u.mem_write(base+V['lookup']+8,bytes.fromhex('b877770000415e415f5dc3'))
        u.mem_write(full,bytes.fromhex('b855550000c3'))
    else:
        u.mem_write(start,bytes(sequence('visit_site')))
        u.mem_write(base+V['lookup'],bytes(sequence('lookup_site')))
    def collect(u,addr,size,data):
        ctx,row=u.reg_read(x.UC_X86_REG_RDI),u.reg_read(x.UC_X86_REG_RSI)
        assert d(ctx+16)==page
        pending.append(q(q(q(row)+8)))
    u.hook_add(uc.UC_HOOK_CODE,collect,begin=add,end=add)
    def field(obj,key):
        u.reg_write(x.UC_X86_REG_RDI,obj)
        u.reg_write(x.UC_X86_REG_RSI,d(base+key))
        return call(q(q(obj)+8))
    def label(key):
        u.reg_write(x.UC_X86_REG_RSI,key)
        obj=call(base+V['lookup'])
        # Take the text as the game does, through the object's own functions.
        for i in range(8):
            u.reg_write(x.UC_X86_REG_RDI,obj)
            u.reg_write(x.UC_X86_REG_RDX,stack+0x800)
            put(stack+0x818,'Q',0)
            answer=call(q(q(obj)+8*i))
            assert answer==(i==2) and q(stack+0x818)==(q(obj+8) if i==2 else 0),(i,answer)
        return bytes(u.mem_read(q(obj+8),144)).split(b'\0')[0].decode('ascii')
    def option(index):
        # Look up the key through the native two-group table, then run
        # the installed text lookup just as we do for the row titles.
        h=index
        for shift,prime in ((16,0x85ebca6b),(13,0xc2b2ae35)):
            h=(h^(h>>shift))*prime & 0xffffffff
        h^=h>>16
        header=base+0xe827050
        assert d(header+24)==2
        g=q(header+32)+((h>>7)&1)*144
        tags=u.mem_read(g,16)
        assert 128 in tags
        keys=[d(g+20+8*i) for i,t in enumerate(tags) if t==(h&127) and d(g+16+8*i)==index]
        assert len(keys)==1,(index,keys)
        return keys[0]
    for i in range(14):
        assert option(i)==0xabc000+i
    for key in sequence('le_keys') if shared else []:
        assert label(key)
    if fgng:            # a key that is nobody's still reaches the game, registers kept
        for r,v in ((x.UC_X86_REG_RBP,0x11),(x.UC_X86_REG_R14,0x22),(x.UC_X86_REG_R15,0x33)): u.reg_write(r,v)
        for key in (0x12345678,menu.joaat('vip_qssr_input')):
            u.reg_write(x.UC_X86_REG_RSI,key)
            assert (call(base+V['lookup'])==0x7777)==(key==0x12345678)
            assert [u.reg_read(r) for r in (x.UC_X86_REG_RBP,x.UC_X86_REG_R14,x.UC_X86_REG_R15)]==[0x11,0x22,0x33]
            assert u.reg_read(x.UC_X86_REG_RSP)==stack+0xf010
    counts=[]
    for page in (0xf2c8edfe,menu.joaat('leonida_page_play'),0x8cb118f1,0x8cb118f1):
        pending=[]
        put(stack+0x22c,'I',page)
        u.reg_write(x.UC_X86_REG_R12,stack)
        u.reg_write(x.UC_X86_REG_RSP,stack+0xf000)
        u.emu_start(start,start+5,count=5000)
        assert u.reg_read(x.UC_X86_REG_RIP)==start+5
        if fgng:
            assert u.reg_read(x.UC_X86_REG_RSP)==stack+0xf000 and u.reg_read(x.UC_X86_REG_RAX)==0x5555
        seen=[]
        for obj in pending:
            loc=field(obj,V['f_loc'])
            if page in (d(loc),d(loc+4)):
                title=d(field(obj,V['f_title']))
                seen.append(label(title))
                if page==0x8cb118f1:
                    desc=label(d(loc+20))
                    assert label(d(loc+8))=='Upscaling' and desc
                    record=struct.unpack('<20I',u.mem_read(loc,80))
                    row=len(seen)-1
                    assert record[6]==[0,2,2,1,0][row]
                    if row in (1,2):
                        assert record[7]==0x70000001 and '1 =' not in desc
                        lo,hi=(14,22) if row==1 else (23,25)
                        assert record[10:15]==(lo,hi,1,lo,hi)
                        names=[label(option(i)) for i in range(lo,hi+1)]
                        assert names==(['1440p','1112p','1080p','1008p','960p','900p','846p','720p','480p']
                                       if row==1 else ['1440p','1800p','2160p']),names
                        value=d(base+0xe826000+4*row)
                        assert label(option(value))==('1112p' if row==1 else '1440p')
        if page==0x8cb118f1:
            assert seen==['QSSR','QSSR Input','QSSR Output','QSSR Sharpness','QSSR Sharp Textures'],seen
        else:
            assert not any('QSSR' in s for s in seen)
        counts.append(len(seen))
    assert counts==([47,18,5,5] if shared else [0,0,5,5]),counts
    print(name,'LEONIDA, PLAY, Display, reopened Display:',counts)

if __name__=='__main__':
    verify(False)
    verify(False,True)
    if '--shared' in sys.argv: verify(True)
