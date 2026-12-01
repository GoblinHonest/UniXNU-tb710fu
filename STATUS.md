# TB710FU Clean-Room `dev` Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Historical archive: tag `archive/codex-dirty-cb03cb2` / branch `archive/codex-tb710fu-dirty` (`cb03cb2`, read-only).

## Current Gate

- **Active Gate**: Gate 1 — L0 Baseline Lock + L1 Minimal Display & Input Kernel (`dev`)
- **L0 Status**: PASS (offline verified; `manifests/baseline.lock.json` + `tools/verify/` fail-fast & `build-receipt.json`)
- **L1 Status**: READY FOR CI BUILD & HARDWARE ACCEPTANCE (15/15 `patches/xnu/core/` + 7/7 `patches/ufs/` clean-apply verified on `UniXNU@0c1bac3` + `xnu@ac9718f`)
- **L2 / L3 Status**: LOCKED PLACEHOLDERS (`patches/xnu/gpu-abi/`, `external/README.md` for `UniXNU/NativeMetal`)

## Single Active Experiment

- **Branch**: `dev` (clean-room rebuild from `main@c1031d5`; no active `exp/plNNN-*` branch yet)
- **Next Verification**: Trigger bounded macOS CI kernel build on `dev`, package with explicit `--base-dir` & `--adt-vendor`, run `tools/verify/verify_baseline.py` + `verify_adt.py`, and verify hardware `/arm-io/intc`, GOP display, touch/input, and multi-cycle cold reboot.

## Latest Passed Baseline Tag

- **Archive Reference Tag**: `archive/codex-dirty-cb03cb2` (`cb03cb2`, read-only parts library)
- **Target Gate 1 Tag**: `dev-gate1-clean-boot` (to be tagged ONLY after hardware acceptance passes)

## Current Blockers

- None in offline L0/L1 code or patch-apply gates.
- Pending: bounded CI kernel compilation and TB710FU hardware Gate 1 acceptance before unlocking L2/L3 (`NativeMetal`).
