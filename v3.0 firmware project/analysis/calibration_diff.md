# V28 vs V3.0 Calibration & SRAM Parameter Diff

**Firmware V28:** `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22` (`115,392 B` container, CRC32 `0x0580B0C9`)  
**Firmware V3.0:** `7494.005311.SPB24-DVC24-006-1010-A05.唯电双电21s70AhNCM.CAN(250k).V3.0.DL.260729.DBA562CB.hex` (`117,504 B` container, CRC32 `0xDBA562CB`, Sum32 `0x00BB6586`)

---

## 1. Scatterload & Memory Region Comparison

| Region | Target SRAM | V28 Size | V3.0 Size | Delta | Status |
| :--- | :--- | ---: | ---: | ---: | :--- |
| Region 0 (RW Config & Tables) | `0x20020000` | 2,960 B (`0x0B90`) | 3,000 B (`0x0BB8`) | +40 B | Modified (`0x20020460..0x200204AA`, new structs @ `0x20020660..0x200208B8`, `0x20020A88`, struct shifts `-14`/`-4`/`+48`/`+56`) |
| Region 1 (Main `.data`) | `0x20000000` | 6,040 B (`0x1798`) | 6,040 B (`0x1798`) | 0 B | **100% Bit-Identical** |
| Region 2 (ZI `.bss`) | `0x20020B90` (V28) -> `0x20020BB8` (V3.0) | 12,176 B | 12,632 B (`0x3158`) | +456 B | Expanded (`0x20020C00`, `0x20020CA0`, `0x20020D40` thermal & voltage sliding windows; `Initial_MSP = 0x20023D10`) |

---

## 2. Unchanged Calibration Data (Bit-Identical After Alignment)

True byte-aligned comparison between `analysis/region0_v28.bin` and `analysis/region0_v30.bin` confirms that the core electrochemical characterization of the **21s 70Ah NCM** pack did **not** change:

| Block | V28 SRAM | V3.0 SRAM | Size | Verification |
| :--- | :--- | :--- | ---: | :--- |
| Design Capacity (`8,000,000` / `0x007A1200`) + SOH LUT floats | `0x20020000` | `0x20020000` | 76 B | Identical |
| 100-Point OCV -> SOC LUT (`3000..4141 mV`, index 99..0) | `0x2002004C` | `0x2002004C` | 400 B | Identical |
| 161-Point 10k NTC LUT (`-40°C..+120°C`, `228.238..0.5623 kΩ`) | `0x200201DC` | `0x200201DC` | 644 B | Identical |
| EEPROM `0x140` Secondary Limits Flag Block (24 B, CRC `0x15D`) | `0x200204C0` | `0x200204C0` | 24 B | Identical |
| **Table 1:** `21×12` Discharge C-Rate / Derating Matrix (`%`) | `0x20020572` | `0x20020564` | 252 B | **0 byte diffs** (shifted `-14 B`) |
| **Table 2:** `21×13` Charge C-Rate / Derating Matrix (`%`) | `0x20020720` | `0x2002071C` | 273 B | **0 byte diffs** (shifted `-4 B`) |

> [!NOTE]
> Previous apparent differences at `0x20020945`, `0x20020A94`, `0x20020AAC`, `0x20020AB0`, and `0x200209C8` were pure address shifts caused by V3.0 inserting structs ahead of them (`+48 B` up to `0x20020A88`, then `+56 B` after inserting `20.0f` (`0x41A00000`) at `0x20020A88..0x20020A8F`). When aligned by `+48 B` and `+56 B`, the entire tail `0x20020890..0x20020B8F` matches except for one trailing zero byte (`V28 0x20020B6A = 0x0A` -> `V30 0x20020BA2 = 0x00`).

---

## 3. Changed Factory EEPROM Defaults (`0x20020460..0x200204AA`)

Unpacked at boot / factory reset by `FUN_0801301c` and its helpers (`FUN_0801571c`, `FUN_08015768`, `FUN_08015f2c`, `FUN_08012f98`, `FUN_080155cc`, `FUN_080141cc`):

### 3.1 EEPROM Block `0x20` (`0x20020460..0x2002047F`, 32 B, CRC @ `0x15F`)

| Byte Offset | Parameter | Decode Formula | V28 Raw | V28 Value | V3.0 Raw | V3.0 Value | Change |
| :---: | :--- | :--- | :---: | :--- | :---: | :--- | :--- |
| `[0x01]` | CHG OCP Trip | `(b[1] + 1) A` (when flag `=0`) | `0x45` (69) | **70 A** | `0x24` (36) | **37 A** | `-33 A` |
| `[0x02]` | Cell OVP Trip | `b[2]/100 + 2.0` | `0xE1` (225) | **4.250 V** | `0xD7` (215) | **4.150 V** | `-0.100 V` |
| `[0x03]` | Cell OVP Delay | `(b[3]&0x7F)*100 - 300` ms | `0x09` (9) | **600 ms** | `0x0E` (14) | **1100 ms** | `+500 ms` |
| `[0x04]` | Cell UVP Trip | `b[4]/20 + 0.7` | `0x2A` (42) | **2.800 V** | `0x2E` (46) | **3.000 V** | `+0.200 V` |
| `[0x05]` | Cell UVP Delay | `(b[5]&0x7F)*100 - 300` ms | `0x09` (9) | **600 ms** | `0x27` (39) | **3600 ms** | `+3000 ms` |
| `[0x06]` | Cell OVP Release | `OVP_trip - b[6]*0.01` | `0x14` (20) | **4.050 V** | `0x0F` (15) | **4.000 V** | `-0.050 V` (`hyst -50 mV`) |
| `[0x07]` | Cell UVP Release | `UVP_trip + b[7]*0.01` | `0x14` (20) | **3.000 V** | `0x0A` (10) | **3.100 V** | `+0.100 V` (`hyst -100 mV`) |
| `[0x0A]` | DSG OT Trip | `b[10] + 30` | `0x23` (35) | **65 °C** | `0x1E` (30) | **60 °C** | `-5 °C` |
| `[0x0B]` | DSG OT Release | `b[11] + 30` | `0x1E` (30) | **60 °C** | `0x14` (20) | **50 °C** | `-10 °C` |
| `[0x0C]` | DSG UT Trip | `b[12] - 40` | `0x14` (20) | **-20 °C** | `0x14` (20) | **-20 °C** | Unchanged |
| `[0x0D]` | DSG UT Release | `b[13] - 40` | `0x19` (25) | **-15 °C** | `0x1E` (30) | **-10 °C** | `+5 °C` |
| `[0x0E]` | CHG OT Trip | `b[14] + 30` | `0x1E` (30) | **60 °C** | `0x0F` (15) | **45 °C** | `-15 °C` |
| `[0x0F]` | CHG OT Release | `b[15] + 30` | `0x19` (25) | **55 °C** | `0x0A` (10) | **40 °C** | `-15 °C` |
| `[0x12]` | Balance Start V | `b[18]*0.05 + 2.0` | `0x28` (40) | **4.000 V** | `0x26` (38) | **3.900 V** | `-0.100 V` |
| `[0x14]` | DSG OCP Trip | `(b[20] + 1) A` | `0x4F` (79) | **80 A** | `0x95` (149) | **150 A** | `+70 A` |
| `[0x15]` | DSG OCP Delay | `(b[21] + 1)*10 - 5` ms | `0x01` (1) | **15 ms** | `0x1D` (29) | **295 ms** | `+280 ms` |
| `[0x16]` | CHG OCP Delay | `(b[22] + 1)*10 - 4` ms | `0x01` (1) | **16 ms** | `0x09` (9) | **96 ms** | `+80 ms` |
| `[0x17]` | AFE SCD Level | `b[23]` (packed `b[23] + 16*b[24]` / `8*b[24]`) | `0x04` (4) | **Level 4** | `0x01` (1) | **Level 1** | Lower SCD threshold |
| `[0x18]` | AFE SCD Delay Code | `b[24]` | `0x0B` (11) | **Code 11** | `0x0C` (12) | **Code 12** | `+1 step` |
| `[0x1A]` | Cell UVP Rel Delay | `(b[26] + 1)*1000 - 300` ms | `0x01` (1) | **1700 ms** | `0x03` (3) | **3700 ms** | `+2000 ms` |

### 3.2 EEPROM Block `0x120` (`0x20020480..0x2002049D`, 30 B, CRC @ `0x15E`)

| Byte Offset | Parameter | Decode Formula | V28 Raw | V28 Value | V3.0 Raw | V3.0 Value |
| :---: | :--- | :--- | :---: | :--- | :---: | :--- |
| `[0x02..0x03]` | Pack OVP Trip | `BE16 / 100.0` | `0x22B3` | **88.83 V** | `0x220B` | **87.15 V** (`21×4.15 V`) |
| `[0x04..0x05]` | Pack OVP Release | `BE16 / 100.0` | `0x21A2` | **86.10 V** | `0x20D0` | **84.00 V** (`21×4.00 V`) |
| `[0x06..0x07]` | Pack UVP Trip | `BE16 / 100.0` | `0x17CA` | **60.90 V** | `0x189C` | **63.00 V** (`21×3.00 V`) |
| `[0x08..0x09]` | Pack UVP Release | `BE16 / 100.0` | `0x189C` | **63.00 V** | `0x196E` | **65.10 V** (`21×3.10 V`) |
| `[0x1C..0x1D]` | Cell Sleep/UVP Cutoff | `BE16 mV` | `0x0B54` | **2900 mV** | `0x0BB8` | **3000 mV** |

### 3.3 EEPROM Block `0xB4` (`0x200204A0..0x200204AA`, 11 B, CRC @ `0x15C`)

| Byte Offset | Parameter | Decode Formula | V28 Raw | V28 Value | V3.0 Raw | V3.0 Value |
| :---: | :--- | :--- | :---: | :--- | :---: | :--- |
| `[0x00..0x01]` | Full-Charge Pack Voltage | `BE16 / 100.0` | `0x220B` | **87.15 V** | `0x2139` | **85.05 V** (`21×4.05 V`) |
| `[0x02..0x03]` | Full-Charge Tail Current | `BE16 * 0.01 A` | `0x00AF` | **1.75 A** | `0x015E` | **3.50 A** (`0.05 C` of 70 Ah) |

---

## 4. New V3.0 Configurable & Runtime SRAM Structures

| SRAM Address | Struct / Field | Default Value | EEPROM Address | Access Functions |
| :--- | :--- | :--- | :--- | :--- |
| `0x200206E3` | `spec.param_a` (`u8`, capped `<= 100`) | `5` (`0x05`) | `0x52` | `0x080147E8`, `0x0802413C/280`, `FUN_08011a60_v30` |
| `0x200206E4` | `spec.param_b` (`u8`, capped `<= 100`) | `10` (`0x0A`) | `0x54` | `0x080147E8`, `0x0802413C/280`, `FUN_08011a60_v30` |
| `0x200206E6` | `spec.spec_u16` (`u16`) | `1` (`0x0001`) | `0x50` | `0x080147E8`, `0x0802413C/280` |
| `0x20020700` | `spec.spec_float` (`f32`, scaled `*100` over UART) | `0.1f` (`0x3DCCCCCD`) | `0x4E` | `0x080147E8`, `0x0802413C/280` |
| `0x2002089C` | `filtered_temp.min_temp_c` (`i32`) | `0` | Runtime | `SUB_0x0800976C`, `FUN_080109cc_v30`, `SUB_0x08023E10/F9C`, `FUN_0801f044_v30` |
| `0x200208A0` | `filtered_temp.max_temp_c` (`i32`) | `0` | Runtime | `SUB_0x0800976C`, `FUN_080109cc_v30`, `SUB_0x08023E10/F9C`, `FUN_0801f044_v30` |
| `0x20020A88` | Balancing high-voltage condition threshold (`f32`) | `20.0f` (`0x41A00000`) | Const RW | `FUN_0800b8dc_v30` |
