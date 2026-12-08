#include "bms_parallel.h"
#include <math.h>

/* V3.0 @ 0x08012248 (FUN_08011a60_v30): Parallel dual-pack arbitration
 * Parameterized in V3.0 via 0x200206E3 (spec->param_a = 5) & 0x200206E4 (spec->param_b = 10)
 */
void bms_parallel_arbitrate(const BmsBatterySpecConfig *spec, BmsParallelState *ps) {
    if (!spec || !ps) {
        return;
    }

    ps->is_master = (ps->pack_sid == BMS_CAN_SID_MASTER);

    if (!ps->peer_online) {
        ps->allow_chg_join = true;
        ps->allow_dsg_join = true;
        return;
    }

    float dv = fabsf(ps->self_pack_v - ps->peer_pack_v);
    float chg_thresh_v = (float)spec->param_a * 0.1f; /* default 0.5 V when param_a == 5 */
    float dsg_thresh_v = (float)spec->param_b * 0.1f; /* default 1.0 V when param_b == 10 */

    ps->allow_chg_join = (dv <= chg_thresh_v);
    ps->allow_dsg_join = (dv <= dsg_thresh_v);
}
