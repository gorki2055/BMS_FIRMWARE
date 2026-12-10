# BMS Dual-Pack Paralleling Architecture & Logic (V28 & V3.0)

This document explains every parallel-operation mechanism reverse-engineered from the **N32G45x 21S 70Ah NCM BMS** firmware (**V28** and **V3.0**), including CAN IDs, role arbitration, join-handshake timeouts, charging priority, break-before-make MOSFET isolation, and J1939 charger current delegation.

---

## 1. Parallel CAN Bus Map (`250 kbps`)

| CAN ID | Frame Type | Direction | Purpose | Firmware Function |
| :--- | :--- | :--- | :--- | :--- |
| **`0x104`, `0x105`, `0x106`** | Std 11-bit | Both Packs | Broadcast 24-byte Pack Serial Number (8 B each) for role arbitration | `FUN_0801ca08` |
| **`0x101`** | Std 11-bit | Master → Slave | Master status & MOSFET control command (`0x47` / `0x48`, `cmd 0..6`, sub-code `0x80..0x87`) | `FUN_08011868` |
| **`0x102`** | Std 11-bit | Slave → Master | Slave status (`0xC7` / `0xC8`), MOSFET states, UVP/OVP flags, SOC, min/max temps | `FUN_0801f044` |
| **`0x103`** | Std 11-bit | Slave → Master | Slave pack voltage (`mV`, LE `uint32`) and signed pack current (`mA`, LE `int32`) | `FUN_0801f044` |
| **`0x141Fxxxx`** | Ext 29-bit | Master → Vehicle | Master telemetry broadcast (`SID = 0x14`) | `FUN_0801b55c` |
| **`0x1D1Fxxxx`** | Ext 29-bit | Slave → Vehicle | Slave telemetry broadcast (`SID = 0x1D`) | `FUN_0801b55c` |
| **`0x1806E5F4`** | Ext 29-bit | Master → Charger | J1939 charger demand (Target V, Max Current, Start/Stop). **Slave stays silent when `parallel_count == 2`.** | `FUN_0801a848` |

---

## 2. Phase 1: Serial-Number Role Arbitration (`FUN_0800c108`)

When `parallel_sid == 0`, each BMS broadcasts its 24-byte serial number on **`0x104`, `0x105`, `0x106`** and compares it against the peer's serial number:

1. **No peer serial received (`return 0 / 1`):** After `20` ticks, defaults to standalone **Master (`0x14`)**.
2. **Compare 3-byte capacity field (`sn[6..8]`):** Larger capacity becomes **Master (`0x14`)**, smaller becomes **Slave (`0x1D`)**.
3. **If capacity matches:** Compare date/sequence fields (`sn[0x0F..0x17]`): smaller value becomes **Master (`0x14`)**, larger becomes **Slave (`0x1D`)**.
4. **Exact Tie (`return 2`, identical serials):** `parallel_sid` stays **`0`**, **29-bit telemetry is suppressed**, and **both CHG & DSG MOSFETs are forced OFF** so the two packs cannot connect together.

```mermaid
flowchart TD
    Start["Boot / parallel_sid == 0"] --> TxSN["Broadcast 24B Serial on 0x104, 0x105, 0x106"]
    TxSN --> Eval["FUN_0800c108: Compare Local SN vs Peer SN"]
    Eval -->|"0 or 1 (No Peer)"| Wait20A["Increment arb_init_cnt"]
    Wait20A -->|"cnt >= 20"| Fallback["Assign Standalone Master (0x14)"]
    Eval -->|"2 (Exact Tie)"| TieCut["Force CHG MOS OFF & DSG MOS OFF<br/>Keep parallel_sid = 0 (Suppress 29-bit TX)"]
    Eval -->|"0x14 or 0x1D"| Wait20B["Increment arb_init_cnt"]
    Wait20B -->|"cnt >= 20"| Assign["Latch parallel_sid = 0x14 (Master) or 0x1D (Slave)<br/>Enter arb_state = 0"]
```

### Code Snippet (`bms_parallel_v30_eval_role`)
Reference: [v3.0 `bms_parallel.c#L298-L333`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L298-L333) | [V28 `bms_parallel.c#L21-L63`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L21-L63)

```c
uint8_t bms_parallel_v30_eval_role(const uint8_t local_sn[24], const uint8_t peer_sn[24],
                                   bool peer_sn_ready) {
    if (!peer_sn_ready || !local_sn || !peer_sn) return 0U;

    uint32_t local_cap = ((uint32_t)local_sn[6] << 16) | ((uint32_t)local_sn[7] << 8) | local_sn[8];
    uint32_t peer_cap  = ((uint32_t)peer_sn[6]  << 16) | ((uint32_t)peer_sn[7]  << 8) | peer_sn[8];
    if (local_cap > peer_cap) return BMS_CAN_SID_MASTER; /* 0x14 */
    if (local_cap < peer_cap) return BMS_CAN_SID_SLAVE;  /* 0x1D */

    /* Compare sn[0x0F..0x17] ... smaller wins Master (0x14) */
    ...
    return 2U; /* Tie / duplicate serial number -> MOSFETs OFF */
}
```

---

## 3. Phase 2: Join Handshake & Timeout Recovery (`FUN_08010f38`)

Once `parallel_sid` is `0x14` or `0x1D`, each pack runs the `arb_state` (`0` = init burst, `1` = steady, `2` = join handshake) state machine:

```mermaid
flowchart LR
    subgraph Master["Master (SID = 0x14)"]
        M0["state 0: Init Burst<br/>15 ticks TX 0x101 (0x47, cmd=0)"] -->|"cnt > 14"| M1["state 1: Steady<br/>TX 0x101 (0x47, cmd, sub)"]
        M1 -->|"Join Triggered"| M2["state 2: Join Handshake<br/>Up to 12 retries TX 0x101 (0x48)"]
        M2 -->|"Retry >= 12 (Timeout)"| MFail["Set master_join_failed = true<br/>Log Event 0xB5 -> Return to state 1"]
        MFail --> M1
    end

    subgraph Slave["Slave (SID = 0x1D)"]
        S0["state 0: Init Burst<br/>15 ticks TX 0x102 (0xC7) + 0x103"] -->|"cnt > 14"| S1["state 1: Steady<br/>Always TX 0x102 (0xC7) + 0x103"]
        S1 -->|"Join Triggered"| S2["state 2: Join Handshake<br/>Wait up to 10 retries"]
        S2 -->|"Retry >= 10 (Timeout)"| SFail["Set slave_join_failed = true (Isolated)<br/>Log Event 0xB7 -> Return to state 1"]
        SFail --> S1
    end
```

> **Important Slave Post-Failure Behavior:** Even after a join handshake timeout (`slave_join_failed == true`, event `0xB7`), the Slave skips closing/joining its MOSFETs in `state == 1`, but **continues transmitting `0x102` (`data[0] = 0xC7`) and `0x103`** on the internal parallel bus every tick, plus its `0x1D` 29-bit telemetry.

### Slave `0x102` & `0x103` Frame Layout (`FUN_0801f044`)
- **`0x102` (8 bytes):**
  - `Byte 0`: Marker (`0xC7` = `199`, or `0xC8` = `200`)
  - `Byte 1`: Bit 0 = `chg_mos_on`, Bit 1 = `dsg_mos_on`, Bit 2 = `chg_allowed`, Bit 3 = `dsg_allowed`, Bit 4 = `chg_mos_fault`, Bit 5 = `dsg_mos_fault`
  - `Byte 2`: Bit 0 = `chg_mode`, Bit 5 = `can_charger`, Bit 6 = `in_uvp`, Bit 7 = `in_ovp`
  - `Byte 3`: `soc_pct` (`0..100%`)
  - `Byte 4`: `max_temp_c + 40`
  - `Byte 5`: `min_temp_c + 40`
- **`0x103` (8 bytes):**
  - `Bytes 0..3`: Pack voltage in `mV` (Little-Endian `uint32`)
  - `Bytes 4..7`: Signed pack current in `mA` (Little-Endian `int32`)

### Code Snippet (`bms_parallel_v30_arb_step` — Timeout & Post-Failure TX)
Reference: [v3.0 `bms_parallel.c#L465-L507`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L465-L507) | [V28 `bms_parallel.c#L583-L633`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L583-L633)

```c
if (rt->parallel_sid == BMS_CAN_SID_SLAVE) {
    if (pc->arb_state == 2U) {
        if (pc->slave_join_retry_cnt < 10U) {
            pc->slave_join_retry_cnt++;
            pc->slave_join_failed = false;
            return BMS_PARALLEL_TX_NONE;
        }
        /* Timeout -> return to state 1, stay isolated, log 0xB7 */
        pc->slave_join_retry_cnt = 0U;
        pc->arb_state            = 1U;
        pc->slave_join_failed    = true;
        bms_event_log_record(0U, BMS_EVT_PARALLEL_SLAVE_TMO);
        return BMS_PARALLEL_TX_NONE;
    }
    /* state == 1: unconditionally pack 0x102 (0xC7) + 0x103 even when isolated */
    bms_parallel_v30_pack_slave_status(rt, prot, ft, 0xC7U, out_frame_a, out_frame_b);
    return BMS_PARALLEL_TX_SLAVE_102_103;
}
```

---

## 4. Phase 3: Dual-Pack Charging Priority (V28 vs. V3.0)

Both firmwares charge **only one pack at a time** once the 3-frame Slave handshake (`rx_handshake_mask == 7`: `0x102(0xC7)`, `0x102(0xC8)`, `0x103`) confirms `parallel_count == 2`.

```mermaid
flowchart TD
    ChgStart["Charger Connected & parallel_count == 2"] --> Ver{"Firmware Version?"}

    Ver -->|"V28"| V28Chk{"Master Blocked?"}
    V28Chk -->|"Yes"| V28S["Charge Slave (0 -> 100%)"]
    V28Chk -->|"No"| V28UVP{"BOTH Packs in UVP?"}
    V28UVP -->|"Yes"| V28Rescue["Slave UVP Rescue (to >=10% SOC)<br/>-> Master (to 100%) -> Slave (to 100%)"]
    V28UVP -->|"No"| V28M["Master (0 -> 100%)<br/>-> Slave (0 -> 100%)"]

    Ver -->|"V3.0"| V30UVP{"Slave in UVP?"}
    V30UVP -->|"Yes (Always Priority #1)"| V30Rescue["Slave UVP Rescue (to >=10% SOC)<br/>-> Master -> Slave"]
    V30UVP -->|"No"| V30Blk{"Master Blocked?"}
    V30Blk -->|"Yes"| V30S["Charge Slave (0 -> 100%)"]
    V30Blk -->|"No"| V30M["Master charges to spec.param_b (10% SOC)<br/>-> One-Shot Switch to Slave (to 100%)<br/>-> Switch Back to Master (10 -> 100%)"]
```

Code References: [V28 `bms_parallel.c#L136-L155`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L136-L155) | [V3.0 `bms_parallel.c#L174-L192`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L174-L192)

---

## 5. Phase 4: Break-Before-Make MOSFET Isolation Handshake (`0x82`–`0x87`)

To prevent cross-pack inrush currents or MOSFET body-diode overheating, both V28 and V3.0 enforce a 3-step closed-loop handover confirmed via Slave's `0x102` reply:

```mermaid
sequenceDiagram
    participant M as Master (0x14)
    participant S as Slave (0x1D)
    participant C as J1939 Charger (0x1806E5F4)

    Note over M,C: Switching TO Slave Charging (0x85 -> 0x86 -> 0x87)
    M->>M: 0x85: Turn OFF Master CHG MOS
    M->>S: 0x101 (cmd = 4: Slave CHG OFF)
    M->>C: 0x1806E5F4 (0.0 A, Stop = 0)
    S-->>M: 0x102 (peer_chg_mos_on = 0)
    M->>S: 0x86: 0x101 (cmd = 6: Clear UVP + Slave DSG ON)
    S-->>M: 0x102 (peer_dsg_mos_on = 1)
    M->>M: Turn OFF Master DSG MOS (Master Fully Isolated)
    M->>S: 0x87: 0x101 (cmd = 3: Slave DSG + CHG ON)
    S-->>M: 0x102 (peer_chg_mos_on = 1, Slave SOC & Temps)
    M->>C: 0x1806E5F4 (Slave Safe Charge Current, Stop = 0)
```

### Slave `0x101` Command Executor (`data[0] == 0x48`)
Reference: [V3.0 `bms_parallel.c#L74-L106`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L74-L106)

```c
switch (data[3]) {
    case 0U: rt->dsg_fet_closed = false; rt->chg_fet_closed = false; break; /* Both OFF */
    case 1U: rt->dsg_fet_closed = true;  break;                             /* DSG ON */
    case 2U: rt->chg_fet_closed = true;  break;                             /* CHG ON */
    case 3U: rt->dsg_fet_closed = true;  rt->chg_fet_closed = true;  break; /* Both ON */
    case 4U: rt->chg_fet_closed = false; break;                             /* CHG OFF */
    case 5U: rt->dsg_fet_closed = false; break;                             /* DSG OFF */
    case 6U: /* CHG OFF + clear UVP latches + DSG ON */
        rt->chg_fet_closed = false;
        prot->cell_uvp = 0U; prot->pack_uvp = 0U;
        rt->dsg_fet_closed = true;
        break;
}
```

---

## 6. Phase 5: Dual-Pack J1939 Charger Current Delegation (`0x1806E5F4`)

When `parallel_count == 2`, **the Slave suppresses all `0x1806E5F4` frames**. Only the **Master** computes and sends the requested charge current:

| Master CHG MOS | Slave CHG MOS (`0x102`) | Requested Current (`Bytes 2..3`, `0.1 A/LSB` BE) | `Byte 4` (Stop) |
| :---: | :---: | :--- | :---: |
| OFF | OFF *(both full/fault)* | `0.0 A` | `1` (**STOP**) |
| OFF | OFF *(handover)* | `0.0 A` | `0` |
| ON | OFF | Master C-rate lookup (V28: raw temp · V3.0: median-filtered temp) | `0` |
| OFF | ON | **Slave C-rate lookup** using `peer_soc_pct`, `peer_max_temp_c`, `peer_min_temp_c` from `0x102` | `0` |
| ON | ON *(if simultaneous)* | **Master lookup + Slave lookup** (summed) | `0` |

### How Master Computes Current for the Active Pack
1. `eff_temp = (min_temp_c < 0) ? min_temp_c : max_temp_c`
2. 2D lookup in the `21×13` Charge C-Rate Table (`SOC` row × `eff_temp` column across `{0, 5, 10, 15, 20, 25, 30, 35, 40, 44, 46, 51}` °C).
3. `curr_a = (table_val * 0.01f) * (design_cap_mah / 1000.0f)` (default `70 Ah`), clamped to `hw_limit_a - 1.0 A` (`36.0 A` in V3.0 default; `70 A` in V28).

### Code Snippet (`bms_can_build_j1939_charger_frame`)
Reference: [V3.0 `bms_can.c#L91-L118`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_can.c#L91-L118) | [V28 `bms_can.c#L509-L540`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_can.c#L509-L540)

```c
if (master_mos && slave_mos) {
    curr_a = bms_c_rate_charge_limit(rt->soc_pct, ft->max_temp_c, ft->min_temp_c, cap_mah, hw_lim_a)
           + bms_c_rate_charge_limit(pc->peer_soc_pct, pc->peer_max_temp_c, pc->peer_min_temp_c, cap_mah, hw_lim_a);
} else if (master_mos) {
    curr_a = bms_c_rate_charge_limit(rt->soc_pct, ft->max_temp_c, ft->min_temp_c, cap_mah, hw_lim_a);
} else {
    /* Master requests current on behalf of the Slave */
    curr_a = bms_c_rate_charge_limit(pc->peer_soc_pct, pc->peer_max_temp_c, pc->peer_min_temp_c, cap_mah, hw_lim_a);
}
max_chg_0_1a = (uint16_t)((curr_a * 10.0f) + 0.5f);
```

---

## 7. Phase 6: Dual-Pack Discharge Switching (`5%` Strategy)

During discharging ([V28 `bms_parallel.c#L259-L286`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L259-L286)):

```mermaid
flowchart LR
    D1["MASTER_ACTIVE<br/>Master discharges down to <= 5% SOC"] -->|"SOC <= 5% & Peer Online & !Peer UVP"| D2["SLAVE_ACTIVE<br/>Slave discharges 100% -> 0%"]
    D2 -->|"Peer SOC == 0% or Peer UVP"| D3["MASTER_REMAINDER<br/>Master uses final 5% -> 0%"]
    D3 -->|"Local SOC == 0% or Cell UVP"| D4["PACKS_DEPLETED<br/>Shutdown"]
```
