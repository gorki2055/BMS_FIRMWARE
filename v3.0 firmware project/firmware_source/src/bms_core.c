#include "bms_core.h"
#include "bms_storage.h"
#include "bms_hal.h"
#include "dvc1124_afe.h"
#include "n32g45x.h"
#include <stddef.h>

/* Exact V3.0 Region 0 Default EEPROM Seed Blocks */
const uint8_t g_v30_default_ee_0x20[32] = {
    0x14, 0x24, 0xD7, 0x0E, 0x2E, 0x27, 0x0F, 0x0A,
    0x02, 0x0C, 0x1E, 0x14, 0x14, 0x1E, 0x0F, 0x0A,
    0x28, 0x2D, 0x26, 0x1C, 0x95, 0x1D, 0x09, 0x01,
    0x0C, 0x01, 0x03, 0x28, 0x23, 0x0A, 0x0F, 0xEE
};

const uint8_t g_v30_default_ee_0x120[30] = {
    0x00, 0x1B, 0x22, 0x0B, 0x20, 0xD0, 0x18, 0x9C,
    0x19, 0x6E, 0x09, 0x09, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x01, 0x0E, 0x00, 0x0A, 0x63,
    0x54, 0x04, 0x01, 0x5A, 0x0B, 0xB8
};

const uint8_t g_v30_default_ee_0xb4[11] = {
    0x21, 0x39, 0x01, 0x5E, 0x00, 0x19, 0x00, 0x05, 0x00, 0x05, 0x0A
};

const uint8_t g_v30_default_ee_0x140[24] = {
    0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x82, 0x6E, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00
};

static void debounce_step(bool cond, uint8_t *cnt, uint8_t limit,
                          uint8_t *flag, uint8_t set_val) {
    if (cond) {
        (*cnt)++;
        if (*cnt >= limit) {
            *cnt = 0U;
            *flag = set_val;
        }
    } else {
        *cnt = 0U;
    }
}

/* V3.0 @ 0x08023C0C (NEW_FUN_0x08023C0C): Ascending bubble sort */
void bms_bubble_sort_i32(int32_t *arr, uint32_t len) {
    if (!arr || len < 2U) {
        return;
    }
    for (uint32_t i = 0U; i < len - 1U; i++) {
        for (uint32_t j = 0U; j < len - 1U - i; j++) {
            if (arr[j] > arr[j + 1U]) {
                int32_t tmp = arr[j];
                arr[j] = arr[j + 1U];
                arr[j + 1U] = tmp;
            }
        }
    }
}

/* V3.0 @ 0x0800976C (SUB_0x0800976C): NTC median / outlier rejection filter */
void bms_ntc_median_filter(const int32_t raw_temps[BMS_NTC_COUNT], BmsFilteredTemp *out) {
    if (!raw_temps || !out) {
        return;
    }

    int32_t valid[BMS_NTC_COUNT];
    uint32_t n = 0U;

    for (uint32_t i = 0U; i < BMS_NTC_COUNT; i++) {
        if (raw_temps[i] > V30_NTC_INVALID_LOW_C && raw_temps[i] < V30_NTC_INVALID_HIGH_C) {
            valid[n++] = raw_temps[i];
        }
    }

    if (n == 0U) {
        out->valid_count = 0U;
        out->all_invalid = true;
        return;
    }

    bms_bubble_sort_i32(valid, n);

    uint32_t lo = 0U;
    uint32_t hi = n - 1U;

    /* Reject isolated low/high outlier spikes (>= 20 C jump) when >= 3 valid channels exist */
    if (n >= 3U) {
        if ((valid[1] - valid[0]) >= V30_NTC_OUTLIER_DELTA_C) {
            lo = 1U;
        }
        if ((hi - lo) >= 1U && (valid[hi] - valid[hi - 1U]) >= V30_NTC_OUTLIER_DELTA_C) {
            hi--;
        }
    }

    out->valid_count = (uint8_t)(hi - lo + 1U);
    out->all_invalid = false;
    out->min_temp_c  = valid[lo];
    out->max_temp_c  = valid[hi];
}

/* V3.0 @ 0x08010B64 (FUN_080109cc_v30): Core protection logic on filtered NTC temps */
void bms_protection_update(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                           BmsProtectionState *prot) {
    if (!rt || !ft || !prot) {
        return;
    }

    /* Cell OVP: >= 4.30 V trip, < 4.25 V release (5 ticks) */
    if (prot->cell_ovp == 0U) {
        debounce_step(rt->max_cell_v >= V30_CORE_CELL_OVP_TRIP_V,
                      &prot->db_cell_ovp_trip, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->cell_ovp, 1U);
        prot->db_cell_ovp_rel = 0U;
    } else {
        debounce_step(rt->max_cell_v < V30_CORE_CELL_OVP_REL_V,
                      &prot->db_cell_ovp_rel, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->cell_ovp, 0U);
        prot->db_cell_ovp_trip = 0U;
    }

    /* Cell UVP: <= 2.90 V trip, >= 3.20 V release (5 ticks) */
    if (prot->cell_uvp == 0U) {
        debounce_step(rt->min_cell_v <= V30_CORE_CELL_UVP_TRIP_V,
                      &prot->db_cell_uvp_trip, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->cell_uvp, 1U);
        prot->db_cell_uvp_rel = 0U;
    } else {
        debounce_step(rt->min_cell_v >= V30_CORE_CELL_UVP_REL_V,
                      &prot->db_cell_uvp_rel, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->cell_uvp, 0U);
        prot->db_cell_uvp_trip = 0U;
    }

    /* Pack Avg UVP: <= 3.00 V/cell trip, >= 3.20 V/cell release (5 ticks) */
    if (prot->pack_uvp == 0U) {
        debounce_step(rt->avg_cell_v <= V30_CORE_PACK_AVG_UVP_V,
                      &prot->db_pack_uvp_trip, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->pack_uvp, 1U);
        prot->db_pack_uvp_rel = 0U;
    } else {
        debounce_step(rt->avg_cell_v >= V30_CORE_PACK_AVG_REL_V,
                      &prot->db_pack_uvp_rel, V30_DEBOUNCE_TICKS_DEFAULT,
                      &prot->pack_uvp, 0U);
        prot->db_pack_uvp_trip = 0U;
    }

    /* Temperature protections use filtered min/max from 0x2002089C/0x200208A0 */
    if (rt->chg_mode_active) {
        if (prot->chg_ot == 0U) {
            debounce_step(ft->max_temp_c >= V30_CORE_CHG_OT_TRIP_C,
                          &prot->db_chg_ot_trip, V30_DEBOUNCE_TICKS_DEFAULT,
                          &prot->chg_ot, 1U);
            prot->db_chg_ot_rel = 0U;
        } else {
            debounce_step(ft->max_temp_c <= V30_CORE_CHG_OT_REL_C,
                          &prot->db_chg_ot_rel, V30_DEBOUNCE_TICKS_DEFAULT,
                          &prot->chg_ot, 0U);
            prot->db_chg_ot_trip = 0U;
        }

        if (prot->chg_ut == 0U) {
            debounce_step(ft->min_temp_c <= V30_CORE_CHG_UT_TRIP_C,
                          &prot->db_chg_ut_trip, V30_DEBOUNCE_TICKS_DEFAULT,
                          &prot->chg_ut, 1U);
            prot->db_chg_ut_rel = 0U;
        } else {
            debounce_step(ft->min_temp_c >= V30_CORE_CHG_UT_REL_C,
                          &prot->db_chg_ut_rel, V30_DEBOUNCE_TICKS_DEFAULT,
                          &prot->chg_ut, 0U);
            prot->db_chg_ut_trip = 0U;
        }
        prot->dsg_ot = 0U;
        prot->dsg_ut = 0U;
    } else {
        /* Discharge temp thresholds use bls #5 -> 6 ticks in V30 disassembly */
        if (prot->dsg_ot == 0U) {
            debounce_step(ft->max_temp_c >= V30_CORE_DSG_OT_TRIP_C,
                          &prot->db_dsg_ot_trip, V30_DEBOUNCE_TICKS_TEMP_MOS,
                          &prot->dsg_ot, 1U);
            prot->db_dsg_ot_rel = 0U;
        } else {
            debounce_step(ft->max_temp_c <= V30_CORE_DSG_OT_REL_C,
                          &prot->db_dsg_ot_rel, V30_DEBOUNCE_TICKS_TEMP_MOS,
                          &prot->dsg_ot, 0U);
            prot->db_dsg_ot_trip = 0U;
        }

        if (prot->dsg_ut == 0U) {
            debounce_step(ft->min_temp_c <= V30_CORE_DSG_UT_TRIP_C,
                          &prot->db_dsg_ut_trip, V30_DEBOUNCE_TICKS_TEMP_MOS,
                          &prot->dsg_ut, 1U);
            prot->db_dsg_ut_rel = 0U;
        } else {
            debounce_step(ft->min_temp_c >= V30_CORE_DSG_UT_REL_C,
                          &prot->db_dsg_ut_rel, V30_DEBOUNCE_TICKS_TEMP_MOS,
                          &prot->dsg_ut, 0U);
            prot->db_dsg_ut_trip = 0U;
        }
        prot->chg_ot = 0U;
        prot->chg_ut = 0U;
    }

    /* Cell Imbalance >= 0.50 V (6 ticks) */
    float dv = rt->max_cell_v - rt->min_cell_v;
    if (prot->cell_imbalance == 0U) {
        debounce_step(dv >= V30_CORE_CELL_IMBALANCE_V,
                      &prot->db_imbalance_trip, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->cell_imbalance, 1U);
        prot->db_imbalance_rel = 0U;
    } else {
        debounce_step(dv < V30_CORE_CELL_IMBALANCE_V,
                      &prot->db_imbalance_rel, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->cell_imbalance, 0U);
        prot->db_imbalance_trip = 0U;
    }

    /* Temp Difference > 15 C */
    prot->temp_diff = ((ft->max_temp_c - ft->min_temp_c) > V30_CORE_TEMP_DIFF_MAX_C) ? 1U : 0U;

    /* Dead-cell UVP <= 1.80 V (6 ticks) */
    if (prot->cell_dead_uvp == 0U) {
        debounce_step(rt->min_cell_v <= V30_CORE_CELL_DEAD_UVP_V,
                      &prot->db_dead_trip, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->cell_dead_uvp, 1U);
        prot->db_dead_rel = 0U;
    } else {
        debounce_step(rt->min_cell_v > V30_CORE_CELL_DEAD_UVP_V,
                      &prot->db_dead_rel, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->cell_dead_uvp, 0U);
        prot->db_dead_trip = 0U;
    }

    /* MOSFET OT >= 90 C / <= 75 C (6 ticks) */
    if (prot->mos_ot == 0U) {
        debounce_step(rt->mos_temp_c >= V30_CORE_MOS_OT_TRIP_C,
                      &prot->db_mos_ot_trip, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->mos_ot, 1U);
        prot->db_mos_ot_rel = 0U;
    } else {
        debounce_step(rt->mos_temp_c <= V30_CORE_MOS_OT_REL_C,
                      &prot->db_mos_ot_rel, V30_DEBOUNCE_TICKS_TEMP_MOS,
                      &prot->mos_ot, 0U);
        prot->db_mos_ot_trip = 0U;
    }
}

/* V3.0 @ 0x08023E10 (SUB_0x08023E10), 0x08023F9C (SUB_0x08023F9C), 0x08024128 */
void bms_secondary_temp_guard(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                              const BmsDecodedDefaults *lim,
                              BmsSecondaryTempGuard *guard, bool *chg_fet, bool *dsg_fet) {
    if (!rt || !ft || !lim || !guard) {
        return;
    }

    /* SUB_0x08023E10: Secondary Charge OT / UT */
    if (!guard->chg_ot_active && ft->max_temp_c >= lim->chg_ot_trip_c) {
        guard->chg_ot_active = true;
        dvc1124_set_chg_fet(false, chg_fet);
        bms_event_log_record(0x11U, BMS_EVT_SEC_CHG_OT_TRIP);
        bms_counter_increment(EE_CNT_CHG_OT);
    } else if (guard->chg_ot_active && ft->max_temp_c <= lim->chg_ot_rel_c) {
        guard->chg_ot_active = false;
    }

    if (!guard->chg_ut_active && ft->min_temp_c <= lim->chg_ut_trip_c) {
        guard->chg_ut_active = true;
        dvc1124_set_chg_fet(false, chg_fet);
        bms_event_log_record(0x0FU, BMS_EVT_SEC_CHG_UT_TRIP);
        bms_counter_increment(EE_CNT_CHG_UT);
    } else if (guard->chg_ut_active && ft->min_temp_c >= lim->chg_ut_rel_c) {
        guard->chg_ut_active = false;
    }

    /* SUB_0x08023F9C: Secondary Discharge OT / UT */
    if (!guard->dsg_ot_active && ft->max_temp_c >= lim->dsg_ot_trip_c) {
        guard->dsg_ot_active = true;
        dvc1124_set_dsg_fet(false, dsg_fet);
        bms_event_log_record(0x12U, BMS_EVT_SEC_DSG_OT_TRIP);
        bms_counter_increment(EE_CNT_DSG_OT);
    } else if (guard->dsg_ot_active && ft->max_temp_c <= lim->dsg_ot_rel_c) {
        guard->dsg_ot_active = false;
    }

    if (!guard->dsg_ut_active && ft->min_temp_c <= lim->dsg_ut_trip_c) {
        guard->dsg_ut_active = true;
        dvc1124_set_dsg_fet(false, dsg_fet);
        bms_event_log_record(0x10U, BMS_EVT_SEC_DSG_UT_TRIP);
        bms_counter_increment(EE_CNT_DSG_UT);
    } else if (guard->dsg_ut_active && ft->min_temp_c >= lim->dsg_ut_rel_c) {
        guard->dsg_ut_active = false;
    }
}

/* V3.0 @ 0x08011694..0x08011C4C: Thermal jump (0xD3/0xD5) & rapid Vdrop (0xD4) */
void bms_thermal_vdrop_monitor(const BmsRuntimeState *rt, BmsThermalVdropState *st,
                               bool *chg_fet, bool *dsg_fet) {
    if (!rt || !st) {
        return;
    }

    if (st->d3_latch_ticks > 0U) {
        st->d3_latch_ticks--;
        if (st->d3_latch_ticks == 0U) {
            st->d3_active = false;
        }
    }

    if (st->startup_ticks < V30_MONITOR_STARTUP_TICKS) {
        st->startup_ticks++;
        return;
    }

    /* Push Temp Window A & Check 0xD3 (any channel jump >= +3 C in 4 samples) */
    uint8_t idx_a = st->win_idx_a;
    uint8_t old_a = (st->win_count_a >= V30_TEMP_WIN_SAMPLES)
                        ? (uint8_t)((idx_a + 1U) % V30_TEMP_WIN_SAMPLES)
                        : 0U;
    for (uint32_t ch = 0U; ch < BMS_NTC_COUNT; ch++) {
        st->temp_win_a[ch][idx_a] = rt->raw_ntc_c[ch];
        if (st->win_count_a >= (V30_TEMP_WIN_SAMPLES - 1U)) {
            int32_t t_new = st->temp_win_a[ch][idx_a];
            int32_t t_old = st->temp_win_a[ch][old_a];
            if (t_new > V30_NTC_INVALID_LOW_C && t_new < V30_NTC_INVALID_HIGH_C &&
                t_old > V30_NTC_INVALID_LOW_C && t_old < V30_NTC_INVALID_HIGH_C &&
                (t_new - t_old) >= V30_TEMP_JUMP_THRESH_C) {
                if (!st->d3_active) {
                    bms_event_log_record(0U, BMS_EVT_TEMP_JUMP_NTC);
                }
                st->d3_active = true;
                st->d3_latch_ticks = V30_TEMP_JUMP_LATCH_TICKS;
            }
        }
    }
    st->win_idx_a = (uint8_t)((idx_a + 1U) % V30_TEMP_WIN_SAMPLES);
    if (st->win_count_a < V30_TEMP_WIN_SAMPLES) {
        st->win_count_a++;
    }

    /* Push Temp Window B & Check 0xD5 (>= +3 C jump while max_temp >= 65 C) */
    int32_t bank_b_max = rt->raw_bank_b_c[0];
    for (uint32_t ch = 1U; ch < BMS_NTC_COUNT; ch++) {
        if (rt->raw_bank_b_c[ch] > bank_b_max) {
            bank_b_max = rt->raw_bank_b_c[ch];
        }
    }
    uint8_t idx_b = st->win_idx_b;
    uint8_t old_b = (st->win_count_b >= V30_TEMP_WIN_SAMPLES)
                        ? (uint8_t)((idx_b + 1U) % V30_TEMP_WIN_SAMPLES)
                        : 0U;
    for (uint32_t ch = 0U; ch < BMS_NTC_COUNT; ch++) {
        st->temp_win_b[ch][idx_b] = rt->raw_bank_b_c[ch];
        if (st->win_count_b >= (V30_TEMP_WIN_SAMPLES - 1U)) {
            int32_t t_new = st->temp_win_b[ch][idx_b];
            int32_t t_old = st->temp_win_b[ch][old_b];
            if ((t_new - t_old) >= V30_TEMP_JUMP_THRESH_C && bank_b_max >= V30_BANK_B_CUTOFF_TEMP_C) {
                if (!st->d5_tripped) {
                    bms_event_log_record(0U, BMS_EVT_THERMAL_RUNAWAY_CUT);
                }
                st->d5_tripped = true;
                dvc1124_set_chg_fet(false, chg_fet);
                dvc1124_set_dsg_fet(false, dsg_fet);
            }
        }
    }
    st->win_idx_b = (uint8_t)((idx_b + 1U) % V30_TEMP_WIN_SAMPLES);
    if (st->win_count_b < V30_TEMP_WIN_SAMPLES) {
        st->win_count_b++;
    }

    /* Push 6-Sample Cell Voltage Window & Check 0xD4 (v_new < 0.75 * v_old while d3_active) */
    uint8_t vi = st->vwin_idx;
    uint8_t v_old_idx = (st->vwin_count >= V30_VOLT_WIN_SAMPLES)
                            ? (uint8_t)((vi + 1U) % V30_VOLT_WIN_SAMPLES)
                            : 0U;
    for (uint32_t c = 0U; c < BMS_CELL_COUNT; c++) {
        st->cell_v_win[c][vi] = rt->cell_v[c];
        if (st->d3_active && st->vwin_count >= (V30_VOLT_WIN_SAMPLES - 1U)) {
            float v_old = st->cell_v_win[c][v_old_idx];
            float v_new = st->cell_v_win[c][vi];
            if (v_old > 0.0f && v_new < (V30_VDROP_RATIO_MIN * v_old)) {
                if (!st->d4_tripped) {
                    bms_event_log_record(0U, BMS_EVT_RAPID_CELL_VDROP);
                }
                st->d4_tripped = true;
                dvc1124_set_chg_fet(false, chg_fet);
                dvc1124_set_dsg_fet(false, dsg_fet);
            }
        }
    }
    st->vwin_idx = (uint8_t)((vi + 1U) % V30_VOLT_WIN_SAMPLES);
    if (st->vwin_count < V30_VOLT_WIN_SAMPLES) {
        st->vwin_count++;
    }
}

/* V3.0 @ 0x08017AD8 (SUB_0x08017AD8): GPIOB PB12 (0xFA) / PB13 (0xFB) monitor */
void bms_hw_pin_fault_monitor(uint32_t gpiob_pid, bool monitor_en, bool active,
                              BmsHwPinFaultState *st) {
    if (!st) {
        return;
    }
    if (!monitor_en || !active) {
        st->pb12_cnt    = 0U;
        st->pb13_cnt    = 0U;
        st->pb12_logged = false;
        st->pb13_logged = false;
        return;
    }

    if ((gpiob_pid & GPIOB_PIN_PB12_MASK) != 0U) {
        if (st->pb12_cnt < V30_HW_PIN_COUNT_CAP) {
            st->pb12_cnt++;
        }
    } else {
        st->pb12_cnt    = 0U;
        st->pb12_fault  = false;
        st->pb12_logged = false;
    }
    if (st->pb12_cnt > (V30_HW_PIN_DEBOUNCE_TICKS - 1U)) {
        st->pb12_cnt   = 0U;
        st->pb12_fault = true;
        if (!st->pb12_logged) {
            bms_event_log_record(0U, BMS_EVT_HW_PIN_PB12_FAULT);
            st->pb12_logged = true;
        }
    }

    if ((gpiob_pid & GPIOB_PIN_PB13_MASK) != 0U) {
        if (st->pb13_cnt < V30_HW_PIN_COUNT_CAP) {
            st->pb13_cnt++;
        }
    } else {
        st->pb13_cnt    = 0U;
        st->pb13_fault  = false;
        st->pb13_logged = false;
    }
    if (st->pb13_cnt > (V30_HW_PIN_DEBOUNCE_TICKS - 1U)) {
        st->pb13_cnt   = 0U;
        st->pb13_fault = true;
        if (!st->pb13_logged) {
            bms_event_log_record(0U, BMS_EVT_HW_PIN_PB13_FAULT);
            st->pb13_logged = true;
        }
    }
}

/* V3.0 @ 0x08017FBC (NEW_HUNK_INSERT): Remote Reset (bit 0) & Shutdown (bits 4..5) */
void bms_remote_control_task(BmsRuntimeState *rt) {
    if (!rt || rt->remote_ctrl_flags == 0U) {
        return;
    }

    if ((rt->remote_ctrl_flags & 0x01U) != 0U) {
        rt->remote_ctrl_flags = 0U;
        bms_eeprom_flush_all();
        bms_event_log_record(0U, BMS_EVT_REMOTE_RESET);
        bms_hal_delay_ticks(20U);
        bms_hal_trigger_sys_reset();
        return;
    }

    if ((rt->remote_ctrl_flags & 0x30U) != 0U) {
        if ((rt->remote_ctrl_flags & 0x20U) != 0U) {
            bms_event_log_record(0U, BMS_EVT_REMOTE_SHUT_B5);
        } else if ((rt->remote_ctrl_flags & 0x10U) != 0U) {
            bms_event_log_record(0U, BMS_EVT_REMOTE_SHUT_B4);
        }
        rt->remote_ctrl_flags = 0U;
        bms_eeprom_flush_all();
        bms_event_log_record(0U, BMS_EVT_REMOTE_SHUTDOWN);
        bms_counter_increment(EE_CNT_REMOTE_SHUTDOWN);
        bms_hal_delay_ticks(20U);
        dvc1124_enter_shutdown();
    }
}

/* V3.0 @ 0x0800C4BC (SUB_0x0800C4BC): Clear comm mode 2/3 after 5 ticks */
void bms_mode_timeout_task(BmsRuntimeState *rt) {
    if (!rt) {
        return;
    }
    if (rt->comm_mode_state == 2U || rt->comm_mode_state == 3U) {
        rt->comm_mode_ticks++;
        if (rt->comm_mode_ticks >= 5U) {
            rt->comm_mode_ticks = 0U;
            rt->comm_mode_state = 0U;
        }
    } else {
        rt->comm_mode_ticks = 0U;
    }
}

/* V3.0 @ 0x0801571C / 0x08015768 / 0x08015F2C / 0x08012F98 / 0x080155CC / 0x080141CC */
void bms_factory_defaults_unpack(const uint8_t ee20[32], const uint8_t ee120[30],
                                 const uint8_t eeb4[11], BmsDecodedDefaults *out) {
    if (!ee20 || !ee120 || !eeb4 || !out) {
        return;
    }

    /* EEPROM 0x20 */
    out->cell_ovp_trip_v      = ((float)ee20[2] / 100.0f) + 2.0f;
    out->cell_ovp_rel_v       = out->cell_ovp_trip_v - ((float)ee20[6] * 0.01f);
    out->cell_ovp_delay_ms    = (uint16_t)(((ee20[3] & 0x7FU) * 100U) - 300U);
    out->cell_ovp_rel_delay_ms = (uint16_t)(((ee20[25] + 1U) * 1000U) - 300U);

    out->cell_uvp_trip_v      = ((float)ee20[4] / 20.0f) + 0.7f;
    out->cell_uvp_rel_v       = out->cell_uvp_trip_v + ((float)ee20[7] * 0.01f);
    out->cell_uvp_delay_ms    = (uint16_t)(((ee20[5] & 0x7FU) * 100U) - 300U);
    out->cell_uvp_rel_delay_ms = (uint16_t)(((ee20[26] + 1U) * 1000U) - 300U);

    out->dsg_ot_trip_c        = (int16_t)ee20[10] + 30;
    out->dsg_ot_rel_c         = (int16_t)ee20[11] + 30;
    out->dsg_ut_trip_c        = (int16_t)ee20[12] - 40;
    out->dsg_ut_rel_c         = (int16_t)ee20[13] - 40;
    out->chg_ot_trip_c        = (int16_t)ee20[14] + 30;
    out->chg_ot_rel_c         = (int16_t)ee20[15] + 30;
    out->chg_ut_trip_c        = (int16_t)ee20[16] - 40;
    out->chg_ut_rel_c         = (int16_t)ee20[17] - 40;

    out->balance_start_v      = ((float)ee20[18] * 0.05f) + 2.0f;
    out->balance_delta_v      = ((float)ee20[19] / 1000.0f) + 0.002f;

    out->chg_ocp_trip_a       = (uint16_t)(ee20[1] + 1U);
    out->chg_ocp_delay_ms     = (uint16_t)(((ee20[22] + 1U) * 10U) - 4U);
    out->dsg_ocp_trip_a       = (uint16_t)(ee20[20] + 1U);
    out->dsg_ocp_delay_ms     = (uint16_t)(((ee20[21] + 1U) * 10U) - 5U);
    out->afe_scd_lvl          = ee20[23];
    out->afe_scd_dly_code     = ee20[24];

    /* EEPROM 0x120 */
    out->pack_ovp_trip_v      = (float)(((uint16_t)ee120[2] << 8) | ee120[3]) / 100.0f;
    out->pack_ovp_rel_v       = (float)(((uint16_t)ee120[4] << 8) | ee120[5]) / 100.0f;
    out->pack_uvp_trip_v      = (float)(((uint16_t)ee120[6] << 8) | ee120[7]) / 100.0f;
    out->pack_uvp_rel_v       = (float)(((uint16_t)ee120[8] << 8) | ee120[9]) / 100.0f;
    out->cell_sleep_uvp_mv    = (uint16_t)(((uint16_t)ee120[28] << 8) | ee120[29]);

    /* EEPROM 0xB4 */
    out->full_charge_pack_v   = (float)(((uint16_t)eeb4[0] << 8) | eeb4[1]) / 100.0f;
    out->full_charge_tail_a   = (float)(((uint16_t)eeb4[2] << 8) | eeb4[3]) * 0.01f;
}
