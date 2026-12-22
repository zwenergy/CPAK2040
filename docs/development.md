# Forty-bank standalone development guide

Only for a fresh, standalone 2 MiB RP2040 Pico with GPIO25 LED. **Never connect USB while inserted in or powered by a controller.** This build leaves core 1 parked and does not serve console reads or writes. Never interrupt a save or flash operation. No power-loss atomicity is promised.

## Build and test

Use Git, Python 3, native GCC/G++, Arm GNU bare-metal tools, Ninja and CMake on PATH. See [tested versions](test-results.md). On this Windows checkout the portable tools are under .build and native GCC is under C:/msys64/mingw64/bin. To reproduce in a fresh checkout, unpack the Windows release ZIPs for CMake 3.29.6, Ninja 1.12.1 and arm-gnu-toolchain-13.2.Rel1-mingw-w64-i686-arm-none-eabi under .build, then use PowerShell.

```powershell
$env:Path="$pwd\.build;$pwd\.build\cmake-3.29.6-windows-x86_64\bin;$pwd\.build\arm-gnu-toolchain-13.2.Rel1-mingw-w64-i686-arm-none-eabi\bin;C:\msys64\mingw64\bin;$env:Path"
git clone --depth 1 -b 1.5.1 https://github.com/raspberrypi/pico-sdk.git .build/sdk
git -C .build/sdk submodule update --init --depth 1 lib/tinyusb
$env:PICO_SDK_PATH="$pwd\.build\sdk"
cmake -S code -B .build/dev -G Ninja -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release
cmake --build .build/dev
python tests/run.py .build/dev/CPAK2040-40-standalone-dev.elf
```

Skip the clone if already present. On Linux/WSL use native Linux tools in a separate build tree and export PICO_SDK_PATH="$PWD/.build/sdk". Run the same CMake commands with a fresh directory and python3. Host tests alone use python tests/run.py. Use only the UF2 from a successful build and verification. No installation, deployment or hardware access occurs in the tests.

```
$env:Path="$pwd\.build;$pwd\.build\cmake-3.29.6-windows-x86_64\bin;$pwd\.build\arm-gnu-toolchain-13.2.Rel1-mingw-w64-i686-arm-none-eabi\bin;C:\msys64\mingw64\bin;$env:Path"
git -C .build/sdk submodule update --init --depth 1 lib/tinyusb
$env:PICO_SDK_PATH="$pwd\.build\sdk"
cmake -S code -B .build/dev -G Ninja -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release
cmake --build .build/dev
python tests/run.py .build/dev/CPAK2040-40-standalone-dev.elf
```

## Windows Pack Manager

Run `artifacts/CPAK2040-Pack-Manager.exe` on Windows. The portable app uses .NET Framework. To rebuild from the repository root with the 64-bit .NET Framework compiler, run `.\tools\windows\build.ps1` in Windows PowerShell. This also tests the utility using temporary files.

Use the standalone Windows directory firmware. Never connect USB while the Pico is connected to a controller. Keep only one CPAK2040 mounted. Click **Refresh drive** after changing modes.

1. **Back up all 40**. Hold BOOTSEL once for two seconds after startup. Choose a local fixed-drive folder. The app creates a new dated subfolder, reads each copy back and writes SHA256SUMS.txt after all 40 succeed.
2. **Restore an MPK**. Eject the backup drive and reconnect the standalone Pico. Select the destination on the Pico and wait for it to settle. Hold twice for two seconds with half a second between holds. Wait five seconds, refresh and check the displayed destination. The volume serial determines the destination regardless of source filename. Choose a raw 32,768-byte MPK from your PC and a local folder for a verified safety copy. Review the target and source before confirming. Cancel leaves the safety copy in place. No deletion, formatting, free space on the Pico or renaming is required.
3. **Verify restore**. Leave the app open. After automatic restart and startup blinks, enter backup mode on the same Pico with one long hold. Refresh and click Verify restore. This compares every byte of the selected pack with the image held in memory. Closing the app discards the pending comparison. If the write was interrupted or the result is uncertain, check a fresh backup before retrying. Do not disconnect during programming.

The app checks size and identity but cannot tell whether an MPK contains valid game data. Volume serials identify the mode and slot, not an individual physical Pico. Keep the same device connected throughout verification.

## Operation

After power-up the LED shows folder 1–5 with 300 ms on/off pulses, a 600 ms dark gap and pack 1–8 with 120 ms on/off pulses. A new successful action replaces stale feedback. The solid LED takes priority during programming. Verification failure latches it on. Metadata programming may briefly interrupt a blink or input sampling.

| Released gesture | Action                                                             |
| ---------------- | ------------------------------------------------------------------ |
| Single short     | Next pack in this folder, 8 wraps to 1. Fast pack count            |
| Double short     | Next folder, 5 wraps to 1. Pack resets to 1. Slow folder count     |
| Triple short     | Previous folder, 1 wraps to 5. Pack resets to 1. Slow folder count |
| One long         | Read-only backup until power cycle                                 |
| Two long         | Experimental restore to the selected bank only                     |

Both edges debounce for 25 ms. A debounced hold of at least 1500 ms is long. After release, wait 350 ms for short or 1000 ms for long gestures. A press starting before expiry keeps the group open through debounce and release. A new edge at expiry starts another group. Mixed and excess presses invalidate the group. USB entry freezes navigation and waits for settled selection. No additional USB blink code is used.

The model queues eight requests in order. Overflow cancels all unacknowledged requests and latches a fault. Do not remove power with writes pending. Only a serialized simulation exercises console writes. It restarts the five-second quiet period on each write, saves a fixed snapshot to the old bank and retries after errors. A dirty handoff is refused.

## Storage, migration and rollback

Flash offsets are relative to XIP base 0x10000000. The first 764 KiB are available for firmware. Selection occupies 0xBF000–0xBFFFF. Forty raw 32768-byte images occupy [0xC0000,0x200000). Folder and pack are one-based in filenames. Offset is 0xC0000 + ((folder − 1) × 8 + pack − 1) × 32768.

After roughly two seconds settled and released, a changed selection erases one sector and programs one 256-byte page. Bytes 0–3 are ASCII CPK followed by version 1, then index 0–39 and its byte complement, with FF padding. Invalid records default to F1/P1 without a startup erase. Power loss may revert selection, invalidate the page or corrupt a bank being programmed. Erases consume endurance. Unformatted banks remain raw until explicitly formatted by a game on future console firmware.

**Do not upgrade a used Pico without explicit approval and verified backups.** Stock USB exposes two aliases of pack 9. Copy accessible MPKs, then obtain two independent raw flash dumps in ROM BOOTSEL mode using a trusted Pico readback tool. Verify both are exactly 2097152 bytes, compare hashes and retain originals offline. A UF2 file is not a raw dump. For confirmed stock layout only, run `python tools/extract_stock.py stock.bin stock-images` to create a new directory. Compare extracted MPKs with available copies and independently verify slot 10 at 0x1F8000. Stop on discrepancies.

Old images at 0x1B0000 map to global slots 31–40 (F4/P7 through F5/P8). Old metadata at 0x1AF000 is inside new slot 30. There is no automatic migration. On approved hardware restore each verified image separately to its chosen destination, then back up and compare all files. Before rollback archive all 40 images and a verified raw dump. Stock selection writes damage new slot 30 and stock banks reuse slots 31–40. Restore a verified matching layout with explicit approval. Never bulk-erase as a migration step.

## Standalone test procedure after approval

1. Disconnect the controller. With a fresh Pico hold BOOTSEL while attaching USB, confirm the ROM drive, release, and copy the verified standalone UF2 once. Allow reboot. Check F1/P1. Use disposable data throughout.
2. Exercise all wraps in the acceptance matrix, mixed holds, four clicks, rapid clicks during blinks and separate actions over 350 ms apart. Confirm only destination counts. Wait for settled selection, completed blinks and no writes before power cycling. Confirm startup counts.
3. After boot hold once for two seconds and release. Verify read-only mount, 40 files F01P01.MPK through F05P08.MPK, each 32768 bytes. Hash all files, eject and disconnect only when idle.
4. Select a disposable destination, wait for persistence, then hold twice for two seconds each with a brief gap below one second. Wait five seconds after mount. Confirm the only file is MEMPAK.MPK (32768 bytes). If Windows asks to insert a disk, cancel and stop. Never format or repair the drive. Zero free space is expected. Explorer copy failed in testing. **Do not delete or truncate MEMPAK.MPK.** Confirm the restore volume serial equals 0x4000 plus the zero-based bank index (00004012 for F3/P3). Keep the original backup separate. The tested Windows method opens the existing file exclusively with FileMode.Open and ReadWrite access, verifies its hash against the backup, seeks to byte zero, writes exactly 32768 verified bytes, calls Flush(true) and closes. Expect restart after about 500 ms. Re-enter backup and compare all 40 hashes, including both edge banks.
5. Restore requires complete byte coverage, identical repeated data, unchanged allocation and a final full root sector with updated modification time and preserved name, attributes, cluster and size. Mount-time timestamps and empty directory entries remain in RAM. Deleting MEMPAK.MPK, reallocating its clusters, changing its modification time partway through a transfer or retrying with conflicting data can fail. Reads show committed flash. A successful OS copy alone proves nothing. If no restart occurs, inspect host errors, eject when safe and verify by backup. Test incomplete transfers only with disposable data and never cut power during programming. Record OS, USB traces, reset behavior and observed LED timing.

## N64 procedure once boards and a qualified bus build exist

Do not use this standalone image. Inspect orientation and continuity unpowered. With USB disconnected, first capture stock timing on disposable hardware. Compare candidate address/data setup, /CE, /OE, /WE, data release, GPIO25 and response latency with a logic analyzer at 250 MHz system clock. Stress BOOTSEL, concurrent writes, metadata and flash commits. Require clean inactive handoffs, no bus contention and verified RAM paths before gameplay.

Format only disposable packs via a game manager. Use several games, unique saves in every slot, rapid switches during saves, repeated writes extending the quiet period, both end banks and power-cycle retention. Confirm busy stays solid and no premature acknowledgment occurs. Some games cache contents. Reselect or reinsert only when safe and fully idle. Power down and isolate from the controller before standalone USB checks. Compare all images against expected saves and stop on any mismatch.
