#ifndef BMS_CAN_H
#define BMS_CAN_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"
#include "bms_parallel.h"

#define BMS_CAN_ID_J1939_CHARGER 0x1806E5F4UL

typedef struct {
    uint32_t std_or_ext_id;
    bool     is_ext;
    uint8_t  dlc;
    uint8_t  data[8];
} BmsCanFrame;

/* V3.0 @ 0x0801FC54 (FUN_0801f044_v30): Pack telemetry CAN frame using filtered min/max temp */
void bms_can_build_status_frame(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                                const BmsBatterySpecConfig *spec, BmsCanFrame *out_frame);

/* V3.0 @ 0x080203EC (FUN_0801f77c_v30): Handle CAN RX & OTA CMD 0x1A on ID 0x28A */
bool bms_can_process_rx(const BmsCanFrame *rx, BmsRuntimeState *rt);

/* V3.0 @ 0x0801B318 (FUN_0801a848_v30): Dual-pack J1939 external charger delegation (0x1806E5F4)
 * Returns false when TX is suppressed (e.g. no charger active, or Slave with parallel_count >= 2).
 */
bool bms_can_build_j1939_charger_frame(const BmsRuntimeState *rt, const BmsProtectionState *prot,
                                       const BmsFilteredTemp *ft, const BmsParallelChargeCtx *pc,
                                       const BmsDecodedDefaults *def, BmsCanFrame *out_frame);

#endif /* BMS_CAN_H */
