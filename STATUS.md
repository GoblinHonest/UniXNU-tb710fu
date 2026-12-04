# TB710FU Clean-Room Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Mainline (`main`) & `dev` synced at hardware-verified **v61** (`47271591537` / `807f408`).

## Current Gate

- **Mainline (`main`) & `dev`**: **HARDWARE VERIFIED — FULL MACOS 27.3 120 Hz DESKTOP + NATIVE WI-FI 7 + NATIVE BLUETOOTH + TOUCH + VIRTUAL KEYBOARD**
- **Verified Kernel**: Run `47271591537` (`807f408`, strict prelink `kernel.macho` `143,441,920` B, sha256 `5830d5c3...`), auto-login Data `46738687177` (`data.dbr` `21,848,208` B), L3 `NativeMetal@60f4f9f`.
- **Verified Runtime Assets (`assets/verified/`)**:
  - `v55-nativemetal-touch-wifi-bt.gpuaddon` (`28,995,528` B, 21 entries, sha256 `6e205919...`)
  - `v55-nativemetal-touch-wifi.trustcache` (`451,420` B, 6 modules, sha256 `da96cb59...`)
- **Canonical Boot-Args (`board.toml`)**: 989 B validated (`vsync=120`, `fb-gamma=2`, `tb710fu-dpu-scanout=1`, `dpu-scanout=2`, `gpu-power=9`, `gpu-metal=1`, `adsp=2`, `battery=1`, `tb710fu-cpufreq=4`, `tb710fu-touch=3`, `tb710fu-keys=1`, `tb710fu-backlight=1`, `wifi=5`, `bt=4`).

## Hardware-Verified Milestones (`v54`–`v61`)

1. **120 Hz Zero-Copy 4-Pipe DPU Direct Scanout**: `vsync=120` with `VIG0..3` (`copy=0`, `misses=0`, notch-free ADT) + Adreno 750 `NativeMetal@60f4f9f` (`stage=9/9`, DCVS `903 MHz`).
2. **Wi-Fi 7 (WCN7850 `17cb:1107`, `wifi=5`)**: SM8650 Stage-1 SMMU + MHI/QRTR/QMI/ath12k + `org.unixnu.wifi.control` (`unixnu-wpa_supplicant`) + native `IO80211Controller` (`en1`, `IFNET_SUBFAMILY_WIFI`, `Apple80211` UserClient); connected via macOS Control Center / System Settings (>1.05 GB transferred, zero drops).
3. **Bluetooth (WCN7850 QUP2 SE6, `bt=4`)**: 3 Mbaud <1 s firmware load (`hmtbtfw20.tlv` + `hmtnv20.bin`, `BTFW.HAMILTON.2.0.1-00442-PATCHZ-1`), QCA IBS (`0xFE/0xFD/0xFC`), Apple/Broadcom VSC shim (`0xFC79`/`0xFC5A`/`0x0C5A`/`0x0C5B` + LE `oat`), programmed unicast `BD_ADDR`, `/dev/cu.BLTH` + native `bluetooth` IOService; `BlueTool` + `bluetoothd` online and working via macOS Control Center / System Settings.
4. **Touch, Keys, Backlight PM & Virtual Keyboard**: NT36532 SPI touch (`tb710fu-touch=3`), SPMI keys (`tb710fu-keys=1`), dual SY7758 backlight PM (`tb710fu-backlight=1`), and `TB710FU Keyboard` virtual USB HID keyboard (`type <text>` via COM5).
5. **Battery & CPU DVFS**: ADSP PAS/GLINK `IOPMPowerSource` battery telemetry + EPSS/L3 frequency scaling (`tb710fu-cpufreq=4`).

## Next on `dev`

- Audio (CoreAudio HAL / speaker output), camera sensors, and power/suspend refinements.
