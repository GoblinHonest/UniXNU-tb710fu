// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB710FU / SM8650Q-AB 4-domain CPU EPSS + L3 DVFS driver.
//
// Origin-Commit: breezeczz/UniXNU-caihong@5052611 (package/PadCpuFreq.cpp)
// Hardware addresses verified against TB710FU sm8650.dtsi (qcom,sm8650-cpufreq-epss /
// qcom,sm8650-epss-l3):
//   domain 0 (0x17d91000): hw slots=2 (TB710FU logical cpu0: A520 E-core, MPIDR 0x000)
//   domain 1 (0x17d92000): hw slots=2 (TB710FU logical cpu3,4: A720-low, MPIDR 0x500,0x600)
//   domain 2 (0x17d93000): hw slots=1 (TB710FU logical cpu5: Cortex-X4, MPIDR 0x700)
//   domain 3 (0x17d94000): hw slots=3 (TB710FU logical cpu1,2: A720-high, MPIDR 0x300,0x400)
//   L3 EPSS  (0x17d90000): shared-offset vote 0x90, LUT 0x100
//
// Boot arg `tb710fu-cpufreq=<mode>` (default 4):
//   0  disabled
//   1  read-only: map windows, parse LUTs, log live state
//   3  static max non-turbo level on all 4 domains + L3
//   4  16 ms dynamic governor with GPU frame floor + L3 scaling
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>

extern "C" {
extern uint64_t tb710fu_cpu_idle_mach(int cpu);
extern bool native_adreno_fences(uint32_t *submitted, uint32_t *retired);
}

namespace {
constexpr unsigned kDomains = 4;
constexpr unsigned kCpus = 6;
constexpr uint64_t kDomainBase[kDomains] = {0x17d91000, 0x17d92000, 0x17d93000, 0x17d94000};
constexpr unsigned kDomainHwSlots[kDomains] = {2, 2, 1, 3};
constexpr unsigned kCpuDomain[kCpus] = {0, 3, 3, 1, 1, 2};
constexpr uint64_t kL3Base = 0x17d90000;
constexpr uint64_t kWindowSize = 0x1000;
constexpr uint32_t kRegEnable = 0x0;
constexpr uint32_t kRegDomainState = 0x20;
constexpr uint32_t kRegL3Vote = 0x90;
constexpr uint32_t kRegDcvsCtrl = 0xb0;
constexpr uint32_t kRegFreqLut = 0x100;
constexpr uint32_t kRegPerfState = 0x320;
constexpr unsigned kLutEntries = 40;
constexpr uint32_t kXoKHz = 19200;
constexpr uint32_t kGpllHalfKHz = 300000;

struct Window {
    IOMemoryMap *map;
    uintptr_t va;
    int voted;
    uint32_t votedKHz;
    uint32_t preKHz;
    uint32_t minKHz;
    uint32_t maxKHz;
    unsigned rawRows;
    unsigned usableRows;
    uint32_t dcvsCtrl;
};

struct Levels {
    unsigned count;
    uint8_t index[kLutEntries];
    uint32_t khz[kLutEntries];
};

Window gDomain[kDomains], gL3;
Levels gLevels[kDomains], gL3Levels;
unsigned gMode = 4;
uint32_t gCapKHz = 0;
uint32_t gFloorKHz = 0;
unsigned gFrameMs = 64;
unsigned gFramePct = 30;
IOLock *gLock = nullptr;
unsigned gStarted = 0;
volatile uint32_t gStage = 0;
volatile uint32_t gGovChanges[kDomains];
volatile uint32_t gGovMeanMHz[kDomains];
volatile uint32_t gGovMeanBusy[kDomains];
volatile uint32_t gFrameWindows = 0;
volatile uint32_t gCurBusyPm[kDomains];

inline uint32_t rd32(uintptr_t base, uint32_t reg) {
    return *reinterpret_cast<volatile uint32_t *>(base + reg);
}

inline void wr32(uintptr_t base, uint32_t reg, uint32_t value) {
    *reinterpret_cast<volatile uint32_t *>(base + reg) = value;
    __asm__ volatile("dsb sy" ::: "memory");
}

inline uint32_t lutKHz(uint32_t row) {
    const uint32_t src = row >> 30;
    const uint32_t lval = row & 0xff;
    return src ? kXoKHz * lval : kGpllHalfKHz;
}

bool mapWindow(Window &w, uint64_t base) {
    IODeviceMemory *mem = IODeviceMemory::withRange(base, kWindowSize);
    w.map = mem ? mem->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
    if (mem) mem->release();
    w.va = w.map ? static_cast<uintptr_t>(w.map->getVirtualAddress()) : 0;
    w.voted = -1;
    return w.va != 0;
}

void buildLevels(Window &w, Levels &l, bool filterTurbo) {
    l.count = 0;
    w.rawRows = 0;
    uint32_t prev = 0;
    for (unsigned i = 0; i < kLutEntries; ++i) {
        const uint32_t row = rd32(w.va, kRegFreqLut + i * 4);
        const uint32_t khz = lutKHz(row);
        if (!khz || (i > 0 && khz == prev)) break;
        w.rawRows = i + 1;
        prev = khz;
        if (filterTurbo && ((row >> 16) & 7) == 1) continue;
        if (gCapKHz && khz > gCapKHz) continue;
        unsigned at = l.count;
        while (at > 0 && l.khz[at - 1] > khz) {
            l.khz[at] = l.khz[at - 1];
            l.index[at] = l.index[at - 1];
            --at;
        }
        l.khz[at] = khz;
        l.index[at] = static_cast<uint8_t>(i);
        ++l.count;
    }
    if (!l.count && filterTurbo) {
        buildLevels(w, l, false);
        return;
    }
    if (gFloorKHz && l.count > 1) {
        unsigned first = 0;
        while (first + 1 < l.count && l.khz[first] < gFloorKHz) ++first;
        for (unsigned i = first; i < l.count; ++i) {
            l.khz[i - first] = l.khz[i];
            l.index[i - first] = l.index[i];
        }
        l.count -= first;
    }
    w.usableRows = l.count;
    w.minKHz = l.count ? l.khz[0] : 0;
    w.maxKHz = l.count ? l.khz[l.count - 1] : 0;
}

void setDomainLevel(unsigned d, unsigned at) {
    Window &w = gDomain[d];
    const uint32_t level = gLevels[d].index[at];
    wr32(w.va, kRegPerfState, level);
    const uint32_t dcvs = rd32(w.va, kRegDcvsCtrl);
    w.dcvsCtrl = dcvs;
    if (dcvs & 1) {
        for (unsigned c = 1; c < kDomainHwSlots[d]; ++c) {
            wr32(w.va, kRegPerfState + c * 4, level);
        }
    }
    w.voted = static_cast<int>(level);
    w.votedKHz = gLevels[d].khz[at];
}

void setL3Level(unsigned at) {
    if (!gL3.va || at >= gL3Levels.count) return;
    const uint32_t level = gL3Levels.index[at];
    if (gL3.voted == static_cast<int>(level)) return;
    wr32(gL3.va, kRegL3Vote, level);
    gL3.voted = static_cast<int>(level);
    gL3.votedKHz = gL3Levels.khz[at];
}

void initEnabledWindows(bool applyStaticVote) {
    for (unsigned d = 0; d < kDomains; ++d) {
        Window &w = gDomain[d];
        if (!w.va || !(rd32(w.va, kRegEnable) & 1)) continue;
        if (!w.usableRows) {
            w.preKHz = (rd32(w.va, kRegDomainState) & 0xff) * kXoKHz;
            w.dcvsCtrl = rd32(w.va, kRegDcvsCtrl);
            buildLevels(w, gLevels[d], kDomainHwSlots[d] > 1);
        }
        if (applyStaticVote && w.voted < 0 && gLevels[d].count) {
            setDomainLevel(d, gLevels[d].count - 1);
        }
    }
    if (gL3.va && (rd32(gL3.va, kRegEnable) & 1)) {
        if (!gL3.usableRows) {
            buildLevels(gL3, gL3Levels, false);
        }
        if (applyStaticVote && gL3.voted < 0 && gL3Levels.count) {
            setL3Level(gL3Levels.count - 1);
        }
    }
}

void governorThread(void *, wait_result_t) {
    thread_set_thread_name(current_thread(), "tb710fu-cpufreq");
    uint64_t lastIdle[kCpus] = {};
    uint64_t lastT = mach_absolute_time();
    for (unsigned c = 0; c < kCpus; ++c) {
        lastIdle[c] = tb710fu_cpu_idle_mach(static_cast<int>(c));
    }
    unsigned cur[kDomains] = {};
    unsigned down[kDomains] = {};
    unsigned quiet[kDomains] = {};
    bool ready[kDomains] = {};
    bool l3Ready = false;
    unsigned curL3 = 0;
    unsigned downL3 = 0;

    uint64_t frameAbs = 0, frameEnd = 0;
    nanoseconds_to_absolutetime(static_cast<uint64_t>(gFrameMs) * 1000000ull, &frameAbs);
    uint32_t submits = 0, retired = 0;
    native_adreno_fences(&submits, &retired);

    uint64_t winNs = 0;
    uint64_t khzNs[kDomains] = {};
    uint64_t busyNs[kDomains] = {};
    uint32_t changes[kDomains] = {};
    bool fastPoll = false;

    for (;;) {
        IOSleep(fastPoll ? 8 : 16);
        const uint64_t t = mach_absolute_time();
        const uint64_t dt = t - lastT;
        lastT = t;
        if (!dt) continue;

        if (frameAbs) {
            uint32_t now = 0, retNow = 0;
            if (native_adreno_fences(&now, &retNow)) {
                if (now != submits) {
                    frameEnd = t + frameAbs;
                }
                submits = now;
            }
        }
        const bool framing = t < frameEnd;
        if (framing) __atomic_fetch_add(&gFrameWindows, 1u, __ATOMIC_RELAXED);

        uint64_t busy[kDomains] = {};
        for (unsigned c = 0; c < kCpus; ++c) {
            const uint64_t idle = tb710fu_cpu_idle_mach(static_cast<int>(c));
            const uint64_t di = idle - lastIdle[c];
            lastIdle[c] = idle;
            const uint64_t b = di >= dt ? 0 : (dt - di) * 1000 / dt;
            const unsigned d = kCpuDomain[c];
            if (b > busy[d]) busy[d] = b;
        }

        uint64_t ns = 0;
        absolutetime_to_nanoseconds(dt, &ns);
        winNs += ns;

        uint64_t maxPBusy = 0;
        const unsigned downHold = fastPoll ? 6u : 4u;
        IOLockLock(gLock);
        for (unsigned d = 0; d < kDomains; ++d) {
            gCurBusyPm[d] = static_cast<uint32_t>(busy[d]);
            Window &w = gDomain[d];
            if (!w.va || !(rd32(w.va, kRegEnable) & 1)) continue;
            Levels &l = gLevels[d];
            if (!ready[d]) {
                if (!w.usableRows) {
                    w.preKHz = (rd32(w.va, kRegDomainState) & 0xff) * kXoKHz;
                    w.dcvsCtrl = rd32(w.va, kRegDcvsCtrl);
                    buildLevels(w, l, kDomainHwSlots[d] > 1);
                }
                if (!l.count) continue;
                cur[d] = l.count - 1;
                setDomainLevel(d, cur[d]);
                ready[d] = true;
            }
            if (d > 0 && busy[d] > maxPBusy) maxPBusy = busy[d];

            unsigned want = l.count - 1;
            if (busy[d] < 650) {
                const uint64_t need = static_cast<uint64_t>(l.khz[cur[d]]) * busy[d] * 145 / 100000;
                want = 0;
                while (want + 1 < l.count && l.khz[want] < need) ++want;
            }
            if (framing) {
                const unsigned floorPct = (d > 0 && busy[d] >= 300) ? (gFramePct > 60u ? gFramePct : 60u) : gFramePct;
                while (want + 1 < l.count &&
                       static_cast<uint64_t>(l.khz[want]) * 100 < static_cast<uint64_t>(l.khz[l.count - 1]) * floorPct) {
                    ++want;
                }
            }
            if (d > 0) {
                quiet[d] = busy[d] < 250 ? quiet[d] + 1 : 0;
                if (quiet[d] < (fastPoll ? 12u : 6u)) {
                    while (want + 1 < l.count && l.khz[want] * 3 < l.khz[l.count - 1]) ++want;
                }
            }
            if (want > cur[d]) {
                cur[d] = want;
                down[d] = 0;
                setDomainLevel(d, want);
                ++changes[d];
            } else if (want < cur[d]) {
                if (++down[d] >= downHold) {
                    cur[d] = want;
                    down[d] = 0;
                    setDomainLevel(d, want);
                    ++changes[d];
                }
            } else {
                down[d] = 0;
            }
            khzNs[d] += static_cast<uint64_t>(l.khz[cur[d]]) / 1000 * ns;
            busyNs[d] += busy[d] * ns / 10;
        }
        fastPoll = framing || maxPBusy >= 350;

        if (gL3.va && (rd32(gL3.va, kRegEnable) & 1)) {
            if (!l3Ready) {
                if (!gL3.usableRows) buildLevels(gL3, gL3Levels, false);
                if (gL3Levels.count) {
                    curL3 = gL3Levels.count - 1;
                    setL3Level(curL3);
                    l3Ready = true;
                }
            }
            if (l3Ready && gL3Levels.count) {
                unsigned wantL3 = gL3Levels.count - 1;
                if (maxPBusy < 650) {
                    wantL3 = static_cast<unsigned>(maxPBusy * (gL3Levels.count - 1) / 650);
                    if (framing) {
                        const unsigned floorL3 = (gL3Levels.count - 1) * 30u / 100u;
                        if (wantL3 < floorL3) wantL3 = floorL3;
                    }
                }
                if (wantL3 > curL3) {
                    curL3 = wantL3;
                    downL3 = 0;
                    setL3Level(curL3);
                } else if (wantL3 < curL3) {
                    if (++downL3 >= 8) {
                        curL3 = wantL3;
                        downL3 = 0;
                        setL3Level(curL3);
                    }
                } else {
                    downL3 = 0;
                }
            }
        }
        IOLockUnlock(gLock);

        if (winNs >= 10000000000ull) {
            for (unsigned d = 0; d < kDomains; ++d) {
                gGovChanges[d] = changes[d];
                gGovMeanMHz[d] = static_cast<uint32_t>(khzNs[d] / winNs);
                gGovMeanBusy[d] = static_cast<uint32_t>(busyNs[d] / winNs);
                changes[d] = 0;
                khzNs[d] = 0;
                busyNs[d] = 0;
            }
            winNs = 0;
        }
    }
}
}  // namespace

extern "C" void tb710fu_cpufreq_start(void) {
    unsigned expected = 0;
    if (!__atomic_compare_exchange_n(&gStarted, &expected, 1u, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;

    unsigned mode = 4, capMHz = 0, minMHz = 0, frameMs = 300, framePct = 60;
    PE_parse_boot_argn("tb710fu-cpufreq", &mode, sizeof(mode));
    PE_parse_boot_argn("tb710fu-cpufreq-cap", &capMHz, sizeof(capMHz));
    PE_parse_boot_argn("tb710fu-cpufreq-min", &minMHz, sizeof(minMHz));
    PE_parse_boot_argn("tb710fu-cpufreq-frame-ms", &frameMs, sizeof(frameMs));
    PE_parse_boot_argn("tb710fu-cpufreq-frame-pct", &framePct, sizeof(framePct));

    gMode = mode;
    gCapKHz = capMHz * 1000u;
    gFloorKHz = minMHz * 1000u;
    gFrameMs = frameMs;
    gFramePct = framePct > 100 ? 100 : framePct;
    if (!gMode) return;

    gLock = IOLockAlloc();
    if (!gLock) return;
    gStage = 1;
    for (unsigned d = 0; d < kDomains; ++d) mapWindow(gDomain[d], kDomainBase[d]);
    mapWindow(gL3, kL3Base);

    IOLockLock(gLock);
    /* Boost all domains out of any 499 MHz boot floor immediately during boot. */
    initEnabledWindows(gMode >= 3);
    gStage = 2;
    IOLog("TB710FU cpufreq: mode=%u d0=%u->%u d1=%u->%u d2=%u->%u d3=%u->%u L3=%u MHz\n",
          gMode,
          gDomain[0].preKHz / 1000, gDomain[0].votedKHz / 1000,
          gDomain[1].preKHz / 1000, gDomain[1].votedKHz / 1000,
          gDomain[2].preKHz / 1000, gDomain[2].votedKHz / 1000,
          gDomain[3].preKHz / 1000, gDomain[3].votedKHz / 1000,
          gL3.votedKHz / 1000);
    IOLockUnlock(gLock);

    if (gMode >= 4) {
        thread_t thread = THREAD_NULL;
        if (kernel_thread_start(governorThread, nullptr, &thread) == KERN_SUCCESS) {
            thread_deallocate(thread);
            gStage = 3;
        }
    }
}
