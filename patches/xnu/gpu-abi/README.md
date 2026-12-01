# L2: GPU Kernel Transport Contract (Placeholder)

Status: **LOCKED / PLACEHOLDER ONLY** until Gate 1 (`dev-gate1-clean-boot`) passes hardware verification.

## Intended Scope (Post-Gate 1)

- Kernel-side transport patches for **`NativeAdrenoABI v2`** / `AGXAccelerator` aligned strictly with upstream `UniXNU` and `https://github.com/UniXNU/NativeMetal`.
- Strictly decoupled from L1 (`patches/xnu/core/`).
- No legacy `metal2vulkan`, Turnip, or old `AdrenoMetal` patches are permitted here.
