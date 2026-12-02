#!/usr/bin/env python3
"""Build TB710FU ArmCpu archive with SM8650 SPI IPI distributor race fix.

Origin-Commit: breezeczz/UniXNU-caihong@5052611 (patches/armcpu/opd2404-spi-ipi-routes.patch)
Reason: Upstream ArmCpu::initCPU() calls spiIpiConfigure() on every secondary CPU in
parallel without locking, performing concurrent RMW on shared GICD_IGROUPR[31] and
GICD_ICFGR[63] for SPI IPIs 1008..1015 without masking ICENABLER or waiting for RWP.
On SM8650 (6 cores), that race corrupts IPI group/trigger routing, causing random Group-0
FIQ resets and multi-minute TLB shootdown stalls during dyld shared cache munmap.
Program all board SPI IPI routes once on CPU 0 before releasing secondary CPUs, and make
armcpu_ipi_sent atomic. Never edits fetched .work/UniXNU/ sources.
"""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys


def load_helper(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def transform_armcpu(text):
    patches = (
        (
            'volatile uint32_t armcpu_gic_boot[8];\n',
            'volatile uint32_t armcpu_gic_boot[8];\n'
            'volatile uint32_t armcpu_tb710fu_spi_ipi_config;\n',
        ),
        (
            '  write32 (dist, 0x100 + (id / 32) * 4, 1U << (id % 32));\n'
            '  __asm__ volatile ("dsb sy" ::: "memory");\n'
            '}\n',
            '  write32 (dist, 0x100 + (id / 32) * 4, 1U << (id % 32));\n'
            '  __asm__ volatile ("dsb sy" ::: "memory");\n'
            '}\n\n'
            'static bool waitClear (uintptr_t base, unsigned offset, uint32_t mask);\n\n'
            '// Program every selected SPI IPI route once on CPU 0 before secondary CPUs start.\n'
            'static void configureBootSpiIpis (uintptr_t dist)\n'
            '{\n'
            '  const auto *topology = ml_get_topology_info ();\n'
            '  uint32_t mask = 0;\n'
            '  for (unsigned i = 0; i < topology->num_cpus; ++i) {\n'
            '    const unsigned core = ml_get_cpu_number (topology->cpus[i].phys_id);\n'
            '    if (core < ARMCPU_SMP_SLOTS) mask |= 1U << ((kIpiSpiBase + core) % 32);\n'
            '  }\n'
            '  const unsigned word = (kIpiSpiBase / 32) * 4;\n'
            '  write32 (dist, 0x180 + word, mask);\n'
            '  if (!waitClear (dist, 0, 1U << 31)) panic ("TB710FU: cannot mask SPI IPIs for setup");\n'
            '  write32 (dist, 0x280 + word, mask);\n'
            '  for (unsigned i = 0; i < topology->num_cpus; ++i) {\n'
            '    const uint32_t affinity = topology->cpus[i].phys_id;\n'
            '    const unsigned core = ml_get_cpu_number (affinity);\n'
            '    if (core < ARMCPU_SMP_SLOTS) spiIpiConfigure (dist, core, affinity);\n'
            '  }\n'
            '  armcpu_tb710fu_spi_ipi_config = read32 (dist, 0xc00 + (kIpiSpiBase / 16) * 4);\n'
            '}\n',
        ),
        (
            '    enableGic ();\n'
            '    if (gSpiIpi) { spiIpiConfigure (gDist, logicalId, affinity); }\n',
            '    enableGic ();\n',
        ),
        (
            '  enableGic ();\n'
            '  if (gSpiIpi) { spiIpiConfigure (gDist, logicalId, affinity); }\n',
            '  enableGic ();\n'
            '  if (gSpiIpi) { configureBootSpiIpis (gDist); }\n',
        ),
        (
            '  armcpu_ipi_sent = armcpu_ipi_sent + 1;\n',
            '  __atomic_fetch_add (&armcpu_ipi_sent, 1, __ATOMIC_RELAXED);\n',
        ),
        # GICv3 LPI dispatch. Origin: fakerUZI/tb710fu-macos
        # patches/armcpu/0001-dispatch-gicv3-lpis.patch (same board). A PCIe MSI
        # on SM8650 arrives as an LPI (INTID >= 8192); the pinned handler treats
        # every INTID >= 1020 as "special", so it completes the interrupt without
        # ever calling a device handler and WCN7850 never sees a DMA completion.
        (
            '// SPDX-License-Identifier: BSD-2-Clause-Patent\n'
            '#include <IOKit/IOCPU.h>\n',
            '// SPDX-License-Identifier: BSD-2-Clause-Patent\n'
            '#include "ArmGicLpi.h"\n'
            '#include <IOKit/IOCPU.h>\n',
        ),
        (
            'static bool spiDispatch (uint32_t intid)\n',
            'static ArmGicLpiDomain gLpiDomain;\n'
            'extern "C" bool armcpu_install_lpi_handler(ArmGicLpiHandler handler)\n'
            '{\n'
            '  return gLpiDomain.install(handler);\n'
            '}\n\n'
            'static bool spiDispatch (uint32_t intid)\n',
        ),
        (
            '    armcpu_irq_id=static_cast<uint32_t>(id & 0xffffff);\n'
            '    if ((id & 0xffffff) >= 1020) {\n',
            '    const uint32_t intid = static_cast<uint32_t>(id & 0xffffff);\n'
            '    const ArmGicIrqClass irqClass = armGicIrqClass(intid);\n'
            '    armcpu_irq_id=intid;\n'
            '    if (irqClass == ArmGicIrqClass::special) {\n',
        ),
        (
            '    } else {\n'
            '      const uint32_t intid = static_cast<uint32_t> (id & 0xffffff);\n'
            '      core.deviceInterrupts = core.deviceInterrupts + 1;\n'
            '      wokenBy (core, 2);\n'
            '      armcpu_irq_phase = 7;\n'
            '      if (spiDispatch (intid)) {\n'
            '      } else if (intid >= 32 && gDist != 0) {\n'
            '        armcpu_spi_unhandled = armcpu_spi_unhandled + 1;\n'
            '        armcpu_spi_unhandled_id = intid;\n'
            '        write32 (gDist, 0x180 + (intid / 32) * 4, 1U << (intid % 32));\n'
            '      } else {\n'
            '        panic ("ArmCpu: unexpected architectural IRQ %llu", id);\n'
            '      }\n'
            '    }\n'
            '    armcpu_irq_phase=6;\n'
            '    __asm__ volatile ("msr icc_eoir1_el1, %0; isb" :: "r" (id) : "memory");\n'
            '  }\n',
            '    } else {\n'
            '      core.deviceInterrupts = core.deviceInterrupts + 1;\n'
            '      wokenBy (core, 2);\n'
            '      armcpu_irq_phase = 7;\n'
            '      if (irqClass == ArmGicIrqClass::lpi) {\n'
            '        gLpiDomain.dispatch(intid);\n'
            '      } else if (irqClass == ArmGicIrqClass::legacy && !spiDispatch(intid)) {\n'
            '        if (intid < 32 || !gDist) {\n'
            '          panic ("ArmCpu: unexpected architectural IRQ %llu", id);\n'
            '        }\n'
            '        armcpu_spi_unhandled = armcpu_spi_unhandled + 1;\n'
            '        armcpu_spi_unhandled_id = intid;\n'
            '        write32 (gDist, 0x180 + (intid / 32) * 4, 1U << (intid % 32));\n'
            '      }\n'
            '    }\n'
            '    armcpu_irq_phase=6;\n'
            '    __asm__ volatile ("msr icc_eoir1_el1, %0; isb" :: "r" (id) : "memory");\n'
            '    // This board does not configure extended peripheral IRQs. Complete the\n'
            '    // acknowledge without touching legacy distributor registers or draining\n'
            '    // an unowned level source forever.\n'
            '    if (irqClass == ArmGicIrqClass::extendedOrReserved) {\n'
            '      armcpu_irq_phase = 0;\n'
            '      break;\n'
            '    }\n'
            '  }\n',
        ),
    )
    for before, after in patches:
        if text.count(before) != 1:
            raise SystemExit('ArmCpu.cpp patch anchor changed: ' + before.splitlines()[0])
        text = text.replace(before, after, 1)
    return text


def main():
    tree = Path.cwd().resolve()
    catalog = tree / 'components.toml'
    if not catalog.is_symlink():
        raise SystemExit('Expected resolved framework catalog link')
    framework = catalog.resolve().parent
    target = load_helper('tb710fu_armcpu_target', framework / 'scripts/kernel_target.py')

    src = framework / 'drivers/ArmCpu/ArmCpu.cpp'
    if not src.is_file():
        raise SystemExit(f'Missing pinned ArmCpu source: {src}')

    recipe = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json'
    if not recipe.is_file():
        raise SystemExit(f'Missing compile record: {recipe}')
    record = json.loads(recipe.read_text().strip().rstrip(','))

    out = tree / 'build/armcpu'
    out.mkdir(parents=True, exist_ok=True)
    gen_src = out / 'ArmCpu.cpp'
    gen_src.write_text(transform_armcpu(src.read_text()))

    # The generated ArmCpu.cpp is compiled from build/armcpu, so the overlay
    # header it includes must sit next to it. Copying keeps the fetched
    # .work/UniXNU tree untouched.
    lpi_header = tree / 'package/ArmGicLpi.h'
    if not lpi_header.is_file():
        raise SystemExit(f'Missing LPI overlay header: {lpi_header}')
    (out / 'ArmGicLpi.h').write_bytes(lpi_header.read_bytes())

    obj = out / 'ArmCpu.o'
    archive = out / 'libArmCpu.a'
    old_sha = sha(archive) if archive.is_file() else None

    arguments = record['arguments']
    cmd = []
    i = 0
    while i < len(arguments):
        v = arguments[i]
        if v == record['file']:
            cmd.append(str(gen_src))
        elif v == '-o':
            cmd.extend(['-o', str(obj)])
            i += 1
        elif v == '-Xclang' and i + 1 < len(arguments) and arguments[i + 1].startswith('-W'):
            i += 1
        elif not v.startswith('-W'):
            cmd.append(v)
        i += 1

    cmd.extend([
        '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
        '-Wno-c99-designator', '-Wno-reorder-init-list',
        '-Wno-deprecated-enum-enum-conversion', '-Wno-unnecessary-virtual-specifier',
        '-Wno-overriding-option', '-I', str(tree / '.cache/xnu-work/osfmk'),
    ])
    cmd = [f'--target={target.TRIPLE}' if v.startswith('--target=') else v for v in cmd]
    (out / 'compile-command.json').write_text(json.dumps(cmd, indent=2) + '\n')

    res = subprocess.run(cmd, cwd=record['directory'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    (out / 'compile.log').write_text(res.stdout)
    if res.returncode:
        raise SystemExit(res.stdout[-3500:])

    target.check_object(obj.read_bytes(), 'ArmCpu')
    archive.unlink(missing_ok=True)
    subprocess.run(['xcrun', 'ar', 'rcs', str(archive), str(obj)], check=True)
    subprocess.run(['xcrun', 'ranlib', str(archive)], check=True)

    new_sha = sha(archive)
    if old_sha != new_sha:
        records = tree / 'build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837'
        for name in ('kernel.development.bcm2837', 'mach.development.bcm2837.unstripped.noctf'):
            p = records / name
            if p.is_file():
                p.unlink()
    print(f'ArmCpu (TB710FU SPI-IPI fix): -Werror build and {target.TRIPLE} object audit passed')


if __name__ == '__main__':
    main()
