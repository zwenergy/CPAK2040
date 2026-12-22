"""Extract the ten stock MPKs from a verified raw 2 MiB flash dump offline."""
from pathlib import Path
import sys

def extract(raw, output):
    if len(raw) != 0x200000:
        raise ValueError("expected an exact 2 MiB raw stock flash dump")
    output.mkdir(exist_ok=False)
    for i in range(10):
        start = 0x1b0000 + i * 32768
        with (output / f"MEMPAK{i+1:02}.MPK").open("xb") as f:
            f.write(raw[start:start+32768])

if __name__ == "__main__":
    source, directory = map(Path,sys.argv[1:])
    extract(source.read_bytes(),directory)
