"""Walk FAT12 directly, independently of the firmware's geometry constants."""
from pathlib import Path
from hashlib import sha256

disk = Path(".build/backup.img").read_bytes()
def u(data, pos, size=2):
    return int.from_bytes(data[pos:pos+size], "little")

block, spc, reserved, copies = u(disk,11), disk[13], u(disk,14), disk[16]
entries, sectors, size = u(disk,17), u(disk,19), u(disk,22)
assert disk[510:512] == b"\x55\xaa" and sectors*block == len(disk)
fat = disk[reserved*block:(reserved+size)*block]
root = (reserved+size*copies)*block
data = root + (entries*32+block-1)//block*block
cluster = block*spc
assert fat[:3] == b"\xf8\xff\xff" and cluster == 2048
used, hashes = set(), set()
for i in range(40):
    start = root + (i+1)*32
    entry = disk[start:start+32]
    assert entry[:11] == f"F0{i//8+1}P0{i%8+1}  MPK".encode()
    c = u(entry,26)
    image = bytearray()
    while c < 0xff8:
        assert c >= 2 and c not in used
        used.add(c)
        pos = data+(c-2)*cluster
        image.extend(disk[pos:pos+cluster])
        c = (u(fat,c*3//2) >> (4*(c%2))) & 4095
    assert len(image) == u(entry,28,4) == 32768
    expected = bytes((i*7+j//512+j%251)%256 for j in range(i*32768,(i+1)*32768))
    assert image == expected
    hashes.add(sha256(image).digest())
assert len(hashes) == 40 and used == set(range(2,642))
assert data + len(used)*cluster == len(disk)
print("PASS 40 unique SHA-256 digests, 640 disjoint FAT12 clusters")
