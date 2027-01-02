"""Build a freestanding device object in the target PS5 version work directory."""
from pathlib import Path
import os
import struct
import subprocess

obj_root = Path(__file__).resolve().parents[1]/'obj'


def compile_device(name, code, limit, source_dir, work, game_dir, optimization='-O2', *flags):
    subprocess.run([os.environ.get('QSSR_CLANG','clang'),'-target','x86_64-unknown-none-elf',optimization,*flags,'-Wall','-Wextra','-Werror',
                    '-ffreestanding','-fpie','-fvisibility=hidden','-mno-red-zone','-fno-builtin',
                    '-fno-stack-protector','-fno-asynchronous-unwind-tables','-fno-jump-tables',
                    '-mno-sse','-mno-avx','-ffunction-sections','-I',game_dir,'-I',work,'-c',source_dir/f'{name}_device.c','-o',f'{name}.o'], cwd=work, check=True)
    subprocess.run([os.environ.get('QSSR_LD','ld.lld.exe' if os.name=='nt' else 'ld.lld'),'-m','elf_x86_64','--emit-relocs','-T',f'{name}.ld','-o',f'{name}.elf',f'{name}.o'], cwd=work, check=True)
    elf = (work/f'{name}.elf').read_bytes()
    entry, _, sh = struct.unpack_from('<QQQ', elf, 24)
    stride, count = struct.unpack_from('<HH',elf,58)
    sections = [struct.unpack_from('<IIQQQQIIQQ',elf,sh+i*stride) for i in range(count)]
    def data(sec):
        return elf[sec[4]:sec[4]+sec[5]]
    section, = [s for s in sections if s[2]&2 and s[5]]
    blob = data(section)
    if entry!=code or section[2]!=6 or section[3]!=code or code+len(blob)>limit:
        raise ValueError(f'unexpected device code placement: {name}, {len(blob)} bytes')
    symtab, = [s for s in sections if s[1]==2]
    names = data(sections[symtab[6]])
    symbols = {names[n:names.index(0,n)].decode():v
               for n,_,_,_,v,_ in struct.iter_unpack('<IBBHQQ',data(symtab))}
    return blob, symbols, movable(elf, sections, symtab, section, code, blob)


def movable(elf, sections, symtab, section, code, blob):
    """Split the blob into its functions, so the host can place each one by itself.
    Returns [(offset, size)] and [(address of a rel32, address it leads to)]."""
    def raw(s):
        return elf[s[4]:s[4]+s[5]]
    table = list(struct.iter_unpack('<IBBHQQ',raw(symtab)))
    pieces = sorted((v-code,size) for _,info,_,shndx,v,size in table
                    if info&15==2 and size and code<=v<code+len(blob) and shndx not in (0,0xfff1))
    covered = 0
    for at,size in pieces:
        if at<covered or any(b!=0xcc for b in blob[covered:at]):
            raise ValueError(f'code outside every function before {at:#x}')
        covered = at+size
    if any(b!=0xcc for b in blob[covered:]):
        raise ValueError('data after the last function')
    starts = {code+at for at,_ in pieces}
    def owner(a):
        return next((i for i,(at,size) in enumerate(pieces) if at<=a-code<at+size),None)
    fixups = set()
    for rel in sections:
        if rel[1]!=4 or sections[rel[7]]!=section:
            continue
        for at,info,_ in struct.iter_unpack('<QQq',raw(rel)):
            if info&0xffffffff not in (2,4):
                raise ValueError(f'relocation type {info&0xffffffff} cannot be moved')
            _,_,_,shndx,value,_ = table[info>>32]
            o = at-code
            to = at+4+struct.unpack_from('<i',blob,o)[0]
            if shndx==0xfff1:       # the game's, the state's or the other blob's
                to = value
            elif to not in starts or not (blob[o-1] in (0xe8,0xe9) or blob[o-2]==0x0f):
                raise ValueError(f'unexpected reference at {at:#x}')
            if owner(at) is None or owner(at)!=owner(at+3):
                raise ValueError('reference outside a function')
            fixups.add((at,to))
    return pieces, sorted(fixups)
