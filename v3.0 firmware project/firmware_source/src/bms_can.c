#include "bms_can.h"
#include "bms_ocv.h"
#include <string.h>

/* V3.0 @ 0x0801FC54 (FUN_0801f044_v30): Builds 250k CAN status frame using filtered temps */
void bms_can_build_status_frame(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                                const BmsBatterySpecConfig *spec, BmsCanFrame *out_frame) {
    if (!rt || !ft || !spec || !out_frame) {
        return;
    }

    uint16_t pv_01v = (uint16_t)(rt->pack_v * 10.0f);
    int32_t  t_min  = ft->min_temp_c + 40;
    int32_t  t_max  = ft->max_temp_c + 40;

    if (t_min < 0)   { t_min = 0; }
    if (t_min > 255) { t_min = 255; }
    if (t_max < 0)   { t_max = 0; }
    if (t_max > 255) { t_max = 255; }

    out_frame->std_or_ext_id = (uint32_t)rt->parallel_sid;
    out_frame->is_ext        = false;
    out_frame->dlc           = 8U;
    out_frame->data[0]       = (uint8_t)(pv_01v >> 8);
    out_frame->data[1]       = (uint8_t)(pv_01v & 0xFFU);
    out_frame->data[2]       = rt->soc_pct;
    out_frame->data[3]       = rt->soh_pct;
    out_frame->data[4]       = (uint8_t)t_min; /* V3.0 uses 0x2002089C + 40 */
    out_frame->data[5]       = (uint8_t)t_max; /* V3.0 uses 0x200208A0 + 40 */
    out_frame->data[6]       = (uint8_t)((rt->chg_fet_closed ? 0x01U : 0x00U) |
                                         (rt->dsg_fet_closed ? 0x02U : 0x00U));
    out_frame->data[7]       = spec->mode_flag; /* 0x200206E2 */
}

/* V3.0 @ 0x080203EC (FUN_0801f77c_v30): CAN RX OTA trigger (ID 0x28A, CMD 0x1A) */
bool bms_can_process_rx(const BmsCanFrame *rx, BmsRuntimeState *rt) {
    if (!rx || !rt || rx->dlc == 0U) {
        return false;
    }
    if (rx->std_or_ext_id == BMS_CAN_OTA_EXT_ID && rx->data[0] == 0x1AU) {
        rt->remote_ctrl_flags |= 0x01U;
        return true;
    }
    return false;
}

/* Raw V3.0 @ 0x0801B318 (FUN_0801a848_v30): J1939 Charger Demand 0x1806E5F4
 * Identical dual-pack delegation to V28, upgraded to use filtered min/max temp (0x2002089C / 0x200208A0).
 */
bool bms_can_build_j1939_charger_frame(const BmsRuntimeState *rt, const BmsProtectionState *prot,
                                       const BmsFilteredTemp *ft, const BmsParallelChargeCtx *pc,
                                       const BmsDecodedDefaults *def, BmsCanFrame *out_frame) {
    if (!rt || !prot || !ft || !pc || !def || !out_frame) {
        return false;
    }

    /* 0x0801B332..0x0801B346: Require CIN or CAN charger AND parallel_count != 0 */
    if (!rt->chg_mode_active && !rt->can_charger_present) {
        return false;
    }
    if (pc->parallel_count == 0U) {
        return false;
    }

    /* 0x0801B348..0x0801B35A: Slave (0x1D) suppresses 0x1806E5F4 TX when parallel_count >= 2 */
    if (rt->parallel_sid != BMS_CAN_SID_MASTER) {
        if (rt->parallel_sid != BMS_CAN_SID_SLAVE) {
            return false;
        }
        if (pc->parallel_count >= 2U) {
            return false;
        }
    }

    memset(out_frame, 0, sizeof(*out_frame));
    out_frame->std_or_ext_id = BMS_CAN_ID_J1939_CHARGER;
    out_frame->is_ext        = true;
    out_frame->dlc           = 8U;

    bool master_fault_stop = (prot->cell_ovp != 0U || prot->pack_ovp != 0U ||
                              prot->chg_ot != 0U   || prot->chg_ut != 0U   ||
                              prot->mos_ot != 0U   || rt->chg_full_lock    ||
                              rt->chg_mos_fault    || rt->chg_fet_inhibit_latched);

    uint32_t cap_mah = (rt->design_cap_mah > 0U) ? rt->design_cap_mah : 70000U;
    float hw_lim_a   = (def->chg_ocp_trip_a > 0U) ? (float)def->chg_ocp_trip_a : 37.0f;

    bool stop_flag = false;
    uint16_t max_chg_0_1a = 0U;

    if (pc->parallel_count == 2U) {
        bool master_mos = rt->chg_fet_closed;
        bool slave_mos  = pc->peer_chg_mos_on;

        if (master_fault_stop && !slave_mos && !pc->peer_chg_allowed) {
            /* 0x0801B3B8..0x0801B3C0 -> 0x0801B4CE: Both packs full/faulted -> Charge Stop */
            stop_flag    = true;
            max_chg_0_1a = 0U;
        } else if (!master_mos && !slave_mos) {
            /* 0x0801B3C2..0x0801B3CA: Zero-current handover (0.0 A, stop = 0) */
            stop_flag    = false;
            max_chg_0_1a = 0U;
        } else {
            float curr_a = 0.0f;
            if (master_mos && slave_mos) {
                /* 0x0801B3EA..0x0801B404: Sum of Master (filtered temp) + Slave (0x102 temp) */
                curr_a = bms_c_rate_charge_limit(rt->soc_pct, ft->max_temp_c, ft->min_temp_c, cap_mah, hw_lim_a)
                       + bms_c_rate_charge_limit(pc->peer_soc_pct, pc->peer_max_temp_c, pc->peer_min_temp_c, cap_mah, hw_lim_a);
            } else if (master_mos) {
                /* 0x0801B41A..0x0801B424: Master only */
                curr_a = bms_c_rate_charge_limit(rt->soc_pct, ft->max_temp_c, ft->min_temp_c, cap_mah, hw_lim_a);
            } else {
                /* 0x0801B42C..0x0801B436: Slave only */
                curr_a = bms_c_rate_charge_limit(pc->peer_soc_pct, pc->peer_max_temp_c, pc->peer_min_temp_c, cap_mah, hw_lim_a);
            }
            stop_flag    = false;
            max_chg_0_1a = (uint16_t)((curr_a * 10.0f) + 0.5f);
        }
    } else {
        /* Single-pack path (0x0801B4B4..0x0801B4E0) */
        if (master_fault_stop) {
            stop_flag    = true;
            max_chg_0_1a = 0U;
        } else if (!rt->chg_fet_closed) {
            stop_flag    = false;
            max_chg_0_1a = 0U;
        } else {
            float curr_a = bms_c_rate_charge_limit(rt->soc_pct, ft->max_temp_c, ft->min_temp_c, cap_mah, hw_lim_a);
            stop_flag    = false;
            max_chg_0_1a = (uint16_t)((curr_a * 10.0f) + 0.5f);
        }
    }

    /* 0x0801B44A..0x0801B498: Big-Endian target voltage (cell_ovp * 21 * 10) & current (0.1 A) */
    uint16_t target_v_0_1v = (uint16_t)((def->cell_ovp_trip_v * (float)BMS_CELL_COUNT * 10.0f) + 0.5f);
    out_frame->data[0] = (uint8_t)(target_v_0_1v >> 8);
    out_frame->data[1] = (uint8_t)(target_v_0_1v & 0xFFU);
    out_frame->data[2] = (uint8_t)(max_chg_0_1a >> 8);
    out_frame->data[3] = (uint8_t)(max_chg_0_1a & 0xFFU);
    out_frame->data[4] = stop_flag ? 1U : 0U;
    return true;
}
