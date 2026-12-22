"""Validate all ELF32 physical load ranges and RP2040 UF2 flash pages."""
from pathlib import Path
from struct import unpack_from
import sys

BASE, LIMIT = 0x10000000, 0x100BF000

def check(ok, reason):
    if not ok:
        raise ValueError(reason)

def verify(elf, uf2):
    check(elf[:6] == b"\x7fELF\x01\x01", "expected little-endian ELF32")
    phoff = unpack_from("<I", elf, 28)[0]
    stride, count = unpack_from("<HH", elf, 42)
    ranges = []
    for i in range(count):
        kind, off, _, addr, size = unpack_from("<5I", elf, phoff+i*stride)
        if kind == 1 and size:
            check(BASE <= addr and addr+size <= LIMIT, "ELF overlaps reserved flash")
            check(off+size <= len(elf), "truncated ELF")
            ranges.append((addr, elf[off:off+size]))
    check(ranges and len(uf2) and len(uf2)%512 == 0, "empty or truncated image")
    pages = {}
    for pos in range(0,len(uf2),512):
        a,b,flags,addr,n,num,total,family = unpack_from("<8I",uf2,pos)
        check((a,b,flags,family)==(0x0a324655,0x9e5d5157,0x2000,0xe48bff56)
              and unpack_from("<I",uf2,pos+508)[0]==0x0ab16f30, "bad UF2 header")
        check(n==256 and addr%256==0 and BASE<=addr and addr+n<=LIMIT,
              "unsafe UF2 destination")
        check(num==pos//512 and total==len(uf2)//512 and addr not in pages,"bad UF2 sequence")
        pages[addr] = uf2[pos+32:pos+32+n]
    for addr, data in ranges:
        for i, value in enumerate(data,addr):
            check(pages[i & ~255][i%256] == value, "ELF/UF2 mismatch")
    check(min(pages)==BASE,"missing boot page")
    print(f"ELF end {max(a+len(d) for a,d in ranges):#x}, "
          f"UF2 [{min(pages):#x}, {max(pages)+256:#x}), limit {LIMIT:#x}")

if __name__ == "__main__":
    verify(*(Path(name).read_bytes() for name in sys.argv[1:]))
