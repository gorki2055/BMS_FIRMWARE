#ifndef BMS_CORE_H
#define BMS_CORE_H

#include "bms_types.h"

/* V3.0 @ 0x08023C0C (NEW_FUN_0x08023C0C) */
void bms_bubble_sort_i32(int32_t *arr, uint32_t len);

/* V3.0 @ 0x0800976C (SUB_0x0800976C) */
void bms_ntc_median_filter(const int32_t raw_temps[BMS_NTC_COUNT], BmsFilteredTemp *out);

/* V3.0 @ 0x08010B64 (FUN_080109cc_v30) */
void bms_protection_update(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                           BmsProtectionState *prot);

/* V3.0 @ 0x08023E10 / 0x08023F9C / 0x08024128 */
void bms_secondary_temp_guard(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                              const BmsDecodedDefaults *lim,
                              BmsSecondaryTempGuard *guard, bool *chg_fet, bool *dsg_fet);

/* V3.0 @ 0x08011694..0x08011C4C */
void bms_thermal_vdrop_monitor(const BmsRuntimeState *rt, BmsThermalVdropState *st,
                               bool *chg_fet, bool *dsg_fet);

/* V3.0 @ 0x08017AD8 (SUB_0x08017AD8) */
void bms_hw_pin_fault_monitor(uint32_t gpiob_pid, bool monitor_en, bool active,
                              BmsHwPinFaultState *st);

/* V3.0 @ 0x08017FBC (NEW_HUNK_INSERT) */
void bms_remote_control_task(BmsRuntimeState *rt);

/* V3.0 @ 0x0800C4BC (SUB_0x0800C4BC) */
void bms_mode_timeout_task(BmsRuntimeState *rt);

/* V3.0 @ 0x0801301C / 0x0801571C / 0x08015768 / 0x08015F2C / 0x08012F98 / 0x080155CC / 0x080141CC */
void bms_factory_defaults_unpack(const uint8_t ee20[32], const uint8_t ee120[30],
                                 const uint8_t eeb4[11], BmsDecodedDefaults *out);

extern const uint8_t g_v30_default_ee_0x20[32];
extern const uint8_t g_v30_default_ee_0x120[30];
extern const uint8_t g_v30_default_ee_0xb4[11];
extern const uint8_t g_v30_default_ee_0x140[24];

#endif /* BMS_CORE_H */
