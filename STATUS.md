# TB710FU Clean-Room `dev` Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Historical archive: tag `archive/codex-dirty-cb03cb2` / branch `archive/codex-tb710fu-dirty` (`cb03cb2`, read-only).

## Current Gate

- **Active Gate**: L2/L3 **Stage 4B v5 HARDWARE VERIFIED** (`exp/pl001-native-metal-l2-l3`, native `46727096813`, strict prelink `46731254011`, L3 `NativeMetal@60f4f9f` `46691036600`)
- **L0 Status**: PASS (`manifests/baseline.lock.json`, 11/11 required artifacts + `--adt-vendor` decoupling + `/arm-io/intc` hard assertions)
- **L1 Status**: **HARDWARE VERIFIED** (CI Run `46642361157`, `dev@4ab5074`)
- **L2 / L3 Status**: **HARDWARE VERIFIED (macOS 27.3 Lock Screen + Battery + NativeMetal A750)** — zero Turnip/`metal2vulkan`/legacy GPU symbols

## Stage 4B v5 Hardware Verification Evidence (`out/pl16-46731254011-l2-l3-stage4b-nativemetal-v5-prelinked-signed/`)

- **Artifacts**: Commit `00f8d7a`, native Run `46727096813`, prelink Run `46731254011` (`kernel.macho` `143,114,240` B `f706f2b6...`, LZMA `24,227,828` B), L3 `NativeMetal@60f4f9f` Run `46691036600` (`gpuaddon.bin` CDHash `1934401776a5cea8f50387bef2a64ce48511c587`), `vendor_boot.img` `a8338c06...` (78 MiB FAT32), `vbmeta.img` `1ea99956...`.
- **Stability (3/3 Consecutive Boots PASS)**: Boot 1 (`COM5 @ 19.5s`, `6969/6969` transfers), Boot 2 (`COM5 @ 15.1s`, `425/425`), Boot 3 (`COM5 @ 15.1s`, `455/455`) — zero hangs, zero spontaneous reboots, zero panics after `0004` (`cpu_ttep` flush), `0005` (`IOWorkLoop` + `pmap_remove` batch), `0006` (VerifiedRoot), and `build-tb710fu-armcpu.py` (CPU0 SPI-IPI setup).
- **GPU & Display**: Adreno 750 `stage=9/9 live=1`, `faults=g:0/gmu:0/gpu:0`, `fences=7107:7107(1)`, `calls=31094`, DCVS `231..903 MHz`; `GopDisplay` `cpu8` fence-wait (`gpuwait=1062`, `maxwait=175.8 ms`) + 4-slot `IOMemoryMap` cache (`surfaces=3`), `copy` `2.38 ms` (P-core) to `17.9 ms` (E-core, `avg=11.8 ms`); `120x75` `frame read` confirmed `src == dst` (`0/75` mismatched rows).
- **Battery / ADSP**: `Tb710fuAdsp` + `Tb710fuPower` (`adsp=2 battery=1`) verified `channel up` -> `published 37-38% 3792-3810 mV`, battery icon visible on lock screen.
- **Open Visual / Perf Items**:
  1. Pre-login lock screen gray radial gradient (`148..172`) is macOS 27's default pre-login background under `fb-gamma=2` (no user wallpaper until login; `fb-gamma=1` maps mid-gray `172` -> `213`).
  2. Top-center Volume HUD pill (`PreloginSystemBa`, `x=58..61, y=1..2`) renders solid `0x000000` black inside GPU `src` IOSurface (not a display-copy bug).
  3. Copy jitter (`2.4 ms` vs `17.9 ms`) indicates `IOWorkLoop` running on E-cores with `armcpu-edge=0`; test `armcpu-edge=1` / `fb-diff=1` or DPU direct scanout.

## Latest Passed Baseline Tag

- **Gate 1 Tag**: `dev-gate1-clean-boot` (clean L0 + L1 hardware-verified baseline, zero probes, zero legacy GPU)
- **Archive Reference Tag**: `archive/codex-dirty-cb03cb2` (`cb03cb2`, read-only parts library)

## Next Action

- Diagnose why `PreloginSystemBa` top-center Volume HUD renders solid black in GPU `src` (compare `supportsProgrammableBlending` / RenderBox shader behavior) and eliminate E-core copy jitter (`armcpu-edge=1` / `fb-gamma=1`).
