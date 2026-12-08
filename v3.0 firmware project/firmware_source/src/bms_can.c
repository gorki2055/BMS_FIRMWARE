#include "bms_can.h"

/* V3.0 @ 0x0801FC54 (FUN_0801f044_v30): Builds 250k CAN status frame using filtered temps */
void bms_can_build_status_frame(const BmsRuntimeState *rt, const BmsFilteredTemp *ft,
                                const BmsBatterySpecConfig *spec, BmsCanFrame *out_frame) {
    if (!rt || !ft || !spec || !out_frame) {
        return;
    }

    uint16_t pv_01v = (uint16_t)(rt->pack_v * 10.0f);
    int32_t  t_min  = ft->min_temp_c + 40;
    int32_t  t_max  = ft->max_temp_c + 40;

    if (t_min < 0)   { t_min = 0; }
    if (t_min > 255) { t_min = 255; }
    if (t_max < 0)   { t_max = 0; }
    if (t_max > 255) { t_max = 255; }

    out_frame->std_or_ext_id = (uint32_t)rt->parallel_sid;
    out_frame->is_ext        = false;
    out_frame->dlc           = 8U;
    out_frame->data[0]       = (uint8_t)(pv_01v >> 8);
    out_frame->data[1]       = (uint8_t)(pv_01v & 0xFFU);
    out_frame->data[2]       = rt->soc_pct;
    out_frame->data[3]       = rt->soh_pct;
    out_frame->data[4]       = (uint8_t)t_min; /* V3.0 uses 0x2002089C + 40 */
    out_frame->data[5]       = (uint8_t)t_max; /* V3.0 uses 0x200208A0 + 40 */
    out_frame->data[6]       = (uint8_t)((rt->chg_fet_closed ? 0x01U : 0x00U) |
                                         (rt->dsg_fet_closed ? 0x02U : 0x00U));
    out_frame->data[7]       = spec->mode_flag; /* 0x200206E2 */
}

/* V3.0 @ 0x080203EC (FUN_0801f77c_v30): CAN RX OTA trigger (ID 0x28A, CMD 0x1A) */
bool bms_can_process_rx(const BmsCanFrame *rx, BmsRuntimeState *rt) {
    if (!rx || !rt || rx->dlc == 0U) {
        return false;
    }
    if (rx->std_or_ext_id == BMS_CAN_OTA_EXT_ID && rx->data[0] == 0x1AU) {
        rt->remote_ctrl_flags |= 0x01U;
        return true;
    }
    return false;
}
