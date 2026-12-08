# BMS Firmware V3.0 Reverse Engineering & Binary-Faithful Reconstruction Summary

**Input Binary:** [7494.005311.SPB24-DVC24-006-1010-A05.唯电双电21s70AhNCM.CAN(250k).V3.0.DL.260729.DBA562CB.hex](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/input/7494.005311.SPB24-DVC24-006-1010-A05.%E5%94%AF%E7%94%B5%E5%8F%8C%E7%94%B521s70AhNCM.CAN%28250k%29.V3.0.DL.260729.DBA562CB.hex)  
**Target Architecture:** Nations Technologies N32G45x (ARM Cortex-M4F, Thumb-2, FPv4-SP-D16) + DVC1124 AFE  
**Pack Configuration:** 21S 70Ah NCM, Dual-Battery Parallel (`0x14` Master / `0x1D` Slave), 250 kbps CAN  
**Workspace Scope:** Strictly isolated inside `v3.0 firmware project/`

---

## 1. Container Extraction, Scatterload & Binary Verification

Verified by [extract_v30.py](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/scripts/extract_v30.py) and recorded in [container_report.json](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/analysis/container_report.json):

| Metric | V3.0 Verified Value |
| :--- | :--- |
| **Header ID String** | `SPB_BMS_ID:7347-SPB24-DVC24-006-1010-A22` |
| **Outer `.hex` CRC32** | `0xDBA562CB` (`CRC32 match: True`) |
| **Header BE Sum32** | `0x00BB6586` (`Sum32 match: True`) |
| **Exact Byte-for-Byte Repack Round-Trip** | `True` |
| **Container Length** | `117,504 B` (`64 B` vendor header + `117,440 B` app image) |
| **Application Flash Range** | `0x08008000..0x08024ABF` (`117,440 B`) |
| **Free Flash Code Cave** | `0x08024AC0..0x08027FFF` (`13,632 B`; V28's `0x08023800` cave is now occupied by V3.0 code `0x08023E10..0x080244AC`) |
| **Initial MSP / Reset Handler** | `0x20023D10` / `0x080081B1` |
| **Keil Scatterload RegionTable** | `0x080244AC` |
| **Region 0 (`0x20020000`)** | `3,000 B` (`0x0BB8`) decompressed from `0x080244DC` via `0x08008820` |
| **Region 1 (`0x20000000`)** | `6,040 B` (`0x1798`) decompressed from `0x08024A58` via `0x08008820` (**100% bit-identical to V28**) |
| **Region 2 (`0x20020BB8` ZI `.bss`)** | `12,632 B` (`0x3158`) zero-initialized via `__scatterload_zeroinit @ 0x08023BFC` (ends at `0x20023D10`) |

### V28 → V3.0 Function Mapping Summary

Generated via [analyze_v30.py](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/scripts/analyze_v30.py) into [function_map.csv](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/analysis/function_map.csv) and annotated in [v30_changed_and_new_disasm.txt](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/decompiled/v30_changed_and_new_disasm.txt):

- **46** functions: Identical at the same Flash address
- **422** functions: Relocated with identical logic (`RELOCATED_IDENTICAL`)
- **54** functions: Modified in V3.0 (`MODIFIED`)
- **4** functions: Completely removed (`REMOVED` — `FUN_0800d960`, `FUN_0800f610`, `FUN_08017cc8`, `FUN_08020684`), plus `FUN_0800fc48` shrunk to a 4-byte fallthrough
- **4** new code hunks inserted (`0x08011694..0x08011C4C`, `0x080147E8`, `0x08017FBC`, `0x08023C0C..0x080244AB`)

---

## 2. Key Verified V28 → V3.0 Changes

Full parameter and architectural comparisons are stored in [V28_vs_V30_CHANGELOG.md](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/docs/V28_vs_V30_CHANGELOG.md), [calibration_diff.md](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/analysis/calibration_diff.md), [calibration_v30.json](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/analysis/calibration_v30.json), and [knowledge_base_v30.md](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/docs/knowledge_base_v30.md).

### 2.1 Factory EEPROM Defaults Diff (`0x20020460..0x200204AA`)

| Block | Parameter | V28 Default | V3.0 Default |
| :--- | :--- | :--- | :--- |
| `EEPROM 0x20` (`CRC 0x15F`) | Cell OVP Trip / Release / Delay | `4.250 V / 4.050 V (600 ms)` | **`4.150 V / 4.000 V (1100 ms)`** |
| `EEPROM 0x20` | Cell UVP Trip / Release / Delay | `2.800 V / 3.000 V (600 ms)` | **`3.000 V / 3.100 V (3600 ms)`** |
| `EEPROM 0x20` | Cell UVP Release Delay | `1700 ms` | **`3700 ms`** |
| `EEPROM 0x20` | CHG OT Trip / Release | `60°C / 55°C` | **`45°C / 40°C`** |
| `EEPROM 0x20` | DSG OT Trip / Release | `65°C / 60°C` | **`60°C / 50°C`** |
| `EEPROM 0x20` | DSG UT Trip / Release | `-20°C / -15°C` | `-20°C` / **`-10°C`** |
| `EEPROM 0x20` | Balancing Start Voltage / Delta | `4.000 V` / `0.030 V` | **`3.900 V`** / `0.030 V` |
| `EEPROM 0x20` | CHG OCP Trip / Delay | `70 A / 16 ms` | **`37 A / 96 ms`** |
| `EEPROM 0x20` | DSG OCP Trip / Delay | `80 A / 15 ms` | **`150 A / 295 ms`** |
| `EEPROM 0x20` | AFE SCD Level / Delay Code | Level `4` / Delay `11` | **Level `1` / Delay `12`** |
| `EEPROM 0x120` (`CRC 0x15E`) | Pack OVP Trip / Release | `88.83 V / 86.10 V` | **`87.15 V / 84.00 V`** |
| `EEPROM 0x120` | Pack UVP Trip / Release | `60.90 V / 63.00 V` | **`63.00 V / 65.10 V`** |
| `EEPROM 0x120` | Cell Sleep / UVP Cutoff | `2900 mV` | **`3000 mV`** |
| `EEPROM 0xB4` (`CRC 0x15C`) | Full-Charge Pack Voltage / Tail Current | `87.15 V / 1.75 A` | **`85.05 V / 3.50 A`** |

**Bit-Identical Unchanged Blocks:** `OCV_MV[100]` (`0x2002004C..0x200201DB`), `NTC_KOHM[161]` (`0x200201DC..0x2002045F`), `TABLE1_DSG[21][12]` (`0x20020564`, `0.1 C`), `TABLE2_CHG[21][13]` (`0x2002071C`, `0.01 C`), `EEPROM 0x140` (`0x200204C0`), and `Region 1` (`0x20000000`, `6,040 B`).

### 2.2 Core Guardrails, New Monitors & Behavioral Changes

- **Hardcoded Core Protection Guardrails (`FUN_080109cc_v30 @ 0x08010B64`):** Cell OVP `4.30 V / 4.25 V` (5 ticks), Cell UVP `2.90 V / 3.20 V` (5 ticks), Pack avg UVP `3.00 V / 3.20 V` (5 ticks), CHG OT `53 / 50°C` (5 ticks), CHG UT `2 / 5°C` (5 ticks), DSG OT `60 / 51°C` (6 ticks), DSG UT `-15 / -10°C` (6 ticks), Imbalance `>= 0.50 V` (6 ticks), Temp diff `> 15°C`, Dead-cell `<= 1.80 V` (6 ticks), MOS OT `90 / 75°C` (6 ticks). Switched to filtered NTC min/max (`0x2002089C`/`0x200208A0`).
- **NTC Median/Outlier Filter (`SUB_0x0800976C` + Bubble Sort `NEW_FUN_0x08023C0C @ 0x08023C0C`):** Discards disconnected/shorted NTC values (`<= -40°C` / `>= 120°C`) and `>= 20°C` isolated single-sensor spikes before feeding `FUN_080109cc_v30`, secondary CHG/DSG temp state machines (`SUB_0x08023E10`, `SUB_0x08023F9C`, events `0x08..0x12`, counters `0x1C4..0x1CA`), and CAN status frames (`FUN_0801f044_v30 @ 0x0801FC54`).
- **Rapid Thermal-Jump & Cell Voltage-Drop Detector (`0x08011694..0x08011C4C`):** Gated behind a `10`-tick startup warmup (`0x200208B6`):
  - `0xD3`: Any NTC channel rises `>= +3°C` across a 4-sample window (`0x20020C00`) → sets a `60`-tick thermal latch and logs event `0xD3`.
  - `0xD5`: Second bank rises `>= +3°C` (`0x20020CA0`) while `max_temp >= 65°C` → logs `0xD5` and opens both CHG & DSG FETs.
  - `0xD4`: Any cell drops `< 0.75 × oldest` across a 6-sample window (`0x20020D40`) while thermal latch is active → logs `0xD4` and opens both CHG & DSG FETs.
- **Hardware Pin & Remote Control Monitors:**
  - `SUB_0x08017AD8`: Polls `GPIOB->PID` (`0x40010C08`) on `PB12` (`0x1000` -> event `0xFA`) and `PB13` (`0x2000` -> event `0xFB`) with `10`-tick debounce (`> 9`, capped `12`).
  - `NEW_HUNK @ 0x08017FBC`: Inspects `[0x2002053E+8]`: bit 0 (`0x01`) flushes EEPROM, logs `0x64`, and triggers `SCB->AIRCR = 0x05FA0004` reset; bits `0x30` log `0xBE`/`0xC0` and `0x02`, increment EEPROM counter `0x1E6`, and enter AFE shutdown (`FUN_08016e44_v30`).
  - `SUB_0x0800C4BC`: Clears `[0x20020543]` back to `0` after 5 consecutive ticks in state `2` or `3`.
- **Balancing, SOH, Self-Discharge & Parallel Spec Config (`0x200206E0`):**
  - **Capacity-Ratio SOH (`FUN_080207fc_v30 @ 0x08021412`):** Replaces cycle decay with `(uint8_t)clamp((actual_cap / (float)design_cap) * 1.01 + 0.5, 0, 100)` (`100` when `design_cap == 0`).
  - **Balancing (`FUN_0800b8dc_v30 @ 0x0800BB5C`):** Adds `20.0f` (`0x20020A88`) gate check; **AFE parser (`FUN_0800f670_v30`)** logs `0x1E..0x22`; **Self-discharge (`SUB_0x080163D4`)** uses `67200.0f` mAh / `0.00025f` slope.
  - **Spec Struct `0x200206E0` + UART `0xEA D1` CMD `0x28`:** Backed by 2-byte Big-Endian (`×100`) EEPROM `0x4E` (`spec_float = 0.1f`), `0x50` (`spec_u16 = 1`), `0x52` (`param_a = 5 <= 100`), `0x54` (`param_b = 10 <= 100`). Read (`CMD 0x28 @ 0x0802413C`, 22-byte body + 2-byte CRC) and write (`0xFF 0x12 @ 0x08024280`, ACK `0xFF 0xFF`) are initialized at boot by `NEW_FUN_0x080147E8 @ 0x080147E8` and parameterize parallel pack arbitration (`FUN_08011a60_v30`).
- **Removed V28 Features:** 5-stage LED SOC bar-graph (`FUN_0800fc48` shrunk to 4-byte fallthrough into `FUN_0800fd3c_v30`) and 4 GPIO/LED helpers (`FUN_0800d960`, `FUN_0800f610`, `FUN_08017cc8`, `FUN_08020684`) are absent in V3.0.
- **Key V3.0 Addresses:** Super-loop `FUN_08021748_v30 @ 0x080223B0`; CAN OTA `CMD 0x1A` (`0x28A`) handler `FUN_0801f77c_v30 @ 0x080203EC`.

---

## 3. Binary-Faithful C11 Reconstruction & Verification

Implemented inside `v3.0 firmware project/firmware_source/` strictly matching verified V3.0 binary routines (no synthetic V28 OCV shift, no removed LED/GPIO paths):

- **Build & Target Files:** [Makefile](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/Makefile), [README.md](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/README.md), [n32g45x_flash.ld](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/n32g45x_flash.ld), [n32g45x.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/cmsis/n32g45x.h), [startup_n32g45x.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/cmsis/startup_n32g45x.c)
- **Headers (`include/`):** [bms_config.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_config.h), [bms_types.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_types.h), [bms_ocv.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_ocv.h), [bms_core.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_core.h), [dvc1124_afe.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/dvc1124_afe.h), [bms_parallel.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_parallel.h), [bms_can.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_can.h), [bms_modbus.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_modbus.h), [bms_storage.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_storage.h), [bms_hal.h](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/include/bms_hal.h)
- **Source & Unit Tests (`src/`, `tests/`):** [bms_ocv.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_ocv.c), [bms_core.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_core.c), [dvc1124_afe.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/dvc1124_afe.c), [bms_parallel.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c), [bms_can.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_can.c), [bms_modbus.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_modbus.c), [bms_storage.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_storage.c), [bms_hal.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/bms_hal.c), [main.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/src/main.c), [test_bms_v30.c](file:///d:/Yatri/battery%20system/projects/BMS_FIRMWARE/v3.0%20firmware%20project/firmware_source/tests/test_bms_v30.c)

### Verification Results

| Check | Outcome |
| :--- | :--- |
| `python "v3.0 firmware project\scripts\extract_v30.py"` | Passed (`CRC32 match: True`, `Sum32 match: True`, `Round-trip: True`) |
| `gcc.exe -std=c11 -Wall -Wextra -Werror -fsyntax-only ... src\main.c` | Passed (`0` errors, `0` warnings) |
| `gcc.exe -std=c11 -Wall -Wextra -Werror -DHOST_TEST ... tests\test_bms_v30.c` | **`BMS V3.0 Tests: 141 passed, 0 failed`** |
