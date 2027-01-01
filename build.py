"""Build VI.QSSR for PS5. Local game and module checks are optional."""
import argparse
from pathlib import Path
import os
import subprocess
import sys
from tools.elf_check import elf_info

ROOT=Path(__file__).resolve().parent
SRC=ROOT/"src"
OBJ=SRC/"obj"
VERSIONS=("01.003.001","01.002.001")
SDK_REV="dfcd88c5b30c6afd60a8ee771e46fef23e6a6aa0"
LD=os.environ.get("QSSR_LD","ld.lld.exe" if os.name=="nt" else "ld.lld")
CC=os.environ.get("QSSR_CLANG","clang")


def run(*cmd):
    subprocess.run(cmd,check=True,cwd=ROOT)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("game",type=Path,nargs="?",help="optionally verify a local GTA VI ELF")
    p.add_argument("module",type=Path,nargs="?",help="optionally identify a local PSML revision")
    p.add_argument("--tools",type=Path,default=ROOT.parent/"FreeSync-14.23",
                   help="directory containing sdk and ps5-payload-sdk")
    p.add_argument("--debug",action="store_true")
    p.add_argument("--live-input",action="store_true",help="Experimental, has crashed on hardware")
    args=p.parse_args()
    sdk=args.tools.resolve()/"ps5-payload-sdk"
    source=args.tools.resolve()/"sdk"
    rev=subprocess.check_output(["git","-c","safe.directory="+source.as_posix(),"-C",source,
                                 "rev-parse","HEAD"],text=True).strip()
    if rev!=SDK_REV:
        raise ValueError("Expected PS5 payload SDK "+SDK_REV)
    switches=[]
    macros=[]
    for flag,name,on in [("--debug","DEBUG",args.debug),("--live-input","LIVE_INPUT",args.live_input)]:
        if on:
            switches.append(flag)
            macros.append("-DVI_QSSR_"+name)
    inputs=[path.resolve() for path in (args.game,args.module) if path is not None]
    run(sys.executable,"-B",SRC/"qssr/build.py",*inputs,*switches)
    flags="-target x86_64-sie-ps5 -fvisibility-nodllstorageclass=default -fno-plt -fno-stack-protector".split()
    objs=[]
    for name in ("crt syscall klog nid kernel rtld rtld_so rtld_sprx rtld_payload rtld_dlfcn "
                 "mdbg patch kernel_procio kernel_iommu _start").split():
        asm=name=="_start"
        o=OBJ/(name+".o")
        run(CC,*flags,"-ffreestanding","-fno-builtin","-nostdlib","-fPIC","-Wall","-Werror",
            "-fms-extensions","-Wno-microsoft-anon-tag","-O1",*(["-masm=intel"] if asm else []),
            "-c",source/"crt"/(name+(".S" if asm else ".c")),"-o",o)
        objs.append(o)
    run(LD,"-m","elf_x86_64","-r","-o",OBJ/"crt1.o",*objs)
    ssl=ROOT/"third_party/bearssl"
    common_cflags=[*flags,"-isysroot",sdk,"-isystem",sdk/"target/include","-femulated-tls",
                   "-I",SRC,"-I",ssl/"inc","-I",ssl/"src",
                   "-ffunction-sections","-fdata-sections","-Wall","-Wextra","-Werror","-O2",*macros]
    units=[]
    for src in (SRC/"main.c",ssl/"src/hash/sha2small.c",ssl/"src/codec/dec32be.c",ssl/"src/codec/enc32be.c"):
        out=OBJ/src.with_suffix(".o").name
        run(CC,*common_cflags,"-c",src,"-o",out)
        units.append(out)
    for ver in VERSIONS:
        out=OBJ/f"core_{ver.replace('.','')}.o"
        run(CC,*common_cflags,"-I",SRC/"game"/ver,"-I",OBJ/ver,"-c",SRC/"core.c","-o",out)
        units.append(out)
    output=ROOT/"out"/("VI.QSSR"+"".join(switches).replace("--","-")+".elf")
    output.parent.mkdir(exist_ok=True)
    run(LD,"-m","elf_x86_64","-pie","-T",sdk/"ldscripts/elf_x86_64.x","--eh-frame-hdr",
        "-z","max-page-size=0x4000","-mllvm","-emulated-tls","-L",sdk/"target/lib","-lc",
        *units,OBJ/"crt1.o","-lkernel_web","-lSceLibcInternal","-lSceNet","--hash-style=gnu",
        "--gc-sections","-o",output)
    layout,deps,_=elf_info(output)
    if layout!=[7,6,6] or deps!=["libkernel_web.sprx","libSceLibcInternal.sprx","libSceNet.sprx"]:
        raise ValueError((layout,deps))
    image=output.read_bytes()
    required=[b"VI.QSSR.elf",b"/data/VI-QSSR/libScePsmlMfsr2b.prx",b"/data/QSSR/libScePsmlMfsr2b.prx",
              b"/data/VI-QSSR/settings.txt",b"/data/VI-QSSR/settings.txt.tmp",b"/data/VI-QSSR/payload.log",
              b"01.003.001",b"01.002.001"]
    for marker in required:
        if marker not in image:
            raise ValueError("Missing standalone path or name "+repr(marker))
    for marker in (b"/data/QSSR/settings.txt",b"/data/QSSR/payload.log",
                   b"leonida-ee.elf",b"Unlock hidden settings=1",b"LEONIDA PLAY",b"HairStudio",
                   b"LooseVI",b"/data/leonida-ee/payload.log",b"vip_weather",
                   b"/data/leonida-ee/qssr/",b"/data/gtavi-qssr/",b"gtavi-qssr.elf",b"Untested QSSR module"):
        if marker in image:
            raise ValueError("Unexpected combined feature in image "+repr(marker))
    if (b"QSSR: surface " in image)!=args.debug or (b"QSSR input busy" in image)!=args.live_input:
        raise ValueError("Wrong variant")
    print(output,output.stat().st_size,"bytes")


if __name__=="__main__":
    main()
