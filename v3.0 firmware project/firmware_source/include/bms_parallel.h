#ifndef BMS_PARALLEL_H
#define BMS_PARALLEL_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"

/* Internal Parallel Bus Standard 11-bit CAN IDs (FUN_08011474_v30 @ 0x08011C4C) */
#define BMS_PARALLEL_CAN_ID_MASTER_CMD  0x00000101UL /* Master -> Slave command (0x47/0x48) */
#define BMS_PARALLEL_CAN_ID_SLAVE_STAT  0x00000102UL /* Slave -> Master status (0xC7/0xC8) */
#define BMS_PARALLEL_CAN_ID_SLAVE_VI    0x00000103UL /* Slave -> Master voltage/current */
#define BMS_PARALLEL_CAN_ID_SN_0        0x00000104UL /* Serial number bytes 0..7 (FUN_0801ca08_v30) */
#define BMS_PARALLEL_CAN_ID_SN_1        0x00000105UL /* Serial number bytes 8..15 (FUN_0801ca08_v30) */
#define BMS_PARALLEL_CAN_ID_SN_2        0x00000106UL /* Serial number bytes 16..23 (FUN_0801ca08_v30) */

/* Return bitmask from bms_parallel_v30_arb_step() */
#define BMS_PARALLEL_TX_NONE            0x00U
#define BMS_PARALLEL_TX_SN_104_106      0x01U
#define BMS_PARALLEL_TX_CMD_101         0x02U
#define BMS_PARALLEL_TX_SLAVE_102_103   0x04U

/* Legacy simplified voltage-delta stub (kept for backward compatibility) */
typedef struct {
    uint8_t pack_sid;        /* 0x14 Master / 0x1D Slave */
    bool    is_master;
    bool    peer_online;
    float   self_pack_v;
    float   peer_pack_v;
    bool    allow_chg_join;
    bool    allow_dsg_join;
} BmsParallelState;

/* Raw V3.0 dual-pack charging priority & isolation handover state
 * (FUN_08011a60_v30 @ 0x08012248, FUN_08011474_v30 @ 0x08011C4C)
 */
typedef struct {
    uint8_t  parallel_count;        /* 0x20020665: 1 = single, 2 = dual parallel confirmed */
    uint8_t  rx_handshake_mask;     /* 0x200206A9: bit0=0x102(0xC7), bit1=0x102(0xC8), bit2=0x103 (>=7 ready) */
    bool     chg_mode_init;         /* p+0x2A: charging priority mode initialized */
    uint8_t  chg_active_pack;       /* p+0x0A: 0=init, 1=Master (Bat1), 2=Slave (Bat2) */
    uint8_t  chg_handover_sub;      /* p+0x2E: 0=isolation handover, 1=steady-state charging */
    bool     master_to_slave_flag;  /* p+0x2F: V3.0 one-shot Master->Slave switch at spec.param_b (10% SOC) */
    bool     slave_uvp_rescue_flag; /* p+0x30: V3.0 Slave UVP rescue flag (switch to Master at >=10% SOC) */
    uint8_t  slave_cmd;             /* p+0x0C: command byte sent to Slave in 0x101 byte 3 */
    uint8_t  slave_sub_code;        /* p+0x0D: sub-step code sent in 0x101 byte 4 (0x80..0x87) */

    /* Decoded Slave telemetry from CAN 0x102 / 0x103 (FUN_08011474_v30) */
    bool     peer_chg_mos_on;       /* 0x200206A3: 0x102 byte 1 bit 0 */
    bool     peer_dsg_mos_on;       /* 0x200206A2: 0x102 byte 1 bit 1 */
    bool     peer_chg_allowed;      /* 0x200206A0: 0x102 byte 1 bit 2 */
    bool     peer_dsg_allowed;      /* 0x200206A1: 0x102 byte 1 bit 3 */
    bool     peer_chg_mos_fault;    /* 0x200206A4: 0x102 byte 1 bit 4 */
    bool     peer_dsg_mos_fault;    /* 0x200206A5: 0x102 byte 1 bit 5 */
    bool     peer_in_uvp;           /* 0x200206A8: 0x102 byte 2 bit 6 */
    uint8_t  peer_soc_pct;          /* 0x200206A6: 0x102 byte 3 */
    int32_t  peer_max_temp_c;       /* 0x200206B8: 0x102 byte 4 - 40 */
    int32_t  peer_min_temp_c;       /* 0x200206BC: 0x102 byte 5 - 40 */
    uint32_t peer_pack_mv;          /* 0x103 bytes 0..3 */

    /* Arbitration & handshake timeout state (FUN_08010f38_v30 @ 0x08011190..0x080113E0) */
    uint8_t  arb_state;             /* r4+0x05: 0=init burst, 1=steady, 2=join handshake */
    uint8_t  arb_init_cnt;          /* r4+0x06: 0..15 init burst / 0..20 arb fallback */
    uint8_t  master_join_retry_cnt; /* r4+0x07: 0..12 retries -> event 0xB5 */
    uint8_t  slave_join_retry_cnt;  /* r4+0x08: 0..10 retries -> event 0xB7 */
    bool     master_join_failed;    /* r4+0x25: Master join handshake timed out */
    bool     slave_join_failed;     /* r4+0x27: Slave join handshake timed out (isolated) */
} BmsParallelChargeCtx;

void bms_parallel_arbitrate(const BmsBatterySpecConfig *spec, BmsParallelState *ps);
void bms_parallel_v30_init(BmsParallelChargeCtx *pc);
uint8_t bms_parallel_v30_eval_role(const uint8_t local_sn[24], const uint8_t peer_sn[24],
                                   bool peer_sn_ready);
void bms_parallel_v30_pack_serial_frames(const uint8_t local_sn[24],
                                         uint8_t out_104[8], uint8_t out_105[8],
                                         uint8_t out_106[8]);
void bms_parallel_v30_pack_slave_status(const BmsRuntimeState *rt,
                                        const BmsProtectionState *prot,
                                        const BmsFilteredTemp *ft, uint8_t marker,
                                        uint8_t out_102[8], uint8_t out_103[8]);
uint8_t bms_parallel_v30_arb_step(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                  const BmsProtectionState *prot, const BmsFilteredTemp *ft,
                                  const uint8_t local_sn[24], const uint8_t peer_sn[24],
                                  bool peer_sn_ready,
                                  uint8_t out_frame_a[8], uint8_t out_frame_b[8]);
bool bms_parallel_v30_process_can_rx(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                     BmsProtectionState *prot, uint32_t can_id,
                                     const uint8_t *data, uint8_t dlc);
bool bms_parallel_v30_charge_step(BmsParallelChargeCtx *pc, BmsRuntimeState *rt,
                                  BmsProtectionState *prot, const BmsBatterySpecConfig *spec,
                                  uint8_t out_cmd_101[8]);

#endif /* BMS_PARALLEL_H */
