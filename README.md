# TB710FU · Native macOS 27.3 on Lenovo Xiaoxin Pad Pro GT

Clean-room [UniXNU](https://github.com/UniXNU/UniXNU) device port bringing native **macOS 27.3 (`26C5035r`, arm64e)** to the **Lenovo Xiaoxin Pad Pro GT (`TB710FU`, Qualcomm Snapdragon 8 Gen 3 / `SM8650Q-AB` 6-core)** — booting directly from internal UFS APFS into a hardware-accelerated **Adreno 750 NativeMetal** desktop (`WindowServer`, `Dock`, `Finder`, `ControlCenter`, `WallpaperAerials`, zero Vulkan / zero Turnip).

> **Authoritative compact status**: see [`STATUS.md`](STATUS.md).
> **Mainline (`main`)**: hardware-verified Stage 4B v6c full macOS 27.3 Desktop baseline (`1ec0f48`, strict prelink Run `46745335519`).
> **Active development (`dev`)**: touchscreen (NT36532 SPI + desktop absolute pointer), dual SY7758 backlight PM & power-button sleep/wake, and notch-free display profile.

---

## Hardware Target

| Component | Lenovo TB710FU Specification |
| --- | --- |
| **SoC** | Qualcomm Snapdragon 8 Gen 3 (`SM8650Q-AB`, 6-core: 1× Cortex-X4 + 3× Cortex-A720 + 2× Cortex-A520) |
| **GPU** | Qualcomm Adreno 750v2 (`A750`, GMU + HFI + SMMU, DCVS up to 903 MHz) |
| **Display** | 11.1" 3200 × 2000 LCD (`lenovo,nt36532-wqhd`), dual Silergy SY7758 I2C backlight (`i2c6`/`i2c2` @ `0x2e`) |
| **Touch** | Novatek NT36532 over QUP1 SE4 SPI (`spi@a90000`, 108-byte point reports) |
| **Storage** | Internal UFS (`ufshc@1d84000`, APFS System + writable Data volumes) |
| **PMIC / Keys / Battery** | PMK8550 + PM8550 (SPMI v7 observer keys; ADSP PMIC GLINK battery telemetry) |
| **Wireless** | Qualcomm WCN7850 (Wi-Fi 7 PCIe + Bluetooth UART) |
| **OS Profile** | `macos-27.3-26C5035r` (`UniXNU/UniXNU@0c1bac3d51a3009dca1708b15a5198f4b43d057a`) |

---

## Hardware Adaptation Status

Every status below reflects **actual on-device hardware verification** on TB710FU (never inferred from a compiler-only or prelink-only build):

| Subsystem | Stage | Verified Details |
| --- | --- | --- |
| **UEFI & XNU Boot** | **Hardware Verified** | Clean-room UEFI + strict prelinked `kernel.macho` (`26C5035r`), `COM5` USB CDC-ACM live console & diagnostic shell (`ps`, `disp`, `frame`, `gpu`, `bl`, `input`, `ioreg`, `edl`) |
| **Internal UFS & APFS** | **Hardware Verified** | Boots from internal UFS APFS System volume with persistent writable Data volume (`autoLoginUser`) |
| **CPU EPSS & L3 DVFS** | **Hardware Verified** | `Tb710fuCpuFreq` (`tb710fu-cpufreq=4`) lifts SM8650 boot floor across all 4 domains (`d0=2265`, `d1=2956`, `d2=3302`, `d3=2956`, `L3=2035 MHz`) |
| **Display (`GopDisplay`)** | **Hardware Verified** | Native 3200 × 2000 8-bit `BGRA` (`fb-gamma=2`), NEON scanout copy (`1.47 ms` last / `8.58 ms` avg), `0/75` frame capture mismatches |
| **Adreno 750 GPU (`NativeMetal`)** | **Hardware Verified** | Zero-Vulkan `NativeMetal@60f4f9f` (`stage=9/9 live=1`, `faults=g:0/gmu:0/gpu:0`, DCVS `903 MHz`, 22+ live Metal clients, full colorful macOS Desktop & Dock) |
| **Battery (ADSP GLINK)** | **Hardware Verified** | `Tb710fuAdsp` + `Tb710fuBattery` (`IOPMPowerSource`), live battery percentage & voltage in menu bar |
| **Hardware Buttons (SPMI)** | **Hardware Verified** | PMK8550 Power + Vol Down & PM8550 GPIO6 Vol Up over SPMI v7 (`tb710fu-keys=1`) |
| **Touchscreen (NT36532)** | **In Testing (`dev`)** | SM8650 GCC QUP1 SE4 clock voting, polled GENI SPI fixes, 108-byte point-report decoder, Digitizer (`0x0D/0x04`) + Desktop Absolute Pointer (`0x01/0x02`) |
| **Backlight & Power Sleep** | **In Testing (`dev`)** | Dual SY7758 (`i2c6`/`i2c2` @ `0x2e`) over GENI I2C with Display PM (`setPowerState`/`applyStateRequest`) and short-press Power sleep/wake |
| **Audio / Speakers** | **Not Yet Enabled** | CoreAudio HAL output not yet integrated (volume HUD appears without audio slider level until an output device is published) |
| **Wi-Fi / Bluetooth / Camera** | **Not Yet Enabled** | Planned after interactive desktop, touch, and sleep/wake are stabilized |

---

## Architecture & Repository Layout

| Path | Responsibility |
| --- | --- |
| `board.toml`, `configs/`, `hardware.toml`, `soc/` | Pinned TB710FU board profile, SM8650Q-AB 6-core facts, and XNU defconfig |
| `upstream.lock.json`, `manifests/baseline.lock.json` | Pinned UniXNU commit, macOS `26C5035r` kernelcache digest, and L0 baseline lock |
| `package/Tb710fuA750/` | Adreno 750v2 GMU/HFI/SMMU/DCVS kernel driver (`libTb710fuA750.a`) |
| `package/GopDisplayStart.cpp`, `package/GopDisplaySupport.cpp` | macOS 27 `IOMobileFramebufferLegacy` runtime vtable adoption, scanout, PM hooks, and `frame` thumbnail capture |
| `package/Tb710fuInput/` | NT36532 GENI SPI touchscreen + absolute pointer, SPMI hardware buttons, shared QUP1 clock voter, and dual SY7758 GENI I2C backlight PM |
| `package/Tb710fuAdsp/`, `package/Tb710fuPower/` | ADSP PAS/GLINK transport and `IOPMPowerSource` battery driver |
| `package/Tb710fuCpuFreq.cpp`, `package/Tb710fuEthernet.cpp` | SM8650 EPSS/L3 frequency scaling and synthetic `en0` for `clocksyncd` |
| `package/Tb710fuUsbCdc/` | DWC3 USB CDC-ACM early console, panic loop, and interactive COM5 diagnostic shell |
| `package/Tb710fuSourceStorage/`, `package/Source*.cpp` | Internal UFS + APFS root binding (`libTb710fuSourceStorage.a`) |
| `scripts/build-tb710fu-*.py` | Reproducible per-archive XNU build & ABI/PAC audit scripts |
| `scripts/check-tb710fu-*.py` | Host-side C unit tests and ABI contract checks |
| `patches/` | Scoped XNU and pre-OS compatibility patches (clean-room, zero legacy GPU) |
| `.github/workflows/` | Cloud CI workflows for native kernel, strict prelink, L3 NativeMetal addon, Data seed, and UEFI |

---

## Cloud Build Workflows (GitHub Actions)

All macOS arm64e builds run on GitHub `macos-26` runners (Xcode 26.6, Python 3.13) without committing any Apple binaries, IPSW members, credentials, or signing keys:

1. **`macos-kernel.yml`** — Builds the native arm64e XNU kernel and all TB710FU static driver archives (`libTb710fuCdcLog.a`, `libTb710fuSourceStorage.a`, `libTb710fuMacos27Services.a`, `libTb710fuGopDisplay.a`, `libTb710fuA750.a`, `libTb710fuPower.a`, `libTb710fuAdsp.a`, `libTb710fuInput.a`, `libTb710fuWifi.a`, `libTb710fuBt.a`).
   - **Dispatch with `stage: prelink` to get the bootable kernel in one run.** The native compile step has no `stage` condition, so `stage: prelink` still builds every archive and then continues through prelink and the production DarwinBoot parser. Only `stage: native` (the default) stops after the native link.
   - Use `stage: prelink` unless a native-only compile check is specifically wanted; the two-dispatch route (`stage: native` then `macos-prelink.yml` with that run's id) costs an extra queue and an extra runner minute.
2. **`macos-prelink.yml`** — Consumes a `native_run_id` and runs official `XnuPrelink` against macOS 27.3 (`26C5035r`) to produce the bootable prelinked `kernel.macho` (~143 MB). Needed only to prelink an *existing* native run, for example one built before the current commit.
3. **`macos-gpu-addon.yml`** — Builds the zero-Vulkan L3 `NativeMetal` Metal bundle (`AGXMetalA750.bundle` / `gpuaddon.bin`) and trustcache.
4. **`macos-userdata.yml`** — Builds a clean APFS `data.dbr` seed image with optional local user auto-login provisioning.
5. **`uefi-firmware.yml`** — Builds the reviewed 3 MiB TB710FU UEFI FD image (`firmware/overlay`).

### Local Host Checks (Linux / WSL / macOS)

```sh
python3 scripts/check-tb710fu-input-host.py
python3 scripts/check-gop-display-abi.py
python3 scripts/check-gop-display-layout.py
```

---

## Key Technical Notes

- **4 KiB XNU vs. 16 KiB APFS `decmpfs`**: Never apply single-page `text-fixup` patches into compressed dyld shared cache pages on 4 KiB XNU — modifying 1 of 4 pages inside a 16 KiB `decmpfs` block causes `apfs_pagein` `error 94` (`EAUTH`) SHA-256 verification failures. Without `text-fixup`, `WindowServer` natively presents 100% 8-bit `BGRA` surfaces.
- **Display Gamma & Scanout Speed**: Use `fb-gamma=2` (native sRGB bypass + NEON copy at ~1.5 ms/frame) rather than `fb-gamma=1` (scalar table lookup + double-gamma washout at ~36 ms/frame).
- **QUP1 Clock Voting**: Accessing SM8650 QUP1 serial engines (`spi4 @ 0xa90000`, `i2c6 @ 0xa98000`, `i2c2 @ 0xa88000`) requires voting `0x152008` (wrapper common bits `21:18` + engine bit) and polling the branch CBCRs (`0x123000`/`0x118000`) before touching GENI MMIO; unclocked reads raise a synchronous hardware bus abort.

---

## Credits & References

- [Same-board peripheral measurements from progt](docs/PROGT_PERIPHERALS.md) — PL93 macOS observations, reproducible host tests and Ubuntu hardware measurements for peripheral bring-up.
- **[UniXNU](https://github.com/UniXNU/UniXNU)** — Core Darwin/XNU ARM64e framework, `GopFramebuffer`, `AppleKeyStoreState`, `SoftwareAES`, and `NativeMetal` architecture.
- **[caihong (OPD2404 / SM8650)](https://github.com/UniXNU/UniXNU)** — Reference SM8650 QUP1 clock voting, absolute desktop pointer HID, and display power-management patterns.
- **[fakerUZI/tb710fu-macos](https://github.com/fakerUZI/tb710fu-macos)** — TB710FU hardware-verified GENI SPI polling and 108-byte Novatek NT36532 point-report decoding patches (`patches/touch-input/0001-touch-spi-and-point-reports.patch`), and GENI I2C backlight diagnostics.
