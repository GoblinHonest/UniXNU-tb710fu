# TB710FU Clean-Room `dev` Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Historical archive: tag `archive/codex-dirty-cb03cb2` / branch `archive/codex-tb710fu-dirty` (`cb03cb2`, read-only).

## Current Gate

- **Active Gate**: L2/L3 **Stage 4B v6c HARDWARE VERIFIED — FULL MACOS 27.3 DESKTOP** (`exp/pl001-native-metal-l2-l3`, native `46742604882`, strict prelink `46745335519`, auto-login Data `46738687177`, L3 `NativeMetal@60f4f9f` `46691036600`)
- **L0 Status**: PASS (`manifests/baseline.lock.json`, 11/11 required artifacts + `--adt-vendor` decoupling + `/arm-io/intc` hard assertions)
- **L1 Status**: **HARDWARE VERIFIED** (CI Run `46642361157`, `dev@4ab5074`)
- **L2 / L3 Status**: **HARDWARE VERIFIED (Full macOS 27.3 Desktop + Dock + Finder + WallpaperAerials + Battery + CPU EPSS DVFS + Adreno 750 NativeMetal)** — zero Turnip/`metal2vulkan`/legacy GPU symbols

## Stage 4B v6c Hardware Verification Evidence (`out/pl16-46745335519-l2-l3-stage4b-nativemetal-v6c-desktop-signed/`)

- **Artifacts**: Commit `54ed389`, native Run `46742604882`, strict prelink Run `46745335519` (`kernel.macho` `143,114,240` B `e319fbf2...`, LZMA `24,238,624` B), auto-login Data seed Run `46738687177` (`data.dbr` `21,848,208` B `a42166a6...`, admin `tb710fu`), L3 `NativeMetal@60f4f9f` Run `46691036600` (`gpuaddon.bin` CDHash `1934401776a5cea8f50387bef2a64ce48511c587`), `vendor_boot.img` `0a621874...` (78 MiB FAT32), `vbmeta.img` `054a50b2...`.
- **Desktop Userspace Verified**: Auto-login into `tb710fu` succeeded (`COM5 @ 19.5s`), launching `WindowServer`, `Dock`, `Finder`, `ControlCenter`, `WallpaperAerials`, `StartupDiskWidget`, and 22 Metal clients. `120x75` `frame read` confirmed full colorful Golden Gate sunset aerial wallpaper, colorful Dock, translucent widgets, menu bar + battery icon (`non_gray_12=5206`, `max_chroma=255`, `src == dst` `0/75` mismatched rows).
- **Critical Fix (v6 -> v6b/v6c)**: Removed legacy `text-fixup0=dyld_shared_cache_arm64e.03,5de1134,...` which modified 1 of 4 4 KiB pages inside a 16 KiB APFS `decmpfs` block and caused `error 94` (`EAUTH`) hash mismatch / `WindowServer` SIGBUS loops; without `text-fixup0`, `WindowServer` still presents 100% 8-bit `BGRA` (`bgra=638, half=0, refused=0`) with zero `decmpfs` errors.
- **CPU EPSS DVFS & Display Perf**: `Tb710fuCpuFreq` (`tb710fu-cpufreq=4`) lifted boot-floored SM8650 clusters cleanly (`d0=1689->2265 d1=499->2956 d2=480->3302 d3=2956->2956 L3=2035 MHz`). Switching `fb-gamma=1` (36.6 ms scalar lookup + double-gamma washout) back to `fb-gamma=2` restored vibrant native sRGB colors and dropped scanout copy to `last_us=1467` (`1.47 ms`, `avg=8.58 ms`).
- **GPU & Battery**: Adreno 750 `stage=9/9 live=1`, `faults=g:0/gmu:0/gpu:0`, `fences=1664:1664(1)` (4035 on v6b), `calls=32318`, `opens=22/22`, DCVS `903 MHz`, `bo=145 MiB`; ADSP/Battery `channel up` -> `published 39% 3817 mV`.
- **Open Items**:
  1. Small black top-center rectangle (`x=58..61, y=1..2`) persists across lock screen and desktop (likely `Mac17,11` notch geometry in SkyLight rather than a Volume HUD bug; test actual Volume Up/Down HUD on Desktop).
  2. Touchscreen (`tb710fu-touch=0`) and Wi-Fi/Audio userspace bring-up remain unenabled for this desktop milestone.

## Latest Passed Baseline Tag

- **Gate 1 Tag**: `dev-gate1-clean-boot` (clean L0 + L1 hardware-verified baseline, zero probes, zero legacy GPU)
- **Archive Reference Tag**: `archive/codex-dirty-cb03cb2` (`cb03cb2`, read-only parts library)

## Next Action

- Collect user verification of Desktop interaction, smoothness, and Volume Up/Down HUD behavior; then investigate `Mac17,11` top-center cutout and touchscreen enablement (`tb710fu-touch=1`).
