"""Compile the QSSR renderer adapter for all supported GTA VI versions."""
import hashlib
from pathlib import Path
import re
import struct
import sys

here = Path(__file__).resolve().parent
src = here.parent
from compile_device import compile_device, obj_root
import menu

# Only this build is hardware-tested. Never promote a local input to the reference.
MODULE_HASH = '3e038374368d196c9bc42cc0167e80a63f29d4413d7110e4233b3bfb3ae25a18'
MODULE_SIZE = 927818
# Both 01.003.001 and 01.002.001 use one immediate for the AMM pool and nine for accounting.
# PSML context sizes measured on base PS5 at 1080p input. Round each to
# the game's 2 MiB pool alignment without changing virtual address ranges.
POOL_BYTES = 6236 << 20
ALIGN = 2 << 20
RESERVE = (79233024 + ALIGN - 1) & -ALIGN
RESERVE_4K = (170459136 + ALIGN - 1) & -ALIGN

VERSIONS = {
    '01.003.001': dict(
        elf_hash='799f90f5a8a36a0b12a97e3b45b4ccea20200dcdb2a27584130ca054f5a18c81',
        text_size=0x8ec92cc,
        pool_sites=(0x806e3b,0xc41dd8,0xc42009,0x63b8558,0x66c1db2,
                    0x83f7794,0x83f7b84,0x84b84b4,0x8a6d8cc,0x8a6df48),
        pro=0xe003cd0,
        game=dict(qs_allocate=0x8ec6980, qs_free=0x8ec6990, qs_is_pro=0x8ec7540,
                  qs_canvas_width=0xbf9fc78, qs_canvas_height=0xcc8fff0,
                  qs_selected=0xb32ed08, qs_provider=0xb32ed18, qs_taa=0xb32f990,
                  qs_record=0x61f5780, qs_copy=0x61fbe40, qs_lod=0xe2af0c8, qs_lod_mode=0xe2af0c4,
                  qs_default_scale=0x9bda204, qs_mask_slot=0xb32fd36,
                  qs_continue_startup=0x6e7f4e0, qs_update_dimensions=0x64143a0),
        exposure_site=0x61f5a43,
        draw_site=0x61f5ca0, draw_target=0x423bd70,
        mask_hash_site=0x2889cf1, mask_slot_site=0x2889d0e,
        mask_flag_site=0x61f5e3f, mask_slot_load=0x61f5f03,
        mask_const_copy=0x61f5f12, mask_scene_flag=0x61f5f4b,
        mask_calls=((0x61f5f59,0x61d2990),(0x61f5faa,0x61c8a40),
                    (0x61f5fc5,0x61c8a40),(0x61f61be,0xd57850),
                    (0x61f64e7,0x61d3120),(0x61f64fd,0x61c8a40)),
        scale_site=0x61f98e0,
        taa_calls=(0x61fa581,0x61fb169,0x61fb56e), taa_call_target=0x931b60,
        taa_aux_site=0x61fb1cd, taa_aux_bytes='4180be98000000010f8525040000',
        copy_check1=0x61fbe61, copy_check2=0x61fbece, copy_check3=0x61fbee5,
        copy_call_site=0x61fbfcc, copy_call_target=0x248400, copy_flip=0x61fc000,
        apply_site=0x36f9c5d, apply_orig='488dbc24e0090000488d9424b00d0000ff5068',
        resize_site=0x6414689,
        startup_site=0x84595c2, pool_init_target=0x84b75c0,
        # The night fix, found by Gaarasu (Clippy95/VI.QSSR pull request #35)
        night=dict(qs_light_index=0xbe6093c, qs_light_buffers=0xbe605e0),
        night_flip_site=0x6178be4, night_use_site=0x2005d3,
    ),
    '01.002.001': dict(
        elf_hash='b7127e0e71ee99ee9b12367d9bfb2e4f0d8b366d7d718b22eaddcf091dfea65a',
        text_size=0x8f692dc,
        pool_sites=(0xc7a3e1,0xc7a627,0x148f3b7,0x64a230e,0x67a2cf2,
                    0x8480de4,0x84811d7,0x85443a4,0x8b032ec,0x8b03968),
        pro=0xe0e7650,
        game=dict(qs_allocate=0x8f669a0, qs_free=0x8f669b0, qs_is_pro=0x8f67550,
                  qs_canvas_width=0xc042d18, qs_canvas_height=0xcd74850,
                  qs_selected=0xb3d2128, qs_provider=0xb3d2138, qs_taa=0xb3d2db0,
                  qs_record=0x62e6c60, qs_copy=0x62ed320, qs_lod=0xe392a48, qs_lod_mode=0xe392a44,
                  qs_default_scale=0x9c7b9ec, qs_mask_slot=0xb3d3156,
                  qs_continue_startup=0x6f65660, qs_update_dimensions=0x64fe0a0),
        exposure_site=0x62e6f23,
        draw_site=0x62e7180, draw_target=0x43875a0,
        mask_hash_site=0x29a0471, mask_slot_site=0x29a048e,
        mask_flag_site=0x62e731f, mask_slot_load=0x62e73e3,
        mask_const_copy=0x62e73f2, mask_scene_flag=0x62e742b,
        mask_calls=((0x62e7439,0x62c5200),(0x62e748a,0x62bb350),
                    (0x62e74a5,0x62bb350),(0x62e769e,0x11de090),
                    (0x62e79c7,0x62c5990),(0x62e79dd,0x62bb350)),
        scale_site=0x62eadc0,
        taa_calls=(0x62eba61,0x62ec649,0x62eca4e), taa_call_target=0x920b80,
        taa_aux_site=0x62ec6ad, taa_aux_bytes='4180be98000000010f8525040000',
        copy_check1=0x62ed341, copy_check2=0x62ed3ae, copy_check3=0x62ed3c5,
        copy_call_site=0x62ed4ac, copy_call_target=0x26a900, copy_flip=0x62ed4e0,
        apply_site=0x384294b, apply_orig='488dbc24c0090000488d9424900d0000ff5068',
        resize_site=0x64fe389,
        startup_site=0x84e4c92, pool_init_target=0x85434b0,
        # The same two places, found in the running game with the patterns of that pull request
        night=dict(qs_light_index=0xbf03abc, qs_light_buffers=0xbf03760),
        night_flip_site=0x626ab94, night_use_site=0x21aa8b,
    ),
}

def identify_elf(path):
    data = Path(path).read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    for ver, spec in VERSIONS.items():
        if digest == spec['elf_hash']:
            return ver, memoryview(data)[0x4000:0x4000+spec['text_size']]
    raise ValueError(f'Unsupported game executable {path}.')

def layout(ver):
    header=(src/'game'/ver/'data_qssr.h').read_text()
    return tuple(int(re.search(r'#define QS_'+key+r'\s+(0x\w+)u',header)[1],16)
                 for key in ('CODE','LIMIT','STATE','END','PM4','PM4_END'))

def night_layout(ver):
    header=(src/'game'/ver/'data_qssr.h').read_text()
    return tuple(int(re.search(r'#define '+key+r'\s+(0x\w+)u',header)[1],16) for key in ('QS_NIGHT','QS_NIGHT_END'))

def night_checks(spec):
    """Two places in the game's code that name its two values. The index flips once a frame, and
    the two buffers follow it. The host looks at both before it uses the addresses."""
    index,buffers=(spec['night'][key] for key in ('qs_light_index','qs_light_buffers'))
    flip,use=spec['night_flip_site'],spec['night_use_site']
    return [(flip,b'\x80\x35'+struct.pack('<i',index-(flip+7))+b'\x01'),
            (use,b'\x48\x63\x05'+struct.pack('<i',index-(use+7))+
                 b'\x48\x8d\x0d'+struct.pack('<i',buffers-0x38-(use+14))+bytes.fromhex('488b3b488b44c138'))]

def jump(op, site, to):
    return bytes([op])+struct.pack('<i',to-(site+5))

def routes(spec, text, symbols, state):
    game = spec['game']
    # Every route declares its expected bytes here. An optional local game
    # image verifies those constants. The host checks them again at launch.
    def expect(site, old):
        if text is not None and text[site:site+len(old)]!=old:
            raise ValueError(f'Unexpected renderer instructions at {site:#x}: got {bytes(text[site:site+len(old)]).hex()} expected {old.hex()}')

    def checked(site, old, new):
        expect(site,old)
        if len(new)>len(old):
            raise ValueError(f'Replacement too long at {site:#x}')
        return site,old,new.ljust(len(old),b'\x90')
    # Leave provider selection, capabilities, history re-use and presentation
    # intact. Use only the graphics recorder with our transient view.
    site=game['qs_record']+0x36
    def compare(target):
        return b'\x80\x3d'+struct.pack('<i',target-(site+7))+b'\x01'
    yield checked(site,compare(spec['pro']),compare(state))
    # The recorder walks the Pro exposure handle before dispatch, even when
    # PSML will ignore it. Pass a null optional descriptor instead. The
    # entry below is after all four mandatory textures have been prepared.
    site=spec['exposure_site']
    exposure=bytes.fromhex('488b41084885c07408488b4028488b5018')
    expect(site+len(exposure),bytes.fromhex('488995'))
    yield checked(site,exposure,bytes.fromhex('31d2eb0d'))
    site=spec['draw_site']
    yield checked(site,jump(0xe8,site,spec['draw_target']),jump(0xe8,site,symbols['qs_draw']))
    # Native PSML mask path. Verify the shared TAA2 constant binding,
    # view flag, scene flag, and the same-size and scaled branches. None
    # of these instructions are replaced.
    checked(spec['mask_hash_site'],bytes.fromhex('bf92dcebe4be03000000'),b'')
    checked(spec['mask_slot_site'],bytes.fromhex('668905')+struct.pack('<i',game['qs_mask_slot']-(spec['mask_slot_site']+7)),b'')
    checked(spec['mask_flag_site'],bytes.fromhex('4180bf4c010000010f85b5060000'),b'')
    checked(spec['mask_slot_load'],bytes.fromhex('410fb7b730020000'),b'')
    checked(spec['mask_const_copy'],bytes.fromhex('498d9760010000b9d0000000'),b'')
    checked(spec['mask_scene_flag'],bytes.fromhex('41807d60010f8580050000'),b'')
    for site,target in spec['mask_calls']:
        checked(site,jump(0xe8,site,target),b'')
    site=spec['scale_site']
    scale=b'\xc4\xe2\x79\x18\x05'+struct.pack('<i',game['qs_default_scale']-site-9)
    yield checked(site,scale+bytes.fromhex('c5f8138790000000c3'),jump(0xe9,site,symbols['qs_scale']))
    # Keep GTA's TAA provider and its auxiliary / pause paths. Intercept
    # normal apply so the recorded interval belongs to this invocation.
    for site in spec['taa_calls']:
        checked(site,jump(0xe8,site,spec['taa_call_target']),b'')
    checked(spec['taa_aux_site'],bytes.fromhex(spec['taa_aux_bytes']),b'')
    # Standard unscaled history copy, then the provider's slot flip.
    checked(spec['copy_check1'],bytes.fromhex('83bf9c000000007446'),b'')
    checked(spec['copy_check2'],bytes.fromhex('488b8f880000004885c97504488b4f58'),b'')
    checked(spec['copy_check3'],bytes.fromhex('0fb687d10100004c8b7908488b84c7780200004c8b7008'),b'')
    checked(spec['copy_call_site'],jump(0xe8,spec['copy_call_site'],spec['copy_call_target']),b'')
    checked(spec['copy_flip'],bytes.fromhex('8a87d0010000b10128c1888fd00100008887d1010000c3'),b'')
    for site,old in night_checks(spec): checked(site,old,b'')
    site=spec['apply_site']
    original=bytes.fromhex(spec['apply_orig'])
    yield checked(site,original,original[:8]+jump(0xe8,site+8,symbols['qs_apply']))
    site=spec['resize_site']
    yield checked(site,jump(0xe8,site,game['qs_update_dimensions']),jump(0xe8,site,symbols['qs_resize']))
    # Only after the main memory pool is successfully reserved. Keep the
    # original setup call and its error paths completely unchanged.
    site=spec['startup_site']
    expect(site-5,jump(0xe8,site-5,spec['pool_init_target']))
    startup=checked(site,jump(0xe8,site,game['qs_continue_startup']),jump(0xe8,site,symbols['qs_after_pool']))
    original=struct.pack('<Q',POOL_BYTES)
    pool_sites=spec['pool_sites']
    if text is not None and tuple(m.start() for m in re.finditer(re.escape(original),text))!=pool_sites:
        raise ValueError('Incomplete or changed direct memory accounting')
    for site in pool_sites:
        yield checked(site,original,struct.pack('<Q',POOL_BYTES-RESERVE))
    # Publish activation only after installing the entire budget.
    yield startup

def build_version(ver, text=None, *, debug=False):
    spec = VERSIONS[ver]
    game = spec['game']
    pool_sites = spec['pool_sites']
    work = obj_root/ver
    game_dir = src/'game'/ver
    code,limit,state,end,pm4,pm4_end=layout(ver)
    work.mkdir(parents=True,exist_ok=True)
    menu.generate(work)
    script = 'ENTRY(qs_after_pool)\n'
    for name, addr in dict(game,qs=state).items():
        script+=f'{name} = {addr:#x};\n'
    sections='SECTIONS { . = '+hex(code)+''';
        .text : { *(.entry) *(.text*) *(.rodata*) }
        /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
    }\n'''
    script+=sections
    (work/'qssr.ld').write_text(script)
    # Keep the adapter inside the existing reservations in both modes.
    # The target CPU supports POPCNT for the alignment check.
    flags=['-fomit-frame-pointer','-mpopcnt']
    if debug: flags.append('-DVI_QSSR_DEBUG')
    blob,symbols,(code_pieces,code_fixups)=compile_device('qssr',code,limit,here,work,game_dir,'-Oz',*flags)
    # Keep the packet validator separate from the startup adapter. The
    # space between them belongs to another Leonida setting.
    script=script.replace('ENTRY(qs_after_pool)','ENTRY(qs_apply)').replace(hex(code)+';',hex(pm4)+';')
    script+=f"qs_attempt = {symbols['qs_attempt']:#x};\n"
    script+=f"qs_snapshot = {symbols['qs_snapshot']:#x};\n"
    script+=f"qs_apply_upscaled = {symbols['qs_apply_upscaled']:#x};\n"
    (work/'qssr_pm4.ld').write_text(script)
    packets,helper,(pm4_pieces,pm4_fixups)=compile_device('qssr_pm4',pm4,pm4_end,here,work,game_dir,'-Oz','-fomit-frame-pointer','-fno-inline-functions')
    symbols['qs_apply']=helper['qs_apply']
    entries=list(routes(spec,text,symbols,state))
    # The waiting code. Every reference in it is to the game or to our words.
    waiting='ENTRY(qs_wait)\n'
    for name, addr in dict(qs=state,qs_far=end+0x30,qs_block=0xe800000,
                           qs_continue_startup=game['qs_continue_startup']).items():
        waiting+=f'{name} = {addr:#x};\n'
    waiting+=sections.replace(hex(code)+';',hex(pm4)+';')
    (work/'qssr_wait.ld').write_text(waiting)
    wait,_,(wait_pieces,wait_fixups)=compile_device('qssr_wait',pm4,pm4+256,here,work,game_dir,'-Oz','-fomit-frame-pointer')
    if len(wait_pieces)!=1:
        raise ValueError('the waiting code is one function')
    wait=wait[:wait_pieces[0][1]]
    # The night fix: one function, and every reference in it is to the game or to our state.
    area=night_layout(ver)
    script='ENTRY(qs_night)\n'
    for name, addr in dict(spec['night'],qs=state,qs_allocate=game['qs_allocate'],qs_free=game['qs_free']).items():
        script+=f'{name} = {addr:#x};\n'
    script+=sections.replace(hex(code)+';',hex(area[0])+';')
    (work/'qssr_night.ld').write_text(script)
    night,_,(night_pieces,night_fixups)=compile_device('qssr_night',*area,here,work,game_dir,'-Oz','-fomit-frame-pointer')
    if len(night_pieces)!=1:
        raise ValueError('the night fix is one function')
    night=night[:night_pieces[0][1]]
    checks=','.join('{%#xu,%d,{%s}}'%(site,len(old),','.join(map(str,old))) for site,old in night_checks(spec))
    night_lines=['static const uint8_t qs_night_code[] = {'+','.join(map(str,night))+'};',
                 'static const uint16_t qs_night_fixups[] = {'+','.join(str(at-area[0]) for at,_ in night_fixups)+'};',
                 'static const struct { uint32_t site; uint8_t size,bytes[24]; } qs_night_checks[] = {'+checks+'};',
                 f'_Static_assert(QS_NIGHT=={area[0]}u,"stale place of the night fix");']
    pieces=[(pm4+at,size) for at,size in pm4_pieces]+[(code+at,size) for at,size in code_pieces]
    def piece(a):
        return next((i for i,(at,size) in enumerate(pieces) if at<=a<at+size),255)
    fixups=[]
    for at,to in pm4_fixups+code_fixups:
        p,t=piece(at),piece(to)
        if t!=255 and to!=pieces[t][0]:
            raise ValueError(f'reference into the middle of a function at {at:#x}')
        if t!=p:
            fixups.append((p,at-pieces[p][0],t))
    # The rel32 in each route that leads into the adapter.
    into={spec['draw_site']:1,spec['scale_site']:1,spec['apply_site']:9,spec['resize_site']:1,spec['startup_site']:1}
    route_fixups=[]
    for i,(site,_,new) in enumerate(entries):
        if site in into:
            o=into[site]
            to=site+o+4+struct.unpack_from('<i',new,o)[0]
            if to not in [p[0] for p in pieces]:
                raise ValueError(f'route {site:#x} does not lead to a function')
            route_fixups.append((i,o,piece(to)))
    if len(route_fixups)!=len(into):
        raise ValueError('missing route into the adapter')
    def values(data):
        return '{'+','.join(map(str,data))+'}'
    pool_start=len(entries)-1-len(pool_sites)
    if tuple(row[0] for row in entries[pool_start:-1])!=pool_sites:
        raise ValueError('Budget must be applied as a group before startup')
    lines=[f'#define QS_POOL_START {pool_start}u',
           f'#define QS_POOL_COUNT {len(pool_sites)}u',
           f'#define QS_POOL_MIB {(POOL_BYTES-RESERVE)>>20}u',
           f'#define QS_POOL_4K_MIB {(POOL_BYTES-RESERVE_4K)>>20}u',
           f'#define QS_MODULE_BYTES {MODULE_SIZE}u',
           'static const uint8_t qs_module_sha256[32] = '+values(bytes.fromhex(MODULE_HASH))+';',
           'static const struct qs_route qs_routes[] = {']
    for addr,old,new in entries:
        lines.append(f'    {{{addr:#x}u,{len(old)},{values(old)},{values(new)}}},')
    lines+=['};','static const uint8_t qs_packets[] = '+values(packets)+';',
            f'_Static_assert(QS_PM4=={pm4}u && QS_PM4_END=={pm4_end}u,"stale QSSR command layout");',
            'static const uint8_t qs_code[] = '+values(blob)+';',
            'static const uint8_t qs_wait_code[] = '+values(wait)+';',
            'static const uint8_t qs_wait_fixups[] = '+values([at-pm4 for at,_ in wait_fixups])+';',
            'static const struct { uint32_t home; uint16_t size; } qs_pieces[] = {'+','.join('{%#xu,%d}'%p for p in pieces)+'};',
            'static const struct { uint8_t piece; uint16_t at; uint8_t to; } qs_fixups[] = {'+','.join('{%d,%d,%d}'%f for f in fixups)+'};',
            'static const struct { uint8_t route,at,piece; } qs_route_fixups[] = {'+','.join('{%d,%d,%d}'%f for f in route_fixups)+'};',
            f'_Static_assert(QS_CODE=={code}u && QS_LIMIT=={limit}u && QS_STATE=={state}u && QS_END=={end}u,"stale QSSR layout");']+night_lines
    (work/'qssr_code.h').write_text('\n'.join(lines)+'\n')
    mode=f'verified game {ver}' if text is not None else f'source build for {ver}'
    print(f'QSSR: {mode}, {len(menu.INPUTS)} input sizes, {len(entries)} graphics sites, {len(blob)} adapter + {len(packets)} frame bytes, {len(wait)} waiting, {len(night)} night')
    return entries

def build(elf=None, module=None, *, debug=False):
    if module is not None:
        path=Path(module)
        tested=path.stat().st_size==MODULE_SIZE and hashlib.sha256(path.read_bytes()).hexdigest()==MODULE_HASH
        print('QSSR: tested module' if tested else 'QSSR: untested module, exports checked at game launch')
    verified_ver, text = identify_elf(elf) if elf is not None else (None, None)
    results = {}
    for ver in VERSIONS:
        results[ver] = build_version(ver, text if ver == verified_ver else None, debug=debug)
    return results

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('elf',nargs='?',help='optionally verify a local GTA VI ELF')
    parser.add_argument('module',nargs='?',help='optionally identify a local PSML revision')
    parser.add_argument('--debug',action='store_true')
    args=parser.parse_args()
    build(args.elf,args.module,debug=args.debug)
