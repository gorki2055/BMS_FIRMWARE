/**
 * @file bms_parallel.c
 * @brief Multi-Pack Dual Battery Parallel Arbitration & 5% Switching Strategy
 */

#include "bms_parallel.h"
#include "bms_can.h"
#include "bms_hal.h"
#include "bms_storage.h"
#include <string.h>

static BmsParallelManager_t s_parallel_mgr;

void bms_parallel_init(BmsContext_t *ctx) {
    memset(&s_parallel_mgr, 0, sizeof(BmsParallelManager_t));
    s_parallel_mgr.stage = PARALLEL_STAGE_MASTER_ACTIVE;
    s_parallel_mgr.active_pack_id = BMS_CAN_MASTER_SID;
    s_parallel_mgr.parallel_count = 1U;
    ctx->role = BMS_ROLE_STANDALONE;
}

void bms_parallel_evaluate_role(BmsContext_t *ctx, const char *local_sn, const char *peer_sn) {
    if (!ctx || !local_sn || !peer_sn) return;

    /*
     * Exact arbitration rules from FUN_0800c108 (Flash 0x0800C108) & FUN_08011a60:
     * 1. Identical serial number -> conflict: reset to standalone (can_sid = 0).
     * 2. Compare 3-byte capacity field at bytes [6..8]: larger capacity = Master (0x14).
     * 3. If capacity matches, compare date & sequence string: smaller = Master (0x14).
     */
    int cmp = strcmp(local_sn, peer_sn);
    if (cmp == 0) {
        /* FUN_0800c108 returns 2 -> FUN_08010f38 L11350-L11361:
         * leave can_sid = 0 and turn OFF both CHG and DSG MOSFETs. */
        ctx->role = BMS_ROLE_STANDALONE;
        ctx->can_sid = 0U;
        ctx->switches.chg_mos_on = false;
        ctx->switches.dsg_mos_on = false;
        bms_hal_set_chg_mos(false);
        bms_hal_set_dsg_mos(false);
        return;
    }

    bool is_master = false;
    if (strlen(local_sn) >= 9U && strlen(peer_sn) >= 9U) {
        uint32_t local_cap = ((uint32_t)(uint8_t)local_sn[6] << 16) |
                             ((uint32_t)(uint8_t)local_sn[7] << 8)  |
                             (uint32_t)(uint8_t)local_sn[8];
        uint32_t peer_cap  = ((uint32_t)(uint8_t)peer_sn[6] << 16)  |
                             ((uint32_t)(uint8_t)peer_sn[7] << 8)   |
                             (uint32_t)(uint8_t)peer_sn[8];
        if (local_cap != peer_cap) {
            is_master = (local_cap > peer_cap);
        } else {
            is_master = (cmp < 0);
        }
    } else {
        is_master = (cmp < 0);
    }

    if (is_master) {
        ctx->role = BMS_ROLE_MASTER;
        ctx->can_sid = BMS_CAN_MASTER_SID;
    } else {
        ctx->role = BMS_ROLE_SLAVE;
        ctx->can_sid = BMS_CAN_SLAVE_SID;
    }

    bms_can_init(ctx->can_sid);
}

static bool master_charge_is_blocked(const BmsContext_t *ctx) {
    return (ctx->faults.bits.cell_ovp || ctx->faults.bits.pack_ovp ||
            ctx->faults.bits.chg_ocp  || ctx->faults.bits.chg_otp  ||
            ctx->faults.bits.chg_utp  || ctx->faults.bits.mos_otp  ||
            ctx->chg_full_lock        || ctx->chg_inhibit);
}

/**
 * @brief Transmit Master -> Slave internal command frame (CAN ID 0x101, FUN_08011868)
 */
void bms_parallel_send_master_cmd(const BmsContext_t *ctx, uint8_t marker, uint8_t cmd, uint8_t sub_code) {
    if (!ctx) return;
    CanMessage_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.id  = BMS_PARALLEL_CAN_ID_MASTER_CMD;
    msg.dlc = 8;
    msg.data[0] = marker; /* 0x47 ('G') or 0x48 ('H') */
    uint8_t b1 = 0U;
    if (ctx->switches.chg_mos_on) b1 |= 0x01U;
    if (ctx->switches.dsg_mos_on) b1 |= 0x02U;
    msg.data[1] = b1;
    uint8_t b2 = 0U;
    if (ctx->switches.cin_active)  b2 |= 0x01U;
    if (ctx->switches.din_active)  b2 |= 0x02U;
    if (ctx->can_charger_present)  b2 |= 0x20U;
    if (ctx->faults.bits.cell_uvp || ctx->faults.bits.pack_uvp) b2 |= 0x40U;
    if (ctx->faults.bits.cell_ovp || ctx->faults.bits.pack_ovp) b2 |= 0x80U;
    msg.data[2] = b2;
    msg.data[3] = cmd;
    msg.data[4] = sub_code;
    msg.data[5] = ctx->telemetry.soc_pct;
    msg.data[7] = (uint8_t)((s_parallel_mgr.chg_active_pack & 0x0FU) << 4);
    bms_can_transmit(&msg);
}

/**
 * @brief Dual-pack charging priority & MOSFET handover state machine
 * @note Reconstructed directly from FUN_08011a60 (Flash 0x08011A60, LAB_08011eb2 lines 11974-12140)
 */
void bms_parallel_process_charge_tick(BmsContext_t *ctx) {
    if (!ctx) return;

    /* Guards from FUN_08011a60 lines 11962-11986 */
    if (ctx->can_sid != BMS_CAN_MASTER_SID) return;
    if (s_parallel_mgr.rx_handshake_mask < 7U) return;
    if (!ctx->switches.cin_active && !ctx->can_charger_present) return;
    if (s_parallel_mgr.parallel_count != 2U) return;

    /* One-time entry initialization (p+0x2A, lines 11987-11994) */
    if (!s_parallel_mgr.chg_mode_init) {
        s_parallel_mgr.chg_mode_init    = true;
        s_parallel_mgr.chg_active_pack  = 0U;
        s_parallel_mgr.chg_handover_sub = 0U;
        s_parallel_mgr.uvp_rescue_flag  = false;
    }

    /* Slave MOS fault override (lines 12001-12012) */
    if (s_parallel_mgr.peer_chg_mos_fault || s_parallel_mgr.peer_dsg_mos_fault) {
        if (ctx->switches.chg_mos_on) {
            ctx->switches.chg_mos_on = false;
            bms_hal_set_chg_mos(false);
        }
        if (ctx->switches.dsg_mos_on) {
            ctx->switches.dsg_mos_on = false;
            bms_hal_set_dsg_mos(false);
        }
        s_parallel_mgr.slave_cmd      = 3U;
        s_parallel_mgr.slave_sub_code = 0x81U;
        bms_parallel_send_master_cmd(ctx, 0x48U, s_parallel_mgr.slave_cmd, s_parallel_mgr.slave_sub_code);
        return;
    }

    bool master_blocked = master_charge_is_blocked(ctx);
    bool master_in_uvp  = (ctx->faults.bits.cell_uvp || ctx->faults.bits.pack_uvp);

    /* Case 0: Initial priority selection when charger connects (lines 12107-12139) */
    if (s_parallel_mgr.chg_active_pack == 0U) {
        if (master_blocked) {
            s_parallel_mgr.chg_active_pack = 2U; /* Slave first */
        } else if (!s_parallel_mgr.peer_in_uvp || !master_in_uvp) {
            s_parallel_mgr.chg_active_pack = 1U; /* Master first (default priority) */
            if (master_in_uvp) {
                s_parallel_mgr.uvp_rescue_flag = true;
                ctx->faults.bits.cell_uvp = 0U;
                ctx->faults.bits.pack_uvp = 0U;
            }
        } else {
            /* Both packs in UVP: pre-charge Slave first to >= 10% SOC, then Master */
            s_parallel_mgr.chg_active_pack = 2U;
            s_parallel_mgr.uvp_rescue_flag = true;
        }
        s_parallel_mgr.chg_handover_sub = 0U;
        return;
    }

    /* Case 1: Master (Battery 1) charging active (lines 12015-12047) */
    if (s_parallel_mgr.chg_active_pack == 1U) {
        if (s_parallel_mgr.chg_handover_sub == 0U) {
            ctx->switches.chg_mos_on = false;
            bms_hal_set_chg_mos(false);
            s_parallel_mgr.slave_cmd      = 4U; /* Slave CHG OFF */
            s_parallel_mgr.slave_sub_code = 0x82U;
            if (!s_parallel_mgr.peer_chg_mos_on) {
                ctx->switches.dsg_mos_on = true;
                bms_hal_set_dsg_mos(true);
                s_parallel_mgr.slave_cmd      = 0U; /* Slave DSG+CHG OFF */
                s_parallel_mgr.slave_sub_code = 0x83U;
                if (!s_parallel_mgr.peer_chg_mos_on && !s_parallel_mgr.peer_dsg_mos_on) {
                    s_parallel_mgr.chg_handover_sub = 1U;
                }
            }
        } else if (s_parallel_mgr.chg_handover_sub == 1U) {
            /* FUN_0800c614: Master closes DSG + CHG MOS while Slave stays isolated */
            if (!master_blocked) {
                ctx->switches.dsg_mos_on = true;
                ctx->switches.chg_mos_on = true;
                bms_hal_set_dsg_mos(true);
                bms_hal_set_chg_mos(true);
            }
            s_parallel_mgr.slave_cmd      = 0U;
            s_parallel_mgr.slave_sub_code = 0x84U;
        }

        s_parallel_mgr.active_pack_id = BMS_CAN_MASTER_SID;
        ctx->active_power_battery     = 1U;
        bms_parallel_send_master_cmd(ctx, 0x48U, s_parallel_mgr.slave_cmd, s_parallel_mgr.slave_sub_code);

        /* Switch Master -> Slave when Master finishes/blocks and Slave can charge (lines 12040-12046, 12099-12105) */
        if (master_blocked && s_parallel_mgr.peer_chg_allowed) {
            s_parallel_mgr.chg_active_pack  = 2U;
            s_parallel_mgr.chg_handover_sub = 0U;
        }
        return;
    }

    /* Case 2: Slave (Battery 2) charging active (lines 12049-12098) */
    if (s_parallel_mgr.chg_active_pack == 2U) {
        if (s_parallel_mgr.chg_handover_sub == 0U) {
            ctx->switches.chg_mos_on = false;
            bms_hal_set_chg_mos(false);
            s_parallel_mgr.slave_cmd      = 4U; /* Slave CHG OFF */
            s_parallel_mgr.slave_sub_code = 0x85U;
            if (!ctx->switches.chg_mos_on && !s_parallel_mgr.peer_chg_mos_on) {
                s_parallel_mgr.slave_cmd      = 6U; /* Slave clear UVP + DSG ON */
                s_parallel_mgr.slave_sub_code = 0x86U;
                if (s_parallel_mgr.peer_dsg_mos_on) {
                    ctx->switches.dsg_mos_on = false;
                    bms_hal_set_dsg_mos(false);
                    s_parallel_mgr.chg_handover_sub = 1U;
                }
            }
        } else if (s_parallel_mgr.chg_handover_sub == 1U) {
            s_parallel_mgr.slave_cmd      = 3U; /* Slave DSG ON + CHG ON */
            s_parallel_mgr.slave_sub_code = 0x87U;
        }

        s_parallel_mgr.active_pack_id = BMS_CAN_SLAVE_SID;
        ctx->active_power_battery     = 2U;
        bms_parallel_send_master_cmd(ctx, 0x48U, s_parallel_mgr.slave_cmd, s_parallel_mgr.slave_sub_code);

        /* Switch-back 1: Slave finished/blocked and Master is healthy (lines 12076-12082) */
        if (!s_parallel_mgr.peer_chg_allowed && !master_blocked) {
            s_parallel_mgr.chg_active_pack  = 1U;
            s_parallel_mgr.chg_handover_sub = 0U;
            return;
        }

        /* Switch-back 2: Both-UVP rescue completes when Slave SOC >= 10% (lines 12083-12093) */
        if (s_parallel_mgr.peer_soc_pct >= 10U && s_parallel_mgr.uvp_rescue_flag) {
            s_parallel_mgr.chg_active_pack  = 1U;
            s_parallel_mgr.chg_handover_sub = 0U;
            s_parallel_mgr.uvp_rescue_flag  = false;
            return;
        }
    }
}

void bms_parallel_process_tick(BmsContext_t *ctx) {
    if (!ctx) return;

    if (ctx->role != BMS_ROLE_MASTER) {
        /* Slave packs respond to commands but do not initiate switches */
        return;
    }

    /* When charger is connected (CIN or CAN charger), run FUN_08011a60 charging priority */
    if (ctx->switches.cin_active || ctx->can_charger_present) {
        bms_parallel_process_charge_tick(ctx);
        return;
    }
    s_parallel_mgr.chg_mode_init = false;

    uint8_t local_soc = ctx->telemetry.soc_pct;

    switch (s_parallel_mgr.stage) {
        case PARALLEL_STAGE_MASTER_ACTIVE:
            /* Master discharges until SOC drops below 5% */
            if (local_soc <= 5 && s_parallel_mgr.peer_connected && !s_parallel_mgr.peer_in_uvp) {   //checks if another pack is in under voltage protection stage or not 
                bms_parallel_request_switch(ctx, BMS_CAN_SLAVE_SID);
                s_parallel_mgr.stage = PARALLEL_STAGE_SLAVE_ACTIVE;
            }
            break;

        case PARALLEL_STAGE_SLAVE_ACTIVE:
            /* Slave discharges until its SOC reaches 0% or UVP trips */
            if (s_parallel_mgr.peer_soc_pct == 0 || s_parallel_mgr.peer_in_uvp) {
                /* Switch back to Master to utilize the final 5% */
                bms_parallel_request_switch(ctx, BMS_CAN_MASTER_SID);
                s_parallel_mgr.stage = PARALLEL_STAGE_MASTER_REMAINDER;
            }
            break;

        case PARALLEL_STAGE_MASTER_REMAINDER:
            if (local_soc == 0 || ctx->faults.bits.cell_uvp) {
                s_parallel_mgr.stage = PARALLEL_STAGE_PACKS_DEPLETED;
            }
            break;

        default:
            break;
    }
}

bool bms_parallel_request_switch(BmsContext_t *ctx, uint8_t target_pack_id) {
    CanMessage_t msg;
    msg.id = BMS_CAN_BUILD_ID(6, ctx->can_sid, target_pack_id, CAN_CMD_CONTROL, CAN_IDX_CTRL_SWITCH_PACK);
    msg.dlc = 1;
    msg.data[0] = (target_pack_id == BMS_CAN_MASTER_SID) ? 0x01 : 0x02;

    bms_can_transmit(&msg);
    s_parallel_mgr.active_pack_id = target_pack_id;
    return true;
}

/**
 * @brief Transmit internal parallel-bus heartbeat frame (0x141DF001, FUN_0801f044)
 */
void bms_parallel_send_heartbeat(const BmsContext_t *ctx) {
    if (!ctx) return;
    CanMessage_t msg;
    memset(&msg, 0, sizeof(msg));
    msg.id  = BMS_PARALLEL_CAN_ID_HEARTBEAT;
    msg.dlc = 8;
    msg.data[0] = ctx->can_sid;
    msg.data[1] = ctx->telemetry.soc_pct;
    uint16_t pack_0_1v = (uint16_t)(ctx->telemetry.pack_voltage_mv / 100U);
    msg.data[2] = (uint8_t)(pack_0_1v & 0xFFU);
    msg.data[3] = (uint8_t)((pack_0_1v >> 8) & 0xFFU);
    msg.data[4] = ctx->faults.bits.cell_uvp ? 1U : 0U;
    msg.data[5] = (uint8_t)ctx->role;
    bms_can_transmit(&msg);
}

/**
 * @brief Process internal parallel-bus CAN frame (0x141DF001, 0x101..0x106, 0x201..0x203, FUN_08011474 / FUN_0801ca08)
 */
bool bms_parallel_process_can_rx(BmsContext_t *ctx, uint32_t can_id, const uint8_t *data, uint8_t dlc) {
    if (!ctx || !data || dlc < 4) return false;

    if (can_id == BMS_PARALLEL_CAN_ID_MASTER_CMD && ctx->can_sid == BMS_CAN_SLAVE_SID && data[0] == 0x48U) {
        /* 0x101 Master -> Slave command frame (FUN_08011474 lines 11727-11835) */
        s_parallel_mgr.peer_connected         = true;
        s_parallel_mgr.parallel_count         = 2U;
        s_parallel_mgr.last_peer_heartbeat_ms = ctx->uptime_seconds * 1000UL;
        switch (data[3]) {
            case 0U: /* DSG OFF + CHG OFF */
                ctx->switches.dsg_mos_on = false;
                bms_hal_set_dsg_mos(false);
                /* fallthrough */
            case 4U: /* CHG OFF */
                ctx->switches.chg_mos_on = false;
                bms_hal_set_chg_mos(false);
                break;
            case 1U: /* DSG ON */
                ctx->switches.dsg_mos_on = true;
                bms_hal_set_dsg_mos(true);
                break;
            case 3U: /* DSG ON + CHG ON */
                ctx->switches.dsg_mos_on = true;
                bms_hal_set_dsg_mos(true);
                /* fallthrough */
            case 2U: /* CHG ON */
                ctx->switches.chg_mos_on = true;
                bms_hal_set_chg_mos(true);
                break;
            case 5U: /* DSG OFF */
                ctx->switches.dsg_mos_on = false;
                bms_hal_set_dsg_mos(false);
                break;
            case 6U: /* CHG OFF + clear UVP latches + DSG ON */
                ctx->switches.chg_mos_on  = false;
                bms_hal_set_chg_mos(false);
                ctx->faults.bits.cell_uvp = 0U;
                ctx->faults.bits.pack_uvp = 0U;
                ctx->switches.dsg_mos_on  = true;
                bms_hal_set_dsg_mos(true);
                break;
            default:
                break;
        }
        return true;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_SLAVE_STAT && (data[0] == 0xC7U || data[0] == 0xC8U)) {
        /* 0x102 Slave status frame (FUN_0801f044 / FUN_08011474 lines 11644-11708) */
        s_parallel_mgr.peer_connected         = true;
        if (data[0] == 0xC7U) {
            s_parallel_mgr.parallel_count     = 2U;
            s_parallel_mgr.rx_handshake_mask |= 0x01U;
        } else {
            s_parallel_mgr.rx_handshake_mask |= 0x02U;
        }
        s_parallel_mgr.peer_chg_mos_on        = (data[1] & 0x01U) != 0U;
        s_parallel_mgr.peer_dsg_mos_on        = (data[1] & 0x02U) != 0U;
        s_parallel_mgr.peer_chg_allowed       = (data[1] & 0x04U) != 0U;
        s_parallel_mgr.peer_dsg_allowed       = (data[1] & 0x08U) != 0U;
        s_parallel_mgr.peer_chg_mos_fault     = (data[1] & 0x10U) != 0U;
        s_parallel_mgr.peer_dsg_mos_fault     = (data[1] & 0x20U) != 0U;
        s_parallel_mgr.peer_in_uvp            = (data[2] & 0x40U) != 0U;
        s_parallel_mgr.peer_soc_pct           = data[3];
        if (dlc >= 6U) {
            s_parallel_mgr.peer_max_temp_c    = (int16_t)data[4] - 40;
            s_parallel_mgr.peer_min_temp_c    = (int16_t)data[5] - 40;
        }
        s_parallel_mgr.last_peer_heartbeat_ms = ctx->uptime_seconds * 1000UL;
        return true;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_SLAVE_VI) {
        /* 0x103 Slave pack voltage/current frame (FUN_0801f044 / FUN_08011474 lines 11709-11725) */
        s_parallel_mgr.peer_connected         = true;
        s_parallel_mgr.rx_handshake_mask     |= 0x04U;
        s_parallel_mgr.peer_pack_voltage_mv   = (uint32_t)data[0] |
                                                ((uint32_t)data[1] << 8) |
                                                ((uint32_t)data[2] << 16) |
                                                ((uint32_t)data[3] << 24);
        s_parallel_mgr.last_peer_heartbeat_ms = ctx->uptime_seconds * 1000UL;
        return true;
    }

    if (can_id == BMS_PARALLEL_CAN_ID_HEARTBEAT ||
        (can_id >= BMS_PARALLEL_CAN_ID_SYNC_BASE && can_id <= (BMS_PARALLEL_CAN_ID_SYNC_BASE + 5U)) ||
        (can_id >= BMS_PARALLEL_CAN_ID_STATUS_BASE && can_id <= (BMS_PARALLEL_CAN_ID_STATUS_BASE + 2U))) {
        s_parallel_mgr.peer_connected       = true;
        s_parallel_mgr.peer_soc_pct         = data[1];
        s_parallel_mgr.peer_pack_voltage_mv = (uint32_t)((uint16_t)data[2] | ((uint16_t)data[3] << 8)) * 100UL;
        if (dlc >= 5) {
            s_parallel_mgr.peer_in_uvp = (data[4] != 0U);
        }
        s_parallel_mgr.last_peer_heartbeat_ms = ctx->uptime_seconds * 1000UL;
        return true;
    }
    return false;
}

const BmsParallelManager_t *bms_parallel_get_manager(void) {
    return &s_parallel_mgr;
}

void bms_parallel_set_arb_state(uint8_t state) {
    s_parallel_mgr.arb_state = state;
}

/**
 * @brief Broadcast 24-byte local serial number across Standard 11-bit CAN IDs 0x104, 0x105, 0x106
 * @note Reconstructed from FUN_0801ca08 (Flash 0x0801CA08, L20782-L20791).
 */
void bms_parallel_send_serial_frames(const char *local_sn) {
    uint8_t sn_buf[24];
    memset(sn_buf, 0, sizeof(sn_buf));
    if (local_sn) {
        size_t n = strlen(local_sn);
        if (n > sizeof(sn_buf)) {
            n = sizeof(sn_buf);
        }
        memcpy(sn_buf, local_sn, n);
    }

    const uint32_t ids[3] = {
        BMS_PARALLEL_CAN_ID_SN_0,
        BMS_PARALLEL_CAN_ID_SN_1,
        BMS_PARALLEL_CAN_ID_SN_2
    };
    for (uint8_t i = 0U; i < 3U; i++) {
        CanMessage_t msg;
        memset(&msg, 0, sizeof(msg));
        msg.id  = ids[i];
        msg.dlc = 8U;
        memcpy(msg.data, &sn_buf[i * 8U], 8U);
        bms_can_transmit(&msg);
    }
}

/**
 * @brief Transmit Slave internal parallel status (0x102) and pack V/I (0x103)
 * @note Reconstructed from FUN_0801f044 (Flash 0x0801F044, L24328-L24440).
 */
void bms_parallel_send_slave_status(const BmsContext_t *ctx, uint8_t marker) {
    if (!ctx) return;

    CanMessage_t msg102;
    memset(&msg102, 0, sizeof(msg102));
    msg102.id      = BMS_PARALLEL_CAN_ID_SLAVE_STAT;
    msg102.dlc     = 8U;
    msg102.data[0] = marker; /* 0xC7 (199) or 0xC8 (200) */

    uint8_t b1 = 0U;
    if (ctx->switches.chg_mos_on) b1 |= 0x01U;
    if (ctx->switches.dsg_mos_on) b1 |= 0x02U;
    if (!master_charge_is_blocked(ctx)) b1 |= 0x04U;
    if (!ctx->faults.bits.cell_uvp && !ctx->faults.bits.pack_uvp &&
        !ctx->faults.bits.dsg_ocp1 && !ctx->faults.bits.dsg_ocp2 &&
        !ctx->faults.bits.dsg_otp  && !ctx->faults.bits.dsg_utp &&
        !ctx->faults.bits.mos_otp) {
        b1 |= 0x08U;
    }
    msg102.data[1] = b1;

    uint8_t b2 = 0U;
    if (ctx->switches.cin_active) b2 |= 0x01U;
    if (ctx->can_charger_present) b2 |= 0x20U;
    if (ctx->faults.bits.cell_uvp || ctx->faults.bits.pack_uvp) b2 |= 0x40U;
    if (ctx->faults.bits.cell_ovp || ctx->faults.bits.pack_ovp) b2 |= 0x80U;
    msg102.data[2] = b2;

    msg102.data[3] = ctx->telemetry.soc_pct;
    msg102.data[4] = (uint8_t)(ctx->telemetry.max_temp_c + 40);
    msg102.data[5] = (uint8_t)(ctx->telemetry.min_temp_c + 40);
    bms_can_transmit(&msg102);

    CanMessage_t msg103;
    memset(&msg103, 0, sizeof(msg103));
    msg103.id  = BMS_PARALLEL_CAN_ID_SLAVE_VI;
    msg103.dlc = 8U;
    uint32_t v_mv = ctx->telemetry.pack_voltage_mv;
    int32_t  i_ma = ctx->telemetry.current_ma;
    msg103.data[0] = (uint8_t)(v_mv & 0xFFU);
    msg103.data[1] = (uint8_t)((v_mv >> 8) & 0xFFU);
    msg103.data[2] = (uint8_t)((v_mv >> 16) & 0xFFU);
    msg103.data[3] = (uint8_t)((v_mv >> 24) & 0xFFU);
    msg103.data[4] = (uint8_t)((uint32_t)i_ma & 0xFFU);
    msg103.data[5] = (uint8_t)(((uint32_t)i_ma >> 8) & 0xFFU);
    msg103.data[6] = (uint8_t)(((uint32_t)i_ma >> 16) & 0xFFU);
    msg103.data[7] = (uint8_t)(((uint32_t)i_ma >> 24) & 0xFFU);
    bms_can_transmit(&msg103);
}

/**
 * @brief Parallel arbitration & join-handshake timeout state machine
 * @note Reconstructed strictly from FUN_08010f38 (decompiled L11330-L11464):
 *       - Unassigned (can_sid == 0): sends 0x104..0x106; if peer_sn_ready:
 *           * tie (cmp == 0) -> opens CHG & DSG MOSFETs, leaves can_sid = 0.
 *           * non-tie -> after 20 ticks assigns 0x14 (Master) or 0x1D (Slave).
 *         if !peer_sn_ready -> after 20 ticks falls back to standalone Master (0x14).
 *       - Master (0x14):
 *           * state 0: 15 ticks sending 0x101 (marker 0x47, cmd 0), then state 1.
 *           * state 1: sends 0x101 (marker 0x47, slave_cmd, slave_sub_code).
 *           * state 2: up to 12 retries sending 0x101 (marker 0x48); on timeout ->
 *             state 1, master_join_failed = true, log event 0xB5.
 *       - Slave (0x1D):
 *           * state 0: 15 ticks sending 0x102 (0xC7) + 0x103, then state 1.
 *           * state 1: unconditionally sends 0x102 (0xC7) + 0x103 even if slave_join_failed.
 *           * state 2: up to 10 retries; on timeout -> state 1, slave_join_failed = true,
 *             log event 0xB7.
 */
void bms_parallel_arbitration_step(BmsContext_t *ctx, const char *local_sn,
                                   const char *peer_sn, bool peer_sn_ready) {
    if (!ctx) return;

    if (ctx->can_sid == 0U) {
        bms_parallel_send_serial_frames(local_sn);

        if (!peer_sn_ready || !local_sn || !peer_sn) {
            /* L11342-L11348: no peer serial -> after 20 ticks default to Master (0x14) */
            s_parallel_mgr.arb_init_cnt++;
            if (s_parallel_mgr.arb_init_cnt >= 20U) {
                s_parallel_mgr.arb_state    = 0U;
                s_parallel_mgr.arb_init_cnt = 0U;
                ctx->role    = BMS_ROLE_MASTER;
                ctx->can_sid = BMS_CAN_MASTER_SID;
                bms_can_init(ctx->can_sid);
            }
            return;
        }

        if (strcmp(local_sn, peer_sn) == 0) {
            /* L11350-L11361: arbitration tie (FUN_0800c108 == 2) -> MOSFETs OFF, can_sid stays 0 */
            ctx->switches.chg_mos_on = false;
            ctx->switches.dsg_mos_on = false;
            bms_hal_set_chg_mos(false);
            bms_hal_set_dsg_mos(false);
            return;
        }

        /* L11363-L11368: valid peer serial -> after 20 ticks latch Master (0x14) or Slave (0x1D) */
        s_parallel_mgr.arb_init_cnt++;
        if (s_parallel_mgr.arb_init_cnt >= 20U) {
            s_parallel_mgr.arb_state    = 0U;
            s_parallel_mgr.arb_init_cnt = 0U;
            bms_parallel_evaluate_role(ctx, local_sn, peer_sn);
        }
        return;
    }

    if (ctx->can_sid == BMS_CAN_MASTER_SID) {
        if (s_parallel_mgr.arb_state == 0U) {
            if (s_parallel_mgr.arb_init_cnt > 14U) {
                s_parallel_mgr.arb_init_cnt = 0U;
                s_parallel_mgr.arb_state    = 1U;
                return;
            }
            s_parallel_mgr.arb_init_cnt++;
            bms_parallel_send_master_cmd(ctx, 0x47U, 0U, 0U);
            return;
        }
        if (s_parallel_mgr.arb_state == 2U) {
            s_parallel_mgr.arb_init_cnt = 0U;
            if (s_parallel_mgr.master_join_retry_cnt < 12U) {
                s_parallel_mgr.master_join_retry_cnt++;
                bms_parallel_send_master_cmd(ctx, 0x48U,
                                             s_parallel_mgr.slave_cmd,
                                             s_parallel_mgr.slave_sub_code);
                s_parallel_mgr.master_join_failed = false;
                return;
            }
            /* L11401-L11409: Master join handshake timeout -> state 1, isolated, log 0xB5 */
            s_parallel_mgr.master_join_retry_cnt = 0U;
            s_parallel_mgr.arb_state             = 1U;
            s_parallel_mgr.master_join_failed    = true;
            (void)bms_storage_log_event(BMS_EVENT_PARALLEL_MASTER_TMO, ctx);
            return;
        }
        /* state == 1 (L11411-L11418) */
        bms_parallel_send_master_cmd(ctx, 0x47U,
                                     s_parallel_mgr.slave_cmd,
                                     s_parallel_mgr.slave_sub_code);
    } else if (ctx->can_sid == BMS_CAN_SLAVE_SID) {
        if (s_parallel_mgr.arb_state == 0U) {
            if (s_parallel_mgr.arb_init_cnt > 14U) {
                s_parallel_mgr.arb_init_cnt = 0U;
                s_parallel_mgr.arb_state    = 1U;
                return;
            }
            s_parallel_mgr.arb_init_cnt++;
            bms_parallel_send_slave_status(ctx, 0xC7U);
            return;
        }
        if (s_parallel_mgr.arb_state == 2U) {
            if (s_parallel_mgr.slave_join_retry_cnt < 10U) {
                s_parallel_mgr.slave_join_retry_cnt++;
                s_parallel_mgr.slave_join_failed = false;
                return;
            }
            /* L11437-L11445: Slave join handshake timeout -> state 1, isolated, log 0xB7 */
            s_parallel_mgr.slave_join_retry_cnt = 0U;
            s_parallel_mgr.arb_state            = 1U;
            s_parallel_mgr.slave_join_failed    = true;
            (void)bms_storage_log_event(BMS_EVENT_PARALLEL_SLAVE_TMO, ctx);
            return;
        }
        /* state == 1 (L11446-L11455): even when slave_join_failed == true,
         * Slave still sends 0x102 (0xC7) + 0x103 every tick. */
        bms_parallel_send_slave_status(ctx, 0xC7U);
    }
}
