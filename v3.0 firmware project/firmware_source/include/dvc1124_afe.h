#ifndef DVC1124_AFE_H
#define DVC1124_AFE_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"

/* V3.0 @ 0x08023C9A (FUN_08022fa2_v30): CRC8 polynomial 0x07 */
uint8_t dvc1124_crc8(const uint8_t *data, uint32_t len);

/* V3.0 @ 0x0800F8F4 (FUN_0800f670_v30): Parse AFE fault status bits -> events 0x1E..0x22 */
void dvc1124_parse_faults(uint32_t afe_status_flags, bool flag_a83, bool flag_ac0);

/* V3.0 @ 0x0800AF10 (FUN_0800ac9c_v30) / 0x0800CC18 (FUN_0800c8f4_v30) / 0x0800CC64 */
void dvc1124_set_chg_fet(bool enable, bool *chg_fet_out);
void dvc1124_set_dsg_fet(bool enable, bool *dsg_fet_out);

/* V3.0 @ 0x0800BB5C (FUN_0800b8dc_v30): Passive cell balancing w/ 20.0f hv gate */
uint32_t dvc1124_update_balancing(const float cell_v[BMS_CELL_COUNT], float min_cell_v,
                                  float pack_current_a, bool chg_or_idle,
                                  float bal_start_v, float bal_delta_v);

/* V3.0 @ 0x080177B4 (FUN_08016e44_v30): AFE sleep/shutdown */
void dvc1124_enter_shutdown(void);

#endif /* DVC1124_AFE_H */
