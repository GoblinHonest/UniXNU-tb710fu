// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB710FU dual Silergy SY7758 backlight power/brightness control over QUP1 SE6 (i2c6 @ 0xa98000,
// master) and SE2 (i2c2 @ 0xa88000, slave), both at 7-bit I2C address 0x2e.
//
// Hardware provenance:
//   - sm8650-lenovo-tb710fu.dts: &i2c6 backlight@2e ("silergy,sy7758-master"),
//     &i2c2 backlight@2e ("silergy,sy7758-salve").
//   - SM8650 GCC QUP1 vote register 0x152008: wrapper common bits 21:18 (0xf << 18),
//     SE6 bit 28 (CBCR 0x11862c), SE2 bit 24 (CBCR 0x118274).
//   - Polled GENI I2C with save/restore of all 11 engine registers and masked external IRQ,
//     following the proven SM8650 handoff pattern.
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/libkern.h>
#include <pexpert/pexpert.h>
#include <string.h>

extern "C" {
#include "GeniI2c.h"
#include "Tb710fuBacklightCore.h"
#include "Tb710fuInput.h"
#include "Tb710fuInputHardware.h"
#include "Tb710fuMem.h"
}

extern "C" uint32_t tb710fu_qup1_vote_update(uint32_t mask, uint32_t value);
extern "C" void tb710fu_gop_blank_now(void);

#define BL_LOG(fmt, ...) IOLog("TB710FU Backlight: " fmt, ##__VA_ARGS__)

namespace {

struct BlRegion {
    IOMemoryMap *map;
    uintptr_t va;
};

bool map_bl_region(uint64_t phys, uint64_t len, BlRegion &out)
{
    out.map = nullptr;
    out.va = 0;
    IODeviceMemory *mem = IODeviceMemory::withRange((IOPhysicalAddress)phys, (IOByteCount)len);
    if (!mem) return false;
    out.map = mem->map(kIOMapAnywhere | kIOMapInhibitCache);
    mem->release();
    out.va = out.map ? (uintptr_t)out.map->getVirtualAddress() : 0;
    return out.va != 0;
}

void unmap_bl_region(BlRegion &r)
{
    if (r.map) {
        r.map->release();
        r.map = nullptr;
    }
    r.va = 0;
}

inline uint32_t rd32(const BlRegion &r, uint32_t off)
{
    return tb710fu_mmio_read32((const void *)r.va, off);
}

inline void wr32(const BlRegion &r, uint32_t off, uint32_t val)
{
    tb710fu_mmio_write32((void *)r.va, off, val);
    tb710fu_mmio_fence();
}

constexpr unsigned kSavedRegs[] = {
    GENI_DMA_MODE, GENI_TX_PACK0, GENI_TX_PACK1, GENI_RX_PACK0, GENI_RX_PACK1,
    GENI_BYTE_GRAN, GENI_TX_WATERMARK, GENI_TX_LEN, GENI_RX_LEN, GENI_M_IRQ_EN,
    GENI_SE_IRQ_EN
};

struct I2cBus {
    GeniI2c i2c;
    BlRegion reg;
    uint32_t saved[11];
    bool configured;
    uint32_t failure;
    uint32_t irq;
};

static_assert(sizeof(I2cBus::saved) == sizeof(kSavedRegs), "GENI I2C saved register count");

uint32_t bus_read(void *ctx, uint32_t offset)
{
    return rd32(static_cast<I2cBus *>(ctx)->reg, offset);
}

void bus_write_poll(void *ctx, uint32_t offset, uint32_t value)
{
    auto *bus = static_cast<I2cBus *>(ctx);
    const uint32_t filtered = (offset == GENI_SE_IRQ_EN) ? (value & ~GENI_SE_M_IRQ_EN) : value;
    wr32(bus->reg, offset, filtered);
}

bool bus_prepare(I2cBus &bus)
{
    for (unsigned i = 0; i < 11u; ++i) {
        bus.saved[i] = rd32(bus.reg, kSavedRegs[i]);
    }
    wr32(bus.reg, GENI_SE_IRQ_EN, rd32(bus.reg, GENI_SE_IRQ_EN) & ~GENI_SE_M_IRQ_EN);
    bus.configured = true;
    GeniIo io{bus_read, bus_write_poll, &bus};
    return geni_i2c_prepare(&bus.i2c, &io, TB710FU_SY7758_ADDRESS, nullptr) == 0;
}

void bus_release(I2cBus &bus)
{
    if (!bus.configured) return;
    for (unsigned i = 0; i < 11u; ++i) {
        wr32(bus.reg, kSavedRegs[i], bus.saved[i]);
    }
    bus.configured = false;
}

bool bus_xfer(I2cBus &bus, uint8_t reg, uint8_t &value, bool write)
{
    if (rd32(bus.reg, 0x40u) & 0x1001u) return false;
    const int rc = write ? geni_i2c_start_write(&bus.i2c, reg, value)
                         : geni_i2c_start_read(&bus.i2c, reg);
    if (rc != 0) return false;
    int result = GeniPending;
    for (unsigned phase = 0; phase < 3u && result == GeniPending; ++phase) {
        for (unsigned i = 0; i < 150u && result == GeniPending; ++i) {
            result = geni_i2c_poll(&bus.i2c);
            if (result == GeniPending) IODelay(20);
        }
        if (result == GeniPending) result = geni_i2c_timeout(&bus.i2c);
    }
    if (result != GeniDone) {
        if (!bus.failure) {
            bus.failure = (write ? 0x10000u : 0u) | ((uint32_t)reg << 8) | bus.i2c.error;
            bus.irq = bus.i2c.error_status;
        }
        return false;
    }
    if (!write) value = bus.i2c.data;
    return true;
}

struct EngineState {
    uint64_t phys;
    uint32_t seNum;
    uint32_t voteBit;
    uint32_t cbcrOff;
    uint32_t branch;
    uint32_t fw, ifDis, clk, scl, status, dma, tx, rx, gsi;
    uint32_t failure, irq;
    bool present;
    bool is12Bit;
    uint8_t devId;
    uint8_t devCtl;
    uint8_t savedLedEnable;
    bool hasLedEnable;
    uint32_t savedLevel;
    uint32_t curLevel;
};

IOLock *gBlLock = nullptr;
bool gBlEnabled = false;
bool gBlProbed = false;
volatile uint32_t gBlPanelOff = 0u;
uint32_t gBlSleeps = 0u;
uint32_t gBlWakes = 0u;
uint32_t gBlSets = 0u;
int gBlLastResult = 0;
uint32_t gBlVoteBefore = 0u;
uint32_t gBlVoteHeld = 0u;
uint32_t gBlVoteAfter = 0u;

EngineState gEngines[2] = {
    {TB710FU_I2C6_BASE, 6u, TB710FU_GCC_SE6_VOTE_MASK, 0x62Cu, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     false, true, 0, 0, 0, false, 0, 0},
    {TB710FU_I2C2_BASE, 2u, TB710FU_GCC_SE2_VOTE_MASK, 0x274u, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     false, true, 0, 0, 0, false, 0, 0},
};

IOLock *ensure_bl_lock(void)
{
    IOLock *lock = __atomic_load_n(&gBlLock, __ATOMIC_ACQUIRE);
    if (lock) return lock;
    IOLock *fresh = IOLockAlloc();
    if (!fresh) return nullptr;
    IOLock *expected = nullptr;
    if (!__atomic_compare_exchange_n(&gBlLock, &expected, fresh, false, __ATOMIC_ACQ_REL,
                                     __ATOMIC_ACQUIRE)) {
        IOLockFree(fresh);
        return expected;
    }
    return fresh;
}

bool read_sy7758_level(I2cBus &bus, bool is12Bit, uint32_t &levelOut)
{
    if (is12Bit) {
        uint8_t lo = 0, hi = 0;
        if (!bus_xfer(bus, TB710FU_SY7758_REG_BRT_12BIT_L, lo, false)) return false;
        if (!bus_xfer(bus, TB710FU_SY7758_REG_BRT_12BIT_H, hi, false)) return false;
        levelOut = tb710fu_backlight_join12(lo, hi);
        return true;
    }
    uint8_t b8 = 0;
    if (!bus_xfer(bus, TB710FU_SY7758_REG_BRT_8BIT, b8, false)) return false;
    levelOut = b8;
    return true;
}

bool write_sy7758_level(I2cBus &bus, bool is12Bit, uint32_t level)
{
    if (is12Bit) {
        uint8_t lo = 0, hi = 0;
        tb710fu_backlight_split12(level, &lo, &hi);
        if (!bus_xfer(bus, TB710FU_SY7758_REG_BRT_12BIT_L, lo, true)) return false;
        if (!bus_xfer(bus, TB710FU_SY7758_REG_BRT_12BIT_H, hi, true)) return false;
        return true;
    }
    uint8_t b8 = (uint8_t)(level > 255u ? 255u : level);
    return bus_xfer(bus, TB710FU_SY7758_REG_BRT_8BIT, b8, true);
}

enum BlOp { kOpProbe, kOpPowerOff, kOpPowerOn, kOpSetLevel };

int run_backlight_op(BlOp op, uint32_t reqLevel)
{
    BlRegion wrapper{}, branches{};
    if (!map_bl_region(TB710FU_GCC_WRAP1_CBCR_BASE, 0x1000u, wrapper) ||
        !map_bl_region(TB710FU_GCC_SE_CBCR_BASE, 0x1000u, branches)) {
        unmap_bl_region(wrapper);
        unmap_bl_region(branches);
        return -12;
    }

    const uint32_t wanted = TB710FU_GCC_WRAP1_COMMON | TB710FU_GCC_SE6_VOTE_MASK |
                            TB710FU_GCC_SE2_VOTE_MASK;
    const uint32_t before = tb710fu_qup1_vote_update(wanted, wanted);
    gBlVoteBefore = before;
    if (before == UINT32_MAX) {
        unmap_bl_region(wrapper);
        unmap_bl_region(branches);
        return -19;
    }
    const uint32_t added = wanted & ~before;
    gBlVoteHeld = before | wanted;

    /* Wait up to 25 ms for QUP1 wrapper clocks and at least SE6 (master). */
    bool wrapOk = false;
    bool seReady[2] = {false, false};
    const uint32_t wrapOffs[4] = {0x154u, 0x144u, 0x13Cu, 0x140u};
    for (unsigned retry = 0; retry < 25u; ++retry) {
        wrapOk = true;
        for (unsigned i = 0; i < 4u; ++i) {
            const uint32_t v = rd32(wrapper, wrapOffs[i]);
            const bool hwGate = (i >= 2u) && ((v & 2u) != 0u);
            if (v == UINT32_MAX || ((v & TB710FU_GCC_BRANCH_OFF) && !hwGate)) wrapOk = false;
        }
        for (unsigned i = 0; i < 2u; ++i) {
            gEngines[i].branch = rd32(branches, gEngines[i].cbcrOff);
            seReady[i] = (gEngines[i].branch != UINT32_MAX) &&
                         ((gEngines[i].branch & TB710FU_GCC_BRANCH_OFF) == 0u);
        }
        if (wrapOk && seReady[0] && seReady[1]) break;
        IODelay(1000);
    }

    int result = -110;
    unsigned found = 0u;
    unsigned acted = 0u;

    if (wrapOk && (seReady[0] || seReady[1])) {
        result = 0;
        for (unsigned i = 0; i < 2u; ++i) {
            auto &e = gEngines[i];
            if (!seReady[i]) continue;
            if (op != kOpProbe && !e.present) continue;

            I2cBus bus{};
            if (!map_bl_region(e.phys, TB710FU_I2C_SE_BYTES, bus.reg)) {
                result = -12;
                continue;
            }
            e.fw = rd32(bus.reg, GENI_FW_REVISION);
            e.ifDis = rd32(bus.reg, GENI_IF_DISABLE);
            e.clk = rd32(bus.reg, GENI_CLK_CFG);
            e.scl = rd32(bus.reg, GENI_SCL_COUNTERS);
            e.status = rd32(bus.reg, 0x40u);
            e.dma = rd32(bus.reg, GENI_DMA_MODE);
            e.tx = rd32(bus.reg, GENI_TX_FIFO_STATUS);
            e.rx = rd32(bus.reg, GENI_RX_FIFO_STATUS);
            e.gsi = rd32(bus.reg, 0xE18u);

            const bool engineOk = (((e.fw >> 8) & 0xFFu) == GENI_PROTO_I2C) &&
                                  ((e.ifDis & 1u) == 0u) && ((e.clk & 1u) != 0u) &&
                                  (e.scl != 0u) && ((e.status & 0x1001u) == 0u) &&
                                  (e.dma == 0u) && (e.gsi == 0u) &&
                                  (GENI_TX_FIFO_WORDS(e.tx) == 0u) &&
                                  (GENI_RX_FIFO_WORDS(e.rx) == 0u);

            if (engineOk && bus_prepare(bus)) {
                if (op == kOpProbe) {
                    uint8_t devId = 0, devCtl = 0, ledEn = 0;
                    if (bus_xfer(bus, TB710FU_SY7758_REG_DEV_ID, devId, false) &&
                        devId == TB710FU_SY7758_DEV_ID_VALUE &&
                        bus_xfer(bus, TB710FU_SY7758_REG_DEV_CTL, devCtl, false)) {
                        e.devId = devId;
                        e.devCtl = devCtl;
                        e.is12Bit = (tb710fu_backlight_mode_12bit(devCtl) != 0);
                        if (bus_xfer(bus, TB710FU_SY7758_REG_LED_ENABLE, ledEn, false)) {
                            e.savedLedEnable = ledEn;
                            e.hasLedEnable = (ledEn != 0u);
                        }
                        uint32_t lvl = 0;
                        if (read_sy7758_level(bus, e.is12Bit, lvl)) {
                            e.curLevel = lvl;
                            e.savedLevel = lvl ? lvl : (e.is12Bit ? 2048u : 128u);
                            e.present = true;
                            ++found;
                        }
                    }
                } else if (op == kOpPowerOff) {
                    uint32_t cur = 0;
                    if (read_sy7758_level(bus, e.is12Bit, cur) && cur > 0u) {
                        e.savedLevel = cur;
                    }
                    bool ok = write_sy7758_level(bus, e.is12Bit, 0u);
                    if (ok && e.hasLedEnable) {
                        uint8_t zero = 0u;
                        (void)bus_xfer(bus, TB710FU_SY7758_REG_LED_ENABLE, zero, true);
                    }
                    if (ok) {
                        e.curLevel = 0u;
                        ++acted;
                    }
                } else if (op == kOpPowerOn) {
                    const uint32_t target = e.savedLevel ? e.savedLevel : (e.is12Bit ? 2048u : 128u);
                    if (e.hasLedEnable) {
                        uint8_t en = e.savedLedEnable;
                        (void)bus_xfer(bus, TB710FU_SY7758_REG_LED_ENABLE, en, true);
                        IODelay(5000);
                    }
                    if (write_sy7758_level(bus, e.is12Bit, target)) {
                        e.curLevel = target;
                        ++acted;
                    }
                } else if (op == kOpSetLevel) {
                    const uint32_t clamped = e.is12Bit
                        ? tb710fu_backlight_clamp(reqLevel)
                        : (reqLevel > 255u ? 255u : reqLevel);
                    if (clamped > 0u) {
                        e.savedLevel = clamped;
                        if (e.hasLedEnable) {
                            uint8_t en = e.savedLedEnable;
                            (void)bus_xfer(bus, TB710FU_SY7758_REG_LED_ENABLE, en, true);
                        }
                    }
                    if (write_sy7758_level(bus, e.is12Bit, clamped)) {
                        e.curLevel = clamped;
                        if (clamped == 0u && e.hasLedEnable) {
                            uint8_t zero = 0u;
                            (void)bus_xfer(bus, TB710FU_SY7758_REG_LED_ENABLE, zero, true);
                        }
                        ++acted;
                    }
                }
                e.failure = bus.failure;
                e.irq = bus.irq;
                bus_release(bus);
            }
            unmap_bl_region(bus.reg);
        }
        if (op == kOpProbe && found == 0u) result = -19;
        if (op != kOpProbe && acted == 0u) result = -5;
    }

    if (added) {
        (void)tb710fu_qup1_vote_update(added, 0u);
    }
    gBlVoteAfter = tb710fu_qup1_vote_update(0u, 0u);
    unmap_bl_region(wrapper);
    unmap_bl_region(branches);
    return result;
}

} /* namespace */

extern "C" void tb710fu_backlight_init(void)
{
    int enabled = 1;
    PE_parse_boot_argn("tb710fu-backlight", &enabled, sizeof(enabled));
    if (enabled == 0) {
        BL_LOG("disabled (tb710fu-backlight=0)\n");
        return;
    }
    IOLock *lock = ensure_bl_lock();
    if (!lock) return;
    IOLockLock(lock);
    if (!gBlProbed) {
        gBlProbed = true;
        gBlLastResult = run_backlight_op(kOpProbe, 0u);
        gBlEnabled = (gBlLastResult == 0);
        for (unsigned i = 0; i < 2u; ++i) {
            const auto &e = gEngines[i];
            BL_LOG("se=%u present=%u id=0x%02x ctl=0x%02x 12bit=%u led=0x%02x level=%u "
                   "branch=0x%08x fw=0x%08x if=0x%x clk=0x%x scl=0x%x err=0x%x\n",
                   e.seNum, e.present ? 1u : 0u, (unsigned)e.devId, (unsigned)e.devCtl,
                   e.is12Bit ? 1u : 0u, (unsigned)e.savedLedEnable, e.curLevel,
                   e.branch, e.fw, e.ifDis, e.clk, e.scl, e.failure);
        }
        BL_LOG("probe rc=%d enabled=%u votes=%x/%x/%x\n",
               gBlLastResult, gBlEnabled ? 1u : 0u, gBlVoteBefore, gBlVoteHeld, gBlVoteAfter);
    }
    IOLockUnlock(lock);
}

extern "C" bool tb710fu_backlight_power(bool on)
{
    IOLock *lock = ensure_bl_lock();
    if (!lock) return false;
    IOLockLock(lock);
    if (!gBlProbed) {
        /* Lazy probe if display PM fires before input_worker finishes its delay. */
        int enabled = 1;
        PE_parse_boot_argn("tb710fu-backlight", &enabled, sizeof(enabled));
        if (enabled != 0) {
            gBlProbed = true;
            gBlLastResult = run_backlight_op(kOpProbe, 0u);
            gBlEnabled = (gBlLastResult == 0);
        }
    }
    if (!gBlEnabled) {
        IOLockUnlock(lock);
        return false;
    }
    const bool currentlyOff = (__atomic_load_n(&gBlPanelOff, __ATOMIC_ACQUIRE) != 0u);
    if (on && !currentlyOff) {
        IOLockUnlock(lock);
        return true;
    }
    if (!on && currentlyOff) {
        IOLockUnlock(lock);
        return true;
    }
    if (!on) {
        tb710fu_gop_blank_now();
    }
    gBlLastResult = run_backlight_op(on ? kOpPowerOn : kOpPowerOff, 0u);
    if (gBlLastResult == 0) {
        __atomic_store_n(&gBlPanelOff, on ? 0u : 1u, __ATOMIC_RELEASE);
        if (on) ++gBlWakes;
        else ++gBlSleeps;
        BL_LOG("power %s ok (sleeps=%u wakes=%u level=%u/%u)\n",
               on ? "ON" : "OFF", gBlSleeps, gBlWakes, gEngines[0].curLevel, gEngines[1].curLevel);
    } else {
        BL_LOG("power %s FAILED rc=%d (err=%x/%x)\n",
               on ? "ON" : "OFF", gBlLastResult, gEngines[0].failure, gEngines[1].failure);
    }
    const bool ok = (gBlLastResult == 0);
    IOLockUnlock(lock);
    return ok;
}

extern "C" bool tb710fu_backlight_is_off(void)
{
    return __atomic_load_n(&gBlPanelOff, __ATOMIC_ACQUIRE) != 0u;
}

extern "C" int tb710fu_backlight_set_level(uint32_t level)
{
    IOLock *lock = ensure_bl_lock();
    if (!lock) return -12;
    IOLockLock(lock);
    if (!gBlEnabled) {
        IOLockUnlock(lock);
        return -19;
    }
    gBlLastResult = run_backlight_op(kOpSetLevel, level);
    if (gBlLastResult == 0) {
        ++gBlSets;
        __atomic_store_n(&gBlPanelOff, level == 0u ? 1u : 0u, __ATOMIC_RELEASE);
    }
    const int rc = gBlLastResult;
    IOLockUnlock(lock);
    return rc;
}

extern "C" void tb710fu_backlight_report(void)
{
    printf("TB710FU Backlight: enabled=%u off=%u rc=%d sleeps=%u wakes=%u sets=%u votes=%x/%x/%x\n",
           gBlEnabled ? 1u : 0u, (unsigned)__atomic_load_n(&gBlPanelOff, __ATOMIC_ACQUIRE),
           gBlLastResult, gBlSleeps, gBlWakes, gBlSets, gBlVoteBefore, gBlVoteHeld, gBlVoteAfter);
    for (unsigned i = 0; i < 2u; ++i) {
        const auto &e = gEngines[i];
        printf("TB710FU Backlight:   se=%u present=%u id=0x%02x ctl=0x%02x 12bit=%u led=0x%02x "
               "cur=%u saved=%u branch=%x fw=%x if=%x clk=%x scl=%x st=%x err=%x irq=%x\n",
               e.seNum, e.present ? 1u : 0u, (unsigned)e.devId, (unsigned)e.devCtl,
               e.is12Bit ? 1u : 0u, (unsigned)e.savedLedEnable, e.curLevel, e.savedLevel,
               e.branch, e.fw, e.ifDis, e.clk, e.scl, e.status, e.failure, e.irq);
    }
}
