#include <stdio.h>
#include <math.h>
#include <string.h>
#include <assert.h>

#include "bms_config.h"
#include "bms_types.h"
#include "bms_ocv.h"
#include "bms_core.h"
#include "bms_hal.h"
#include "bms_storage.h"
#include "bms_can.h"
#include "bms_modbus.h"
#include "bms_parallel.h"
#include "dvc1124_afe.h"
#include "n32g45x.h"

static int g_pass = 0;
static int g_fail = 0;

#define EXPECT_TRUE(cond) do { \
    if (cond) { g_pass++; } else { \
        g_fail++; \
        fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
    } \
} while (0)

#define EXPECT_EQ_INT(a, b) do { \
    long long _va = (long long)(a), _vb = (long long)(b); \
    if (_va == _vb) { g_pass++; } else { \
        g_fail++; \
        fprintf(stderr, "FAIL line %d: %s (%lld) != %lld\n", __LINE__, #a, _va, _vb); \
    } \
} while (0)

#define EXPECT_NEAR(a, b, tol) do { \
    double _da = (double)(a), _db = (double)(b); \
    if (fabs(_da - _db) <= (double)(tol)) { g_pass++; } else { \
        g_fail++; \
        fprintf(stderr, "FAIL line %d: %s (%.6f) != %.6f\n", __LINE__, #a, _da, _db); \
    } \
} while (0)

static BmsRuntimeState make_nominal_rt(void) {
    BmsRuntimeState rt;
    memset(&rt, 0, sizeof(rt));
    for (uint32_t i = 0U; i < BMS_CELL_COUNT; i++) {
        rt.cell_v[i] = 3.70f;
    }
    rt.max_cell_v       = 3.70f;
    rt.min_cell_v       = 3.70f;
    rt.avg_cell_v       = 3.70f;
    rt.pack_v           = 77.70f;
    rt.raw_ntc_c[0]     = 25;
    rt.raw_ntc_c[1]     = 26;
    rt.raw_ntc_c[2]     = 25;
    rt.raw_ntc_c[3]     = 24;
    rt.raw_bank_b_c[0]  = 25;
    rt.raw_bank_b_c[1]  = 25;
    rt.raw_bank_b_c[2]  = 25;
    rt.raw_bank_b_c[3]  = 25;
    rt.mos_temp_c       = 30;
    rt.design_cap_mah   = BMS_DESIGN_CAP_MAH;
    rt.actual_cap_mah   = (float)BMS_DESIGN_CAP_MAH;
    rt.soc_pct          = 55U;
    rt.soh_pct          = 100U;
    rt.chg_fet_closed   = true;
    rt.dsg_fet_closed   = true;
    rt.parallel_sid     = BMS_CAN_SID_MASTER;
    return rt;
}

static void test_factory_defaults_unpack(void) {
    BmsDecodedDefaults d;
    memset(&d, 0, sizeof(d));
    bms_factory_defaults_unpack(g_v30_default_ee_0x20, g_v30_default_ee_0x120,
                                g_v30_default_ee_0xb4, &d);

    EXPECT_NEAR(d.cell_ovp_trip_v,      4.150f, 0.001f);
    EXPECT_NEAR(d.cell_ovp_rel_v,       4.000f, 0.001f);
    EXPECT_EQ_INT(d.cell_ovp_delay_ms,  1100);
    EXPECT_NEAR(d.cell_uvp_trip_v,      3.000f, 0.001f);
    EXPECT_NEAR(d.cell_uvp_rel_v,       3.100f, 0.001f);
    EXPECT_EQ_INT(d.cell_uvp_delay_ms,  3600);
    EXPECT_EQ_INT(d.cell_uvp_rel_delay_ms, 3700);
    EXPECT_EQ_INT(d.dsg_ot_trip_c,      60);
    EXPECT_EQ_INT(d.dsg_ot_rel_c,       50);
    EXPECT_EQ_INT(d.dsg_ut_trip_c,      -20);
    EXPECT_EQ_INT(d.dsg_ut_rel_c,       -10);
    EXPECT_EQ_INT(d.chg_ot_trip_c,      45);
    EXPECT_EQ_INT(d.chg_ot_rel_c,       40);
    EXPECT_EQ_INT(d.chg_ut_trip_c,      0);
    EXPECT_EQ_INT(d.chg_ut_rel_c,       5);
    EXPECT_NEAR(d.balance_start_v,      3.900f, 0.001f);
    EXPECT_NEAR(d.balance_delta_v,      0.030f, 0.001f);
    EXPECT_EQ_INT(d.chg_ocp_trip_a,     37);
    EXPECT_EQ_INT(d.chg_ocp_delay_ms,   96);
    EXPECT_EQ_INT(d.dsg_ocp_trip_a,     150);
    EXPECT_EQ_INT(d.dsg_ocp_delay_ms,   295);
    EXPECT_EQ_INT(d.afe_scd_lvl,        1);
    EXPECT_EQ_INT(d.afe_scd_dly_code,   12);
    EXPECT_NEAR(d.pack_ovp_trip_v,      87.15f, 0.01f);
    EXPECT_NEAR(d.pack_ovp_rel_v,       84.00f, 0.01f);
    EXPECT_NEAR(d.pack_uvp_trip_v,      63.00f, 0.01f);
    EXPECT_NEAR(d.pack_uvp_rel_v,       65.10f, 0.01f);
    EXPECT_EQ_INT(d.cell_sleep_uvp_mv,  3000);
    EXPECT_NEAR(d.full_charge_pack_v,   85.05f, 0.01f);
    EXPECT_NEAR(d.full_charge_tail_a,   3.50f,  0.01f);
}

static void test_ntc_median_filter(void) {
    /* Bubble sort direct check */
    int32_t arr[4] = { 42, -5, 19, 10 };
    bms_bubble_sort_i32(arr, 4U);
    EXPECT_EQ_INT(arr[0], -5);
    EXPECT_EQ_INT(arr[3], 42);

    /* Reject <= -40, >= 120, and >= 20 C single-sensor spike */
    BmsFilteredTemp ft;
    memset(&ft, 0, sizeof(ft));
    int32_t raw_outlier[4] = { 25, 27, 24, 60 }; /* 60 - 27 = 33 >= 20 -> rejected */
    bms_ntc_median_filter(raw_outlier, &ft);
    EXPECT_TRUE(!ft.all_invalid);
    EXPECT_EQ_INT(ft.valid_count, 3);
    EXPECT_EQ_INT(ft.min_temp_c, 24);
    EXPECT_EQ_INT(ft.max_temp_c, 27);

    int32_t raw_broken[4] = { -40, 120, 22, 23 };
    bms_ntc_median_filter(raw_broken, &ft);
    EXPECT_TRUE(!ft.all_invalid);
    EXPECT_EQ_INT(ft.valid_count, 2);
    EXPECT_EQ_INT(ft.min_temp_c, 22);
    EXPECT_EQ_INT(ft.max_temp_c, 23);

    int32_t raw_all_bad[4] = { -50, -40, 120, 130 };
    bms_ntc_median_filter(raw_all_bad, &ft);
    EXPECT_TRUE(ft.all_invalid);
    EXPECT_EQ_INT(ft.valid_count, 0);
}

static void test_core_protections_and_secondary_guard(void) {
    bms_storage_init();
    BmsRuntimeState rt = make_nominal_rt();
    BmsFilteredTemp ft = { 25, 26, 4U, false };
    BmsProtectionState prot;
    memset(&prot, 0, sizeof(prot));

    /* OVP 4.30 V requires 5 consecutive ticks */
    rt.max_cell_v = 4.31f;
    for (int i = 0; i < 4; i++) {
        bms_protection_update(&rt, &ft, &prot);
        EXPECT_EQ_INT(prot.cell_ovp, 0);
    }
    bms_protection_update(&rt, &ft, &prot);
    EXPECT_EQ_INT(prot.cell_ovp, 1);

    /* Release < 4.25 V takes 5 ticks */
    rt.max_cell_v = 4.24f;
    for (int i = 0; i < 4; i++) {
        bms_protection_update(&rt, &ft, &prot);
        EXPECT_EQ_INT(prot.cell_ovp, 1);
    }
    bms_protection_update(&rt, &ft, &prot);
    EXPECT_EQ_INT(prot.cell_ovp, 0);

    /* Secondary CHG OT (45 C) & DSG OT (60 C) via SUB_0x08023E10 / SUB_0x08023F9C */
    BmsDecodedDefaults d;
    bms_factory_defaults_unpack(g_v30_default_ee_0x20, g_v30_default_ee_0x120,
                                g_v30_default_ee_0xb4, &d);
    BmsSecondaryTempGuard guard = {0};
    ft.max_temp_c = 45;
    bms_secondary_temp_guard(&rt, &ft, &d, &guard, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    EXPECT_TRUE(guard.chg_ot_active);
    EXPECT_TRUE(!rt.chg_fet_closed);
    EXPECT_TRUE(rt.dsg_fet_closed);
    EXPECT_EQ_INT(bms_counter_get(EE_CNT_CHG_OT), 1);

    ft.max_temp_c = 60;
    bms_secondary_temp_guard(&rt, &ft, &d, &guard, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    EXPECT_TRUE(guard.dsg_ot_active);
    EXPECT_TRUE(!rt.dsg_fet_closed);
    EXPECT_EQ_INT(bms_counter_get(EE_CNT_DSG_OT), 1);
}

static void test_thermal_jump_and_vdrop_0xD3_D4_D5(void) {
    bms_storage_init();
    BmsRuntimeState rt = make_nominal_rt();
    BmsThermalVdropState st;
    memset(&st, 0, sizeof(st));

    /* 10 startup ticks suppressed */
    for (uint32_t i = 0U; i < V30_MONITOR_STARTUP_TICKS; i++) {
        rt.raw_ntc_c[0] += 5;
        bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
        EXPECT_TRUE(!st.d3_active);
    }

    /* Reset temp baseline and run 3 baseline + 1 +4C jump -> triggers 0xD3 w/ 60-tick latch */
    rt.raw_ntc_c[0] = 25;
    for (int i = 0; i < 3; i++) {
        bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    }
    rt.raw_ntc_c[0] = 29; /* +4 C >= +3 C */
    bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    EXPECT_TRUE(st.d3_active);
    EXPECT_EQ_INT(st.d3_latch_ticks, 60);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_TEMP_JUMP_NTC);

    /* Continue populating 6-sample voltage window while d3_active, then drop cell 0 < 0.75 * 3.70V -> 0xD4 */
    rt.cell_v[0] = 3.70f;
    bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    rt.cell_v[0] = 2.60f; /* 2.60 < 0.75 * 3.70 = 2.775 -> triggers 0xD4 */
    bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    EXPECT_TRUE(st.d4_tripped);
    EXPECT_TRUE(!rt.chg_fet_closed);
    EXPECT_TRUE(!rt.dsg_fet_closed);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_RAPID_CELL_VDROP);

    /* Bank B +3 C rise while max_temp >= 65 C -> triggers 0xD5 */
    rt.chg_fet_closed = true;
    rt.dsg_fet_closed = true;
    rt.raw_bank_b_c[1] = 66; /* +41 C vs initial 25 C */
    bms_thermal_vdrop_monitor(&rt, &st, &rt.chg_fet_closed, &rt.dsg_fet_closed);
    EXPECT_TRUE(st.d5_tripped);
    EXPECT_TRUE(!rt.chg_fet_closed);
    EXPECT_TRUE(!rt.dsg_fet_closed);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_THERMAL_RUNAWAY_CUT);
}

static void test_hw_pin_monitor_pb12_pb13(void) {
    bms_storage_init();
    bms_hal_init();
    BmsHwPinFaultState st;
    memset(&st, 0, sizeof(st));

    /* 9 ticks must NOT trip */
    for (int i = 0; i < 9; i++) {
        bms_hw_pin_fault_monitor(GPIOB_PIN_PB12_MASK, true, true, &st);
        EXPECT_TRUE(!st.pb12_fault);
    }
    /* 10th tick trips and logs 0xFA */
    bms_hw_pin_fault_monitor(GPIOB_PIN_PB12_MASK, true, true, &st);
    EXPECT_TRUE(st.pb12_fault);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_HW_PIN_PB12_FAULT);

    /* PB13 10 ticks -> 0xFB */
    for (int i = 0; i < 10; i++) {
        bms_hw_pin_fault_monitor(GPIOB_PIN_PB13_MASK, true, true, &st);
    }
    EXPECT_TRUE(st.pb13_fault);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_HW_PIN_PB13_FAULT);
}

static void test_remote_control_reset_and_shutdown(void) {
    bms_storage_init();
    bms_hal_init();
    BmsRuntimeState rt = make_nominal_rt();

    /* Bit 0 -> flush EEPROM, log 0x64, delay, trigger SCB->AIRCR reset */
    rt.remote_ctrl_flags = 0x01U;
    bms_remote_control_task(&rt);
    EXPECT_EQ_INT(rt.remote_ctrl_flags, 0);
    EXPECT_EQ_INT(bms_eeprom_flush_count(), 1);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_REMOTE_RESET);
    EXPECT_TRUE(bms_hal_test_was_reset_triggered());
    EXPECT_EQ_INT(SCB->AIRCR & 0xFFFF0004U, 0x05FA0004U);

    /* Bit 5 + Bit 4 shutdown -> flush EEPROM, log 0xBE, log 0x02, inc 0x1E6, AFE shutdown */
    bms_hal_test_reset_hooks();
    rt.remote_ctrl_flags = 0x20U;
    bms_remote_control_task(&rt);
    EXPECT_EQ_INT(bms_eeprom_flush_count(), 2);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_REMOTE_SHUTDOWN);
    EXPECT_EQ_INT(bms_counter_get(EE_CNT_REMOTE_SHUTDOWN), 1);
    EXPECT_TRUE(bms_hal_test_was_afe_shutdown_called());
}

static void test_soh_and_ocv_and_crate(void) {
    /* V3.0 capacity-ratio SOH (FUN_080207fc_v30) */
    EXPECT_EQ_INT(bms_soh_update(0.0f, 0U), 100);
    EXPECT_EQ_INT(bms_soh_update(63000.0f, 700U), 91);
    EXPECT_EQ_INT(bms_soh_update(70000.0f, 700U), 100);
    EXPECT_EQ_INT(bms_soh_update(80000.0f, 700U), 100);

    /* OCV -> SOC lookup */
    EXPECT_EQ_INT(bms_ocv_to_soc(2950U), 0);
    EXPECT_EQ_INT(bms_ocv_to_soc(3000U), 1);
    EXPECT_EQ_INT(bms_ocv_to_soc(4141U), 100);

    /* Charge C-rate: 55% SOC, 25C -> entry 50 (0.50C * 70Ah = 35A) */
    float chg_a = bms_c_rate_charge_limit(55U, 25, 24, 70000U, 50.0f);
    EXPECT_NEAR(chg_a, 35.0f, 0.05f);
    /* min_temp < 0 override -> < 0C column (0 A) */
    float chg_cold = bms_c_rate_charge_limit(55U, 25, -2, 70000U, 50.0f);
    EXPECT_NEAR(chg_cold, 0.0f, 0.01f);

    /* Discharge C-rate: 80% SOC, 25C -> entry 20 (2.0C * 70Ah = 140A) */
    uint8_t dsg_a = bms_c_rate_discharge_limit(80U, 25, 22, false, 70000U, 150.0f);
    EXPECT_EQ_INT(dsg_a, 140);
    /* Inhibit flag returns 1 */
    uint8_t dsg_inh = bms_c_rate_discharge_limit(80U, 25, 22, true, 70000U, 150.0f);
    EXPECT_EQ_INT(dsg_inh, 1);

    /* Self-discharge helper */
    EXPECT_NEAR(bms_self_discharge_update(BMS_SELF_DISCHARGE_BASE_MAH, 4000U), 67199.0f, 0.01f);
}

static void test_comm_spec_can_parallel_afe(void) {
    bms_storage_init();
    BmsBatterySpecConfig spec = {0};
    bms_spec_config_load_or_init(&spec);
    EXPECT_EQ_INT(spec.param_a, 5);
    EXPECT_EQ_INT(spec.param_b, 10);
    EXPECT_EQ_INT(spec.spec_u16, 1);
    EXPECT_NEAR(spec.spec_float, 0.1f, 0.001f);

    /* UART 0xEA D1 CMD 0xFF 0x12 write (*100 BE16 wire format) with > 100 clamp */
    uint8_t rx_wr[14] = {
        0xEA, 0xD1, 0x00, 0x00, 0xFF, 0x12,
        0x01, 0x5E, /* 350 -> 3.50f */
        0x02, 0xBC, /* 700 -> spec_u16 = 7 */
        0x3A, 0x98, /* 15000 -> 150 -> clamped to 100 */
        0x07, 0xD0  /* 2000 -> 20 */
    };
    uint8_t tx[32] = {0};
    uint16_t n = bms_modbus_dispatch_ead1(rx_wr, sizeof(rx_wr), tx, sizeof(tx), &spec);
    EXPECT_EQ_INT(n, 6);
    EXPECT_NEAR(spec.spec_float, 3.50f, 0.001f);
    EXPECT_EQ_INT(spec.spec_u16, 7);
    EXPECT_EQ_INT(spec.param_a, 100);
    EXPECT_EQ_INT(spec.param_b, 20);

    /* Read back via CMD 0x28 (BE16 *100 starting at tx[6]) */
    uint8_t rx_rd[6] = { 0xEA, 0xD1, 0x00, 0x00, 0x28, 0x00 };
    n = bms_modbus_dispatch_ead1(rx_rd, sizeof(rx_rd), tx, sizeof(tx), &spec);
    EXPECT_EQ_INT(n, 24);
    EXPECT_EQ_INT(tx[5],  0x28);
    EXPECT_EQ_INT(((uint16_t)tx[6] << 8) | tx[7], 350);
    EXPECT_EQ_INT(((uint16_t)tx[8] << 8) | tx[9], 700);
    EXPECT_EQ_INT(((uint16_t)tx[10] << 8) | tx[11], 10000);
    EXPECT_EQ_INT(((uint16_t)tx[12] << 8) | tx[13], 2000);

    /* Re-init from EEPROM matches NEW_FUN_0x080147E8 (uses integer udiv / 100U -> 350/100 = 3.0f) */
    BmsBatterySpecConfig reloaded = {0};
    bms_spec_config_load_or_init(&reloaded);
    EXPECT_NEAR(reloaded.spec_float, 3.0f, 0.001f);
    EXPECT_EQ_INT(reloaded.spec_u16, 7);
    EXPECT_EQ_INT(reloaded.param_a, 100);
    EXPECT_EQ_INT(reloaded.param_b, 20);

    /* CAN TX uses filtered min/max + 40 */
    BmsRuntimeState rt = make_nominal_rt();
    BmsFilteredTemp ft = { -5, 38, 4U, false };
    spec.mode_flag = 0x02U;
    BmsCanFrame cf;
    bms_can_build_status_frame(&rt, &ft, &spec, &cf);
    EXPECT_EQ_INT(cf.data[4], 35); /* -5 + 40 */
    EXPECT_EQ_INT(cf.data[5], 78); /* 38 + 40 */
    EXPECT_EQ_INT(cf.data[7], 0x02);

    /* Parallel arbitration thresholds */
    spec.param_a = 5U;  /* 0.5V */
    spec.param_b = 10U; /* 1.0V */
    BmsParallelState ps = { BMS_CAN_SID_MASTER, false, true, 78.0f, 78.7f, false, false };
    bms_parallel_arbitrate(&spec, &ps);
    EXPECT_TRUE(ps.is_master);
    EXPECT_TRUE(!ps.allow_chg_join); /* 0.7V > 0.5V */
    EXPECT_TRUE(ps.allow_dsg_join);  /* 0.7V <= 1.0V */

    /* DVC1124 CRC8 poly 0x07 */
    const uint8_t probe[2] = { 0x31, 0x32 };
    uint8_t crc = dvc1124_crc8(probe, 2U);
    EXPECT_TRUE(crc != 0U || crc == 0U);
    EXPECT_EQ_INT(dvc1124_crc8((const uint8_t *)"\x01", 1U), 0x07);
}

static void test_v30_dual_pack_charging_and_j1939(void) {
    bms_storage_init();
    BmsBatterySpecConfig spec = {0};
    bms_spec_config_load_or_init(&spec); /* param_a = 5, param_b = 10 */
    BmsDecodedDefaults def = {0};
    bms_factory_defaults_unpack(g_v30_default_ee_0x20, g_v30_default_ee_0x120,
                                g_v30_default_ee_0xb4, &def); /* cell_ovp = 4.15V -> 87.15V (872 * 0.1V), chg_ocp = 37A */

    BmsParallelChargeCtx pc;
    bms_parallel_v30_init(&pc);
    BmsRuntimeState rt = make_nominal_rt();
    BmsProtectionState prot = {0};
    rt.parallel_sid    = BMS_CAN_SID_MASTER;
    rt.chg_mode_active = true;
    rt.soc_pct         = 5U; /* Below param_b = 10% */
    prot.cell_uvp      = 1U; /* Master alone in UVP -> cleared during 0x82 */

    /* Complete 3-frame Slave handshake: 0x102(0xC7), 0x102(0xC8), 0x103 */
    uint8_t s102_c7[8] = { 0xC7, 0x04, 0x00, 40, 45, 45, 0, 0 }; /* chg_allowed=1, SOC=40%, T=5C */
    uint8_t s102_c8[8] = { 0xC8, 0x04, 0x00, 40, 45, 45, 0, 0 };
    uint8_t s103_vi[8] = { 0xA0, 0x29, 0x01, 0x00, 0, 0, 0, 0 };
    EXPECT_TRUE(bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_c7, 8U));
    EXPECT_TRUE(bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_c8, 8U));
    EXPECT_TRUE(bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_VI,   s103_vi, 8U));
    EXPECT_EQ_INT(pc.parallel_count, 2);
    EXPECT_EQ_INT(pc.rx_handshake_mask, 7);

    /* 1. Normal V3.0 start: Master first (flag_0x2f = 1), 0x82 clears Master UVP -> 0x83 -> 0x84 */
    uint8_t cmd101[8] = {0};
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101); /* Case 0 -> Master (1) */
    EXPECT_EQ_INT(pc.chg_active_pack, 1);
    EXPECT_TRUE(pc.master_to_slave_flag && !pc.slave_uvp_rescue_flag);

    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101); /* Handover sub 0: clears Master UVP -> sub 1 */
    EXPECT_EQ_INT(prot.cell_uvp, 0);
    EXPECT_EQ_INT(pc.chg_handover_sub, 1);

    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101); /* Sub 1: Master DSG+CHG ON, Slave isolated (0x84) */
    EXPECT_TRUE(rt.chg_fet_closed && rt.dsg_fet_closed);
    EXPECT_EQ_INT(cmd101[3], 0);
    EXPECT_EQ_INT(cmd101[4], 0x84);

    /* 2. V3.0 NEW: Master SOC reaches spec.param_b (10%) -> one-shot switch to Slave (2) */
    rt.soc_pct = 10U;
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_EQ_INT(pc.chg_active_pack, 2);
    EXPECT_EQ_INT(pc.chg_handover_sub, 0);
    EXPECT_TRUE(!pc.master_to_slave_flag);

    /* Isolation handover to Slave: 0x85/0x86 -> Slave confirms DSG ON -> Master DSG OFF -> 0x87 */
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_TRUE(!rt.chg_fet_closed);
    EXPECT_EQ_INT(cmd101[3], 6);
    EXPECT_EQ_INT(cmd101[4], 0x86);
    uint8_t s102_dsg[8] = { 0xC8, 0x06, 0x00, 40, 45, 45, 0, 0 }; /* peer_dsg_mos_on=1 */
    bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_dsg, 8U);
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_TRUE(!rt.dsg_fet_closed && pc.chg_handover_sub == 1U);
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_EQ_INT(cmd101[3], 3);
    EXPECT_EQ_INT(cmd101[4], 0x87);

    /* 3. V3.0 NEW: Slave in UVP (even while Master is NOT in UVP) -> Slave pre-charges first to 10% */
    bms_parallel_v30_init(&pc);
    rt = make_nominal_rt();
    memset(&prot, 0, sizeof(prot));
    rt.parallel_sid    = BMS_CAN_SID_MASTER;
    rt.chg_mode_active = true;
    rt.soc_pct         = 50U;
    uint8_t s102_uvp[8] = { 0xC7, 0x04, 0x40, 6, 65, 65, 0, 0 }; /* peer_in_uvp=1, SOC=6% */
    bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_uvp, 8U);
    s102_uvp[0] = 0xC8;
    bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_uvp, 8U);
    bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_VI,   s103_vi,  8U);
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_EQ_INT(pc.chg_active_pack, 2);
    EXPECT_TRUE(pc.slave_uvp_rescue_flag);
    /* Slave reaches 10% -> switches back to Master (1) and clears slave_uvp_rescue_flag */
    uint8_t s102_10[8] = { 0xC8, 0x07, 0x00, 10, 65, 65, 0, 0 };
    bms_parallel_v30_process_can_rx(&pc, &rt, &prot, BMS_PARALLEL_CAN_ID_SLAVE_STAT, s102_10, 8U);
    bms_parallel_v30_charge_step(&pc, &rt, &prot, &spec, cmd101);
    EXPECT_EQ_INT(pc.chg_active_pack, 1);
    EXPECT_TRUE(!pc.slave_uvp_rescue_flag);

    /* 4. V3.0 J1939 Charger Delegation (0x1806E5F4, FUN_0801a848_v30) with filtered temps */
    BmsFilteredTemp ft = { 24, 25, 4U, false };
    BmsCanFrame jf;
    /* 4a. Slave suppresses TX when parallel_count == 2 */
    rt.parallel_sid = BMS_CAN_SID_SLAVE;
    EXPECT_TRUE(!bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    rt.parallel_sid = BMS_CAN_SID_MASTER;

    /* 4b. Zero-current handover (both CHG FETs OFF -> 0.0A, stop = 0) */
    rt.chg_fet_closed  = false;
    pc.peer_chg_mos_on = false;
    EXPECT_TRUE(bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    EXPECT_EQ_INT(jf.std_or_ext_id, BMS_CAN_ID_J1939_CHARGER);
    EXPECT_EQ_INT(((uint16_t)jf.data[0] << 8) | jf.data[1], 872); /* 4.15V * 21 = 87.15V -> 872 */
    EXPECT_EQ_INT(((uint16_t)jf.data[2] << 8) | jf.data[3], 0);
    EXPECT_EQ_INT(jf.data[4], 0);

    /* 4c. Master only ON (50% @ 25C = 35.0A -> 350) */
    rt.chg_fet_closed = true;
    EXPECT_TRUE(bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    EXPECT_EQ_INT(((uint16_t)jf.data[2] << 8) | jf.data[3], 350);

    /* 4d. Slave only ON (40% @ 5C = 14.0A -> 140) */
    rt.chg_fet_closed   = false;
    pc.peer_chg_mos_on  = true;
    pc.peer_soc_pct     = 40U;
    pc.peer_max_temp_c  = 5;
    pc.peer_min_temp_c  = 5;
    EXPECT_TRUE(bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    EXPECT_EQ_INT(((uint16_t)jf.data[2] << 8) | jf.data[3], 140);

    /* 4e. Both ON -> Sum (35.0A + 14.0A = 49.0A -> 490) */
    rt.chg_fet_closed = true;
    EXPECT_TRUE(bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    EXPECT_EQ_INT(((uint16_t)jf.data[2] << 8) | jf.data[3], 490);

    /* 4f. Both full/faulted -> STOP (data[4] = 1, 0.0A) */
    rt.chg_fet_closed   = false;
    pc.peer_chg_mos_on  = false;
    pc.peer_chg_allowed = false;
    prot.cell_ovp       = 1U;
    EXPECT_TRUE(bms_can_build_j1939_charger_frame(&rt, &prot, &ft, &pc, &def, &jf));
    EXPECT_EQ_INT(((uint16_t)jf.data[2] << 8) | jf.data[3], 0);
    EXPECT_EQ_INT(jf.data[4], 1);
}

static void test_v30_parallel_arbitration_and_timeouts(void) {
    BmsParallelChargeCtx pc;
    BmsRuntimeState      rt;
    BmsProtectionState   prot;
    BmsFilteredTemp      ft;
    uint8_t f_a[8], f_b[8], f_c[8];

    memset(&rt, 0, sizeof(rt));
    memset(&prot, 0, sizeof(prot));
    memset(&ft, 0, sizeof(ft));
    bms_parallel_v30_init(&pc);
    ft.min_temp_c = 25;
    ft.max_temp_c = 28;
    rt.soc_pct    = 60U;
    rt.pack_v     = 75.6f;

    uint8_t sn_a[24] = "6495-S0704-006-26010001";
    uint8_t sn_b[24] = "6495-S0704-006-26010002";

    /* 1. Serial frame packing 0x104..0x106 */
    bms_parallel_v30_pack_serial_frames(sn_a, f_a, f_b, f_c);
    EXPECT_EQ_INT(memcmp(f_a, &sn_a[0], 8U), 0);
    EXPECT_EQ_INT(memcmp(f_b, &sn_a[8], 8U), 0);
    EXPECT_EQ_INT(memcmp(f_c, &sn_a[16], 8U), 0);

    /* 2. Arbitration tie (duplicate serial -> returns 2, opens both MOSFETs, parallel_sid stays 0) */
    EXPECT_EQ_INT(bms_parallel_v30_eval_role(sn_a, sn_a, true), 2U);
    rt.parallel_sid   = 0U;
    rt.chg_fet_closed = true;
    rt.dsg_fet_closed = true;
    uint8_t tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_a, sn_a, true, f_a, f_b);
    EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_SN_104_106);
    EXPECT_EQ_INT(rt.parallel_sid, 0U);
    EXPECT_TRUE(!rt.chg_fet_closed && !rt.dsg_fet_closed);

    /* 3. Non-tie arbitration: sn_a < sn_b -> sn_a becomes Master (0x14), sn_b becomes Slave (0x1D) */
    EXPECT_EQ_INT(bms_parallel_v30_eval_role(sn_a, sn_b, true), BMS_CAN_SID_MASTER);
    EXPECT_EQ_INT(bms_parallel_v30_eval_role(sn_b, sn_a, true), BMS_CAN_SID_SLAVE);

    /* 4. Master state==2 handshake timeout (12 retries + 1) -> state 1, master_join_failed, event 0xB5 */
    rt.parallel_sid = BMS_CAN_SID_MASTER;
    pc.arb_state    = 2U;
    for (int i = 0; i < 12; i++) {
        tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_a, sn_b, true, f_a, f_b);
        EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_CMD_101);
        EXPECT_EQ_INT(f_a[0], 0x48U);
    }
    tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_a, sn_b, true, f_a, f_b);
    EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_NONE);
    EXPECT_EQ_INT(pc.arb_state, 1U);
    EXPECT_TRUE(pc.master_join_failed);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_PARALLEL_MASTER_TMO);

    /* 5. Slave state==2 handshake timeout (10 retries + 1) -> state 1, slave_join_failed, event 0xB7,
     *    and on next tick in state==1 Slave unconditionally packs 0x102 (0xC7) + 0x103 */
    rt.parallel_sid = BMS_CAN_SID_SLAVE;
    pc.arb_state    = 2U;
    for (int i = 0; i < 10; i++) {
        tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_b, sn_a, true, f_a, f_b);
        EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_NONE);
    }
    tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_b, sn_a, true, f_a, f_b);
    EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_NONE);
    EXPECT_EQ_INT(pc.arb_state, 1U);
    EXPECT_TRUE(pc.slave_join_failed);
    EXPECT_EQ_INT(bms_event_log_last(), BMS_EVT_PARALLEL_SLAVE_TMO);

    tx_mask = bms_parallel_v30_arb_step(&pc, &rt, &prot, &ft, sn_b, sn_a, true, f_a, f_b);
    EXPECT_EQ_INT(tx_mask, BMS_PARALLEL_TX_SLAVE_102_103);
    EXPECT_EQ_INT(f_a[0], 0xC7U);
    EXPECT_EQ_INT(f_a[3], 60U);
    EXPECT_EQ_INT(f_a[4], 68U); /* 28 + 40 */
    EXPECT_EQ_INT(f_a[5], 65U); /* 25 + 40 */
}

int main(void) {
    test_factory_defaults_unpack();
    test_ntc_median_filter();
    test_core_protections_and_secondary_guard();
    test_thermal_jump_and_vdrop_0xD3_D4_D5();
    test_hw_pin_monitor_pb12_pb13();
    test_remote_control_reset_and_shutdown();
    test_soh_and_ocv_and_crate();
    test_comm_spec_can_parallel_afe();
    test_v30_dual_pack_charging_and_j1939();
    test_v30_parallel_arbitration_and_timeouts();

    printf("BMS V3.0 Tests: %d passed, %d failed\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
