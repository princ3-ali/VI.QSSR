"""Exercise the compiled PS5 adapter with simulated renderer and PSML callbacks.
Run after qssr/build.py. Requires clang and Unicorn, no GPU or console.
"""
import re
import struct
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

import unicorn as uc
from unicorn import x86_const as x

ver = '01.002.001' if '--version' in sys.argv and sys.argv[sys.argv.index('--version')+1]=='01.002.001' else '01.003.001'
VERSIONS = {
    '01.003.001': dict(
        exp=0x61f5a43, view=0xb32f990, vt=0xa2a85d0, taa=0x61f9980, rec=0x61f5780, copy=0x61fbe40,
        def_scale=0x9bda204, provider=0xb32ed18, lod_mode=0xe2af0c4, mask_slot=0xb32fd36,
        dims=0x64143a0, draw_site=0x61f5ca0, resize_site=0x6414689, scale_site=0x61f98e0,
        apply_site=0x36f9c5d, out_off=0x9e0, raw_off=0xdb0,
        allocate=0x8ec6980, free=0x8ec6990, light_index=0xbe6093c, light_buffers=0xbe605e0,
        light_flip=0x6178be4, light_use=0x2005d3, padding=0x8ec9310,
    ),
    '01.002.001': dict(
        exp=0x62e6f23, view=0xb3d2db0, vt=0xa34c440, taa=0x62eae60, rec=0x62e6c60, copy=0x62ed320,
        def_scale=0x9c7b9ec, provider=0xb3d2138, lod_mode=0xe392a44, mask_slot=0xb3d3156,
        dims=0x64fe0a0, draw_site=0x62e7180, resize_site=0x64fe389, scale_site=0x62eadc0,
        apply_site=0x384294b, out_off=0x9c0, raw_off=0xd90,
        allocate=0x8f669a0, free=0x8f669b0, light_index=0xbf03abc, light_buffers=0xbf03760,
        light_flip=0x626ab94, light_use=0x21aa8b, padding=0x8f69310,
    ),
}
V = VERSIONS[ver]
src = Path(__file__).resolve().parents[1]/'src'
header = (src/'obj'/ver/'qssr_code.h').read_text()
code = bytes(map(int,header.split('qs_code[] = {')[1].split('};')[0].split(',')))
packets = bytes(map(int,header.split('qs_packets[] = {')[1].split('};')[0].split(',')))
pm4 = int(re.search(r'QS_PM4==(\d+)u',header)[1])
# --placed FILE: the bytes the host wrote for code moved around another mod.
placed = Path(sys.argv[sys.argv.index('--placed')+1]) if '--placed' in sys.argv else None
routes = {}
originals = {}
for line in header.split('qs_routes[] = {')[1].split('};')[0].splitlines():
    if not line.strip():
        continue
    address, size, *pieces = re.findall(r'0x[0-9a-f]+|\d+',line)
    assert len(pieces)==2*int(size)
    originals[int(address,16)] = bytes(map(int,pieces[:int(size)]))
    routes[int(address,16)] = bytes(map(int,pieces[int(size):]))


def layout():
    fields = ['report.active','report.phase','report.width','report.height',
              'report.input','report.sharpness','report.input_scale','report.frames','report.skipped','report.requested',
              'report.snapshots','report.bypasses','report.retained','report.launches','report.aux_frames','report.dirty','report.sharp',
              'night','night_page','report.bytes',
              'api.dispatch','context','input_lines','output_lines','input_scale','output_scale']
    with TemporaryDirectory() as directory:
        exe = Path(directory)/'layout.exe'
        c = Path(directory)/'layout.c'
        c.write_text('#include "qssr.h"\n#include <stdio.h>\nint main(void){\n'+
                     ''.join(f'printf("%zu\\n",offsetof(struct qs_state,{f}));\n' for f in fields)+
                     'printf("%u\\n%u\\n%u\\n%u\\n",QS_STATE,QS_CODE,QS_BOUND,QS_STANDBY);}\n')
        subprocess.run(['clang','-m64','-I',src/'qssr','-I',src/'game'/ver,c,'-o',exe],check=True)
        return dict(zip(fields+['state','code','bound','standby'],
                        map(int,subprocess.check_output([exe]).split())))


def exposure():
    # Reproduce the legacy recorder on an empty exposure handle. No user
    # game data is needed beyond the bytes verified by the build.
    at=V['exp']
    u=uc.Uc(uc.UC_ARCH_X86,uc.UC_MODE_64)
    u.mem_map(at&~4095,4096)
    u.mem_write(at,originals[at])
    try:
        u.emu_start(at,at+17,count=10)
    except uc.UcError as exc:
        assert exc.errno==uc.UC_ERR_READ_UNMAPPED and u.reg_read(x.UC_X86_REG_RIP)==at
    else:
        raise AssertionError('Expected old exposure read to require a valid handle')
    u.mem_write(at,routes[at])
    u.ctl_remove_cache(at,at+17)
    for rcx in (0,0x40081000):
        u.reg_write(x.UC_X86_REG_RCX,rcx)
        u.reg_write(x.UC_X86_REG_RDX,0xffffffff)
        u.emu_start(at,at+17,count=10)
        assert u.reg_read(x.UC_X86_REG_RIP)==at+17 and u.reg_read(x.UC_X86_REG_RDX)==0
    print('Original null exposure read reproduced. Internal exposure avoids the optional handle.')


NIGHT = bytes(map(int,header.split('qs_night_code[] = {')[1].split('};')[0].split(',')))
NIGHT_FIX = list(map(int,header.split('qs_night_fixups[] = {')[1].split('};')[0].split(',')))
NIGHT_HOME = int(re.search(r'QS_NIGHT==(\d+)u',header)[1])


def night_places():
    """What the host compares with the game: xor byte [index],1 and the code that picks a buffer."""
    found=re.findall(r'\{(0x[0-9a-f]+)u,(\d+),\{([\d,]+)\}\}',header.split('qs_night_checks[] = {')[1].split('};')[0]+'}')
    (flip,_,a),(use,_,b)=found
    flip,use=int(flip,16),int(use,16)
    a,b=(bytes(map(int,v.split(','))) for v in (a,b))
    rel=lambda code,at:struct.unpack_from('<i',code,at)[0]
    assert (flip,use)==(V['light_flip'],V['light_use'])
    assert len(a)==7 and a[:2]==b'\x80\x35' and a[6]==1 and flip+7+rel(a,2)==V['light_index']
    assert len(b)==22 and b[:3]==b'\x48\x63\x05' and use+7+rel(b,3)==V['light_index']
    assert b[7:10]==b'\x48\x8d\x0d' and use+14+rel(b,10)+0x38==V['light_buffers'] and b[14:]==bytes.fromhex('488b3b488b44c138')


def night(base, offsets, rva):
    """The night fix as machine code, moved to rva as the host does it."""
    u=uc.Uc(uc.UC_ARCH_X86,uc.UC_MODE_64)
    mapped=set()

    def put(p,data):
        for page in range(p&~4095,p+len(data),4096):
            if page not in mapped:
                u.mem_map(page,4096)
                mapped.add(page)
        u.mem_write(p,data)

    def write(p,fmt,*args):
        put(p,struct.pack('<'+fmt,*args))

    def get(p,fmt):
        return struct.unpack('<'+fmt,u.mem_read(p,struct.calcsize('<'+fmt)))

    moved=bytearray(NIGHT)
    for at in NIGHT_FIX:
        struct.pack_into('<I',moved,at,(struct.unpack_from('<I',moved,at)[0]+NIGHT_HOME-rva)&0xffffffff)
    entry,state=base+rva,base+offsets['state']
    data=0x7000000000
    page,cb,context,scene,chain,screen,tls,top,stop=(data+i*0x100000 for i in range(9))
    map_call=data+0x900000
    allocate,free,index,buffers=(base+a for a in (V['allocate'],V['free'],V['light_index'],V['light_buffers']))
    put(entry,bytes(moved)); put(state,bytes(528)); put(page-4096,bytes(0x6000)); put(top-0x4000,bytes(0x5000))
    put(context,bytes(0xa000)); put(cb,bytes(0x3000)); put(stop,b'\xf4')
    for p in (allocate,free,map_call): put(p,b'\xc3')
    write(context+0x9d44,'B',1)
    write(tls,'Q',tls); write(tls-40,'Q',cb+0x2000-0x12610); u.reg_write(x.UC_X86_REG_FS_BASE,tls)
    words=cb+0x2000
    write(index,'I',0)
    for i in range(2):
        b=scene+0x100*i
        write(b,'Q2IQQ',0,1,16,0,0); write(b+8,'I',1); write(b+12,'H',16); write(b+24,'Q',0x300000+16*i)
        write(buffers+8*i,'Q',b)
    write(chain+40,'Q',chain+0x100); write(chain+0x100+24,'Q',chain+0x200)
    write(chain+0x200,'4I',(screen>>8)&0xffffffff,0x04d00000|screen>>40,0,0x90000fac)
    inputs=chain+0x300
    write(inputs,'22Q',*[chain if i==6 else 0 for i in range(22)])
    write(state+offsets['night'],'2Q',entry,map_call)
    write(state+offsets['context'],'Q',context)
    write(state+offsets['report.bytes'],'Q',0x4b90000)
    kept=[x.UC_X86_REG_RBX,x.UC_X86_REG_RBP,x.UC_X86_REG_R12,x.UC_X86_REG_R13,x.UC_X86_REG_R14,x.UC_X86_REG_R15]
    for k in kept: u.reg_write(k,0x904000+k)
    touched=[]
    allowed=[(page,page+0x4000),(cb,cb+0x3000),(context+0x9d44,context+0x9d45),(top-0x1000,top),
             (state+offsets['night'],state+offsets['night']+16)]

    def store(u,_,addr,size,value,__):
        assert any(a<=addr and addr+size<=b for a,b in allowed+[(frame_at,frame_at+112)]),hex(addr)

    def called(u,addr,size,_):
        assert u.reg_read(x.UC_X86_REG_RSP)%16==8
        a,b,c,d,e,f=(u.reg_read(r) for r in (x.UC_X86_REG_RDI,x.UC_X86_REG_RSI,x.UC_X86_REG_RDX,x.UC_X86_REG_RCX,x.UC_X86_REG_R8,x.UC_X86_REG_R9))
        touched.append(addr)
        if addr==allocate:
            assert (a,b,c)==(0x4000,0x4000,12); write(d,'Q',0x77770000)
        elif addr==map_call:
            assert (b,c,d,e,f)==(0x4000,0x33,0,0x77770000,0x4000); write(a,'Q',page)
        u.reg_write(x.UC_X86_REG_RAX,0)

    frame_at=chain+0x600
    u.hook_add(uc.UC_HOOK_MEM_WRITE,store)
    for p in (allocate,free,map_call): u.hook_add(uc.UC_HOOK_CODE,called,begin=p,end=p)

    def call(a,b):
        write(top-8,'Q',stop)
        u.reg_write(x.UC_X86_REG_RSP,top-8)
        u.reg_write(x.UC_X86_REG_RDI,a); u.reg_write(x.UC_X86_REG_RSI,b)
        u.emu_start(entry,stop,count=40000)
        assert u.reg_read(x.UC_X86_REG_RIP)==stop and u.reg_read(x.UC_X86_REG_RSP)==top
        assert [u.reg_read(k) for k in kept]==[0x904000+k for k in kept]
        return u.reg_read(x.UC_X86_REG_RAX)&0xffffffff

    put(page,b'\xa5'*0x4000)
    call(0,0)
    assert touched==[allocate,map_call] and get(state+offsets['night'],'2Q')==(entry,page)
    assert bytes(u.mem_read(page,0x4000))==bytes(0x4000)
    used=0
    for n in range(200):
        a=1.1 if n%3 else 0.9
        now=n&1
        write(index,'I',now)
        write(state+offsets['report.frames'],'I',n)
        write(words,'7Q',cb,cb+0x2000,cb,cb+0x2000,0,0,0)
        fits=call(inputs,0)
        assert fits==(n!=1)
        slot=page+n%64*256
        copies=get(cb,'14I')
        for i,(source,to) in enumerate(((0x300000+16*now,slot),(screen,slot+64))):
            assert copies[7*i:7*i+7]==(0xc0055000,0xe0302000,source&0xffffffff,source>>32,to&0xffffffff,to>>32,0x40000010)
        assert get(words+16,'Q')==(cb+56,)
        textures=(1,2,3,4,0,0)
        write(frame_at,'6Q15If',*textures,*[0x3f800000,0,0,1920,1080,0,0,0,0,0,0,0,0,0,11],0.5)
        call(0,frame_at)
        got=get(frame_at,'6Q15If')
        assert get(context+0x9d44,'B')==(int(n==0),)
        if n:
            used+=1
            assert got[:4]==textures[:4] and got[5]==0 and got[6+14]==9 and got[21]==0.5
            assert abs(struct.unpack('<f',struct.pack('<I',got[6]))[0]*0.8-1)<0.15
            assert get(got[4],'8I')==((slot>>8)&0xffffffff,0x04d00000|slot>>40,0,0x90000fac,0,0,0,0)
        else: assert got[4]==0 and got[6]==0x3f800000 and got[6+14]==11
        # the GPU
        write(slot,'4f',a,1/a,0,0); write(slot+64,'4f',0.8,0,0,0)
    assert get(page+128,'4I')[1:]==(1,used,1)


def check(base, offsets, iw, ih, oh, with_night=0):
    ow=oh*16//9
    input_bits=struct.unpack('<I',struct.pack('<f',ih/2160))[0]
    output_bits=struct.unpack('<I',struct.pack('<f',oh/2160))[0]+(oh==1800)
    u=uc.Uc(uc.UC_ARCH_X86,uc.UC_MODE_64)
    mapped=set()

    def put(p,data):
        for page in range(p&~4095,p+len(data),4096):
            if page not in mapped:
                u.mem_map(page,4096)
                mapped.add(page)
        u.mem_write(p,data)

    def write(p,fmt,*args):
        put(p,struct.pack('<'+fmt,*args))

    def get(p,fmt):
        return struct.unpack('<'+fmt,u.mem_read(p,struct.calcsize('<'+fmt)))

    state=base+offsets['state']
    view=base+V['view']
    vt=base+V['vt']
    taa=base+V['taa']
    rec=base+V['rec']
    copy=base+V['copy']
    cmd=base+0x18001000
    params=cmd+0x200
    submit=cmd+0x500
    context=cmd+0x600
    at_night=cmd+0x680
    top=base+0x16010000
    rbp=top+0x200
    out=top+V['out_off']
    raw=top+V['raw_off']
    end=top+0x3000
    put(top-0x10000,bytes(0x14000))
    put(state,bytes(528))
    if placed:
        for line in placed.read_text().splitlines():
            rva,byte=(int(v,16) for v in line.split())
            put(base+rva,bytes([byte]))
    else:
        put(base+offsets['code'],code)
        put(base+pm4,packets)
        for rva,block in routes.items():
            put(base+rva,block)
    write(base+V['def_scale'],'f',2/3)
    write(base+V['provider'],'Q',view)
    write(base+V['lod_mode'],'II',1,0)
    write(view,'Q',vt)
    write(vt+104,'Q',taa)
    tls=cmd+0x2000
    u.reg_write(x.UC_X86_REG_FS_BASE,tls)
    write(tls,'Q',tls)
    write(tls-40,'Q',cmd-0x12610)
    gpu=cmd+0x4000
    put(gpu,bytes(0x10000))
    target=cmd+0x800
    alt=cmd+0x840
    for i in range(7):
        h=target+64*i
        write(h,'6Q',0,h,0,h,0,h)
    write(raw,'6Q',target+128,target+192,0,0,0,target+256)
    write(view+68,'4I',iw,ih,ow,oh)
    write(view+248,'ff',0.25,-0.5)
    write(base+V['mask_slot'],'H',0x634)
    write(view+328,'5Q',1,2,3,4,5)
    write(view+260,'4I',0,2,0,0x3f666666)
    write(raw+112,'Q',target+128)
    write(raw+136,'Q',target+192)
    write(state,'BBHH',1,offsets['standby'],ow,oh)
    # Start at a different size. The display rebuild has to pick up the one asked for.
    other = 960 if ih==480 else 480
    other_bits = struct.unpack('<I',struct.pack('<f',other/2160))[0]
    initial,requested = (other,other_bits),(ih,input_bits)
    for f,v in [('report.input',initial[0]),('report.input_scale',initial[1]),('output_lines',oh),('output_scale',output_bits),
                ('input_lines',requested[0]),('input_scale',requested[1])]:
        write(state+offsets[f],'I',v)
    write(state+offsets['api.dispatch'],'Q',submit)
    write(state+offsets['context'],'Q',context)
    # The two game calls end in stub returns. Use the generated redirect
    # for the PSML callback so this also verifies stack alignment and ABI.
    dims=base+V['dims']
    for address in (taa,submit,dims,copy,at_night):
        put(address,b'\xc3')
    if with_night: write(state+offsets['night'],'Q',at_night)
    put(rec,b'\x48\x83\xec\x08\xe9'+struct.pack('<i',base+V['draw_site']-rec-9))
    put(base+V['draw_site']+5,b'\x48\x83\xc4\x08\xc3')
    tex=[cmd+0x80+i*32 for i in range(4)]
    for i,fmt in enumerate([71,71,29,22]):
        w,h=(iw,ih) if i else (ow,oh)
        write(tex[i],'8I',12+i,((w-1)&3)<<30|(fmt<<20),((h-1)<<14)|((w-1)>>2),
              0x91b00fac,0,0x700000,0,0)
    history=[target+320,target+384]
    write(view+632,'2Q',*history)
    for n,handle in enumerate(history):
        desc=cmd+0xb00+n*32
        write(desc,'8I',70+n,*get(tex[0]+4,'7I'))
        write(handle+24,'Q',desc)
    for h in (target,alt):
        write(h+24,'Q',tex[0])
    write(params,'6Q',*tex,0,0)
    write(params+60,'II',iw,ih)
    write(params+104,'I',1)
    regs=[x.UC_X86_REG_RDI,x.UC_X86_REG_RSI,x.UC_X86_REG_RDX]
    rsp=x.UC_X86_REG_RSP
    kept=[x.UC_X86_REG_RBX,x.UC_X86_REG_RBP,x.UC_X86_REG_R12,x.UC_X86_REG_R13,
          x.UC_X86_REG_R14,x.UC_X86_REG_R15]
    for k in kept:
        u.reg_write(k,0x904000+k)
    u.reg_write(x.UC_X86_REG_R14,view)
    u.reg_write(x.UC_X86_REG_RBP,rbp)
    saved=[u.reg_read(k) for k in kept]
    calls=[]

    def event(u,addr,size,_):
        assert u.reg_read(rsp)%16==8
        a,b,c=map(u.reg_read,regs)
        calls.append(addr)
        if addr==taa:
            assert (a,b)==(out,view) and get(c+61,'B')==(int(previous),)
            assert get(c,'6Q')==get(raw,'6Q')
            assert get(view+0xa8,'I')==(1 if entering and detail and iw<ow else 2,)
            write(a,'7Q',*outputs)
            write(gpu,f'{len(stock)}I',*stock)
            write(cmd+16,'Q',gpu+start)
            u.reg_write(x.UC_X86_REG_RAX,out)
        elif addr==at_night:                 # the scene inputs, then the private frame
            if calls[-2]==taa:
                assert (a,b)==(raw,0)
                u.reg_write(x.UC_X86_REG_RAX,int(frames%2))
            else:
                assert a==0 and calls[-2]==rec and b!=params and get(b,'4Q')==tuple(tex)
        elif addr==rec:
            assert c==raw and a<top and b!=view
            assert get(b+264,'I')==(int(drawing and not rebuild and (not with_night or frames%2)),)
            assert get(b+88,'Q')==(override or target,)
            assert get(b+144,'Q')==(context,) and get(b+332,'B')==(int(masks),)
            if masks:
                assert get(b+560,'H')==(0x634,) and get(b+444,'I')==(3,)
                assert get(b+496,'5Q')==(1,2,3,4,5)
                assert get(b+428,'ii')==(-1,2)
            else:
                assert get(b+560,'H')==(0,)
            assert get(b+224,'4f')==(-0.25,-0.25,0.5,0.5)
            assert get(b+272,'4I')==(iw,ih,ow,oh)
            for k,v in zip(regs,[context,cmd,params]):
                u.reg_write(k,v)
        elif addr==copy:
            assert a!=view and calls[-2]==submit
            assert get(a+88,'Q')==(history[slot],) and get(a+136,'Q')==(0,)
            assert get(a+156,'I')==(0,) and get(a+465,'B')==(0,)
            assert get(a+632,'Q')==(override or target,)
            assert get(gpu,'I')==get(gpu+28,'I')==(0xc0031000,)
        elif addr==submit:
            assert (a,b)==(context,cmd) and c!=params and calls[-2]==(at_night if with_night else rec)
            assert get(c,'4Q')==tuple(tex) and get(c+104,'I')==((11 if sharp else 3),)
            assert get(c+108,'f')==(sharp,)
            if problem!='empty':
                write(gpu+start,'6I',0xc0031000 if problem=='padding' else 0xc0031502,
                      32,24,1,1,0xeff91000)
                write(cmd+16,'Q',gpu+start+49152)
                if problem=='roll':
                    write(cmd,'Q',gpu+start)
            u.reg_write(x.UC_X86_REG_RAX,int(problem=='error'))
        else:
            assert addr==dims

    for p in (taa,rec,submit,dims,copy,at_night):
        u.hook_add(uc.UC_HOOK_CODE,event,begin=p,end=p)
    previous=drawing=False
    frames=0
    active=0
    bypasses=0
    for enabled,override,problem in [
            (0,0,''),(1,alt,''),(1,0,''),(1,0,'alias'),(1,0,''),
            (1,alt,'extra'),(1,0,''),(1,0,'empty'),(1,alt,''),
            (1,0,'padding'),(1,0,'roll'),(1,0,'odd'),(1,0,''),
            (0,alt,''),(0,0,''),(1,0,''),(1,0,'error'),(1,0,'latched')]:
        calls.clear()
        sharp=(0,0.5,1.0)[frames%3]
        write(state+offsets['report.sharpness'],'f',sharp)
        rebuild=active!=enabled
        active=enabled
        if rebuild:
            write(state+offsets['report.requested'],'B',enabled)
            u.reg_write(rsp,top)
            u.emu_start(base+V['resize_site'],base+V['resize_site']+5,count=200)
            assert calls==[dims]
            calls.clear()
        write(top-8,'Q',end)
        u.reg_write(rsp,top-8)
        u.reg_write(regs[0],view)
        u.emu_start(base+V['scale_site'],end,count=200)
        assert get(view+144,'2I')==((input_bits,output_bits) if enabled else (0x3f2aaaab,0x3f2aaaab))
        assert u.reg_read(rsp)==top
        write(tex[1],'I',12 if problem=='alias' else 13)
        outputs=(target,101,102,103,104,105,override)
        slot=bypasses&1
        write(view+464,'BB',slot,slot^1)
        write(view+88,'7Q',*outputs)
        write(view+152,'B',int(problem=='extra'))
        masks=bool(override or problem=='padding')
        write(raw+96,'B',int(masks))
        write(raw+61,'B',0)
        write(cmd,'4Q',gpu,gpu+65536,gpu,gpu+65536)
        stock=[0xc0031502,(iw+7)//8,(ih+7)//8,1,1,0xc0007602,0x91,0xc0031502,(ow+7)//8,(oh+7)//8,1,1]
        stock+=[0xc0064902,0x528,0x20000000,0x1230,7,99,0,3]   # GTA's own release
        start=4*len(stock)
        if problem=='odd':
            stock[2]+=1
        entering=enabled and problem not in ('extra','latched')
        detail=frames%3!=1
        write(state+offsets['report.sharp'],'B',int(detail))
        write(view+0xa8,'I',2)     # the game's own, as after its reset
        u.reg_write(regs[1],view)
        u.emu_start(base+V['apply_site'],base+V['apply_site']+19,count=5000)
        bypass=enabled and not problem
        extra=[at_night] if with_night else []
        assert calls==[taa]+(extra+[rec]+extra+([] if problem=='alias' else [submit]) if entering else [])+([copy] if bypass else []), calls
        assert u.reg_read(x.UC_X86_REG_RIP)==base+V['apply_site']+19 and u.reg_read(rsp)==top
        assert u.reg_read(x.UC_X86_REG_RAX)==out
        assert [u.reg_read(k) for k in kept]==saved
        assert get(view+88,'7Q')==get(out,'7Q')==outputs
        assert get(raw+61,'B')==(0,)
        assert get(view+0xa8,'I')==(2,)
        if bypass:
            stock[0]=stock[7]=0xc0031000
            assert get(state+offsets['report.launches'],'I')==(1,)
        assert get(gpu,f'{len(stock)}I')==tuple(stock),problem
        if entering and problem not in ('alias','empty'):
            tail=get(gpu+start+49152-32,'8I')
            assert get(gpu+start+49152,'I')==(0,)
            # PSML's own commands are never changed.
            assert get(gpu+start+20,'I')==(0xeff91000,) and tail==(0,)*8
        put(gpu,bytes(0x10000))
        previous=bypass
        drawing=enabled and problem in ('','odd','roll','padding')
        frames+=int(drawing)
        bypasses+=int(bypass)
        assert get(state+offsets['report.dirty'],'B')==(int(bypass),)
        assert get(state+offsets['report.bypasses'],'I')==(bypasses,)
        assert get(state+offsets['report.frames'],'I')==(frames,)
        assert get(state+offsets['report.snapshots'],'I')==(bypasses,)
        assert get(view+632,'2Q')==tuple(history) and get(view+464,'BB')==(slot,slot^1)
        assert get(state+offsets['report.retained'],'I')==(frames-bypasses,)
    assert get(state+offsets['report.skipped'],'I')==(2,)
    assert get(state+offsets['report.aux_frames'],'I')==(1,)



if __name__=='__main__':
    exposure()
    fields=layout()
    for address in (0x400000,0x21248000,0x4400120000):
        for width,height in [(2560,1440),(1976,1112),(1920,1080),(1792,1008),(1706,960),(1600,900),(1504,846),(1280,720),(853,480)]:
            for output in (1440,1800,2160):
                check(address,fields,width,height,output)
                check(address,fields,width,height,output,1)
        print(f'{address:#x} all 27 size pairs, mask bindings, TAA skip, map history, live toggles and fallbacks passed')
    night_places()
    # as built, in the padding, and in the block
    for address in (0x400000,0x21248000,0x4400120000):
        for rva in (NIGHT_HOME,V['padding'],0xE8310D0): night(address,fields,rva)
    print(f'Night fix: {len(NIGHT)} bytes, run at 3 places, 200 frames each. Writes only what is its own')
