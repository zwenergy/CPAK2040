# CPAK2040 development plan

Baseline 16c1cd8aff02875f6252409f3fb89c48d0c309bc (zwenergy, GPLv3, TinyUSB MIT notices retained). Initial tree had untracked AGENTS.md and .vscode/. The code/ CMake entry uses -Ofast, RP2040, TinyUSB MSC, hardware_flash and multicore. With SDK 1.5.1 the attempted default RAM setting still leaves .text in XIP. Inspect actual addresses on each build.

## Findings

* Core 1 polls GPIO0–14, 15–22 and 26–28 at a 250 MHz system clock. /WE wins over /OE. Whole-port gpio_put_all also clears GPIO25. Core 0 samples QSPI SS with interrupts masked. A startup delay provides no handshake.
* rewriteFlash is cleared before a blocking five-second wait and again after programming live SRAM. Concurrent writes can tear a snapshot or disappear. memPakCntr changes before an in-place load, so a late write can be lost or reach another bank. Selection uses one unchecked page with uninitialized padding and a two-second delay.
* Blocking blinks, zero timestamp sentinels, no debounce, two recorded presses and one 1000 ms gap preclude folder navigation. Code uses >1500 ms despite README guidance to hold over two seconds.
* Two copies of flash math and static FAT12 tables diverge easily. Backup needs 643 sectors but advertises 640. Files 9 and 10 both start at cluster 130. Restore advertises 230 sectors and can read past its bank. Unchecked sequential appends ignore offsets and duplicates, can overflow 64 KiB, and a directory write triggers a commit by byte count alone.

## Stages and gates

1. Share checked 5 × 8 geometry, test every offset, wrap and gesture on host before target integration. Check ELF load addresses and padded UF2 blocks against 0x100BF000.
2. Decode debounced releases with unsigned elapsed times. Test boundaries, mixed sequences, pending presses and rollover. Schedule replaceable feedback with save priority. Validate a versioned selection page and settle for two seconds.
3. Model serialized ownership. Keep requests queued while dirty. After five quiet seconds snapshot for an explicit bank, verify and recheck for writes. Stage the destination separately. Only the bus owner can accept a clean swap at an inactive bus boundary. Test injected writes at copy, commit and handoff. 
4. Generate a flat read-only FAT12 volume and compare every chain and byte with an independent parser. Restrict experimental restore to one fixed file, exact coverage and a validated final directory entry. Reject incompatible host behavior.
5. Build a standalone Pico image for navigation, persistence and USB. Gate console activation on logic analyzer measurements. A new idle branch, pointer load, barriers or masked GPIO operation can change response latency. Preserve the original bus source for comparison. Before enabling, measure /CE high time and worst-case read setup, write capture, turnaround and GPIO25 under contention. Prove ordering with RAM-resident producer/consumer acknowledgments and memory barriers, interrupts accounted for, no XIP dependencies or bus lockout. If no bounded handoff fits, stop for design review.

Acceptance requires the AGENTS.md matrix, including real standalone and N64 tests. Simulation cannot qualify bus timing, power interruption or OS caching.
