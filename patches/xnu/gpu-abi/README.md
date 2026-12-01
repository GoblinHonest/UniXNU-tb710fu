# L2 Minimal XNU GPU ABI Patch Series (`patches/xnu/gpu-abi/`)

This directory isolates the minimal kernel-side GPU ABI patches layered strictly **on top of** the frozen Gate 1 `patches/xnu/core/` series (`board.toml` applies `"device:patches/xnu/gpu-abi/series"` after `"device:patches/xnu/core/series"`).

All other macOS 27.3 GPU kernel infrastructure (`zzy-native-gpu-addon-mount`, `zzw-native-adreno-sandbox-grant`, `zzwb-native-sandbox-grant-set-properties`, `offline-native-gpu-broker`, `macos-gpu-bundles`, `gpubundle-system-extensions-view`, `gpucache-system-shader-cache-view`, `gpupool-device-pager-close`) is already supplied upstream by `UniXNU/UniXNU@0c1bac3d` (`arch:arm64e` + `os:macos-27.3-26C5035r`).

## Patch Inventory
- `0001-tb710fu-adreno-pmap-user-mappings.patch` — Exports `native_pmap_user_mappings(ppnum_t, void **, uint64_t *, char *)` in `osfmk/arm/pmap/pmap.c` (gated by `XNU_TB710FU_GPU_ABI=1`) so `drivers/Adreno740/NativeAdrenoMemory.cpp` can audit 4 KiB CPU user aliases before releasing wired GPU pages.

## Hygiene Rules
- Never modify `patches/xnu/core/` to fix GPU ABI or driver issues.
- Zero legacy Vulkan, Turnip, `metal2vulkan`, or `Tb710fuGpu` hooks.
