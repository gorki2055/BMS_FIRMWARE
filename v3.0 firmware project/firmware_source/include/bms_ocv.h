#ifndef BMS_OCV_H
#define BMS_OCV_H

#include <stdint.h>
#include <stdbool.h>

extern const uint32_t g_v30_ocv_mv_lut[100];
extern const float    g_v30_ntc_kohm_lut[161];
extern const uint8_t  g_v30_table1_dsg[21][12];
extern const uint8_t  g_v30_table2_chg[21][13];

/* V3.0 @ 0x08020948 (FUN_0801fc8c) & 0x08021480 (FUN_08020858_v30) */
uint8_t bms_ocv_to_soc(uint32_t cell_mv);

/* V3.0 NTC 10k LUT lookup (-40..+120 C @ 0x200201DC) */
int32_t bms_ntc_resistance_to_temp_c(float r_kohm);

/* V3.0 @ 0x08010564 (FUN_080103c8_v30) */
float bms_c_rate_charge_limit(uint8_t soc_pct, int32_t max_temp_c, int32_t min_temp_c,
                              uint32_t design_cap_mah, float hw_limit_a);

/* V3.0 @ 0x080107F0 (FUN_08010654_v30) */
uint8_t bms_c_rate_discharge_limit(uint8_t soc_pct, int32_t max_temp_c, int32_t min_temp_c,
                                   bool dsg_inhibit, uint32_t design_cap_mah, float hw_limit_a);

/* V3.0 @ 0x08021412 (FUN_080207fc_v30) */
uint8_t bms_soh_update(float actual_cap_units, uint32_t design_cap_units);

/* V3.0 @ 0x080163D4 (SUB_0x080163D4 self-discharge helper) */
float bms_self_discharge_update(float cap_mah, uint32_t idle_ticks);

#endif /* BMS_OCV_H */
