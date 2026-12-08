#ifndef BMS_STORAGE_H
#define BMS_STORAGE_H

#include <stdint.h>
#include <stdbool.h>
#include "bms_types.h"

#define BMS_EEPROM_SIZE_BYTES 512U

/* V3.0 EEPROM Block & Event/Counter Map */
#define EE_ADDR_PROT_0X20      0x0020U
#define EE_ADDR_PROT_0X20_CRC  0x015FU
#define EE_ADDR_SPEC_FLOAT_4E  0x004EU
#define EE_ADDR_SPEC_U16_50    0x0050U
#define EE_ADDR_SPEC_PARAMA_52 0x0052U
#define EE_ADDR_SPEC_PARAMB_54 0x0054U
#define EE_ADDR_FULLCHG_B4     0x00B4U
#define EE_ADDR_FULLCHG_CRC    0x015CU
#define EE_ADDR_PACKV_120      0x0120U
#define EE_ADDR_PACKV_CRC      0x015EU
#define EE_ADDR_FLAGS_140      0x0140U
#define EE_ADDR_FLAGS_CRC      0x015DU
#define EE_CNT_CHG_UT          0x01C4U
#define EE_CNT_CHG_OT          0x01C6U
#define EE_CNT_DSG_UT          0x01C8U
#define EE_CNT_DSG_OT          0x01CAU
#define EE_CNT_REMOTE_SHUTDOWN 0x01E6U

void bms_storage_init(void);
void bms_storage_read(uint16_t addr, uint8_t *dst, uint16_t len);
void bms_storage_write(uint16_t addr, const uint8_t *src, uint16_t len);
uint8_t bms_storage_checksum(const uint8_t *buf, uint16_t len); /* FUN_0800ba48 */

/* V3.0 @ 0x080147E8 (NEW_FUN_0x080147E8) */
void bms_spec_config_load_or_init(BmsBatterySpecConfig *spec);
void bms_spec_config_save(const BmsBatterySpecConfig *spec);

/* V3.0 @ 0x0801A300 (FUN_08019844_v30), 0x0801A18C (FUN_080196d0_v30), 0x0801A218 */
void bms_event_log_record(uint8_t category, BmsEventCode code);
void bms_counter_increment(uint16_t ee_counter_addr);
void bms_eeprom_flush_all(void);

uint16_t bms_event_log_count(void);
BmsEventCode bms_event_log_last(void);
uint16_t bms_counter_get(uint16_t ee_counter_addr);
uint32_t bms_eeprom_flush_count(void);

#endif /* BMS_STORAGE_H */
