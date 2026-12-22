# Initial development cycle • 2026-12-22

Original and current HEAD are 16c1cd8aff02875f6252409f3fb89c48d0c309bc on main. Changes remain uncommitted. Pre-existing untracked AGENTS.md and .vscode/settings.json were left alone. No PCB changes, device operations, remote publication or global Git configuration changes.

## Reproduction and artifacts

Windows PowerShell, Python 3.15.0, native MinGW GCC 16.1.0, CMake 3.29.6, Ninja 1.12.1, Arm GNU 13.2.Rel1, Pico SDK 1.5.1 (6a7db34ff63345a7badec79ebea3aaef1712f374), TinyUSB 86c416d4c0fb38432460b3e11b08b9de76941bf5. Portable tools and SDK downloaded under .build. WSL reported a NAT configuration failure and was not used for validation. Git required a command-local safe.directory override due to sandbox ownership.

Before source edits ran `cmake -S code -B .build/base -G Ninja -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release` and `cmake --build .build/base`. To repeat, use a separate checkout at the original commit and the environment in [development.md](development.md). The modified build used .build/dev. Both builds passed without compiler warnings. Git diff --check passed with Windows line-ending conversion notices.

Inspected arm-none-eabi-size, nm, objdump -h, objdump -d --disassemble, generated .elf.map and .dis files. Ran `python code/check_image.py .build/base/CPAK2040.elf .build/base/CPAK2040.uf2` and `python tests/run.py .build/dev/CPAK2040-40-standalone-dev.elf`. The target also runs the checker post-link. All ends below are exclusive.

| Measurement | Stock CPAK2040 | CPAK2040-40-standalone-dev |
|---|---:|---:|
| BIN bytes | 31,468 | 27,616 |
| ELF file bytes | 69,232 | 63,216 |
| Map file bytes | 266,866 | 290,276 |
| UF2 file bytes | 62,976 | 55,296 |
| ELF flash end | 0x10007AEC | 0x10006BE0 |
| UF2 start | 0x10000000 | 0x10000000 |
| UF2 end | 0x10007B00 | 0x10006C00 |
| Main SRAM through BSS, including alignment | 111,700 | 135,896 |
| Two linker stack reservations | 4,096 | 4,096 |
| Estimated static total of 270,336 bytes | 115,796 | 139,992 |

No peak stack or heap measurement. Main SRAM usage is __bss_end__ minus 0x20000000. The development build includes two 32 KiB slots and USB staging/coverage. It excludes the running console service. The padded image occupies 27,648 of 782,336 available flash bytes. Artifacts are in .build/base and .build/dev. Verified copy at artifacts/CPAK2040-40-standalone-dev.uf2 has SHA-256 `0D941B4A90B2F879C44EA5D417E7211CB0C7C332D6AB91A7E08D3BFCCF7DE012`.

Stock doMemPakAction is at 0x200000C0 but .text starts at 0x10000100. The development target explicitly selects copy_to_ram. Main runs at 0x20000BE4. getBootSelButton at 0x20005840 masks interrupts, performs the QSPI sampling loop without calls and restores PRIMASK. flash_range_erase at 0x20005A34 and flash_range_program at 0x20005AB4 use SDK ROM functions, RAM boot2 copy and cache flush. Program data is in SRAM, core 0 masks interrupts and core 1 remains parked. These checks cover only this standalone build.

## Test matrix

| Status | Scope and evidence |
|---|---|
| PASS | Stock and standalone builds, ELF load addresses and every UF2 page and payload. Mutated ELF and UF2 destinations at the metadata boundary were rejected. |
| PASS | All offsets, sector alignment, last byte, invalid indices, every navigation destination, eight-step cycles and folder resets. |
| PASS | Host button traces for bounce, exact 25/350/1000 ms boundaries, 1499/1500 ms holds, pending presses, wrap, mixed, excess and both USB commands. LED startup sampled each millisecond for all selections, replacement and busy priority. |
| PASS | Erased and damaged metadata, deterministic padding, settled delay, selection restart. Serialized model tests cover quiet-period extension, immutable snapshot with additional write, failed store, dirty staging veto, queue order and overflow. |
| PASS | Independent Python FAT12 walker checked exact bytes and 40 distinct SHA-256 digests, 640 distinct clusters in 40 disjoint file chains, 2566 sectors including one boot, two FAT and three root sectors. |
| PASS | Simulated 67-sector restore volume, every captured target, all other images unchanged, incomplete, repeated, conflicting, reordered, partial and oversized transfers, unchanged/wrong-size directory writes, eject and remount. |
| PASS | Synthetic offline stock dump extraction including independent slots 9 and 10. |
| FAIL | Stock source audit found duplicate final cluster, undersized backup, unbounded restore, dirty flag races and GPIO25 interference. No physical reproduction attempted. |
| BLOCKED | Core 1 integration, real concurrent save integrity and bus timing require an assembled board and measured safe handoff. The original loop is archived in upstream-bus.c.txt. No N64 service is linked into the development UF2. |
| NOT RUN | Physical BOOTSEL, GPIO25, power cycles, flash endurance, OS mounting, TinyUSB transport, host write patterns, suspend/eject/reset and gameplay. Follow the two procedures in development.md after approval. |

The host FAT walker is independent test code, not a desktop filesystem driver. Restore tests exercise the volume backend. A host can cache data, omit the final directory change or use unsupported write ordering. No transaction identifier exists for unrelated writes within one mount. Use a single disposable replacement per mount and independently compare a fresh backup. Power interruption during erase/program can destroy the destination.

## Change inventory

README.md, .gitignore and docs/ cover safety, build and testing. code/CMakeLists.txt and check_image.py enforce target and image checks. code/main.c and msc_disk.c integrate the standalone target. code/pak.*, session.* and volume.* implement portable logic. tests/ contains host runners, simulations and FAT inspection. tools/extract_stock.py processes an existing raw dump offline.
