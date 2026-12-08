#ifndef BMS_MODBUS_H
#define BMS_MODBUS_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"

/* V3.0 @ 0x0801D5A4 (FUN_0801ca54_v30), 0x0802413C & 0x08024280 (CMD 0x28 R/W) */
uint16_t bms_modbus_dispatch_ead1(const uint8_t *rx_buf, uint16_t rx_len,
                                  uint8_t *tx_buf, uint16_t tx_max,
                                  BmsBatterySpecConfig *spec);

#endif /* BMS_MODBUS_H */
