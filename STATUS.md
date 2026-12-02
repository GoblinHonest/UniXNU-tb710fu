# TB710FU Clean-Room `dev` Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Mainline (`main`): `1ec0f48` (hardware-verified Stage 4B v6c full macOS 27.3 Desktop).
> Historical archive: tag `archive/codex-dirty-cb03cb2` (`cb03cb2`, read-only).

## Current Gate

- **Mainline (`main`)**: **HARDWARE VERIFIED — FULL MACOS 27.3 DESKTOP** (commit `1ec0f48`, native `46742604882`, strict prelink `46745335519`, auto-login Data `46738687177`, L3 `NativeMetal@60f4f9f` `46691036600`)
- **Active Branch (`dev`)**: Touch (NT36532 SPI + GCC QUP1 SE4 clock vote + 108-byte point reports + Desktop Absolute Pointer), Dual SY7758 Backlight PM (`i2c6`/`i2c2` @ `0x2e`) + Power-Button Sleep/Wake, Notch-Free ADT, and rewritten `README.md`
- **L0 / L1 / L2 / L3**: L0 PASS (`manifests/baseline.lock.json`), L1 HARDWARE VERIFIED (`dev-gate1-clean-boot`), L2/L3 HARDWARE VERIFIED (zero Turnip/`metal2vulkan`/legacy GPU)

## Stage 4B v6c Hardware Verification Evidence (`main@1ec0f48`)

- **Artifacts**: Native Run `46742604882`, strict prelink Run `46745335519` (`kernel.macho` `143,114,240` B `e319fbf2...`, LZMA `24,238,624` B), auto-login Data seed Run `46738687177` (`data.dbr` `21,848,208` B `a42166a6...`, admin `tb710fu`), L3 `NativeMetal@60f4f9f` Run `46691036600` (CDHash `1934401776a5cea8f50387bef2a64ce48511c587`).
- **Desktop Userspace Verified**: Auto-login straight into macOS 27.3 Desktop (`COM5 @ 19.5s`, `WindowServer`, `Dock`, `Finder`, `ControlCenter`, `WallpaperAerials`, `StartupDiskWidget`, 22 Metal clients). `120x75` `frame read` confirmed full colorful Golden Gate sunset aerial wallpaper, colorful Dock, translucent widgets, menu bar + battery icon (`non_gray_12=5206`, `max_chroma=255`, `src == dst` `0/75` mismatched rows).
- **Critical Fixes Kept**: Dropped `text-fixup0` (avoiding 4 KiB vs 16 KiB `decmpfs` `error 94` / SIGBUS), kept `fb-gamma=2` (`1.47 ms` NEON copy, `bgra=638 half=0 refused=0`), CPU EPSS DVFS `tb710fu-cpufreq=4` (`d0=2265 d1=2956 d2=3302 d3=2956 L3=2035 MHz`), Adreno 750 `stage=9/9 live=1 faults=g:0/gmu:0/gpu:0` DCVS `903 MHz`, Battery `39% 3817 mV`.

## Active `dev` Changes (Pending Hardware Verification on Stage 4B v7)

1. **NT36532 Touchscreen Fix (`package/Tb710fuInput/`)**: Added `IOLock`-protected SM8650 GCC QUP1 wrapper + SE4 clock voting (`0x152008` + CBCR polling) before GENI MMIO (fixing v6d pre-COM5 unclocked SE4 bus abort); ported verified GENI SPI polling fixes and 108-byte NT36532 point-report decoder (`tb710fu_nvt_decode_points`); added `kUSBContainerID`/`displayUUID` display binding and Desktop Absolute Pointer (`0x01/0x02`) alongside Digitizer (`0x0D/0x04`); 368/368 host checks pass.
2. **Dual SY7758 Backlight PM & Power-Button Sleep/Wake**: Added `GeniI2c.{c,h}`, `Tb710fuBacklightCore.{c,h}`, and `Tb710fuBacklightPm.cpp` driving SY7758 master (`i2c6 @ 0xa98000`) + slave (`i2c2 @ 0xa88000`) at `0x2e` with QUP1 SE6/SE2 clock votes; hooked `NativeLegacyDisplay::setPowerState` and `applyStateRequest` plus Power-key short-press sleep/wake and touch-to-wake; added COM5 `bl` and `input` commands.
3. **Fake Top-Center Notch Removal**: ADT packager strips `/product` keys `partially-occluded-display`, `has-round-cornered-mac-display`, `oled-display`, `supports-burnin-mitigation`.

## Next Action

- Build native kernel + strict prelink on `dev`, package Stage 4B v7 (touch=3 + backlight=1 + notch-stripped ADT), flash to EDL COM3, and hardware-verify Desktop, touch tap/drag, power-button screen-off/wake, and notch removal.
