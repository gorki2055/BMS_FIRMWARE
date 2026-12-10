/**
 * @file bms_parallel.h
 * @brief Multi-Pack Dual Battery Parallel Arbitration & Switching Logic
 * @note Implements 5% switching strategy and Master/Slave negotiation
 */

#ifndef __BMS_PARALLEL_H__
#define __BMS_PARALLEL_H__

#include "bms_types.h"
#include <stdbool.h>
#include <stdint.h>

/* Dual-Pack Discharge Switching Stage */
typedef enum {
  PARALLEL_STAGE_MASTER_ACTIVE = 0,  /**< Master discharges down to 5% */
  PARALLEL_STAGE_SWITCHING_TO_SLAVE, /**< Handshake and transition to Slave */
  PARALLEL_STAGE_SLAVE_ACTIVE, /**< Slave discharges from 100% down to 0% */
  PARALLEL_STAGE_SWITCHING_TO_MASTER, /**< Handshake back to Master */
  PARALLEL_STAGE_MASTER_REMAINDER,    /**< Master exhausts final 5% */
  PARALLEL_STAGE_PACKS_DEPLETED       /**< Both packs empty (shutdown) */
} ParallelStage_t;

/* Parallel Management Context */
typedef struct {
  ParallelStage_t stage;
  uint8_t active_pack_id;        /**< 0x14 (Master) or 0x1D (Slave) */
  uint8_t peer_soc_pct;          /**< Remote pack SOC */
  uint32_t peer_pack_voltage_mv; /**< Remote pack voltage */
  bool peer_connected;           /**< Heartbeat received from second pack */
  bool peer_in_uvp; /**< Remote pack in under-voltage protection (0x200206B4) */
  uint32_t last_peer_heartbeat_ms;

  /* Raw binary dual-pack charging priority & link state (FUN_08011a60 /
   * FUN_08011474) */
  uint8_t parallel_count;    /**< 0x20020673: 1 = single pack, 2 = dual parallel
                                confirmed */
  uint8_t rx_handshake_mask; /**< 0x200206B5: bit0=0x102(0xC7),
                                bit1=0x102(0xC8), bit2=0x103 (>=7 ready) */
  bool
      chg_mode_init; /**< 0x2002066E+0x2A: charging priority mode initialized */
  uint8_t chg_active_pack;  /**< 0x20020678: 0=init, 1=Master (Bat1), 2=Slave
                               (Bat2) */
  uint8_t chg_handover_sub; /**< 0x2002066E+0x2E: 0=MOSFET isolation handover,
                               1=active charging */
  bool uvp_rescue_flag; /**< 0x2002066E+0x2F: Both-UVP rescue flag (charge Slave
                           to >=10% then Master) */
  uint8_t slave_cmd; /**< 0x2002066E+0x0C: Command byte sent to Slave in 0x101
                        byte 3 */
  uint8_t slave_sub_code; /**< 0x2002066E+0x0D: Sub-step code sent to Slave in
                             0x101 byte 4 (0x80..0x87) */

  /* Slave telemetry decoded from 0x102 (FUN_08011474 @ 0x08011474) */
  bool peer_chg_mos_on;    /**< 0x200206AF: 0x102 byte 1 bit 0 */
  bool peer_dsg_mos_on;    /**< 0x200206AE: 0x102 byte 1 bit 1 */
  bool peer_chg_allowed;   /**< 0x200206AC: 0x102 byte 1 bit 2 */
  bool peer_dsg_allowed;   /**< 0x200206AD: 0x102 byte 1 bit 3 */
  bool peer_chg_mos_fault; /**< 0x200206B0: 0x102 byte 1 bit 4 */
  bool peer_dsg_mos_fault; /**< 0x200206B1: 0x102 byte 1 bit 5 */
  int16_t peer_max_temp_c; /**< 0x200206C4: 0x102 byte 4 - 40 */
  int16_t peer_min_temp_c; /**< 0x200206C8: 0x102 byte 5 - 40 */

  /* Arbitration & handshake timeout state (FUN_08010f38 @ L11330-L11464) */
  uint8_t arb_state;             /**< iVar1+0x05: 0=init burst, 1=steady, 2=join handshake */
  uint8_t arb_init_cnt;          /**< iVar1+0x06: 0..15 init burst / 0..20 arb fallback */
  uint8_t master_join_retry_cnt; /**< iVar1+0x07: 0..12 retries -> event 0xB5 */
  uint8_t slave_join_retry_cnt;  /**< iVar1+0x08: 0..10 retries -> event 0xB7 */
  bool master_join_failed;       /**< iVar1+0x25: Master join handshake timed out */
  bool slave_join_failed;        /**< iVar1+0x27: Slave join handshake timed out (isolated) */
} BmsParallelManager_t;

/* Internal Multi-Pack Parallel Bus Frame IDs (reconstructed from FUN_0801ca08 /
 * FUN_0801f044) */
#define BMS_PARALLEL_CAN_ID_HEARTBEAT 0x141DF001UL
#define BMS_PARALLEL_CAN_ID_SYNC_BASE                                          \
  0x00000101UL /* 0x101..0x106 Master->Slave sync */
#define BMS_PARALLEL_CAN_ID_STATUS_BASE                                        \
  0x00000201UL /* 0x201..0x203 Slave->Master status */
#define BMS_PARALLEL_CAN_ID_MASTER_CMD                                         \
  0x00000101UL /* Master -> Slave command (FUN_08011868) */
#define BMS_PARALLEL_CAN_ID_SLAVE_STAT                                         \
  0x00000102UL /* Slave -> Master status (FUN_0801f044) */
#define BMS_PARALLEL_CAN_ID_SLAVE_VI                                           \
  0x00000103UL /* Slave -> Master voltage/current (FUN_0801f044) */
#define BMS_PARALLEL_CAN_ID_SN_0                                               \
  0x00000104UL /* Serial number bytes 0..7 (FUN_0801ca08) */
#define BMS_PARALLEL_CAN_ID_SN_1                                               \
  0x00000105UL /* Serial number bytes 8..15 (FUN_0801ca08) */
#define BMS_PARALLEL_CAN_ID_SN_2                                               \
  0x00000106UL /* Serial number bytes 16..23 (FUN_0801ca08) */

/* Function Prototypes */
void bms_parallel_init(BmsContext_t *ctx);
void bms_parallel_evaluate_role(BmsContext_t *ctx, const char *local_sn,
                                const char *peer_sn);
void bms_parallel_send_serial_frames(const char *local_sn);
void bms_parallel_send_slave_status(const BmsContext_t *ctx, uint8_t marker);
void bms_parallel_arbitration_step(BmsContext_t *ctx, const char *local_sn,
                                   const char *peer_sn, bool peer_sn_ready);
void bms_parallel_set_arb_state(uint8_t state);
void bms_parallel_process_tick(BmsContext_t *ctx);
void bms_parallel_process_charge_tick(BmsContext_t *ctx);
bool bms_parallel_request_switch(BmsContext_t *ctx, uint8_t target_pack_id);
void bms_parallel_send_master_cmd(const BmsContext_t *ctx, uint8_t marker,
                                  uint8_t cmd, uint8_t sub_code);
void bms_parallel_send_heartbeat(const BmsContext_t *ctx);
bool bms_parallel_process_can_rx(BmsContext_t *ctx, uint32_t can_id,
                                 const uint8_t *data, uint8_t dlc);
const BmsParallelManager_t *bms_parallel_get_manager(void);

#endif /* __BMS_PARALLEL_H__ */
