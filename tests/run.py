"""Run from the repository root with a native GCC on PATH."""
from pathlib import Path
import os
import subprocess
import sys

out = Path(".build")
out.mkdir(exist_ok=True)
for name, sources in {"test":["pak"], "session":["pak","session"], "volume":["volume"]}.items():
    binary = out / (name + (".exe" if os.name == "nt" else ""))
    subprocess.run(["gcc","-std=c11","-Wall","-Wextra","-Werror","-Icode",
                    *(f"code/{x}.c" for x in sources), f"tests/{name}.c","-o",binary], check=True)
    subprocess.run([binary],check=True)
subprocess.run([sys.executable,"tests/fat.py"],check=True)

from tempfile import TemporaryDirectory
sys.path.insert(0,str(Path("tools").resolve()))
from extract_stock import extract
with TemporaryDirectory(dir=out) as tmp:
    dest = Path(tmp)/"stock"
    packs = [bytes([i])*32768 for i in range(10)]
    extract(bytes(0x1b0000)+b"".join(packs),dest)
    assert [p.read_bytes() for p in sorted(dest.glob("*.MPK"))] == packs
    print("PASS stock extraction including distinct ninth and tenth images")

if len(sys.argv) > 1:
    import struct
    sys.path.insert(0,str(Path("code").resolve()))
    from check_image import verify, LIMIT
    elf = Path(sys.argv[1])
    raw = elf.read_bytes()
    uf2 = elf.with_suffix(".uf2").read_bytes()
    verify(raw,uf2)
    for fmt in ("ELF","UF2"):
        a,b = bytearray(raw),bytearray(uf2)
        if fmt == "ELF":
            phoff = struct.unpack_from("<I",a,28)[0]
            struct.pack_into("<I",a,phoff+12,LIMIT)
        else:
            struct.pack_into("<I",b,16,LIMIT)
        try:
            verify(a,b)
        except ValueError as exc:
            assert "overlaps" in str(exc) or "unsafe" in str(exc)
        else:
            raise AssertionError(fmt+" overlap accepted")
    print("PASS simulated ELF and UF2 overlap rejected")
