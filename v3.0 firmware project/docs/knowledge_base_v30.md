# BMS Firmware V3.0 Reverse Engineering Knowledge Base

**Firmware Image:** `7494.005311.SPB24-DVC24-006-1010-A05.唯电双电21s70AhNCM.CAN(250k).V3.0.DL.260729.DBA562CB.hex`  
**Internal ID:** `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22`  
**MCU:** Nations Technologies N32G45x (ARM Cortex-M4F, Thumb-2, FPv4-SP-D16)  
**AFE:** DVC1124 (I2C + CRC8 poly `0x07`)  
**Pack Configuration:** 21S 70Ah NCM, Dual-Battery Parallel (`0x14` Master / `0x1D` Slave), 250 kbps CAN

---

## 1. Container Format & Binary Layout

- **Intel HEX Record Structure:**
  - `0x08000000` bootloader region (`0x0000..0x7FFF`) is excluded from the `.hex` payload.
  - Application container spans `0x08008000..0x08024AFF` (`117,504` bytes total):
    - **64-byte Vendor Header (`0x08008000` shifted container pre-image / file offset `0..63`):**
      - Bytes `0x00..0x27`: ASCII `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22`
      - Byte `0x28`: `0x00`
      - Bytes `0x29..0x2C`: Big-Endian 32-bit byte-sum (`0x00BB6586`) over application binary
      - Bytes `0x2D..0x3F`: `0xFF` padding
    - **117,440-byte Application Image (`0x08008000..0x08024ABF`):**
      - Outer `.hex` CRC32: `0xDBA562CB`
      - `Initial_MSP`: `0x20023D10`
      - `Reset_Handler`: `0x080081B1`
- **Free Flash Cave:** `0x08024AC0..0x08027FFF` (`13,632 B`). (V28's `0x08023800` area is occupied by V3.0 code `0x08023E10..0x080244AC`.)

---

## 2. Keil Scatterload & SRAM Memory Map

Unpacked from `__scatterload` / `RegionTable @ 0x080244AC`:

| Region | Target Address | Size | Source / Init Method | Contents |
| :--- | :--- | ---: | :--- | :--- |
| Region 0 | `0x20020000` | `3,000 B` (`0x0BB8`) | `0x080244DC` (Keil LZ77 decompression) | SOH & OCV LUT, NTC LUT, Factory EEPROM seeds, Spec struct, C-Rate matrices, thresholds |
| Region 1 | `0x20000000` | `6,040 B` (`0x1798`) | `0x08024A58` (Keil LZ77 decompression) | Main runtime `.data` (bit-identical to V28) |
| Region 2 | `0x20020BB8` | `12,632 B` (`0x3158`) | `__scatterload_zeroinit @ 0x08023BFC` | Zero-init `.bss`, ending at `Initial_MSP = 0x20023D10` |

### Key Verified SRAM Addresses in V3.0

| SRAM Address | Symbol / Role | Notes |
| :--- | :--- | :--- |
| `0x20020000` | Design Capacity constant (`8,000,000` / `0x007A1200`) | Scaled `/100` in SOC/SOH |
| `0x20020004` | SOH (%) (`uint8_t` / `uint32_t`) | Also mirrored to `0x20020AEF` |
| `0x2002004C..0x200201DB` | `OCV_MV[100]` (`4141..3000 mV`) | Scanned reverse index `99 - soc` in `FUN_0801fc8c` |
| `0x200201DC..0x2002045F` | `NTC_KOHM[161]` (`-40°C..+120°C`, `228.238..0.5623 kΩ`) | 10k B=3950 thermistor table |
| `0x20020460..0x2002047F` | Factory EEPROM `0x20` seed (`32 B`, CRC `0x15F`) | Cell OVP/UVP, CHG/DSG OT/UT, OCP, SCD, balance |
| `0x20020480..0x2002049D` | Factory EEPROM `0x120` seed (`30 B`, CRC `0x15E`) | Pack OVP/UVP, cell sleep cutoff |
| `0x200204A0..0x200204AA` | Factory EEPROM `0xB4` seed (`11 B`, CRC `0x15C`) | Full-charge voltage (`85.05 V`) & tail current (`3.50 A`) |
| `0x200204C0..0x200204D7` | Factory EEPROM `0x140` seed (`24 B`, CRC `0x15D`) | Secondary flags |
| `0x2002053E` | Global runtime control block (`+0x08`: reset/shutdown flags, `+0x10`: DSG inhibit) | Accessed by `0x08017FBC`, `FUN_08010654_v30` |
| `0x20020543` | Comm/Mode state (`2` or `3` auto-clears after 5 ticks) | `SUB_0x0800C4BC` |
| `0x20020544` | Parallel pack CAN SID (`0x14` Master / `0x1D` Slave) | Checked in `FUN_08011a60_v30` |
| `0x20020564` | Table 1: `21×12` Discharge C-Rate matrix (`0.1 C`) | Indexed by `0x2002053E + 0x26` |
| `0x20020660` | Debounce/HW fault struct (`+0x0E`/`0x0F`, `+0x31..0x34`, `+0x36`) | PB12/PB13 + mode timeout |
| `0x200206E0` | Battery Spec config struct (`+0x02` mode, `+0x03` u8 `5`, `+0x04` u8 `10`, `+0x06` u16 `1`, `+0x20` f32 `0.1f`) | Backed by EEPROM `0x4E..0x54` |
| `0x2002071C` | Table 2: `21×13` Charge C-Rate matrix (`0.01 C`) | Charge current derating |
| `0x2002089C / 0x200208A0` | Filtered NTC `min_temp_c` / `max_temp_c` (`int32_t`) | Output of `SUB_0x0800976C` |
| `0x20020A88` | Balancing high-voltage/current threshold (`20.0f`) | Used in `FUN_0800b8dc_v30` |
| `0x20020C00 / 0x20020CA0 / 0x20020D40` | Sliding-window BSS arrays (`4×4×4 B` temp A, `4×4×4 B` temp B, `21×6×4 B` cell V) | Used by `0x08011694..0x08011C4C` |

---

## 3. Protection Architecture

### 3.1 Factory EEPROM Defaults (`0x20`, `0x120`, `0xB4`)

- **Cell OVP:** Trip `4.150 V` (`1100 ms` delay) / Release `4.000 V` (`1700 ms`)
- **Cell UVP:** Trip `3.000 V` (`3600 ms` delay) / Release `3.100 V` (`3700 ms`)
- **Pack OVP / UVP:** OVP `87.15 V / 84.00 V`; UVP `63.00 V / 65.10 V`; Sleep cell cutoff `3000 mV`
- **Temp Protection (EEPROM):** CHG OT `45 / 40°C`, CHG UT `0 / +5°C`, DSG OT `60 / 50°C`, DSG UT `-20 / -10°C`
- **OCP / SCD:** CHG OCP `37 A / 96 ms`, DSG OCP `150 A / 295 ms`, AFE SCD Level `1`, Delay Code `12`
- **Balancing & Full Charge:** Balance start `3.900 V`, delta `0.030 V`; Full charge `85.05 V`, tail `3.50 A`

### 3.2 Core Hardcoded Safety Guardrails (`FUN_080109cc_v30 @ 0x08010B64`)

Operates on filtered NTC min/max temperatures (`0x2002089C`/`0x200208A0`):
- Cell OVP `4.30 V / 4.25 V` (5 ticks), Cell UVP `2.90 V / 3.20 V` (5 ticks), Pack avg UVP `3.00 V / 3.20 V` (5 ticks)
- CHG OT `53 / 50°C` (5 ticks), CHG UT `2 / 5°C` (5 ticks)
- DSG OT `60 / 51°C` (6 ticks), DSG UT `-15 / -10°C` (6 ticks)
- Cell imbalance `>= 0.50 V` (6 ticks), Temp diff `> 15°C`, Dead-cell UVP `<= 1.80 V` (6 ticks), MOS OT `90 / 75°C` (6 ticks)

### 3.3 Specialized V3.0 Safety Monitors

- **NTC Median/Outlier Filter (`SUB_0x0800976C` + `NEW_FUN_0x08023C0C`):** Sorts valid readings (`-39..119°C`), drops `>= 20°C` extreme outliers when `>= 3` sensors are valid.
- **Secondary CHG/DSG Temp Guard (`SUB_0x08023E10`, `SUB_0x08023F9C` via `SUB_0x08024128`):** Logs events `0x08..0x12`, increments EEPROM counters `0x1C4..0x1CA`, opens CHG/DSG FETs independently.
- **Thermal-Jump & Vdrop Detector (`0x08011694..0x08011C4C`):** After `10` startup ticks:
  - `0xD3`: NTC channel rises `>= +3°C` across 4 samples -> `60`-tick thermal latch + event `0xD3`
  - `0xD5`: Bank B rises `>= +3°C` while `max_temp >= 65°C` -> event `0xD5` + opens CHG & DSG FETs
  - `0xD4`: Cell voltage drops `< 0.75 × oldest` across 6 samples while `0xD3` latch active -> event `0xD4` + opens CHG & DSG FETs
- **GPIOB Hardware Pin Monitor (`SUB_0x08017AD8`):** Debounces `PB12` (`0x1000` -> `0xFA`) and `PB13` (`0x2000` -> `0xFB`) for `10` ticks (`GPIOB->PID @ 0x40010C08`).
- **Remote Reset / Shutdown (`0x08017FBC`):** Bit 0 triggers EEPROM flush + `0x64` log + `SCB->AIRCR` (`0x05FA0004`); bits `0x30` log `0xBE`/`0xC0`/`0x02` + counter `0x1E6` + AFE sleep (`FUN_08016e44_v30`).

---

## 4. SOC, SOH & C-Rate Engine

- **OCV -> SOC (`FUN_0801fc8c`, `FUN_08020858_v30`):** Binary scan across `g_v30_ocv_mv_lut[99 - idx]` (`3000..4141 mV`) during rest; coulomb counting during active load.
- **SOH (`FUN_080207fc_v30 @ 0x08021412`):** `(uint8_t)clamp(((actual_cap / (float)design_cap) * 1.01 + 0.5), 0, 100)` (or `100` if `design_cap == 0`).
- **Self-Discharge (`SUB_0x080163D4`):** `67200.0f` mAh base / `0.00025f` slope.
- **Charge C-Rate (`FUN_080103c8_v30 @ 0x08010564`):** `21×13` LUT (`0.01 C * design_Ah`), using `min_temp_c` if `< 0°C` else `max_temp_c`.
- **Discharge C-Rate (`FUN_08010654_v30 @ 0x080107F0`):** `21×12` LUT (`0.1 C * design_Ah`), returns `1` immediately when `[0x2002053E+0x10]` inhibit is set.

---

## 5. Communications & Key V3.0 Addresses

- **CAN Bus (250 kbps):** Master `0x14`, Slave `0x1D`, OTA reset ID `0x28A` (`CMD 0x1A` @ `FUN_0801f77c_v30 @ 0x080203EC`). `FUN_0801f044_v30 @ 0x0801FC54` packs filtered `min_temp_c + 40` and `max_temp_c + 40` in `data[4..5]`.
- **UART / BLE / RS485 (`0xEA 0xD1`, `FUN_0801ca54_v30 @ 0x0801D5A4`):** Supports **CMD `0x28`** read (`0x0802413C`, 22-byte body + 2-byte CRC) and `0xFF 0x12` write (`0x08024280`, ACKs `0xFF 0xFF`), persisting `spec_float`, `spec_u16`, `param_a <= 100`, `param_b <= 100` as 2-byte Big-Endian `val × 100` at EEPROM `0x4E`, `0x50`, `0x52`, `0x54`.
- **Super-loop:** `0x080223B0` (`FUN_08021748_v30`).
- **LED SOC Bar-Graph (`FUN_0800fc48` + `FUN_0800d960/f610/17cc8/20684`):** Removed in V3.0.

---

## 6. Dual-Pack Parallel Charging Priority, Isolation Handshake & J1939 Delegation

- **Unchanged from V28 (`RELOCATED_IDENTICAL`):**
  - Serial number role arbitration (`FUN_0800c108` $\rightarrow$ `0x0800C3A0`).
  - Internal parallel CAN parser (`0x101`/`0x102`/`0x103`) & Slave `case 0..6` MOSFET executor (`FUN_08011474` $\rightarrow$ `0x08011C4C`).
  - Break-before-make isolation handshake (`0x82`/`0x83`/`0x84` for Master, `0x85`/`0x86`/`0x87` for Slave, `0x80`/`0x81` fault overrides).
- **V3.0 Upgrades in `FUN_08011a60_v30` (`@ 0x08012248`, ported in `src/bms_parallel.c`):**
  - **Slave UVP Always Pre-Charges First:** Anytime `peer_in_uvp` (`0x200206A8`) is set (even if Master is healthy), Slave charges first (`p+0x30 = 1`) until Slave reaches **`>= 10%` SOC**, then switches to Master.
  - **One-Shot Master $\rightarrow$ Slave Switch at `spec.param_b`:** On normal Master start (`p+0x2F = 1`), once **Master SOC `>= spec.param_b`** (`0x200206E4`, default `10%`, EEPROM `0x54`), Master performs a one-shot switch to Slave so Slave charges to 100% first, then switches back to finish Master to 100%.
  - **Configurable Discharge Reserve (`spec.param_a`):** Discharge reserve threshold uses `spec.param_a` (`0x200206E3`, default `5%`, EEPROM `0x52`) instead of a hardcoded 5%.
  - **Master UVP Clear in `0x82` & `0x2002083A` Guard:** Clears Master UVP latches during handshake `0x82` (`0x08012804..0x08012830`) and checks V3.0 secondary guard `0x2002083A` (`sec_chg_guard_block`).
- **V3.0 J1939 Charger Delegation (`FUN_0801a848_v30 @ 0x0801B318`, `0x1806E5F4`, ported in `src/bms_can.c`):**
  - Identical dual-pack delegation (Slave silent when `parallel_count >= 2`, `0.0 A` zero-current handover, Master/Slave/Sum routing, Both-Full STOP `Byte 4 = 1`), upgraded to use **median-filtered** `min_temp_c` (`0x2002089C`) and `max_temp_c` (`0x200208A0`).
