/**
 * @file bms_types.h
 * @brief Core Data Types for 21S BMS Firmware
 */

#ifndef __BMS_TYPES_H__
#define __BMS_TYPES_H__

#include <stdint.h>
#include <stdbool.h>
#include "bms_config.h"

/* Operational States */
typedef enum {
    BMS_STATE_INIT = 0,
    BMS_STATE_STANDBY,
    BMS_STATE_PRECHARGE,    /* Timed pre-charge sequence (FUN_0801647c) */
    BMS_STATE_DISCHARGE,
    BMS_STATE_CHARGE,
    BMS_STATE_BALANCING,
    BMS_STATE_FAULT,
    BMS_STATE_SLEEP
} BmsState_t;

/* Multi-pack Dual Role */
typedef enum {
    BMS_ROLE_STANDALONE = 0,
    BMS_ROLE_MASTER,        /* ID 0x14 */
    BMS_ROLE_SLAVE          /* ID 0x1D */
} BmsRole_t;

/* Fault and Protection Flags */
typedef union {
    uint32_t all;
    struct {
        uint32_t cell_ovp      : 1;  /* Cell Over-Voltage Protection */
        uint32_t cell_uvp      : 1;  /* Cell Under-Voltage Protection */
        uint32_t pack_ovp      : 1;  /* Total Pack Over-Voltage */
        uint32_t pack_uvp      : 1;  /* Total Pack Under-Voltage */
        uint32_t chg_ocp       : 1;  /* Charge Over-Current */
        uint32_t dsg_ocp1      : 1;  /* Discharge Over-Current Level 1 */
        uint32_t dsg_ocp2      : 1;  /* Discharge Over-Current Level 2 / Short */
        uint32_t chg_otp       : 1;  /* Charge Over-Temperature */
        uint32_t chg_utp       : 1;  /* Charge Under-Temperature */
        uint32_t dsg_otp       : 1;  /* Discharge Over-Temperature */
        uint32_t dsg_utp       : 1;  /* Discharge Under-Temperature */
        uint32_t mos_otp       : 1;  /* Power MOSFET Over-Temperature */
        uint32_t afe_comm_fail : 1;  /* DVC1124 I2C communication error */
        uint32_t cell_unbalance: 1;  /* Excessive voltage divergence */
        uint32_t aux_overload  : 1;  /* ACC auxiliary path current > 2A */
        uint32_t precharge_fail: 1;  /* Pre-charge bus rise timeout (Fault 0xBE, FUN_0801647c) */
        uint32_t reserved      : 16;
    } bits;
} BmsFaultFlags_t;

/* MOSFET & Contactor Status */
typedef struct {
    bool chg_mos_on;         /* Main charging MOSFET state */
    bool dsg_mos_on;         /* Main discharging MOSFET state */
    bool precharge_mos_on;   /* Pre-charge circuit state */
    bool acc_wake_active;    /* ACC input line active */
    bool cin_active;         /* CIN charger input line active */
    bool din_active;         /* DIN discharge request line active */
} BmsSwitchState_t;

/* Complete Battery Pack Telemetry */
typedef struct {
    uint16_t cell_mv[BMS_SERIES_CELLS];  /* Cell voltages in mV */
    uint16_t min_cell_mv;                /* Lowest cell voltage */
    uint16_t max_cell_mv;                /* Highest cell voltage */
    uint8_t  min_cell_idx;               /* Index of lowest cell */
    uint8_t  max_cell_idx;               /* Index of highest cell */
    uint16_t cell_delta_mv;              /* Difference (max - min) */

    int16_t  temp_c[BMS_NTC_TEMP_SENSORS]; /* NTC Temperatures in °C */
    int16_t  min_temp_c;
    int16_t  max_temp_c;
    int16_t  mos_temp_c;                 /* Power stage temperature */
    int16_t  connector_temp_c;           /* Connector temperature (°C) */

    int32_t  current_ma;                 /* Pack current in mA (+ charge, - discharge) */
    uint32_t pack_voltage_mv;            /* Total stack voltage in mV */

    uint8_t  soc_pct;                    /* State of Charge (0 - 100%) */
    uint8_t  soh_pct;                    /* State of Health (0 - 100%) */
    uint32_t remaining_mah;              /* Remaining capacity in mAh */
    uint32_t total_capacity_mah;         /* Total calibrated capacity (70000 mAh) */
    uint32_t accum_chg_mah;              /* Cumulative charging capacity in mAh */
    uint32_t accum_dsg_mah;              /* Cumulative discharging capacity in mAh */

    uint16_t cycle_count;                /* Charge/discharge cycle count */
    uint16_t max_uncharged_hours;        /* Longest uncharged interval in hours */
    uint16_t recent_uncharged_hours;     /* Most recent uncharged interval in hours */
    uint16_t est_chg_time_min;           /* Estimated remaining charge time in minutes */
    uint16_t idle_hours;                 /* Pack idle duration in hours */
    uint32_t balance_mask;               /* Bitmask of active balancing cells (bits 0..20) */
} BmsTelemetry_t;

/* Runtime Protection Limits & Thresholds (Stored in EEPROM 0x0020) */
typedef struct {
    uint16_t cell_ovp_mv;         /* Cell Over-Voltage Protection (default: 4185 mV) */
    uint16_t cell_uvp_mv;         /* Cell Under-Voltage Protection (default: 2621 mV) */
    int32_t  chg_ocp_ma;          /* Charge Over-Current (default: 35000 mA) */
    int32_t  dsg_ocp_ma;          /* Discharge Over-Current (default: 70000 mA) */
    float    ot_protect_c;        /* Over-Temperature Cutoff (default: 65.0 C) */
    float    ut_protect_c;        /* Under-Temperature Cutoff (default: -10.0 C) */
} BmsLimits_t;

/* Dynamic SOC Estimator State (Coulomb Counter + 2D OCV Fusion) */
typedef struct {
    int64_t  accum_coulombs_mas;   /* Accumulated milliampere-seconds (mAs) */
    uint32_t rest_duration_sec;    /* Consecutive seconds in quiescent state (< 0.8A) */
    bool     is_relaxed;           /* True when polarization voltage has decayed */
    uint8_t  last_ocv_soc;         /* Last chemical OCV calibration anchor (0-100%) */
} BmsSocEstimator_t;

/* Overall BMS Runtime Context */
typedef struct {
    BmsState_t        state;
    BmsRole_t         role;
    uint8_t           can_sid;            /* 0x14 for Master, 0x1D for Slave */
    BmsFaultFlags_t   faults;
    BmsSwitchState_t  switches;
    BmsTelemetry_t    telemetry;
    BmsLimits_t       limits;             /* Runtime / EEPROM protection limits */
    BmsSocEstimator_t soc_est;            /* Hybrid Coulomb-Counting / 2D OCV estimator */
    uint32_t          uptime_seconds;
    bool              can_silent;           /* True when silenced by CMD 0x1F/0x1F "SILENCE" */
    bool              door_lock_prohibit_dsg; /* Electric door lock discharge prohibit (CMD 0x14/0x05) */
    bool              ota_update_requested; /* True when CMD 0x1A/0x00 "UPDATE" received */
    uint8_t           active_power_battery; /* 0x01 = Bat1 (Master), 0x02 = Bat2 (Slave) */
    uint8_t           parallel_switch_status; /* Parallel linkage status (0=Idle, 1=Searching, 2=Found, 3=Success) */
    uint8_t           precharge_ticks;      /* Elapsed 100ms ticks in BMS_STATE_PRECHARGE (FUN_0801647c) */
    bool              precharge_bus_ready;  /* True when load bus capacitor voltage has risen */
    uint8_t           balance_phase;        /* Current 3-phase interleaved balancing phase (0..2, FUN_08008af4) */
    bool              calibration_authorized; /* True when MCU 96-bit UID + EEPROM 0x0100 lock matches (FUN_08017b3c) */
    float             cell_cal_gain[BMS_SERIES_CELLS]; /* Per-cell voltage gain multipliers (FUN_08016000) */
    bool              overload_throttled;   /* True when 20-tick discharge overload throttle active (FUN_0801b55c) */
    uint8_t           throttled_dsg_a;      /* Dynamically throttled CAN D6 discharge current limit in A (FUN_0801b55c) */
    uint8_t           overload_ticks;       /* Consecutive overload/recovery ticks (FUN_0801b55c) */
    bool              can_charger_present;  /* SRAM 0x20020718: CAN charger connected (FUN_0800bfd8) */
    bool              chg_full_lock;        /* SRAM 0x200208B0: Full-charge / charge-stop lock (FUN_08011a60 / FUN_0801a848) */
    bool              chg_inhibit;          /* SRAM 0x2002071A: Charge prohibit flag (FUN_0800c520 / FUN_08011a60) */
    char              serial_number[32];
} BmsContext_t;

#endif /* __BMS_TYPES_H__ */
