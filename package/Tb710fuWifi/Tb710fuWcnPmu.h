/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* WCN7850 PMU rail provider for TB710FU (SM8650Q-AB).
 *
 * The WCN7850 module is powered by seven board rails, all RPMH voltage levels on the
 * PMIC set described by sm8650-lenovo-tb710fu.dts (node wcn7850-pmu):
 *
 *   vdd       = <&vreg_s4i_0p3>    300 mV   PMIC i SMPS4
 *   vddio     = <&vreg_l15b_1p8>  1800 mV   PMIC b LDO15
 *   vddio1p2  = <&vreg_l3c_1p2>   1200 mV   PMIC c LDO3
 *   vddaon    = <&vreg_s2c_0p5>    500 mV   PMIC c SMPS2
 *   vdddig    = <&vreg_s3c_0p9>    904 mV   PMIC c SMPS3
 *   vddrfa1p2 = <&vreg_s1c_1p2>   1224 mV   PMIC c SMPS1
 *   vddrfa1p8 = <&vreg_s6c_1p8>   1856 mV   PMIC c SMPS6
 *
 * cmd-db names them <type><id><pmic-id>: smp4i, ldob15, ldoc3, smp2c, smp3c, smp1c, smp6c.
 * The rule is the one CdcBoardPower.h already uses for the USB PHY rails (ldoi1, ldoi3,
 * ldob15, ldob5), and ldob15 is the same PMIC b LDO15 the USB path has already driven on
 * hardware, so this half of the mapping is not a guess.
 *
 * The RPMH transaction itself is CdcQcomRpmh.h, the same helper the CDC transport uses to
 * raise those USB rails. Nothing here re-implements an RPMH command: this file only supplies
 * the resource list and the read-modify-write policy.
 *
 * Every lookup is resolved against the live cmd-db first. A rail that the command database
 * does not describe is reported and skipped; no address is invented and no write is issued
 * for it. That keeps a wrong name from turning into an arbitrary PMIC write.
 */
#ifndef TB710FU_WCN_PMU_H
#define TB710FU_WCN_PMU_H

#include <stddef.h>
#include <stdint.h>

/* The RPMH transaction types come from CdcQcomRpmh.h (the same helper the USB CDC transport
 * uses). Forward-declaring them here keeps this header free of that dependency for callers that
 * only need the rail table. */
struct tb710fu_cdc_rsc_layout;
struct tb710fu_cdc_rpmh_write;

/* This header is shared by a C translation unit (Tb710fuWcnPmu.c) and a C++ one
 * (Tb710fuBluetoothWcnPmu.cpp). The definitions live in the C object, so the C++ caller has to
 * see C linkage; without these guards it emits a mangled reference and the kernel link fails on
 * an undefined _Z14tb_wcn_resolvePKhmP16tb_wcn_pmu_state. Every other header shared across the
 * boundary in this tree (Tb710fuBluetoothPower.h, Tb710fuWifiBoard.h, ...) carries the same
 * guards. */
#ifdef __cplusplus
extern "C" {
#endif

/* Live command database and the apps RSC TCS block, both from CdcHardware.h:
 * sm8650.dtsi cmd-db 0x81c60000 + 0x20000 and apps RSC 0x17a20000. */
#define TB_WCN_CMD_DB_BASE   UINT64_C(0x081c60000)
#define TB_WCN_CMD_DB_BYTES  0x20000u
#define TB_WCN_RSC_BASE      UINT64_C(0x17a20000)
#define TB_WCN_RSC_BYTES     0x10000u

/* RPMH_REGULATOR_MODE_HPM, the mode every vreg_* in the board DTS requests. */
#define TB_WCN_REG_MODE_HPM  7u

struct tb_wcn_rail {
    const char *resource;   /* cmd-db name, e.g. "ldob15" */
    const char *node;       /* device-tree label, for the log */
    uint32_t millivolts;
};

static const struct tb_wcn_rail tb_wcn_rails[] = {
    {"smp4i",  "vreg_s4i_0p3",   300},
    {"ldob15", "vreg_l15b_1p8", 1800},
    {"ldoc3",  "vreg_l3c_1p2",  1200},
    {"smp2c",  "vreg_s2c_0p5",   500},
    {"smp3c",  "vreg_s3c_0p9",   904},
    {"smp1c",  "vreg_s1c_1p2",  1224},
    {"smp6c",  "vreg_s6c_1p8",  1856},
};

#define TB_WCN_RAIL_COUNT (sizeof(tb_wcn_rails) / sizeof(tb_wcn_rails[0]))

/* Per-rail outcome, so a partial power-up names exactly which rail failed instead of
 * collapsing to one error code. */
struct tb_wcn_rail_result {
    uint32_t found;        /* cmd-db described the resource */
    uint32_t enabled;      /* the enable write was issued */
    uint32_t address;      /* resource base from cmd-db (0 when not found) */
};

struct tb_wcn_pmu_state {
    uint32_t rails_found;
    uint32_t rails_enabled;
    uint32_t failed_at;    /* index of the first rail that did not resolve, or TB_WCN_RAIL_COUNT */
    struct tb_wcn_rail_result rail[TB_WCN_RAIL_COUNT];
};

/* Resolve every board rail against the live command database. Returns the number of rails the
 * database actually describes. Rails it does not describe are left unresolved in `state` and
 * are never encoded. */
unsigned tb_wcn_resolve(const uint8_t *db, size_t bytes, struct tb_wcn_pmu_state *state);

/* Encode the mode -> level -> enable RPMH request for one resolved rail. Returns the number of
 * TCS writes produced, or 0 when that rail did not resolve. */
unsigned tb_wcn_rail_writes(const struct tb_wcn_pmu_state *state, unsigned index,
                            const struct tb710fu_cdc_rsc_layout *layout, unsigned tcs,
                            struct tb710fu_cdc_rpmh_write *writes, unsigned capacity);

/* Return the TCS to idle once the request has been accepted. */
unsigned tb_wcn_finish_writes(const struct tb710fu_cdc_rsc_layout *layout, unsigned tcs,
                              struct tb710fu_cdc_rpmh_write *writes, unsigned capacity);

#ifdef __cplusplus
}
#endif

#endif /* TB710FU_WCN_PMU_H */
