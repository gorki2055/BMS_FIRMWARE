#ifndef BMS_PARALLEL_H
#define BMS_PARALLEL_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"

/* V3.0 @ 0x08012248 (FUN_08011a60_v30), 0x0801B318 (FUN_0801a848_v30) */
typedef struct {
    uint8_t pack_sid;        /* 0x14 Master / 0x1D Slave */
    bool    is_master;
    bool    peer_online;
    float   self_pack_v;
    float   peer_pack_v;
    bool    allow_chg_join;
    bool    allow_dsg_join;
} BmsParallelState;

void bms_parallel_arbitrate(const BmsBatterySpecConfig *spec, BmsParallelState *ps);

#endif /* BMS_PARALLEL_H */
