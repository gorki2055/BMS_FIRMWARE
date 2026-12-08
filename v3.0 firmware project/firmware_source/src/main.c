#include "bms_config.h"
#include "bms_types.h"
#include "bms_ocv.h"
#include "bms_core.h"
#include "bms_hal.h"
#include "bms_storage.h"
#include "bms_can.h"
#include "bms_modbus.h"
#include "bms_parallel.h"
#include "dvc1124_afe.h"
#include <string.h>

static BmsRuntimeState       g_rt;
static BmsFilteredTemp       g_ft;
static BmsBatterySpecConfig  g_spec;
static BmsDecodedDefaults    g_defaults;
static BmsProtectionState    g_prot;
static BmsSecondaryTempGuard g_sec_guard;
static BmsThermalVdropState  g_tv_state;
static BmsHwPinFaultState    g_hw_pin_state;

/* V3.0 @ 0x080204B2..0x080204D2: 100 ms periodic temp/guard/rate dispatcher */
static void bms_periodic_100ms_task(void) {
    bms_ntc_median_filter(g_rt.raw_ntc_c, &g_ft);
    bms_secondary_temp_guard(&g_rt, &g_ft, &g_defaults, &g_sec_guard,
                             &g_rt.chg_fet_closed, &g_rt.dsg_fet_closed);
    (void)bms_c_rate_discharge_limit(g_rt.soc_pct, g_ft.max_temp_c, g_ft.min_temp_c,
                                     g_rt.dsg_inhibit_flag, g_rt.design_cap_mah, 150.0f);
    (void)bms_c_rate_charge_limit(g_rt.soc_pct, g_ft.max_temp_c, g_ft.min_temp_c,
                                  g_rt.design_cap_mah, 37.0f);
    /* FUN_0800fc48 LED SOC bar-graph removed in V3.0 (2-byte fallthrough) */
}

/* V3.0 @ 0x080204D6 (FUN_0801f860_v30): Core cyclic task + new V3.0 hooks */
static void bms_cyclic_protection_task(void) {
    bool chg_or_idle = (g_rt.pack_current_a >= 0.0f);
    bms_hw_pin_fault_monitor(bms_hal_read_gpiob_pid(),
                             g_rt.hw_fault_monitor_en, true, &g_hw_pin_state);
    (void)dvc1124_update_balancing(g_rt.cell_v, g_rt.min_cell_v, g_rt.pack_current_a,
                                   chg_or_idle, g_defaults.balance_start_v,
                                   g_defaults.balance_delta_v);
    bms_protection_update(&g_rt, &g_ft, &g_prot);
    bms_mode_timeout_task(&g_rt);
    bms_thermal_vdrop_monitor(&g_rt, &g_tv_state, &g_rt.chg_fet_closed, &g_rt.dsg_fet_closed);
}

/* V3.0 @ 0x0802053C (SUB_0x0802053C -> FUN_080207fc_v30) */
static void bms_slow_soh_task(void) {
    g_rt.soh_pct = bms_soh_update(g_rt.actual_cap_mah, g_rt.design_cap_mah);
}

/* V3.0 @ 0x0802054A (FUN_0801f88a_v30 -> 0x08017FBC) */
static void bms_remote_shutdown_task(void) {
    bms_remote_control_task(&g_rt);
}

/* V3.0 @ 0x080223B0 (FUN_08021748_v30): Main Super-Loop */
int main(void) {
    memset(&g_rt, 0, sizeof(g_rt));
    memset(&g_ft, 0, sizeof(g_ft));
    memset(&g_spec, 0, sizeof(g_spec));
    memset(&g_prot, 0, sizeof(g_prot));
    memset(&g_sec_guard, 0, sizeof(g_sec_guard));
    memset(&g_tv_state, 0, sizeof(g_tv_state));
    memset(&g_hw_pin_state, 0, sizeof(g_hw_pin_state));

    bms_hal_init();
    bms_storage_init();
    bms_spec_config_load_or_init(&g_spec);
    bms_factory_defaults_unpack(g_v30_default_ee_0x20, g_v30_default_ee_0x120,
                                g_v30_default_ee_0xb4, &g_defaults);

    g_rt.design_cap_mah      = BMS_DESIGN_CAP_MAH;
    g_rt.actual_cap_mah      = (float)BMS_DESIGN_CAP_MAH;
    g_rt.soh_pct             = 100U;
    g_rt.parallel_sid        = BMS_CAN_SID_MASTER;
    g_rt.chg_fet_closed      = true;
    g_rt.dsg_fet_closed      = true;
    g_rt.hw_fault_monitor_en = true;

    while (1) {
        bms_periodic_100ms_task();
        bms_cyclic_protection_task();
        bms_slow_soh_task();
        bms_remote_shutdown_task();
        bms_hal_watchdog_kick();
    }

    return 0;
}
