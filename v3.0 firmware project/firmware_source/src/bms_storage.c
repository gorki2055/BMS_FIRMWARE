#include "bms_storage.h"
#include "bms_core.h"
#include <string.h>

static uint8_t      s_eeprom[BMS_EEPROM_SIZE_BYTES];
static uint16_t     s_event_count = 0U;
static BmsEventCode s_last_event  = BMS_EVT_NONE;
static uint32_t     s_flush_count = 0U;

void bms_storage_init(void) {
    memset(s_eeprom, 0xFF, sizeof(s_eeprom));
    s_event_count = 0U;
    s_last_event  = BMS_EVT_NONE;
    s_flush_count = 0U;

    /* Seed verified V3.0 factory EEPROM blocks + checksums */
    bms_storage_write(EE_ADDR_PROT_0X20, g_v30_default_ee_0x20, 32U);
    uint8_t c20 = bms_storage_checksum(g_v30_default_ee_0x20, 32U);
    bms_storage_write(EE_ADDR_PROT_0X20_CRC, &c20, 1U);

    bms_storage_write(EE_ADDR_PACKV_120, g_v30_default_ee_0x120, 30U);
    uint8_t c120 = bms_storage_checksum(g_v30_default_ee_0x120, 30U);
    bms_storage_write(EE_ADDR_PACKV_CRC, &c120, 1U);

    bms_storage_write(EE_ADDR_FULLCHG_B4, g_v30_default_ee_0xb4, 11U);
    uint8_t cb4 = bms_storage_checksum(g_v30_default_ee_0xb4, 11U);
    bms_storage_write(EE_ADDR_FULLCHG_CRC, &cb4, 1U);

    bms_storage_write(EE_ADDR_FLAGS_140, g_v30_default_ee_0x140, 24U);
    uint8_t c140 = bms_storage_checksum(g_v30_default_ee_0x140, 24U);
    bms_storage_write(EE_ADDR_FLAGS_CRC, &c140, 1U);

    /* Zero counters */
    uint8_t z[2] = { 0U, 0U };
    bms_storage_write(EE_CNT_CHG_UT, z, 2U);
    bms_storage_write(EE_CNT_CHG_OT, z, 2U);
    bms_storage_write(EE_CNT_DSG_UT, z, 2U);
    bms_storage_write(EE_CNT_DSG_OT, z, 2U);
    bms_storage_write(EE_CNT_REMOTE_SHUTDOWN, z, 2U);
}

void bms_storage_read(uint16_t addr, uint8_t *dst, uint16_t len) {
    if (!dst || addr >= BMS_EEPROM_SIZE_BYTES) {
        return;
    }
    uint16_t n = (addr + len > BMS_EEPROM_SIZE_BYTES) ? (BMS_EEPROM_SIZE_BYTES - addr) : len;
    memcpy(dst, &s_eeprom[addr], n);
}

void bms_storage_write(uint16_t addr, const uint8_t *src, uint16_t len) {
    if (!src || addr >= BMS_EEPROM_SIZE_BYTES) {
        return;
    }
    uint16_t n = (addr + len > BMS_EEPROM_SIZE_BYTES) ? (BMS_EEPROM_SIZE_BYTES - addr) : len;
    memcpy(&s_eeprom[addr], src, n);
}

/* FUN_0800ba48: 8-bit sum checksum used across EEPROM blocks */
uint8_t bms_storage_checksum(const uint8_t *buf, uint16_t len) {
    uint8_t sum = 0U;
    for (uint16_t i = 0U; i < len; i++) {
        sum = (uint8_t)(sum + buf[i]);
    }
    return sum;
}

static uint16_t read_be16_ee(uint16_t addr) {
    uint8_t b[2] = { 0xFFU, 0xFFU };
    bms_storage_read(addr, b, 2U);
    return (uint16_t)(((uint16_t)b[0] << 8) | b[1]);
}

static void write_be16_ee(uint16_t addr, uint16_t val) {
    uint8_t b[2] = { (uint8_t)(val >> 8), (uint8_t)(val & 0xFFU) };
    bms_storage_write(addr, b, 2U);
}

/* V3.0 @ 0x080147E8 (NEW_FUN_0x080147E8): Load/init 2-byte BE16 EEPROM 0x4E..0x54 -> 0x200206E0 */
void bms_spec_config_load_or_init(BmsBatterySpecConfig *spec) {
    if (!spec) {
        return;
    }

    /* 0x4E -> spec_float (+0x20): default 0.1f when 0xFFFF; else (float)(be16 / 100U) per 0x0801482C */
    uint16_t raw_4e = read_be16_ee(EE_ADDR_SPEC_FLOAT_4E);
    if (raw_4e == 0xFFFFU) {
        spec->spec_float = V30_SPEC_FLOAT_DEFAULT;
    } else {
        spec->spec_float = (float)(raw_4e / 100U);
    }

    /* 0x50 -> spec_u16 (+0x06): default 1 when 0xFFFF; else be16 / 100U */
    uint16_t raw_50 = read_be16_ee(EE_ADDR_SPEC_U16_50);
    spec->spec_u16 = (raw_50 == 0xFFFFU) ? V30_SPEC_U16_DEFAULT : (uint16_t)(raw_50 / 100U);

    /* 0x52 -> param_a (+0x03): default 5 when 0xFFFF; else (uint8_t)(be16 / 100U) */
    uint16_t raw_52 = read_be16_ee(EE_ADDR_SPEC_PARAMA_52);
    spec->param_a = (raw_52 == 0xFFFFU) ? V30_SPEC_PARAM_A_DEFAULT : (uint8_t)(raw_52 / 100U);

    /* 0x54 -> param_b (+0x04): default 10 when 0xFFFF; else (uint8_t)(be16 / 100U) */
    uint16_t raw_54 = read_be16_ee(EE_ADDR_SPEC_PARAMB_54);
    spec->param_b = (raw_54 == 0xFFFFU) ? V30_SPEC_PARAM_B_DEFAULT : (uint8_t)(raw_54 / 100U);
}

void bms_spec_config_save(const BmsBatterySpecConfig *spec) {
    if (!spec) {
        return;
    }
    uint8_t a = (spec->param_a > V30_SPEC_U8_MAX) ? V30_SPEC_U8_MAX : spec->param_a;
    uint8_t b = (spec->param_b > V30_SPEC_U8_MAX) ? V30_SPEC_U8_MAX : spec->param_b;
    uint16_t raw_4e = (uint16_t)(spec->spec_float * 100.0f + 0.5f);
    write_be16_ee(EE_ADDR_SPEC_FLOAT_4E,  raw_4e);
    write_be16_ee(EE_ADDR_SPEC_U16_50,    (uint16_t)(spec->spec_u16 * 100U));
    write_be16_ee(EE_ADDR_SPEC_PARAMA_52, (uint16_t)(a * 100U));
    write_be16_ee(EE_ADDR_SPEC_PARAMB_54, (uint16_t)(b * 100U));
}

/* V3.0 @ 0x0801A300 (FUN_08019844_v30) */
void bms_event_log_record(uint8_t category, BmsEventCode code) {
    (void)category;
    s_event_count++;
    s_last_event = code;
}

/* V3.0 @ 0x0801A18C (FUN_080196d0_v30) */
void bms_counter_increment(uint16_t ee_counter_addr) {
    uint16_t cur = bms_counter_get(ee_counter_addr);
    cur++;
    bms_storage_write(ee_counter_addr, (const uint8_t *)&cur, 2U);
}

/* V3.0 @ 0x0801A218 (FUN_0801975c_v30) */
void bms_eeprom_flush_all(void) {
    s_flush_count++;
}

uint16_t bms_event_log_count(void) {
    return s_event_count;
}

BmsEventCode bms_event_log_last(void) {
    return s_last_event;
}

uint16_t bms_counter_get(uint16_t ee_counter_addr) {
    uint16_t val = 0U;
    bms_storage_read(ee_counter_addr, (uint8_t *)&val, 2U);
    return (val == 0xFFFFU) ? 0U : val;
}

uint32_t bms_eeprom_flush_count(void) {
    return s_flush_count;
}
