#include "bms_parallel.h"
#include "bms_storage.h"
#include <math.h>
#include <string.h>

/* Legacy simplified stub kept for existing test compatibility */
void bms_parallel_arbitrate(const BmsBatterySpecConfig *spec, BmsParallelState *ps) {
    if (!spec || !ps) {
        return;
    }

    ps->is_master = (ps->pack_sid == BMS_CAN_SID_MASTER);

    if (!ps->peer_online) {
        ps->allow_chg_join = true;
        ps->allow_dsg_join = true;
        return;
    }

    float dv = fabsf(ps->self_pack_v - ps->peer_pack_v);
    float chg_thresh_v = (float)spec->param_a * 0.1f;
    float dsg_thresh_v = (float)spec->param_b * 0.1f;

    ps->allow_chg_join = (dv <= chg_thresh_v);
    ps->allow_dsg_join = (dv <= dsg_thresh_v);
}

void bms_parallel_v30_init(BmsParallelChargeCtx *pc) {
    if (!pc) {
        return;
    }
    memset(pc, 0, sizeof(*pc));
    pc->parallel_count = 1U;
}

static bool v30_master_charge_blocked(const BmsRuntimeState *rt, const BmsProtectionState *prot) {
    return (prot->cell_ovp != 0U || prot->pack_ovp != 0U ||
            prot->chg_ot != 0U   || prot->chg_ut != 0U   ||
            prot->mos_ot != 0U   || rt->chg_full_lock    ||
            rt->chg_inhibit      || rt->sec_chg_guard_block ||
            rt->chg_fet_inhibit_latched);
}

static void pack_v30_cmd_101(const BmsParallelChargeCtx *pc, const BmsRuntimeState *rt,
                             const BmsProtectionState *prot, uint8_t out[8]) {
    if (!out) {
        return;
    }
    memset(out, 0, 8U);
    out[0] = 0x48U; /* 'H' */
    uint8_t b1 = 0U;
    if (rt->chg_fet_closed) { b1 |= 0x01U; }
    if (rt->dsg_fet_closed) { b1 |= 0x02U; }
    out[1] = b1;
    uint8_t b2 = 0U;
    if (rt->chg_mode_active)     { b2 |= 0x01U; }
    if (rt->can_charger_present) { b2 |= 0x20U; }
    if (prot->cell_uvp != 0U || prot->pack_uvp != 0U) { b2 |= 0x40U; }
    if (prot->cell_ovp != 0U || prot->pack_ovp != 0U) { b2 |= 0x80U; }
    out[2] = b2;
    out[3] = pc->slave_cmd;
    out[4] = pc->slave_sub_code;
    out[5] = rt->soc_pct;
    out[7] = (uint8_t)((pc->chg_active_pack & 0x0FU) << 4);
}

/* Raw V3.0 @ 0x08011C4C (FUN_08011474_v30, RELOCATED_IDENTICAL to V28) */
bool bms_parallel_v30_process_can_rx(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                     BmsProtectionState *prot, uint32_t can_id,
                                     const uint8_t *data, uint8_t dlc) {
    if (!pc || !rt || !prot || !data || dlc < 4U) {
        return false;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_MASTER_CMD &&
        rt->parallel_sid == BMS_CAN_SID_SLAVE && data[0] == 0x48U) {
        pc->parallel_count = 2U;
        switch (data[3]) {
            case 0U: /* DSG OFF + CHG OFF */
                rt->dsg_fet_closed = false;
                rt->chg_fet_closed = false;
                break;
            case 4U: /* CHG OFF */
                rt->chg_fet_closed = false;
                break;
            case 1U: /* DSG ON */
                rt->dsg_fet_closed = true;
                break;
            case 3U: /* DSG ON + CHG ON */
                rt->dsg_fet_closed = true;
                rt->chg_fet_closed = true;
                break;
            case 2U: /* CHG ON */
                rt->chg_fet_closed = true;
                break;
            case 5U: /* DSG OFF */
                rt->dsg_fet_closed = false;
                break;
            case 6U: /* CHG OFF + clear UVP latches + DSG ON */
                rt->chg_fet_closed = false;
                prot->cell_uvp     = 0U;
                prot->pack_uvp     = 0U;
                rt->dsg_fet_closed = true;
                break;
            default:
                break;
        }
        return true;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_SLAVE_STAT && (data[0] == 0xC7U || data[0] == 0xC8U)) {
        if (data[0] == 0xC7U) {
            pc->parallel_count     = 2U;
            pc->rx_handshake_mask |= 0x01U;
        } else {
            pc->rx_handshake_mask |= 0x02U;
        }
        pc->peer_chg_mos_on    = (data[1] & 0x01U) != 0U;
        pc->peer_dsg_mos_on    = (data[1] & 0x02U) != 0U;
        pc->peer_chg_allowed   = (data[1] & 0x04U) != 0U;
        pc->peer_dsg_allowed   = (data[1] & 0x08U) != 0U;
        pc->peer_chg_mos_fault = (data[1] & 0x10U) != 0U;
        pc->peer_dsg_mos_fault = (data[1] & 0x20U) != 0U;
        pc->peer_in_uvp        = (data[2] & 0x40U) != 0U;
        pc->peer_soc_pct       = data[3];
        if (dlc >= 6U) {
            pc->peer_max_temp_c = (int32_t)data[4] - 40;
            pc->peer_min_temp_c = (int32_t)data[5] - 40;
        }
        return true;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_SLAVE_VI) {
        pc->rx_handshake_mask |= 0x04U;
        pc->peer_pack_mv = (uint32_t)data[0] |
                           ((uint32_t)data[1] << 8) |
                           ((uint32_t)data[2] << 16) |
                           ((uint32_t)data[3] << 24);
        return true;
    }

    return false;
}

/* Raw V3.0 @ 0x08012248 (FUN_08011a60_v30, charging branch 0x080126B4..0x0801297A) */
bool bms_parallel_v30_charge_step(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                  BmsProtectionState *prot, const BmsBatterySpecConfig *spec,
                                  uint8_t out_cmd_101[8]) {
    if (!pc || !rt || !prot || !spec) {
        return false;
    }

    /* Guards: Master only, 3-frame handshake complete, charger active, dual-pack confirmed */
    if (rt->parallel_sid != BMS_CAN_SID_MASTER) { return false; }
    if (pc->rx_handshake_mask < 7U)             { return false; }
    if (!rt->chg_mode_active && !rt->can_charger_present) { return false; }
    if (pc->parallel_count != 2U)               { return false; }

    /* One-time entry init (0x080126DC..0x080126F0) */
    if (!pc->chg_mode_init) {
        pc->chg_mode_init    = true;
        pc->chg_active_pack  = 0U;
        pc->chg_handover_sub = 0U;
    }

    /* Master DSG MOS fault override (0x08012700..0x08012716) */
    if (rt->dsg_mos_fault) {
        pc->slave_cmd      = 0U;
        pc->slave_sub_code = 0x80U;
        pack_v30_cmd_101(pc, rt, prot, out_cmd_101);
        return true;
    }

    /* Slave MOS fault override (0x08012718..0x0801274A) */
    if (pc->peer_chg_mos_fault || pc->peer_dsg_mos_fault) {
        rt->chg_fet_closed = false;
        rt->dsg_fet_closed = false;
        pc->slave_cmd      = 3U;
        pc->slave_sub_code = 0x81U;
        pack_v30_cmd_101(pc, rt, prot, out_cmd_101);
        return true;
    }

    bool master_blocked = v30_master_charge_blocked(rt, prot);

    /* Case 0: Initial V3.0 priority selection (0x08012778..0x080127D0) */
    if (pc->chg_active_pack == 0U) {
        if (master_blocked) {
            pc->chg_active_pack = 2U; /* Slave first */
        }
        /* V3.0: Anytime Slave is in UVP (0x200206A8 != 0), Slave pre-charges first to 10% SOC */
        if (pc->peer_in_uvp) {
            pc->chg_active_pack       = 2U;
            pc->master_to_slave_flag  = true; /* p+0x2F */
            pc->slave_uvp_rescue_flag = true; /* p+0x30 */
        } else if (!master_blocked) {
            pc->chg_active_pack       = 1U;
            pc->master_to_slave_flag  = true; /* p+0x2F: one-shot switch at spec->param_b */
            pc->slave_uvp_rescue_flag = false;
        }
        pc->chg_handover_sub = 0U;
        return false;
    }

    /* Case 1: Master (Battery 1) charging (0x080127D4..0x080128CE) */
    if (pc->chg_active_pack == 1U) {
        if (pc->chg_handover_sub == 0U) {
            rt->chg_fet_closed = false;
            pc->slave_cmd      = 4U;
            pc->slave_sub_code = 0x82U;
            if (!pc->peer_chg_mos_on) {
                /* V3.0 (0x08012804..0x08012830): Clear Master UVP latches during 0x82 */
                prot->cell_uvp     = 0U;
                prot->pack_uvp     = 0U;
                rt->dsg_fet_closed = true;
                pc->slave_cmd      = 0U;
                pc->slave_sub_code = 0x83U;
                if (!pc->peer_chg_mos_on && !pc->peer_dsg_mos_on) {
                    pc->chg_handover_sub = 1U;
                }
            }
        } else if (pc->chg_handover_sub == 1U) {
            if (!master_blocked) {
                rt->dsg_fet_closed = true;
                rt->chg_fet_closed = true;
            }
            pc->slave_cmd      = 0U;
            pc->slave_sub_code = 0x84U;
        }

        pack_v30_cmd_101(pc, rt, prot, out_cmd_101);

        /* Switch 1: Master blocked/full and Slave can charge (0x0801286E..0x080128AA) */
        if (master_blocked) {
            if (pc->peer_chg_allowed) {
                pc->chg_active_pack  = 2U;
                pc->chg_handover_sub = 0U;
            }
            return true;
        }

        /* Switch 2 (V3.0 NEW @ 0x080128AC..0x080128CE):
         * Once Master SOC >= spec->param_b (0x200206E4, default 10%) and flag_0x2f == 1,
         * perform one-shot switch to Slave so Slave charges to 100%, then finish Master.
         */
        if (rt->soc_pct >= spec->param_b && pc->master_to_slave_flag) {
            pc->chg_active_pack      = 2U;
            pc->chg_handover_sub     = 0U;
            pc->master_to_slave_flag = false;
        }
        return true;
    }

    /* Case 2: Slave (Battery 2) charging (0x080128D0..0x0801297A) */
    if (pc->chg_active_pack == 2U) {
        if (pc->chg_handover_sub == 0U) {
            rt->chg_fet_closed = false;
            pc->slave_cmd      = 4U;
            pc->slave_sub_code = 0x85U;
            if (!rt->chg_fet_closed && !pc->peer_chg_mos_on) {
                pc->slave_cmd      = 6U;
                pc->slave_sub_code = 0x86U;
                if (pc->peer_dsg_mos_on) {
                    rt->dsg_fet_closed   = false;
                    pc->chg_handover_sub = 1U;
                }
            }
        } else if (pc->chg_handover_sub == 1U) {
            pc->slave_cmd      = 3U;
            pc->slave_sub_code = 0x87U;
        }

        pack_v30_cmd_101(pc, rt, prot, out_cmd_101);

        /* Switch-back 1: Slave finished/blocked and Master is healthy (0x0801291C..0x08012950) */
        if (!pc->peer_chg_allowed && !master_blocked) {
            pc->chg_active_pack  = 1U;
            pc->chg_handover_sub = 0U;
            return true;
        }

        /* Switch-back 2 (V3.0 @ 0x08012952..0x0801296E):
         * Slave UVP rescue completes when Slave SOC >= 10% (0x0A) and flag_0x30 == 1.
         */
        if (pc->peer_soc_pct >= 10U && pc->slave_uvp_rescue_flag) {
            pc->chg_active_pack       = 1U;
            pc->chg_handover_sub      = 0U;
            pc->slave_uvp_rescue_flag = false;
        }
        return true;
    }

    return false;
}

/* Raw V3.0 @ 0x0800C3A0 (FUN_0800c108_v30): Exact serial-number role arbitration.
 * Returns: 0 = no peer ready, 2 = identical serial tie, 0x14 = Master, 0x1D = Slave.
 */
uint8_t bms_parallel_v30_eval_role(const uint8_t local_sn[24], const uint8_t peer_sn[24],
                                   bool peer_sn_ready) {
    if (!peer_sn_ready || !local_sn || !peer_sn) {
        return 0U;
    }

    uint32_t local_cap = ((uint32_t)local_sn[6] << 16) | ((uint32_t)local_sn[7] << 8) | local_sn[8];
    uint32_t peer_cap  = ((uint32_t)peer_sn[6]  << 16) | ((uint32_t)peer_sn[7]  << 8) | peer_sn[8];
    if (local_cap > peer_cap) {
        return BMS_CAN_SID_MASTER;
    }
    if (local_cap < peer_cap) {
        return BMS_CAN_SID_SLAVE;
    }

    uint16_t l1 = (uint16_t)(((uint16_t)local_sn[0x0F] << 8) | local_sn[0x10]);
    uint16_t p1 = (uint16_t)(((uint16_t)peer_sn[0x0F]  << 8) | peer_sn[0x10]);
    if (l1 < p1) return BMS_CAN_SID_MASTER;
    if (l1 > p1) return BMS_CAN_SID_SLAVE;

    uint16_t l2 = (uint16_t)(((uint16_t)local_sn[0x11] << 8) | local_sn[0x12]);
    uint16_t p2 = (uint16_t)(((uint16_t)peer_sn[0x11]  << 8) | peer_sn[0x12]);
    if (l2 < p2) return BMS_CAN_SID_MASTER;
    if (l2 > p2) return BMS_CAN_SID_SLAVE;

    uint16_t l3 = (uint16_t)(((uint16_t)local_sn[0x13] << 8) | local_sn[0x14]);
    uint16_t p3 = (uint16_t)(((uint16_t)peer_sn[0x13]  << 8) | peer_sn[0x14]);
    if (l3 < p3) return BMS_CAN_SID_MASTER;
    if (l3 > p3) return BMS_CAN_SID_SLAVE;

    uint32_t l4 = ((uint32_t)local_sn[0x15] << 16) | ((uint32_t)local_sn[0x16] << 8) | local_sn[0x17];
    uint32_t p4 = ((uint32_t)peer_sn[0x15]  << 16) | ((uint32_t)peer_sn[0x16]  << 8) | peer_sn[0x17];
    if (l4 < p4) return BMS_CAN_SID_MASTER;
    if (l4 > p4) return BMS_CAN_SID_SLAVE;

    return 2U; /* Tie / duplicate serial number */
}

/* Raw V3.0 @ 0x0801D558 (FUN_0801ca08_v30): Pack 24-byte serial into 0x104, 0x105, 0x106 */
void bms_parallel_v30_pack_serial_frames(const uint8_t local_sn[24],
                                         uint8_t out_104[8], uint8_t out_105[8],
                                         uint8_t out_106[8]) {
    if (!local_sn) return;
    if (out_104) memcpy(out_104, &local_sn[0],  8U);
    if (out_105) memcpy(out_105, &local_sn[8],  8U);
    if (out_106) memcpy(out_106, &local_sn[16], 8U);
}

/* Raw V3.0 @ 0x0801FC54 (FUN_0801f044_v30): Pack Slave status (0x102) and pack V/I (0x103) */
void bms_parallel_v30_pack_slave_status(const BmsRuntimeState *rt,
                                        const BmsProtectionState *prot,
                                        const BmsFilteredTemp *ft, uint8_t marker,
                                        uint8_t out_102[8], uint8_t out_103[8]) {
    if (!rt || !prot || !ft) return;

    if (out_102) {
        memset(out_102, 0, 8U);
        out_102[0] = marker; /* 0xC7 (199) or 0xC8 (200) */
        uint8_t b1 = 0U;
        if (rt->chg_fet_closed) b1 |= 0x01U;
        if (rt->dsg_fet_closed) b1 |= 0x02U;
        if (!v30_master_charge_blocked(rt, prot)) b1 |= 0x04U;
        if (prot->cell_uvp == 0U && prot->pack_uvp == 0U &&
            prot->dsg_ot == 0U   && prot->dsg_ut == 0U   &&
            prot->mos_ot == 0U   && !rt->dsg_inhibit_flag) {
            b1 |= 0x08U;
        }
        if (rt->chg_mos_fault) b1 |= 0x10U;
        if (rt->dsg_mos_fault) b1 |= 0x20U;
        out_102[1] = b1;

        uint8_t b2 = 0U;
        if (rt->chg_mode_active)     b2 |= 0x01U;
        if (rt->can_charger_present) b2 |= 0x20U;
        if (prot->cell_uvp != 0U || prot->pack_uvp != 0U) b2 |= 0x40U;
        if (prot->cell_ovp != 0U || prot->pack_ovp != 0U) b2 |= 0x80U;
        out_102[2] = b2;

        out_102[3] = rt->soc_pct;
        out_102[4] = (uint8_t)(ft->max_temp_c + 40);
        out_102[5] = (uint8_t)(ft->min_temp_c + 40);
    }

    if (out_103) {
        memset(out_103, 0, 8U);
        uint32_t v_mv = (rt->pack_v > 0.0f) ? (uint32_t)(rt->pack_v * 1000.0f + 0.5f) : 0U;
        int32_t  i_ma = (int32_t)(rt->pack_current_a * 1000.0f);
        out_103[0] = (uint8_t)(v_mv & 0xFFU);
        out_103[1] = (uint8_t)((v_mv >> 8) & 0xFFU);
        out_103[2] = (uint8_t)((v_mv >> 16) & 0xFFU);
        out_103[3] = (uint8_t)((v_mv >> 24) & 0xFFU);
        out_103[4] = (uint8_t)((uint32_t)i_ma & 0xFFU);
        out_103[5] = (uint8_t)(((uint32_t)i_ma >> 8) & 0xFFU);
        out_103[6] = (uint8_t)(((uint32_t)i_ma >> 16) & 0xFFU);
        out_103[7] = (uint8_t)(((uint32_t)i_ma >> 24) & 0xFFU);
    }
}

/* Raw V3.0 @ 0x08011190..0x080113E0 (FUN_08010f38_v30):
 * Parallel arbitration tie MOSFET cutoff, 20-tick role assignment / fallback,
 * Master 12-retry timeout (0xB5), Slave 10-retry timeout (0xB7), and Slave
 * unconditional 0x102 (0xC7) + 0x103 TX in state 1 even when slave_join_failed.
 */
uint8_t bms_parallel_v30_arb_step(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                  const BmsProtectionState *prot, const BmsFilteredTemp *ft,
                                  const uint8_t local_sn[24], const uint8_t peer_sn[24],
                                  bool peer_sn_ready,
                                  uint8_t out_frame_a[8], uint8_t out_frame_b[8]) {
    if (!pc || !rt || !prot || !ft) {
        return BMS_PARALLEL_TX_NONE;
    }

    if (rt->parallel_sid == 0U) {
        uint8_t role = bms_parallel_v30_eval_role(local_sn, peer_sn, peer_sn_ready);
        if (role == 0U || role == 1U) {
            pc->arb_init_cnt++;
            if (pc->arb_init_cnt >= 20U) {
                pc->arb_state    = 0U;
                pc->arb_init_cnt = 0U;
                rt->parallel_sid = BMS_CAN_SID_MASTER;
            }
            return BMS_PARALLEL_TX_SN_104_106;
        }
        if (role == 2U) {
            /* Tie: open both CHG & DSG MOSFETs, leave parallel_sid = 0 */
            rt->chg_fet_closed = false;
            rt->dsg_fet_closed = false;
            return BMS_PARALLEL_TX_SN_104_106;
        }
        pc->arb_init_cnt++;
        if (pc->arb_init_cnt >= 20U) {
            pc->arb_state    = 0U;
            pc->arb_init_cnt = 0U;
            rt->parallel_sid = role;
        }
        return BMS_PARALLEL_TX_SN_104_106;
    }

    if (rt->parallel_sid == BMS_CAN_SID_MASTER) {
        if (pc->arb_state == 0U) {
            if (pc->arb_init_cnt > 14U) {
                pc->arb_init_cnt = 0U;
                pc->arb_state    = 1U;
                return BMS_PARALLEL_TX_NONE;
            }
            pc->arb_init_cnt++;
            if (out_frame_a) {
                pack_v30_cmd_101(pc, rt, prot, out_frame_a);
                out_frame_a[0] = 0x47U;
                out_frame_a[3] = 0U;
                out_frame_a[4] = 0U;
            }
            return BMS_PARALLEL_TX_CMD_101;
        }
        if (pc->arb_state == 2U) {
            pc->arb_init_cnt = 0U;
            if (pc->master_join_retry_cnt < 12U) {
                pc->master_join_retry_cnt++;
                pc->master_join_failed = false;
                if (out_frame_a) {
                    pack_v30_cmd_101(pc, rt, prot, out_frame_a);
                    out_frame_a[0] = 0x48U;
                }
                return BMS_PARALLEL_TX_CMD_101;
            }
            /* 0x0801131C..0x0801132E: timeout -> state 1, isolated, log 0xB5 */
            pc->master_join_retry_cnt = 0U;
            pc->arb_state             = 1U;
            pc->master_join_failed    = true;
            bms_event_log_record(0U, BMS_EVT_PARALLEL_MASTER_TMO);
            return BMS_PARALLEL_TX_NONE;
        }
        /* state == 1 */
        if (out_frame_a) {
            pack_v30_cmd_101(pc, rt, prot, out_frame_a);
            out_frame_a[0] = 0x47U;
        }
        return BMS_PARALLEL_TX_CMD_101;
    }

    if (rt->parallel_sid == BMS_CAN_SID_SLAVE) {
        if (pc->arb_state == 0U) {
            if (pc->arb_init_cnt > 14U) {
                pc->arb_init_cnt = 0U;
                pc->arb_state    = 1U;
                return BMS_PARALLEL_TX_NONE;
            }
            pc->arb_init_cnt++;
            bms_parallel_v30_pack_slave_status(rt, prot, ft, 0xC7U, out_frame_a, out_frame_b);
            return BMS_PARALLEL_TX_SLAVE_102_103;
        }
        if (pc->arb_state == 2U) {
            if (pc->slave_join_retry_cnt < 10U) {
                pc->slave_join_retry_cnt++;
                pc->slave_join_failed = false;
                return BMS_PARALLEL_TX_NONE;
            }
            /* 0x080113C0..0x080113D8: timeout -> state 1, isolated, log 0xB7 */
            pc->slave_join_retry_cnt = 0U;
            pc->arb_state            = 1U;
            pc->slave_join_failed    = true;
            bms_event_log_record(0U, BMS_EVT_PARALLEL_SLAVE_TMO);
            return BMS_PARALLEL_TX_NONE;
        }
        /* state == 1 (0x0801135C..0x0801138A): unconditionally pack 0x102 (0xC7) + 0x103
         * even when slave_join_failed == true */
        bms_parallel_v30_pack_slave_status(rt, prot, ft, 0xC7U, out_frame_a, out_frame_b);
        return BMS_PARALLEL_TX_SLAVE_102_103;
    }

    return BMS_PARALLEL_TX_NONE;
}
