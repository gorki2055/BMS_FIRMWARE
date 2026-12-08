#include "bms_modbus.h"
#include "bms_storage.h"
#include <stddef.h>

/* V3.0 @ 0x0801D5A4 (FUN_0801ca54_v30), 0x0802413C (CMD 0x28 read), 0x08024280 (CMD 0x28 write) */
uint16_t bms_modbus_dispatch_ead1(const uint8_t *rx_buf, uint16_t rx_len,
                                  uint8_t *tx_buf, uint16_t tx_max,
                                  BmsBatterySpecConfig *spec) {
    if (!rx_buf || !tx_buf || !spec || rx_len < 6U || tx_max < 26U) {
        return 0U;
    }

    if (rx_buf[0] != 0xEAU || rx_buf[1] != 0xD1U) {
        return 0U;
    }

    uint8_t cmd = rx_buf[4];

    /* Read Battery Spec Command (0x28 -> SUB_0x0802413C) */
    if (cmd == 0x28U) {
        uint16_t val_f100 = (uint16_t)(spec->spec_float * 100.0f + 0.5f);
        uint16_t val_u16  = (uint16_t)(spec->spec_u16 * 100U);
        uint16_t val_a    = (uint16_t)(((spec->param_a > V30_SPEC_U8_MAX) ? V30_SPEC_U8_MAX : spec->param_a) * 100U);
        uint16_t val_b    = (uint16_t)(((spec->param_b > V30_SPEC_U8_MAX) ? V30_SPEC_U8_MAX : spec->param_b) * 100U);

        for (uint16_t i = 0U; i < 24U; i++) {
            tx_buf[i] = 0U;
        }
        tx_buf[0]  = 0xEAU;
        tx_buf[1]  = 0xD1U;
        tx_buf[2]  = 0x01U;
        tx_buf[3]  = 0x1AU;
        tx_buf[4]  = 0xFFU;
        tx_buf[5]  = 0x28U;
        tx_buf[6]  = (uint8_t)(val_f100 >> 8);
        tx_buf[7]  = (uint8_t)(val_f100 & 0xFFU);
        tx_buf[8]  = (uint8_t)(val_u16 >> 8);
        tx_buf[9]  = (uint8_t)(val_u16 & 0xFFU);
        tx_buf[10] = (uint8_t)(val_a >> 8);
        tx_buf[11] = (uint8_t)(val_a & 0xFFU);
        tx_buf[12] = (uint8_t)(val_b >> 8);
        tx_buf[13] = (uint8_t)(val_b & 0xFFU);
        return 24U;
    }

    /* Write Battery Spec Command (0xFF 0x12 -> SUB_0x08024280) */
    if (cmd == 0xFFU && rx_buf[5] == 0x12U && rx_len >= 14U) {
        uint16_t raw_f100 = (uint16_t)(((uint16_t)rx_buf[6] << 8) | rx_buf[7]);
        uint16_t raw_u16  = (uint16_t)((((uint16_t)rx_buf[8] << 8) | rx_buf[9]) / 100U);
        uint16_t raw_a    = (uint16_t)((((uint16_t)rx_buf[10] << 8) | rx_buf[11]) / 100U);
        uint16_t raw_b    = (uint16_t)((((uint16_t)rx_buf[12] << 8) | rx_buf[13]) / 100U);

        if (raw_a > V30_SPEC_U8_MAX) {
            raw_a = V30_SPEC_U8_MAX;
        }
        if (raw_b > V30_SPEC_U8_MAX) {
            raw_b = V30_SPEC_U8_MAX;
        }

        spec->spec_float = (float)raw_f100 / 100.0f;
        spec->spec_u16   = raw_u16;
        spec->param_a    = (uint8_t)raw_a;
        spec->param_b    = (uint8_t)raw_b;

        bms_spec_config_save(spec);

        tx_buf[0] = 0xEAU;
        tx_buf[1] = 0xD1U;
        tx_buf[4] = 0xFFU;
        tx_buf[5] = 0xFFU;
        return 6U;
    }

    return 0U;
}
