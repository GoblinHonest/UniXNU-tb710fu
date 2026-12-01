# L3: External Submodules (Placeholder)

Status: **PLACEHOLDER ONLY** until Gate 1 (`dev-gate1-clean-boot`) passes hardware verification.

## Planned Submodule Mount

After `dev-gate1-clean-boot` is tagged and L2 (`patches/xnu/gpu-abi/`) passes its gate, mount the official `NativeMetal` driver here as a Git Submodule:

```bash
git submodule add https://github.com/UniXNU/NativeMetal.git external/NativeMetal
```

Physical isolation rule: `external/NativeMetal` must remain an upstream submodule; do not copy legacy `metal2vulkan` / Turnip / old `AdrenoMetal` files into this repository.
