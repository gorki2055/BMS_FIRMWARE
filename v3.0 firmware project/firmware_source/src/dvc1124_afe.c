#include "dvc1124_afe.h"
#include "bms_storage.h"
#include "bms_hal.h"

/* V3.0 @ 0x08023C9A (FUN_08022fa2_v30): CRC8 poly 0x07 MSB-first */
uint8_t dvc1124_crc8(const uint8_t *data, uint32_t len) {
    uint8_t crc = 0U;
    for (uint32_t i = 0U; i < len; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; bit++) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8_t)((crc << 1) ^ 0x07U);
            } else {
                crc = (uint8_t)(crc << 1);
            }
        }
    }
    return crc;
}

/* V3.0 @ 0x0800F8F4 (FUN_0800f670_v30): AFE fault bit parser -> events 0x1E..0x22 */
void dvc1124_parse_faults(uint32_t afe_status_flags, bool flag_a83, bool flag_ac0) {
    if (!flag_a83 && !flag_ac0 && afe_status_flags == 0U) {
        return;
    }
    if ((afe_status_flags & (1U << 0)) != 0U) {
        bms_event_log_record(0U, BMS_EVT_AFE_FAULT_1E);
    }
    if ((afe_status_flags & (1U << 1)) != 0U) {
        bms_event_log_record(0U, BMS_EVT_AFE_FAULT_1F);
    }
    if ((afe_status_flags & (1U << 2)) != 0U) {
        bms_event_log_record(0U, BMS_EVT_AFE_FAULT_20);
    }
    if ((afe_status_flags & (1U << 3)) != 0U || flag_ac0) {
        bms_event_log_record(0U, BMS_EVT_AFE_FAULT_22);
    }
}

void dvc1124_set_chg_fet(bool enable, bool *chg_fet_out) {
    if (chg_fet_out) {
        *chg_fet_out = enable;
    }
}

void dvc1124_set_dsg_fet(bool enable, bool *dsg_fet_out) {
    if (dsg_fet_out) {
        *dsg_fet_out = enable;
    }
}

/* V3.0 @ 0x0800BB5C (FUN_0800b8dc_v30): Cell passive balancing w/ 20.0f high-current/volt gate */
uint32_t dvc1124_update_balancing(const float cell_v[BMS_CELL_COUNT], float min_cell_v,
                                  float pack_current_a, bool chg_or_idle,
                                  float bal_start_v, float bal_delta_v) {
    if (!cell_v || !chg_or_idle) {
        return 0U;
    }
    /* V3.0 added condition referencing 0x20020A88 = 20.0f */
    if (pack_current_a > V30_BAL_HV_COND_DEFAULT || pack_current_a < -V30_BAL_HV_COND_DEFAULT) {
        return 0U;
    }

    uint32_t mask = 0U;
    for (uint32_t i = 0U; i < BMS_CELL_COUNT; i++) {
        if (cell_v[i] >= bal_start_v && (cell_v[i] - min_cell_v) >= bal_delta_v) {
            mask |= (1U << i);
        }
    }
    return mask;
}

/* V3.0 @ 0x080177B4 (FUN_08016e44_v30) */
void dvc1124_enter_shutdown(void) {
#ifdef HOST_TEST
    bms_hal_test_set_afe_shutdown_called();
#endif
}
