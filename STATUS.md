# TB710FU Clean-Room `dev` Status

> Authoritative compact status (hard limit: <= 80 lines; enforced by `.githooks/pre-commit`).
> Historical archive: tag `archive/codex-dirty-cb03cb2` / branch `archive/codex-tb710fu-dirty` (`cb03cb2`, read-only).

## Current Gate

- **Active Gate**: Gate 1 **PASSED** (`dev-gate1-clean-boot`) → Unlocking **L2/L3 (`UniXNU/NativeMetal`)**
- **L0 Status**: PASS (`manifests/baseline.lock.json`, 11/11 required artifacts + `--adt-vendor` decoupling + `/arm-io/intc` hard assertions)
- **L1 Status**: **HARDWARE VERIFIED** (CI Run `46642361157`, `dev@4ab5074`, `kernel.macho` `142,966,784` B `ad3fe2be...`, `verify_kernel_l1.py` + `verify_adt.py` + `DarwinBoot` parser PASS)
- **L2 / L3 Status**: UNLOCKED FOR NEXT PHASE (`patches/xnu/gpu-abi/`, `external/NativeMetal` submodule)

## Gate 1 Hardware Verification Evidence (`v4`, `out/pl16-46642361157-gate1-cpu-render-v4-signed/`)

- **Artifacts**: `vendor_boot.img` `ec367021...`, `vbmeta.img` `60997520...`, TrustCache `out/macos-27.3-26C5035r-with-bootshim.trustcache` (`8f09a185...`, zero legacy GPU CDHashes), ADT `eb8d8ea0...` (`Mac17,11`, 5 GiB `0x140000000`, `/arm-io/intc` `arm,gic-v3`).
- **Verified on TB710FU**: 5 GiB (`pmap_startup` 1,249,639 entries), GICv3/IRQ (`gic=1 irq=1`), UFS + SourceStorage + Data mount (`apfs_boot_util` PASS), `AppleKeyStore` + `SoftwareAES` + `en0`, `TB710FU Keys` (`PON apid=533`, `PM8550-GPIO6 apid=559`), `GopDisplay` (`IOMobileFramebufferLegacy`, 483 vtable slots, `phys=0xd5100000 3200x2000 stride=12800`, user client + mode calls `status=0`), 124 userspace processes (`loginwindow`, `WindowServer`), live `COM5` zero panic.
- **Cold Reboot Stability**: 3 consecutive full-userspace boots PASS (initial boot + `reboot` cycle 1 & 2); cycle 3 hit known intermittent `dyld[1] check_np ENOMEM` (`count=1`, `COM5` alive, zero panic).
- **Display Note**: Without a Metal device, `26C5035r` `WindowServer` hits `SkyLight` `___WSSystemCanCompositeWithMetal_block_invoke` (`SIGABRT`) as expected; desktop compositing awaits L2/L3 `NativeMetal`.

## Latest Passed Baseline Tag

- **Gate 1 Tag**: `dev-gate1-clean-boot` (clean L0 + L1 hardware-verified baseline, zero probes, zero legacy GPU)
- **Archive Reference Tag**: `archive/codex-dirty-cb03cb2` (`cb03cb2`, read-only parts library)

## Next Action

- Begin L2 (`patches/xnu/gpu-abi/`) and L3 (`external/NativeMetal` submodule) bring-up on a new `exp/plNNN-*` branch from `dev-gate1-clean-boot`.
