"""Compile shim.c and compare it with the machine code in prepare_for_vi_qssr.py."""
# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import runpy
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
FLAGS = ("-target x86_64-linux-gnu -Os -fPIC -ffreestanding -fno-builtin -fno-vectorize "
         "-fno-slp-vectorize -fno-jump-tables -fno-stack-protector "
         "-fno-asynchronous-unwind-tables -mno-red-zone -mno-sse").split()

with tempfile.TemporaryDirectory() as folder:
    obj = Path(folder) / "shim.o"
    subprocess.run(["clang", *FLAGS, "-c", HERE / "shim.c", "-o", obj], check=True)
    table = subprocess.check_output(["readelf", "-SW", obj], text=True).replace("[ ", "[")
    data, code = obj.read_bytes(), b""
    for line in table.splitlines():
        if " .text." in line:
            field = line.split()
            start, size = int(field[4], 16), int(field[5], 16)
            code += b"\xcc" * (-len(code) % 16) + data[start:start + size]
packaged = runpy.run_path(str(HERE / "prepare_for_vi_qssr.py"))["SHIM"]
print("identical" if code == packaged else "different: another clang version orders or encodes code differently")
