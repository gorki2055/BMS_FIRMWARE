# BMS Firmware Technical Changelog: V28 → V3.0

**Baseline (V28):** `SPB24-DVC24-006-1010` (`0x08008000..0x080242BF`, `115,392 B` container, CRC32 `0x0580B0C9`)  
**Target (V3.0):** `7494.005311.SPB24-DVC24-006-1010-A05.唯电双电21s70AhNCM.CAN(250k).V3.0.DL.260729.DBA562CB.hex` (`0x08008000..0x08024ABF`, `117,504 B` container, CRC32 `0xDBA562CB`)

---

## 1. Executive Summary

V3.0 keeps the identical core 21s 70Ah NCM electrochemical model (100-point OCV LUT, 161-point 10k NTC LUT, `21×12` Discharge C-Rate table, `21×13` Charge C-Rate table, and the `6,040 B` Region 1 RAM block are **100% bit-identical** to V28), while introducing substantial field-safety, sensor-resilience, diagnostic, and factory-tuning changes:

1. **Tighter NCM Voltage & Thermal Operating Envelope:** Factory cell OVP lowered `4.25 V → 4.15 V`, cell UVP raised `2.80 V → 3.00 V` (delay `600 → 3600 ms`), charge OT tightened `60°C → 45°C`, balance start lowered `4.00 V → 3.90 V`, charge OCP lowered `70 A → 37 A`, discharge OCP raised `80 A → 150 A`, and full-charge pack voltage/tail current adjusted to `85.05 V / 3.50 A`.
2. **NTC Median/Outlier Rejection Filter + Secondary Temp State Machines:** Rejects disconnected/shorted (`<= -40°C` / `>= 120°C`) and `>= 20°C` outlier jumps using bubble sort before feeding protections and CAN telemetry (`SUB_0x0800976C` / `NEW_FUN_0x08023C0C`), backed by dedicated secondary CHG/DSG temp limit enforcement (`SUB_0x08023E10`, `SUB_0x08023F9C`).
3. **Thermal Runaway & Rapid Cell Voltage-Drop Fault Detectors (`0xD3`, `0xD4`, `0xD5`):** Sliding-window temperature (`4×4`) and cell voltage (`21×6`) monitors detect `>= +3°C` sudden temperature rises and `>25%` cell voltage collapses, latching faults and cutting both CHG & DSG FETs (`0x08011694..0x08011C4C`).
4. **Hardware Fault Pin Monitor (`PB12`/`PB13` -> `0xFA`/`0xFB`) & Remote Reset/Shutdown (`0x08017FBC`):** Adds debounced `GPIOB->PID` hardware pin monitoring (`SUB_0x08017AD8`) and remote command handling for EEPROM-flushed `SCB->AIRCR` MCU reset (`0x64`) and controlled AFE shutdown (`0xBE`/`0xC0`/`0x02`).
5. **Capacity-Ratio SOH Replaces Linear Cycle Decay (`FUN_080207fc_v30`):** SOH is computed directly from `actual_cap / design_cap` instead of cycle count.
6. **UART `0xEA 0xD1` CMD `0x28` + EEPROM `0x4E..0x54` Battery Spec Config:** Adds read/write configuration of `0x200206E0` parameters across all 4 communication channels (`FUN_0801ca54_v30`, `SUB_0x0802413C`, `SUB_0x08024280`, `NEW_FUN_0x080147E8`).
7. **Removed V28 LED Bar-Graph & GPIO Helpers:** Strips the 5-stage LED SOC indicator (`FUN_0800fc48` shrunk to 2-byte fallthrough) and four GPIO LED helpers (`FUN_0800d960`, `FUN_0800f610`, `FUN_08017cc8`, `FUN_08020684`).

---

## 2. Container, Vector Table & Memory Map Diff

| Property | V28 | V3.0 | Notes |
| :--- | :--- | :--- | :--- |
| Container Header ID | `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22` | `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22` | Identical internal string |
| Header BE Sum32 | `0x00B85A17` | `0x00BB6586` | `40` B app sum |
| Outer `.hex` CRC32 | `0x0580B0C9` | `0xDBA562CB` | Matches filename token |
| Declared Image Length | `115,392 B` (`64 B` hdr + `115,328 B` app) | `117,504 B` (`64 B` hdr + `117,440 B` app) | `+2,112 B` growth |
| App Flash Span | `0x08008000..0x080242BF` | `0x08008000..0x08024ABF` | `+2,048 B` end shift |
| Free Flash Gap | `0x080242C0..0x08027FFF` (`15,680 B`) | `0x08024AC0..0x08027FFF` (`13,632 B`) | **V28 `0x08023800` cave now occupied by V3.0 code (`0x08023E10..0x080244AC`)** |
| Initial MSP | `0x20023B20` | `0x20023D10` | `+496 B` RAM growth (`Region 0 +40 B`, `ZI +456 B`) |
| Function Diff Totals (526 V28 funcs) | Baseline | `46` identical same-addr, `422` relocated identical, `54` modified, `4` removed, `4` new code hunks | Mapped in `analysis/function_map.csv` |

---

## 3. Factory EEPROM Parameter & Core Protection Diff

### 3.1 Factory Defaults (`0x20020460..0x200204AA`)

See `analysis/calibration_diff.md` for full byte-level formulas. Key changes:
- **Cell OVP / Release / Delay:** `4.25 V / 4.05 V / 600 ms` → **`4.15 V / 4.00 V / 1100 ms`**
- **Pack OVP / Release:** `88.83 V / 86.10 V` → **`87.15 V / 84.00 V`**
- **Cell UVP / Release / Delay / Rel-Delay:** `2.80 V / 3.00 V / 600 ms / 1700 ms` → **`3.00 V / 3.10 V / 3600 ms / 3700 ms`**
- **Pack UVP / Release / Cell Sleep Cutoff:** `60.90 V / 63.00 V / 2900 mV` → **`63.00 V / 65.10 V / 3000 mV`**
- **Charge OT Trip / Release:** `60°C / 55°C` → **`45°C / 40°C`**
- **Discharge OT / UT Release:** `65°C→60°C`, release `60°C→50°C`; DSG UT `-20°C` unchanged, release `-15°C→-10°C`
- **Balancing Start:** `4.00 V` → **`3.90 V`** (delta unchanged `0.030 V`)
- **Charge OCP / Delay:** `70 A / 16 ms` → **`37 A / 96 ms`**
- **Discharge OCP / Delay:** `80 A / 15 ms` → **`150 A / 295 ms`**
- **AFE SCD Config (`0x23`/`0x24`):** Level `4` / Delay `11` → Level `1` / Delay `12`
- **Full-Charge Target (`EEPROM 0xB4`):** `87.15 V / 1.75 A` → **`85.05 V / 3.50 A`**

### 3.2 Core Protection Task (`FUN_080109cc_v30 @ 0x08010B64`)

- Retains the hard secondary safety guardrails: Cell OVP `4.30 / 4.25 V`, Cell UVP `2.90 / 3.20 V`, Pack avg cell `4.25..4.30 V` / `3.00..3.20 V`, CHG OT `53 / 50°C`, CHG UT `2 / 5°C`, DSG OT `60 / 51°C`, DSG UT `-15 / -10°C`, imbalance `>= 0.50 V`, temp diff `> 15°C`, dead-cell `<= 1.80 V`, MOS OT `90 / 75°C`.
- **Key behavioral upgrade:** Replaces raw `NTC min/max` reads with filtered `0x2002089C` (`min_temp_c`) and `0x200208A0` (`max_temp_c`) produced by `SUB_0x0800976C`.

---

## 4. Newly Added V3.0 Subsystems

### 4.1 NTC Median / Outlier Rejection Filter (`SUB_0x0800976C` + `NEW_FUN_0x08023C0C`)
- Uses bubble sort (`NEW_FUN_0x08023C0C @ 0x08023C0C`) on all 4 NTC temperature readings.
- Rejects broken/shorted thermistors (`T <= -40°C` or `T >= 120°C`).
- Rejects isolated single-sensor spikes deviating `>= 20°C` from neighbor readings.
- Updates `0x2002089C` (`min_temp_c`) and `0x200208A0` (`max_temp_c`). Invoked first inside `SUB_0x08024128` (called from `0x080204B4`).
- `FUN_08009144_v30` also expanded (`+132 B`) for open-NTC smoothing.

### 4.2 Secondary CHG/DSG Temperature Protection (`SUB_0x08023E10`, `SUB_0x08023F9C`, `SUB_0x08024128`)
- `SUB_0x08024128` calls `SUB_0x0800976C` followed by `SUB_0x08023E10` (CHG OT/UT state machine) and tail-branches to `SUB_0x08023F9C` (DSG OT/UT state machine).
- Compares filtered `min_temp_c`/`max_temp_c` against dynamic protection thresholds (`0x20021474`), opening CHG (`FUN_0800ac9c_v30`, events `(0x0F, 9)` / `(0x11, 0x0B)`, EEPROM counters `0x1C4`/`0x1C6`) or DSG (`FUN_0800c940_v30`, events `(0x10, 8)` / `(0x12, 0x0A)`, counters `0x1C8`/`0x1CA`).

### 4.3 Thermal-Jump & Rapid Cell Voltage-Drop Detector (`0x08011694..0x08011C4C`)
- Tail-called from `FUN_0801f860_v30 @ 0x08020524`. Gated by a 10-tick startup warmup (`0x200208B6 == 10`).
- **Event `0xD3`:** Tracks a 4-sample sliding window (`0x20020C00`) across 4 NTC channels. Any rise `>= +3°C` (within `-40 < T < 120°C`) sets a `60`-tick thermal latch and logs `FUN_08019844(0, 0xD3)`.
- **Event `0xD5`:** Tracks a second 4-sample bank (`0x20020CA0`). A rise `>= +3°C` while `max_temp >= 65°C` logs `(0, 0xD5)` and immediately opens CHG & DSG FETs (`FUN_0800ac9c_v30` + `FUN_0800c8f4_v30`).
- **Event `0xD4`:** Tracks a 6-sample voltage window across all 21 cells (`0x20020D40`). If `v_newest < 0.75f * v_oldest` while the thermal latch is active, logs `(0, 0xD4)` and opens both CHG & DSG FETs.

### 4.4 Hardware Fault Pin Monitor (`SUB_0x08017AD8 @ 0x08017AD8`)
- Called from `FUN_0801f860_v30 @ 0x080204FC`. Polls `GPIOB->PID` (`0x40010C08`).
- When active (`[0x200215A0+0x4C]` and `+0x4D` non-zero), debounces **PB12** (`0x1000`, `>= 10` ticks -> sets `[0x20020660+0x0F]`, logs `0xFA`) and **PB13** (`0x2000`, `>= 10` ticks -> sets `[0x20020660+0x0E]`, logs `0xFB`).

### 4.5 Remote Reset & Shutdown Handler (`0x08017FBC..0x08018042`)
- Tail-called from `FUN_0801f88a_v30` -> `FUN_0801f89c_v30 @ 0x08020558`. Monitors `[0x2002053E+8]`:
  - **Bit 0 (`0x01`):** Flushes EEPROM (`FUN_0801975c_v30`), logs `(0, 0x64)`, delays 20 ticks (`FUN_0800db18_v30`), triggers `SCB->AIRCR = (AIRCR & 0x700) | 0x05FA0004` (`SYSRESETREQ`).
  - **Bits 4..5 (`0x30`):** Bit 5 logs `(0, 0xBE)`, bit 4 logs `(0, 0xC0)`, flushes EEPROM, logs `(0, 0x02)`, increments EEPROM counter `0x1E6`, delays 20 ticks, and tail-calls `FUN_08016e44_v30` (AFE shutdown/sleep).

### 4.6 SOC / SOH / Balancing & Self-Discharge
- **Capacity-Ratio SOH (`FUN_080207fc_v30 @ 0x08021410`):** Replaced cycle-count formula `(300 - cycles)*...` with `(actual_cap / (float)design_cap) * 1.01 + 0.5`, clamped `0..100` (`100` when `design_cap == 0`), stored to both `0x20020004` and `0x20020AEF`.
- **Self-Discharge / Capacity Init (`FUN_080159fc_v30` + `SUB_0x080163D4`):** Adds `67200.0f` mAh / `0.00025f` self-discharge slope handling alongside EEPROM `0xB4`/`0x193` verification.
- **Cell Balancing (`FUN_0800b8dc_v30 @ 0x0800BB5C`):** Adds high-voltage gate check against `0x20020A88` (`20.0f`).
- **AFE Fault Parser (`FUN_0800f670_v30 @ 0x0800F8F4`):** Expanded (`480 → 492 B`) for `0x20020AC0`/`0x20020A83` flag handling and fault logs `0x1E..0x22`.

### 4.7 Communications, Parallel Mode & Mode Timeout
- **CAN Telemetry (`FUN_0801f044_v30 @ 0x0801FC54`):** Uses filtered `min_temp_c` (`0x2002089C`) and `max_temp_c` (`0x200208A0`) `+ 40` in payload bytes `4..5` and references `0x200206E2`.
- **Parallel Dual-Pack Arbitration (`FUN_08011a60_v30 @ 0x08012248`):** Uses `spec.param_a` (`0x200206E3`, default `5`) and `spec.param_b` (`0x200206E4`, default `10`) plus updated helpers `SUB_0x0800C824` and `SUB_0x0800C928`.
- **UART `0xEA 0xD1` CMD `0x28` (`FUN_0801ca54_v30` -> `SUB_0x0802413C` / `SUB_0x08024280`):** Adds read (`0x28`) and write (`0xFF 0x12`) handlers for `0x200206E0` parameters stored as 2-byte Big-Endian `val × 100` in EEPROM `0x4E` (`spec_float`), `0x50` (`spec_u16`), `0x52` (`param_a <= 100`), and `0x54` (`param_b <= 100`), initialized at boot by `NEW_FUN_0x080147E8 @ 0x080147E8`.
- **Mode Timeout (`SUB_0x0800C4BC`):** Clears `[0x20020543]` back to `0` after 5 consecutive ticks in state `2` or `3`.

---

## 5. Removed V28 Features

| V28 Function | V28 Role | V3.0 Status |
| :--- | :--- | :--- |
| `FUN_0800fc48` (`244 B`) | 5-stage LED SOC bar-graph driver | **Shrunk to 4 B** (fallthrough into `FUN_0800fd3c_v30`) |
| `FUN_0800d960` (`104 B`) | LED/GPIO helper | **Removed** (`0 B`) |
| `FUN_0800f610` (`96 B`) | GPIO bit clear helper | **Removed** (`0 B`) |
| `FUN_08017cc8` (`24 B`) | LED/GPIO mask helper | **Removed** (`0 B`) |
| `FUN_08020684` (`168 B`) | LED blink / GPIO pin setter | **Removed** (`0 B`) |

---

## 6. V3.0 Safe-Patch Address Map

| Symbol | V28 Address | V3.0 Address | Status |
| :--- | :--- | :--- | :--- |
| Super-loop | `0x08021748` | **`0x080223B0`** | `RELOCATED_IDENTICAL` (`272 B`) |
| CAN / OTA `CMD 0x1A` (`0x28A`) | `0x0801F77C` | **`0x080203EC`** | `RELOCATED_IDENTICAL` (`60 B`) |
| CAN Frame Builder | `0x0801F044` | **`0x0801FC54`** | `MODIFIED` (`888 B`) |
| Protection State Machine | `0x080109CC` | **`0x08010B64`** | `MODIFIED` (`1,428 B`) |
| SOH Calculator | `0x080207FC` | **`0x08021412`** | `MODIFIED` (`110 B`) |
| **Free Flash Code Cave** | `0x080242C0..0x08027FFF` (+ `0x08023800`) | **`0x08024AC0..0x08027FFF`** (`13,632 B`) | Only `0x08024AC0+` is safe! |
