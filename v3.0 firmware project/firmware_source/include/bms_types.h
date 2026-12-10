#ifndef BMS_TYPES_H
#define BMS_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_config.h"

/* Black-box event & protection fault codes observed in V3.0 disassembly */
typedef enum {
    BMS_EVT_NONE                  = 0x00,
    BMS_EVT_REMOTE_SHUTDOWN       = 0x02, /* 0x08017FBC */
    BMS_EVT_SEC_DSG_UT_TRIP       = 0x08, /* SUB_0x08023F9C */
    BMS_EVT_SEC_CHG_UT_TRIP       = 0x09, /* SUB_0x08023E10 */
    BMS_EVT_SEC_DSG_OT_TRIP       = 0x0A,
    BMS_EVT_SEC_CHG_OT_TRIP       = 0x0B,
    BMS_EVT_SEC_CHG_UT_LATCH      = 0x0F,
    BMS_EVT_SEC_DSG_UT_LATCH      = 0x10,
    BMS_EVT_SEC_CHG_OT_LATCH      = 0x11,
    BMS_EVT_SEC_DSG_OT_LATCH      = 0x12,
    BMS_EVT_AFE_FAULT_1E          = 0x1E, /* FUN_0800f670_v30 */
    BMS_EVT_AFE_FAULT_1F          = 0x1F,
    BMS_EVT_AFE_FAULT_20          = 0x20,
    BMS_EVT_AFE_FAULT_22          = 0x22,
    BMS_EVT_CELL_IMBALANCE        = 0x25,
    BMS_EVT_REMOTE_RESET          = 0x64, /* 0x08017FBC bit 0 */
    BMS_EVT_PARALLEL_MASTER_TMO   = 0xB5, /* 0x0801132C (FUN_08010f38_v30) */
    BMS_EVT_PARALLEL_SLAVE_TMO    = 0xB7, /* 0x080113D4 (FUN_08010f38_v30) */
    BMS_EVT_REMOTE_SHUT_B5        = 0xBE, /* 0x08017FBC bit 5 */
    BMS_EVT_REMOTE_SHUT_B4        = 0xC0, /* 0x08017FBC bit 4 */
    BMS_EVT_TEMP_JUMP_NTC         = 0xD3, /* 0x08011694 */
    BMS_EVT_RAPID_CELL_VDROP      = 0xD4, /* 0x08011694 */
    BMS_EVT_THERMAL_RUNAWAY_CUT   = 0xD5, /* 0x08011694 */
    BMS_EVT_HW_PIN_PB12_FAULT     = 0xFA, /* SUB_0x08017AD8 */
    BMS_EVT_HW_PIN_PB13_FAULT     = 0xFB  /* SUB_0x08017AD8 */
} BmsEventCode;

typedef struct {
    float    cell_ovp_trip_v;
    float    cell_ovp_rel_v;
    uint16_t cell_ovp_delay_ms;
    uint16_t cell_ovp_rel_delay_ms;
    float    cell_uvp_trip_v;
    float    cell_uvp_rel_v;
    uint16_t cell_uvp_delay_ms;
    uint16_t cell_uvp_rel_delay_ms;
    int16_t  dsg_ot_trip_c;
    int16_t  dsg_ot_rel_c;
    int16_t  dsg_ut_trip_c;
    int16_t  dsg_ut_rel_c;
    int16_t  chg_ot_trip_c;
    int16_t  chg_ot_rel_c;
    int16_t  chg_ut_trip_c;
    int16_t  chg_ut_rel_c;
    float    balance_start_v;
    float    balance_delta_v;
    uint16_t chg_ocp_trip_a;
    uint16_t chg_ocp_delay_ms;
    uint16_t dsg_ocp_trip_a;
    uint16_t dsg_ocp_delay_ms;
    uint8_t  afe_scd_lvl;
    uint8_t  afe_scd_dly_code;
    float    pack_ovp_trip_v;
    float    pack_ovp_rel_v;
    float    pack_uvp_trip_v;
    float    pack_uvp_rel_v;
    uint16_t cell_sleep_uvp_mv;
    float    full_charge_pack_v;
    float    full_charge_tail_a;
} BmsDecodedDefaults;

/* 0x200206E0: Battery Spec Config struct */
typedef struct {
    uint8_t  mode_flag;    /* +0x02 */
    uint8_t  param_a;      /* +0x03 (default 5, <= 100, EEPROM 0x52) */
    uint8_t  param_b;      /* +0x04 (default 10, <= 100, EEPROM 0x54) */
    uint16_t spec_u16;     /* +0x06 (default 1, EEPROM 0x50) */
    float    spec_float;   /* +0x20 (default 0.1f, EEPROM 0x4E, *100 UART) */
} BmsBatterySpecConfig;

/* 0x20020890: Filtered temperature range */
typedef struct {
    int32_t min_temp_c;    /* 0x2002089C */
    int32_t max_temp_c;    /* 0x200208A0 */
    uint8_t valid_count;
    bool    all_invalid;
} BmsFilteredTemp;

/* Core Protection Flags + Debounce Counters */
typedef struct {
    uint8_t cell_ovp;
    uint8_t pack_ovp;
    uint8_t cell_uvp;
    uint8_t pack_uvp;
    uint8_t chg_ot;
    uint8_t chg_ut;
    uint8_t dsg_ot;
    uint8_t dsg_ut;
    uint8_t cell_imbalance;
    uint8_t temp_diff;
    uint8_t cell_dead_uvp;
    uint8_t mos_ot;

    uint8_t db_cell_ovp_trip;
    uint8_t db_cell_ovp_rel;
    uint8_t db_cell_uvp_trip;
    uint8_t db_cell_uvp_rel;
    uint8_t db_pack_ovp_trip;
    uint8_t db_pack_ovp_rel;
    uint8_t db_pack_uvp_trip;
    uint8_t db_pack_uvp_rel;
    uint8_t db_chg_ot_trip;
    uint8_t db_chg_ot_rel;
    uint8_t db_chg_ut_trip;
    uint8_t db_chg_ut_rel;
    uint8_t db_dsg_ot_trip;
    uint8_t db_dsg_ot_rel;
    uint8_t db_dsg_ut_trip;
    uint8_t db_dsg_ut_rel;
    uint8_t db_imbalance_trip;
    uint8_t db_imbalance_rel;
    uint8_t db_dead_trip;
    uint8_t db_dead_rel;
    uint8_t db_mos_ot_trip;
    uint8_t db_mos_ot_rel;
} BmsProtectionState;

/* Secondary CHG/DSG Temp Guard State (SUB_0x08023E10 / SUB_0x08023F9C) */
typedef struct {
    bool chg_ot_active;
    bool chg_ut_active;
    bool dsg_ot_active;
    bool dsg_ut_active;
} BmsSecondaryTempGuard;

/* Thermal-Jump & Cell Voltage-Drop State (0x08011694..0x08011C4C) */
typedef struct {
    uint8_t  startup_ticks;
    uint8_t  win_idx_a;
    uint8_t  win_count_a;
    uint8_t  win_idx_b;
    uint8_t  win_count_b;
    uint8_t  vwin_idx;
    uint8_t  vwin_count;
    int32_t  temp_win_a[BMS_NTC_COUNT][V30_TEMP_WIN_SAMPLES]; /* 0x20020C00 */
    int32_t  temp_win_b[BMS_NTC_COUNT][V30_TEMP_WIN_SAMPLES]; /* 0x20020CA0 */
    float    cell_v_win[BMS_CELL_COUNT][V30_VOLT_WIN_SAMPLES]; /* 0x20020D40 */
    uint16_t d3_latch_ticks;
    bool     d3_active;
    bool     d4_tripped;
    bool     d5_tripped;
} BmsThermalVdropState;

/* Hardware Fault Pin State (SUB_0x08017AD8 -> GPIOB PB12/PB13) */
typedef struct {
    uint8_t pb12_cnt;
    uint8_t pb13_cnt;
    bool    pb12_fault;
    bool    pb13_fault;
    bool    pb12_logged;
    bool    pb13_logged;
} BmsHwPinFaultState;

/* FET & Telemetry Runtime Snapshot */
typedef struct {
    float    cell_v[BMS_CELL_COUNT];
    float    max_cell_v;
    float    min_cell_v;
    float    avg_cell_v;
    float    pack_v;
    float    pack_current_a; /* + charging, - discharging */
    int32_t  raw_ntc_c[BMS_NTC_COUNT];
    int32_t  raw_bank_b_c[BMS_NTC_COUNT];
    int16_t  mos_temp_c;

    float    actual_cap_mah;
    uint32_t design_cap_mah;
    uint8_t  soc_pct;
    uint8_t  soh_pct;

    bool     chg_fet_closed;
    bool     dsg_fet_closed;
    bool     chg_fet_inhibit_latched;
    bool     hw_fault_monitor_en;
    bool     chg_mode_active;       /* 0x20020662: CIN hardware charger detect */
    bool     can_charger_present;   /* 0x20020714: CAN charger connected */
    bool     chg_full_lock;         /* 0x200208E0: Full-charge / charge-stop lock */
    bool     chg_inhibit;           /* 0x20020716: Charge prohibit flag */
    bool     sec_chg_guard_block;   /* 0x2002083A: V3.0 secondary charge guard block */
    bool     chg_mos_fault;         /* 0x200215A0+0x44: Master CHG MOS fault */
    bool     dsg_mos_fault;         /* 0x200215A0+0x45: Master DSG MOS fault */
    bool     dsg_inhibit_flag;      /* [0x2002053E + 0x10] */
    uint8_t  remote_ctrl_flags;     /* [0x2002053E + 0x08] */
    uint8_t  comm_mode_state;       /* [0x20020543] */
    uint8_t  comm_mode_ticks;       /* [0x20020660 + 0x36] */
    uint8_t  parallel_sid;          /* 0x14 Master / 0x1D Slave */
} BmsRuntimeState;

#endif /* BMS_TYPES_H */
