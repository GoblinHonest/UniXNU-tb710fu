# TB710FU Clean-Room Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> `main` and `dev` are currently synced; active hardware bring-up targets `dev`.

## Hardware-Verified Subsystems (Updated 2026-12-21)

- **Adreno 750 NativeMetal & 60/120/144 Hz Display (`pl287-v7`, `4d4ede1`)**:
  - Zero-copy 4-pipe DPU direct scanout (`VIG0..3`, `copy=0`) with flash-free 60/120/144 Hz HFP-DFPS + HS DCS switching.
  - NativeMetal V2 (`0001`–`0048`): A750 GMEM DS-clear fusion, flat TLS per-draw SDS dedup, incremental GMEM fusion budget, small-buffer view pool, IOSurface prefault (fixed translucent horizontal dashes on Terminal/Touch Keyboard/Boot Logo), lock-free non-purgeable `contents`, `BlitCopyBuffer` byte-range hazard tracking (`bar 22 → 2`), 32 B+ `CP_MEMCPY` coalescing (`blit 90 → 30 us`), and OpenGL 4.1 / MoltenVK support.
  - PlayCover MCPE 16-chunk (`3200×2000`): static **72 → 114.3 FPS**, active 15s movement **80.1 FPS**, 0 GPU faults; Java 26.4.1 (`3200×2000`) **56.9 FPS**.
- **Power Modes & Boot Reliability**:
  - Coordinated CPU/GPU thermal DVFS (`Tb710fuCpuFreq` + `Tb710fuA750`, 84–91°C soft taper) + `tb710fu-power-mode` LaunchDaemon syncing macOS `pmset powermode` (`0/1/2`) to `kern.tb710fu_power_mode` in real time.
  - LUN4 `boot_b` GPT attribute marked `0x7F` (`successful_boot=1, tries=7`), preventing boot retry decrement on normal macOS boots.
- **Lenovo 3-Pin Pogo Keyboard & Touchpad (PR #12, `8e94964`)**: PM8550B `ldob1`/`ldob8` RPMh TCS 2 rails, QUP1_SE7 921600 8N1 half-duplex GENI UART, 3-state `owb_ppp` parser, `IOLock`-serialized HID keyboard (`0x11`/`0x12` Fn/media keys) and multi-finger touchpad (`0x13` tap/scroll/right-click).
- **USB 3.0 5 Gbps OTG Host (`Tb710fuOtg`)**: SM8650 QMP USB3 PHY + DWC3 + `AppleUSBXHCI` bridge (`kern.tb710fu_otg_usb3=8`, `tb710fu-otg-usb3=0` USB2 fallback); 5 Gbps in 254 ms, 89–90 MB/s auto-mount, clean return to `COM5` CDC.
- **Iris33 HW Video Decode/Encode (`Tb710fuIris`)**: SM8650 Iris33 (`vpu33_4v.mbn`) + native `AppleAVD` clear H.264/HEVC/HEIC decode & `VtParavirt` `VTDecompressionSession` / `VTCompressionSession` (`phase=2 stage=6 err=0 fault=0`).
- **Sensors, Auto-Brightness, Camera & Controls**: `Tb710fuSensors` (`tb710fu-als=1`, `sensors.pack` in boot addon) drives STK6B9X CoreBrightness auto-brightness + gravity/accel; `OPDTouchControl` owns menu bar, widgets & auto-rotate; `Tb710fuCamera` (GC13A2/OV13B10 + Virtual UVC 1.1) auto-enables at `+18s` after Iris33 (`tb710fu-cam=0` to disable).
- **Audio (`Tb710fuAudio`)**: Four AW88461 speakers (`0x34`–`0x37`) with reboot-persistent volume/mute + WCD9395 dual analog mics over ADSP AudioReach 48 kHz stereo DMA + CoreAudio HAL.
- **Wi-Fi 7 & Bluetooth (WCN7850)**: `wifi=5` native `IO80211Controller` + `unixnu-wpa_supplicant` with cold-boot `airportd` auto-join (`kEvDriverAvailable`); `bt=4` 3 Mbaud UART + QCA IBS + VSC shim + native `bluetoothd`/`BlueTool`.
- **Platform Standby & Core Platform**: Internal UFS APFS root + persistent Data + `/` capacity forwarding (`0024`), NT36532 SPI touch, dual SY7758 backlight, ADSP GLINK battery/`AppleSMC`, `platform-sleep=1` single-press Power/Hall wake, Mac App Store/FairPlay (`acm_fastsim=1`, `vmm-hide`), and PlayCover (`no-lc=1`).

## Open Items

- **Kernel DPU UBWC 4.0 Direct Scanout**: `GopDisplay` currently scans out LINEAR `CAMetalDrawable` (`c0=f80/LINS`); adding SM8650 DPU UBWC4 scanout can save an additional `~0.53 ms` GPU per 3200×2000 frame.
- **Minor Polish**: cold-login dynamic wallpaper delay; BlueTool ~5 s vendor query on BT power toggle.

## Branch Baseline

- **`main` & `dev`**: Synced with all verified `pl287-v7` driver optimizations and PR #12 Pogo keyboard/touchpad support.
