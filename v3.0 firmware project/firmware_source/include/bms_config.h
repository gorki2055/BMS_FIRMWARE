#ifndef BMS_CONFIG_H
#define BMS_CONFIG_H

/* ============================================================================
 * BMS Firmware V3.0 Verified Binary Configuration & Calibration Constants
 * Source: 7494.005311.SPB24-DVC24-006-1010-A05...V3.0.DL.260729.DBA562CB.hex
 * ============================================================================ */

#define BMS_FW_ID_STRING             "SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22"
#define BMS_FW_VERSION_CODE          0x0300U
#define BMS_CELL_COUNT               21U
#define BMS_NTC_COUNT                4U
#define BMS_DESIGN_CAP_MAH           70000U      /* 70 Ah pack */
#define BMS_SELF_DISCHARGE_BASE_MAH  67200.0f    /* V3.0 SUB_0x080163D4 */
#define BMS_SELF_DISCHARGE_SLOPE     0.00025f    /* V3.0 SUB_0x080163D4 */

/* Core Hardcoded Protection Limits (V3.0 FUN_080109cc_v30 @ 0x08010B64) */
#define V30_CORE_CELL_OVP_TRIP_V     4.30f
#define V30_CORE_CELL_OVP_REL_V      4.25f
#define V30_CORE_CELL_UVP_TRIP_V     2.90f
#define V30_CORE_CELL_UVP_REL_V      3.20f
#define V30_CORE_PACK_AVG_UVP_V      3.00f
#define V30_CORE_PACK_AVG_REL_V      3.20f
#define V30_CORE_CELL_DEAD_UVP_V     1.80f
#define V30_CORE_CELL_IMBALANCE_V    0.50f
#define V30_CORE_TEMP_DIFF_MAX_C     15
#define V30_CORE_CHG_OT_TRIP_C       53          /* 0x35 */
#define V30_CORE_CHG_OT_REL_C        50          /* 0x32 */
#define V30_CORE_CHG_UT_TRIP_C       2
#define V30_CORE_CHG_UT_REL_C        5
#define V30_CORE_DSG_OT_TRIP_C       60          /* 0x3C */
#define V30_CORE_DSG_OT_REL_C        51          /* 0x33 */
#define V30_CORE_DSG_UT_TRIP_C       (-15)
#define V30_CORE_DSG_UT_REL_C        (-10)
#define V30_CORE_MOS_OT_TRIP_C       90          /* 0x5A */
#define V30_CORE_MOS_OT_REL_C        75          /* 0x4B */
#define V30_DEBOUNCE_TICKS_DEFAULT   5U
#define V30_DEBOUNCE_TICKS_TEMP_MOS  6U

/* V3.0 Factory EEPROM Defaults (Unpacked from 0x20020460..0x200204AA) */
#define V30_EE_CELL_OVP_TRIP_V       4.150f      /* raw 0xD7 */
#define V30_EE_CELL_OVP_REL_V        4.000f      /* hyst 15 */
#define V30_EE_CELL_OVP_DELAY_MS     1100U       /* raw 0x0E */
#define V30_EE_CELL_UVP_TRIP_V       3.000f      /* raw 0x2E */
#define V30_EE_CELL_UVP_REL_V        3.100f      /* hyst 10 */
#define V30_EE_CELL_UVP_DELAY_MS     3600U       /* raw 0x27 */
#define V30_EE_CELL_UVP_REL_DLY_MS   3700U       /* raw 0x03 */
#define V30_EE_PACK_OVP_TRIP_V       87.15f      /* raw 0x220B */
#define V30_EE_PACK_OVP_REL_V        84.00f      /* raw 0x20D0 */
#define V30_EE_PACK_UVP_TRIP_V       63.00f      /* raw 0x189C */
#define V30_EE_PACK_UVP_REL_V        65.10f      /* raw 0x196E */
#define V30_EE_CELL_SLEEP_CUTOFF_MV  3000U       /* raw 0x0BB8 */
#define V30_EE_DSG_OT_TRIP_C         60          /* raw 0x1E + 30 */
#define V30_EE_DSG_OT_REL_C          50          /* raw 0x14 + 30 */
#define V30_EE_DSG_UT_TRIP_C         (-20)       /* raw 0x14 - 40 */
#define V30_EE_DSG_UT_REL_C          (-10)       /* raw 0x1E - 40 */
#define V30_EE_CHG_OT_TRIP_C         45          /* raw 0x0F + 30 */
#define V30_EE_CHG_OT_REL_C          40          /* raw 0x0A + 30 */
#define V30_EE_CHG_UT_TRIP_C         0           /* raw 0x28 - 40 */
#define V30_EE_CHG_UT_REL_C          5           /* raw 0x2D - 40 */
#define V30_EE_BAL_START_V           3.900f      /* raw 0x26 */
#define V30_EE_BAL_DELTA_V           0.030f      /* raw 0x1C */
#define V30_EE_CHG_OCP_TRIP_A        37U         /* raw 0x24 + 1 */
#define V30_EE_CHG_OCP_DELAY_MS      96U         /* raw 0x09 */
#define V30_EE_DSG_OCP_TRIP_A        150U        /* raw 0x95 + 1 */
#define V30_EE_DSG_OCP_DELAY_MS      295U        /* raw 0x1D */
#define V30_EE_FULL_CHG_PACK_V       85.05f      /* raw 0x2139 */
#define V30_EE_FULL_CHG_TAIL_A       3.50f       /* raw 0x015E */

/* V3.0 NTC Median/Outlier Filter (SUB_0x0800976C) */
#define V30_NTC_INVALID_LOW_C        (-40)
#define V30_NTC_INVALID_HIGH_C       120
#define V30_NTC_OUTLIER_DELTA_C      20

/* V3.0 Thermal-Jump & Rapid Voltage-Drop Monitor (0x08011694..0x08011C4C) */
#define V30_MONITOR_STARTUP_TICKS    10U
#define V30_TEMP_WIN_SAMPLES         4U
#define V30_VOLT_WIN_SAMPLES         6U
#define V30_TEMP_JUMP_THRESH_C       3
#define V30_TEMP_JUMP_LATCH_TICKS    60U
#define V30_BANK_B_CUTOFF_TEMP_C     65
#define V30_VDROP_RATIO_MIN          0.75f

/* V3.0 Hardware Pin Fault Monitor (SUB_0x08017AD8) */
#define V30_HW_PIN_DEBOUNCE_TICKS    10U         /* triggers when count > 9 */
#define V30_HW_PIN_COUNT_CAP         12U

/* V3.0 Battery Spec Struct Defaults (NEW_FUN_0x080147E8 -> 0x200206E0) */
#define V30_SPEC_PARAM_A_DEFAULT     5U          /* EEPROM 0x52, max 100 */
#define V30_SPEC_PARAM_B_DEFAULT     10U         /* EEPROM 0x54, max 100 */
#define V30_SPEC_U16_DEFAULT         1U          /* EEPROM 0x50 */
#define V30_SPEC_FLOAT_DEFAULT       0.1f        /* EEPROM 0x4E */
#define V30_SPEC_U8_MAX              100U

/* V3.0 SOH Capacity Ratio Constants (FUN_080207fc_v30 @ 0x08021410) */
#define V30_SOH_RATIO_SCALE          1.01
#define V30_SOH_ROUND_BIAS           0.5
#define V30_SOH_MAX_PCT              100U

/* V3.0 Cell Balancing High-Voltage Threshold (0x20020A88) */
#define V30_BAL_HV_COND_DEFAULT      20.0f

/* CAN & Parallel Bus IDs */
#define BMS_CAN_BITRATE_BPS          250000UL
#define BMS_CAN_SID_MASTER           0x14U
#define BMS_CAN_SID_SLAVE            0x1DU
#define BMS_CAN_OTA_EXT_ID           0x28AU

#endif /* BMS_CONFIG_H */
