# AGENTS.md — CPAK2040: 40-bank firmware

## Project context

This repository is a personal fork of [zwenergy/CPAK2040](https://github.com/zwenergy/CPAK2040), an open-source Raspberry Pi Pico (RP2040) replacement for the SRAM in an N64 Controller Pak. The device emulates the original 32 KiB memory, maintains the active virtual Controller Pak in SRAM, and persists changes to onboard flash. The upstream implementation supports ten virtual packs and uses the Pico's BOOTSEL button and onboard LED for navigation and feedback. USB mass-storage backup and experimental restore are also supported.

Custom CPAK2040 PCBs have been ordered and are not yet available for testing. The target is the original non-W Raspberry Pi Pico with RP2040, 2 MiB flash, and GPIO25 onboard LED. Use the existing PCB, pin mapping, and SRAM bus timing. No new buttons, displays, wiring, or PCB redesign are requested. Initial development should be possible without a PCB; N64 integration testing remains a separate hardware milestone.

## Goals and non-goals

- Increase capacity from 10 to **40 independent virtual Controller Paks**, each exactly 32 KiB (32,768 bytes).
- Organize the packs into **5 logical folders, each containing 8 packs**. Folders are a navigation abstraction, not an on-device filesystem requirement.
- Use only the existing BOOTSEL button and LED to navigate and identify the active pack/folder.
- Preserve data isolation, persistence, N64 compatibility, the existing long-press USB commands, and the original pack image format (`.MPK`).
- Make every pack available for USB backup and allow restoration to the explicitly selected pack. Do not expand accidental write permissions.
- Preserve original licensing and attribution; keep changes focused and documented. Do not redesign the hardware or introduce unnecessary libraries, platforms, features, or changes to upstream signal timing.

## Navigation requirements

User-visible folder numbers are 1–5; pack numbers are 1–8 within each folder. Internal indices are zero-based.

| Completed BOOTSEL gesture     | Result                                                             | LED confirmation                    |
| ----------------------------- | ------------------------------------------------------------------ | ----------------------------------- |
| One short click               | Advance one pack within the current folder; pack 8 wraps to pack 1 | Blink the destination pack number   |
| Two short clicks              | Advance one folder; folder 5 wraps to folder 1                     | Blink the destination folder number |
| Three short clicks            | Move back one folder; folder 1 wraps to folder 5                   | Blink the destination folder number |
| One long press                | Existing USB backup/read mode                                      | Preserve existing USB indication    |
| Two long presses              | Existing USB restore/write mode                                    | Preserve existing USB indication    |
| Other/mixed/invalid sequences | No navigation or USB action                                        | No success indication               |

A folder change resets the pack number to the first pack of the folder (e.g., F2/P4 → F3/P1). This is the initial design choice; do not silently change it or remember-last-per-folder. A completed gesture changes selection once, only after its destination is ready. Single clicks intended as separate actions must be separated by the multi-click window. Three short clicks must not trigger two intermediate actions. More than three short clicks in one sequence are invalid. The sequence must be recognized after releases and expiry of the applicable inter-press window, not upon the first falling edge.

Represent selection with a single bank index (0–39), compatible with the upstream `memPakCntr` concept. The conversions are `folder = index / PACKS_PER_FOLDER`, `pack = index % PACKS_PER_FOLDER`, `index = folder * PACKS_PER_FOLDER + pack`. For a short click increment only `pack` modulo 8; for folder navigation increment/decrement only `folder` modulo 5. Use shared constants; avoid duplicated magic values. Do not expose global indices 1–40 in LED navigation.

## Button interpretation and LED UX

Suggested initial timing values (tunable after real-device usability testing):

- Debounce both edges: 25 ms.
- Short-click grouping window: 350 ms after a debounced release. Do not classify the sequence while a subsequent press is held. Test exact boundaries.
- Long-press threshold: retain upstream 1,500 ms unless measured behavior requires a documented change. Keep the existing two-long-press grouping opportunity (upstream 1,000 ms pause). Use distinct short and long sequence timing where necessary; do not allow mixed gestures to perform a partial navigation or USB restore.
- Pack blink: 120 ms on, 120 ms off, one pulse per destination pack number.
- Folder blink: 300 ms on, 300 ms off, one pulse per destination folder number.
- Startup: after loading the valid saved selection, blink the folder number slowly, pause approximately 600 ms, then blink the pack number quickly.
- LED solid when a save is pending or in progress, preserving the safety meaning of the original indicator. Busy/save status has priority over selection feedback. Display navigation confirmation only after a successful bank transition, and never imply that a pending write has completed. Preserve USB behavior; document any intentional changes.

Implement a debounced, non-blocking gesture state machine and non-blocking LED scheduler based on monotonic time. Use wrap-safe elapsed-time comparisons rather than raw timestamp ordering; avoid using zero timestamps as the only validity flag. Avoid `sleep_ms()` in normal button/LED/save scheduling paths; the original long blocking delays can miss input. Do not make a click act immediately before it is known whether another follows. Define how feedback for consecutive successful actions is replaced/queued without losing navigation actions or mixing pulse counts. Prefer the most recent completed selection notification over a stale blink sequence. Any bounded pending-navigation queue must have a defined overflow behavior that does not silently perform the wrong command.

BOOTSEL is not an ordinary GPIO: on the original Pico it shares the QSPI flash chip-select signal. Preserve the existing RAM-resident sampling technique (`getBootSelButton()`), interrupt handling, and flash/XIP safety. Do not change sampling cadence or introduce interrupt/timer/core synchronization code in a way that can access flash while QSPI is unavailable. Verify critical code and dependencies against the actual SDK/toolchain and build map. Holding BOOTSEL while powering/resetting the Pico must continue to allow the ROM UF2 bootloader.

## Storage layout and compatibility

Upstream `code/main.c` uses an end-of-flash allocation, with a sector immediately preceding it for the selected-bank index. `code/msc_disk.c` duplicates the pack count and base-address calculation. Confirm the actual source and commit before editing; consolidate the configuration in a shared header/module where practical.

Expected layout on a 2 MiB original Pico (offsets relative to flash base, not XIP addresses):

| Item                          | Original 10-bank layout | New 40-bank layout          |
| ----------------------------- | ----------------------- | --------------------------- |
| Pack region size              | 327,680 bytes (320 KiB) | 1,310,720 bytes (1,280 KiB) |
| First bank offset             | `0x1B0000`              | `0x0C0000`                  |
| Selection metadata sector     | `0x1AF000`              | `0x0BF000`                  |
| End of pack region, exclusive | `0x200000`              | `0x200000`                  |

The new layout leaves 782,336 bytes (764 KiB) before the metadata sector for firmware and any other verified reservation. These values are expected from the current source, not proof that an actual built image fits. Use `PICO_FLASH_SIZE_BYTES`, compile-time alignment/count/range checks, and a linker/build-time check that all programmed firmware regions end before metadata/storage. Verify the map/ELF and UF2 address ranges. Fail the build on unsafe overlap. Flash erase/program operations must follow SDK alignment requirements (4 KiB sectors, 256-byte pages on RP2040); a 32 KiB bank is naturally aligned. Bounds-check every bank, offset, and transfer length; use checked or inherently bounded arithmetic and a single mapping used by firmware and USB.

**Migration warning:** changing the count shifts the base address. Without migration, old packs 1–10 occupy new global slots 31–40, not slots 1–10; the old metadata sector lies within the expanded bank region. Do not assume existing saves are disposable, autoformat, bulk-erase, or silently migrate data. We expect new hardware for initial testing. Document how to back up stock saves and restore to the desired new slots; old-firmware rollback must also be treated as a layout change. Do not flash a used device without explicit confirmation and verified backups. Detect invalid/uninitialized selection metadata and safely default to folder 1/pack 1 without erasing existing pack data. Do not treat arbitrary erased-looking bytes as proof that an entire flash is safe to overwrite. Preserve the stock `.MPK` image format and handle unformatted/new packs consistently with upstream.

Persist the complete active index after approximately 2 seconds of settled selection (existing behavior). Keep metadata writes separate from pack writes. Do not erase metadata repeatedly during navigation; consider flash endurance, validate the stored index and document power-loss behavior. If metadata format changes, document versioning and migration. Initialize any flash-programmed padding deterministically.

## Save integrity and RP2040 concurrency

This is the highest-risk part of the change. Upstream uses core 1 for the timing-sensitive parallel SRAM emulation (`doMemPakAction()`, GPIO address/data/control lines, not a new PIO implementation) and core 0 for flash, input, display and USB (`rewriteFlashListener()`). Keep the active SRAM image approach; do not allocate all 40 packs in RAM. Preserve clock settings, pin assignments, memory protocol, and signal timing unless a demonstrable fix is needed and separately documented.

- Audit upstream `rewriteFlash`, `memPakCntr`, `readMemPakFromFlash()`, `writeMemPakToFlash()`, `doMemPakAction()`, and selection persistence. A volatile flag alone is not a complete cross-core synchronization protocol.
- Keep dirty tracking associated with the active bank and ensure every flash write has an explicit validated bank destination. Preserve the existing five-second quiet period for save commits unless a documented safe alternative is justified. Do not let a dirty buffer be written under a changed index.
- When a navigation request arrives with a pending write, defer or safely commit the old bank before changing the active index. Poll/debounce inputs without blocking during the quiet period. Define how pending requests are serialized and acknowledged. If newly arriving console writes prevent a safe transition, retain the current selection and busy indication; never drop or misdirect game data to make navigation appear responsive.
- A bank transition must not expose a partially loaded new SRAM image to core 1 or lose writes that race with the transition. Evaluate a staging buffer and safe handoff or other bounded, verified synchronization at a bus-safe boundary; validate RAM usage, timing, and any interruption to the console. Do not introduce a spinlock around a hot SRAM access loop or blindly pause the bus for flash operations. Keep immutable save snapshots or otherwise prove concurrent writes, dirty-generation updates and flash writes cannot race. Recheck dirty status after commits. Stop and report if a safe design needs real-hardware measurements before progressing.
- RP2040 flash programming and BOOTSEL reads temporarily interfere with XIP. Verify both cores, interrupts, RAM-resident call paths, constants and dependencies actually remain safe. Do not indiscriminately use SDK multicore lockout while emulating SRAM; it may break N64 timing. Audit the existing `gpio_put_all()` behavior for possible interference with GPIO25 LED and preserve safe unrelated GPIO behavior without untested timing changes.
- Verify erase/program success and data integrity where practical. The original design is not guaranteed power-loss atomic; do not claim crash-proof saves without implementing and testing that guarantee. Preserve the existing warning to wait for save completion before disconnecting. Never recommend removing a pack during a pending save. Some games may require reselecting/reinserting the pack while not saving; document and test behavior on real hardware.

## USB backup/restore

Upstream `code/msc_disk.c` defines hard-coded FAT12 boot, FAT and root-directory sectors; increasing the bank count alone will not expose 40 correct files. USB read mode should remain read-only and expose all 40 raw 32 KiB `.MPK` files. USB write mode is experimental upstream and targets the active pack. Preserve deliberate entry by two long presses and ensure no ambiguous/mixed button sequence triggers it. Do not connect to USB while the device is inserted/powered by an N64 controller; use USB with the standalone Pico only.

Prefer programmatic generation of a consistent FAT12 volume (or a well-tested equivalent minimal implementation) using shared layout constants. Initial proposed backup filenames are flat 8.3-compatible names `F01P01.MPK` through `F05P08.MPK`. Actual directory entries are optional future enhancement, not required now. Calculate the capacity, BPB, FAT entries/cluster chains, root directory size, data-start sector, all file sizes and last-sector bounds; keep volume geometry consistent with TinyUSB READ CAPACITY. With 512-byte sectors and four sectors per cluster, 40 files require 2,560 data sectors, 640 data clusters, at least two FAT sectors and three root-directory sectors for 41 entries including a volume label (derive and verify, not hardcode). Keep declared and actual disk sizes consistent. Review the upstream final-file cluster mapping and end-of-disk size for off-by-one/overlap defects rather than blindly extending the old tables.

- Read callbacks must safely handle valid LBA/offset/length and reject out-of-range requests without returning flash contents outside the volume or bank. Verify each backup file maps to exactly one distinct bank and that the last file is complete.
- Restore must target a captured valid active bank and accept only a complete correctly sized 32 KiB image. Validate bounds before copying; account for partial, repeated, out-of-order and malformed transfers; do not rely solely on arrival order or cumulative byte count. Avoid writing other banks or treating arbitrary host metadata writes as a commit. Do not change selection during USB restore. Preserve existing safe eject/reset behavior where appropriate. If the existing experimental USB mechanism cannot safely support a host's write pattern, report the limitation rather than claim success or introduce unsafe writes.
- Test the generated read volume using an independent FAT parser and per-bank unique known patterns/checksums. Test restore targeting and interrupted/invalid writes using a simulated backend before USB hardware tests. Verify memory use of staging buffers and USB tables; the Pico has limited SRAM.

## Work workflow and build constraints

1. Inspect the local fork, its `git status`, commit, README, relevant sources, licensing, existing instructions and CMake build files. Respect unrelated user changes; do not overwrite, force-push or reset the working tree. Determine the Pico SDK, ARM toolchain, CMake/Ninja requirements and documented build entry point (`code/` in upstream). Prefer a reproducible pinned compatible SDK/toolchain; document any installation commands rather than silently altering the user's system. Support the user's Windows/WSL development setup where applicable.
2. Establish a baseline build of the unmodified firmware and record commands, warnings, SDK/toolchain versions, artifact sizes, map/ELF/UF2 and relevant source behavior. If a required dependency cannot be installed or baseline cannot be built, report the concrete blocker; do not pretend success. Baseline hardware behavior remains unverified until hardware is available.
3. Implement in small, reviewable stages: shared geometry/index math and host tests; gesture decoder/LED tests; safe navigation and save coordination; USB filesystem/restore safety; documentation and target build. Keep pure logic hardware-independent for host testing where practical. Use focused regression tests before integrating riskier changes. Do not introduce unrelated refactoring.
4. Preserve upstream attribution and license. Update README or a dedicated `docs/` guide with configuration, gesture timings, LED patterns, USB filename/restore mapping, flash layout, migration and rollback, build/flash instructions, and test procedures. Clearly identify experimental behavior.
5. Build the target for the original `pico`, generate a clearly identified development UF2, report real firmware size and RAM estimates vs. limits, verify actual programming addresses and storage boundary, and run available host tests. Do not claim successful flash or console behavior unless personally observed with appropriate hardware. Do not automatically flash a connected Pico, erase flash, restore pack data, alter PCBs, or publish/merge/push changes without explicit user authorization. Use fresh test hardware and disposable save data first.

## Acceptance and test matrix

| Area                       | Required checks                                                                                                                                                                                                |
| -------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Index/geometry             | Every 40-bank location distinct, valid, nonoverlapping and sector-aligned; F1/P1 and F5/P8 boundaries; build cannot overlap storage/metadata.                                                                  |
| Single click               | F2/P7 → F2/P8 → F2/P1; full eight-click cycle stays in same folder.                                                                                                                                            |
| Double click               | F4/P3 → F5/P1 → F1/P1; no intermediate pack change.                                                                                                                                                            |
| Triple click               | F2/P6 → F1/P1 → F5/P1; no intermediate action.                                                                                                                                                                 |
| Gesture timing             | Bounce, rapid/slow clicks, timer boundary and wrap, long holds, mixed/four-plus clicks, invalid sequences, USB read/write preservation.                                                                        |
| LED                        | Counts/cadence, startup folder + pack, non-blocking input, busy precedence and rapid selection feedback.                                                                                                       |
| Save/persistence           | Unique data in each bank; change while dirty and while additional writes arrive; ensure old/new data never mix; settled index persists; invalid metadata defaults safely; document actual power-loss behavior. |
| USB                        | 40 correct 32 KiB files, independent FAT consistency, first/last bank/checksums, read-only backup, selected-bank restore only; invalid/partial/out-of-order write or read bounds; reset/eject behavior.        |
| Build                      | Reproducible baseline and modified target builds, ELF/map/UF2 offsets, SRAM use, relevant warnings, host tests.                                                                                                |
| Standalone hardware        | After approval, Pico powered through USB with controller disconnected: test button/LED, power-cycle, backup/restore with disposable data.                                                                      |
| N64 hardware (PCB pending) | After assembly: SRAM bus/read/write timing and gameplay on representative games, save/load, bank switching and retention, reboot/reinsert only when safe, no cross-bank corruption.                            |

Distinguish **PASS**, **FAIL**, **BLOCKED**, and **NOT RUN** in test reports. Host tests and successful compilation are not a substitute for bench or N64 hardware validation.

## Reporting and decision policy

Report the original and current commit, files modified, commands executed, baseline and target build/test results, artifact location, measured flash/RAM footprint, limitations, and remaining hardware checks. Make unverified assumptions explicit. Ask before deviating from the intended gesture behavior, changing storage/migration semantics, hardware connections, or introducing materially different USB write semantics. Do not publish, push, merge, release, or deploy unattended. Do not conceal pre-existing bugs or failed/incomplete tests.
