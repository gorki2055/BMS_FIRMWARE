# 100 C Programming Practice Questions for BMS Firmware Engineering

> **Target Platform:** Nations N32G452 (ARM Cortex-M4F @ 144MHz)  
> **System Target:** 21S 70Ah NCM Lithium-ion Battery Management System (BMS)  
> **Firmware Versions:** V2.8 Baseline & V3.0 Functional Safety Extension  
> **Topics:** Embedded C (C99/C11), Bit Manipulation, Pointer Architecture, Modbus RTU, CAN 2.0B, Analog Signal Chain, Digital Filtering, Automotive Protections, Parallel Batteries & Watchdog Concurrency.

---

## How to Use This Workbook

This workbook is structured into **8 progressive modules** containing exactly **100 practice questions**. Every question is directly grounded in real challenges and architectures from this BMS repository:

1. **Module 1 (Q1 - Q12):** Embedded C Fundamentals, Fixed-Point Math & Types
2. **Module 2 (Q13 - Q26):** Bitwise Logic, Masks, Register Manipulation & Hardware Access
3. **Module 3 (Q27 - Q40):** Pointers, Struct Layout, Alignment & Memory Buffers
4. **Module 4 (Q41 - Q55):** Communication Protocols — Modbus RTU & CAN 2.0B
5. **Module 5 (Q56 - Q70):** Sensor Acquisition, ADC Math, Calibration & Filtering
6. **Module 6 (Q71 - Q84):** Battery Safety Protections, Hysteresis & Failsafe State Machines
7. **Module 7 (Q85 - Q92):** Multi-Pack Parallel Battery Management (`bms_parallel.c`)
8. **Module 8 (Q93 - Q100):** Concurrency, Interrupt Safety, Memory Barriers & Architecture

---

## Module 1: Embedded C Fundamentals, Fixed-Point Math & Types (Q1 - Q12)

*Focuses on exact-width integer types (`stdint.h`), sign representation in sensor readings, fixed-point scaling, and avoiding overflow in safety-critical firmware.*

### Question 001: Fixed-Point Millivolt to Volt Conversion

**BMS Context:**
In our 21S battery pack, cell voltages are measured by the AFE in millivolts (`uint16_t`, 0 to 5000 mV). Total pack voltage can reach up to 90,000 mV (90.0V).

**Problem / Task:**
Write a function `float bms_mv_to_volts(uint32_t total_mv)` and a non-floating point alternative `uint16_t bms_mv_to_deci_volts(uint32_t total_mv)` that returns voltage scaled to 0.1V units without precision loss or truncation error.

**Expected C Signature / Prototype:**
```c
float bms_mv_to_volts(uint32_t total_mv);
uint16_t bms_mv_to_deci_volts(uint32_t total_mv);
```

**Test Case / Example:**
> Input: 88200 mV -> Output: 88.20f and 882 dV (deci-volts).

**Core Concept:** Understanding floating-point vs fixed-point tradeoffs on Cortex-M4F.

---

### Question 002: Signed Current Representation (Two's Complement in Shunt Sensing)

**BMS Context:**
The shunt sensor registers discharge current as negative and charge current as positive. In CAN and Modbus frames, current is transmitted as a 16-bit signed integer in units of 0.1 A.

**Problem / Task:**
Write a function `int32_t bms_decode_current_ma(int16_t raw_current_0_1a)` that converts the 16-bit raw signed value into standard milliamperes (`int32_t`). Ensure negative numbers are properly sign-extended.

**Expected C Signature / Prototype:**
```c
int32_t bms_decode_current_ma(int16_t raw_current_0_1a);
```

**Test Case / Example:**
> Input: -250 (representing -25.0 A discharge) -> Output: -25000 mA.

**Core Concept:** Two's complement sign extension and unit conversion.

---

### Question 003: Integer Overflow Prevention in Pack Voltage Summation

**BMS Context:**
Summing 21 cell voltages (each up to 4500 mV) can overflow if an inappropriate variable width is chosen.

**Problem / Task:**
Write a function `uint32_t bms_calculate_pack_voltage(const uint16_t *cell_mv, uint8_t cell_count)` that safely sums cell voltages up to `cell_count` (21). It must validate that `cell_mv` is non-NULL and `cell_count <= 32`. Return 0 on invalid parameters.

**Expected C Signature / Prototype:**
```c
uint32_t bms_calculate_pack_voltage(const uint16_t *cell_mv, uint8_t cell_count);
```

**Test Case / Example:**
> Input: array of 21 cells each at 4200 mV -> Output: 88200 mV.

**Core Concept:** Type promotion, const pointers, and boundary checking.

---

### Question 004: Thermistor Fixed-Point Bias Encoding

**BMS Context:**
BMS NTC sensors report temperatures from -40°C to +120°C. In the firmware telemetry payload, temperature is encoded as an unsigned byte (`uint8_t`) with a +40°C offset: `encoded_byte = temp_c + 40`.

**Problem / Task:**
Write two functions: `uint8_t bms_encode_temp_byte(int8_t temp_c)` and `int8_t bms_decode_temp_byte(uint8_t encoded_byte)`. Include bounds clamping so out-of-range temperatures do not underflow or overflow the byte.

**Expected C Signature / Prototype:**
```c
uint8_t bms_encode_temp_byte(int8_t temp_c);
int8_t bms_decode_temp_byte(uint8_t encoded_byte);
```

**Test Case / Example:**
> Input: -40°C -> 0; 0°C -> 40; 25°C -> 65; 120°C -> 160.

**Core Concept:** Offset binary representation and defensive clamping.

---

### Question 005: Saturation Arithmetic for Cell Voltage Imbalance

**BMS Context:**
Cell delta voltage is defined as $V_{\text{max}} - V_{\text{min}}$. In faulty sensor conditions, an erroneous negative difference must never wrap around to a huge positive `uint16_t`.

**Problem / Task:**
Write a function `uint16_t bms_calc_cell_delta(uint16_t v_max, uint16_t v_min)` that returns the difference, or `0` if `v_max < v_min`.

**Expected C Signature / Prototype:**
```c
uint16_t bms_calc_cell_delta(uint16_t v_max, uint16_t v_min);
```

**Test Case / Example:**
> Input: v_max = 4150, v_min = 4120 -> Output: 30 mV; Input: 4100, 4120 -> Output: 0.

**Core Concept:** Defensive saturation math in safety calculations.

---

### Question 006: Integer Power Calculation Without Floating Point

**BMS Context:**
Instantaneous pack power is calculated as $P = V \times I$. Total voltage is in mV (e.g. 84,000 mV) and current is in mA (e.g. 50,000 mA). Multiplying these directly yields up to $4.5 \times 10^9$, overflowing a standard 32-bit signed integer.

**Problem / Task:**
Write a function `int32_t bms_calc_power_watts(uint32_t pack_mv, int32_t pack_ma)` that computes instantaneous power in Watts using 64-bit intermediate arithmetic (`int64_t`) and returns a signed 32-bit Watt value.

**Expected C Signature / Prototype:**
```c
int32_t bms_calc_power_watts(uint32_t pack_mv, int32_t pack_ma);
```

**Test Case / Example:**
> Input: 84000 mV, -35000 mA (-35A) -> Output: -2940 W.

**Core Concept:** 64-bit integer arithmetic on 32-bit Cortex-M4 processors.

---

### Question 007: Coulomb Counting Delta Integration

**BMS Context:**
State of Charge (SOC) is tracked by integrating current over time: $\Delta Q = I \times \Delta t$.

**Problem / Task:**
Write a function `int32_t bms_coulomb_integrate_mah(int32_t current_ma, uint32_t delta_ms)` that converts current in mA over a discrete time slice in milliseconds to accumulated milliampere-hours (mAh). Note: 1 hour = 3,600,000 ms.

**Expected C Signature / Prototype:**
```c
int32_t bms_coulomb_integrate_mah(int32_t current_ma, uint32_t delta_ms);
```

**Test Case / Example:**
> Input: 70000 mA (70A) for 1000 ms (1 sec) -> Output: 19 mAh (truncated or rounded).

**Core Concept:** Time-based numerical integration and unit dimensional analysis.

---

### Question 008: Rounding Integer Division

**BMS Context:**
Standard C integer division truncates towards zero. In sensor calibration, truncation leads to systematic negative drift over time.

**Problem / Task:**
Write a macro or function `int32_t bms_div_round_closest(int32_t numerator, int32_t denominator)` that implements symmetric rounding to the nearest integer for both positive and negative values.

**Expected C Signature / Prototype:**
```c
int32_t bms_div_round_closest(int32_t numerator, int32_t denominator);
```

**Test Case / Example:**
> Input: 7 / 2 -> 4; -7 / 2 -> -4; 6 / 2 -> 3.

**Core Concept:** Numerical rounding techniques without float library overhead.

---

### Question 009: Bit Width and Type Safety in C99 Constants

**BMS Context:**
Writing `1 << 31` causes undefined behavior in C99 because `1` is a signed 32-bit integer, and shifting into the sign bit is undefined.

**Problem / Task:**
Review the following bad snippet and rewrite it safely using standard integer suffixes and typed macros:
`#define CELL_FAULT_MASK (1 << 31)`
`#define PACK_CAPACITY   (70 * 1000)`

**Expected C Signature / Prototype:**
```c
/* Correct safe C definitions */
```

**Test Case / Example:**
> Use `1ULL`, `1UL`, `UINT32_C()`, `UINT64_C()`.

**Core Concept:** C integer literal suffixes and standards conformance.

---

### Question 010: Percentage State of Charge (SOC) Clamping

**BMS Context:**
Battery SOC is represented as $0.0\% - 100.0\%$ with 0.1% resolution (`0` to `1000`). Under extreme cold or heavy load, raw SOC algorithms can estimate values $< 0$ or $> 1000$.

**Problem / Task:**
Write a function `uint16_t bms_clamp_soc(int32_t raw_soc_per_mille)` that strictly clamps the input to `[0, 1000]`.

**Expected C Signature / Prototype:**
```c
uint16_t bms_clamp_soc(int32_t raw_soc_per_mille);
```

**Test Case / Example:**
> Input: -45 -> 0; 1042 -> 1000; 785 -> 785.

**Core Concept:** Boundary validation in vehicle telemetry.

---

### Question 011: Lookup Table Index Mapping for Non-Linear ADC

**BMS Context:**
An ADC measures 12-bit voltage (0 to 4095). A lookup table maps this to an initial State of Charge with 17 calibration breakpoints (0%, 6.25%, 12.5%, ... 100%).

**Problem / Task:**
Write a function `uint8_t bms_adc_to_lut_index(uint16_t adc_val)` that maps a 12-bit ADC value (`0..4095`) to a table index (`0..16`) using pure integer arithmetic (no floating point).

**Expected C Signature / Prototype:**
```c
uint8_t bms_adc_to_lut_index(uint16_t adc_val);
```

**Test Case / Example:**
> Input: 0 -> 0; 4095 -> 16; 2048 -> 8.

**Core Concept:** Lookup table indexing and scaling.

---

### Question 012: Fixed-Point Resistance Calculation (NTC Voltage Divider)

**BMS Context:**
An NTC thermistor is placed in a low-side voltage divider with a $10.0\text{ k}\Omega$ high-side pullup to $V_{\text{ref}} = 3300\text{ mV}$. The equation is $R_{\text{ntc}} = R_{\text{pullup}} \times \frac{V_{\text{adc}}}{V_{\text{ref}} - V_{\text{adc}}}$.

**Problem / Task:**
Write a function `uint32_t bms_calc_ntc_resistance(uint16_t adc_mv, uint32_t r_pullup_ohms, uint16_t vref_mv)` with safeguards against division by zero ($V_{\text{adc}} \ge V_{\text{ref}}$). Return `UINT32_MAX` on error.

**Expected C Signature / Prototype:**
```c
uint32_t bms_calc_ntc_resistance(uint16_t adc_mv, uint32_t r_pullup_ohms, uint16_t vref_mv);
```

**Test Case / Example:**
> Input: adc_mv = 1650, r_pullup = 10000, vref = 3300 -> Output: 10000 ohms.

**Core Concept:** Sensor transfer function conversion and guard conditions.

---

## Module 2: Bitwise Logic, Masks, Register Manipulation & Hardware Access (Q13 - Q26)

*Focuses on direct peripheral register manipulation, atomic bit manipulation, fault bitmasks, hardware watchdog registers, and packed flags.*

### Question 013: Fault Status Register: Bit Setting and Clearing

**BMS Context:**
The BMS maintains a 32-bit primary fault register `g_bms_fault_flags`. Bit 0 is OVP, Bit 1 is UVP, Bit 2 is OTP, Bit 3 is UTP, Bit 4 is OCPC (overcurrent charge), Bit 5 is OCPD (overcurrent discharge).

**Problem / Task:**
Write three inline functions: `void bms_fault_set(uint32_t *reg, uint8_t bit_idx)`, `void bms_fault_clear(uint32_t *reg, uint8_t bit_idx)`, and `bool bms_fault_is_set(uint32_t reg, uint8_t bit_idx)`.

**Expected C Signature / Prototype:**
```c
static inline void bms_fault_set(uint32_t *reg, uint8_t bit_idx);
static inline void bms_fault_clear(uint32_t *reg, uint8_t bit_idx);
static inline bool bms_fault_is_set(uint32_t reg, uint8_t bit_idx);
```

**Test Case / Example:**
> Set bit 2 -> `reg` has `(1U << 2)` asserted.

**Core Concept:** Standard embedded bitwise operators: `|=`, `&= ~`, `&`.

---

### Question 014: Multi-Bit Mask Extraction (Cell Balancing Channel Mask)

**BMS Context:**
The AFE cell balancing register controls balancing FETs for cells 1 through 21 using a 32-bit integer where bits 0..20 represent cells 1..21.

**Problem / Task:**
Write a function `uint8_t bms_count_active_balancing_cells(uint32_t balance_mask)` that counts how many cells are currently balancing, ignoring any bits above bit 20.

**Expected C Signature / Prototype:**
```c
uint8_t bms_count_active_balancing_cells(uint32_t balance_mask);
```

**Test Case / Example:**
> Input: `0x00000007` (bits 0,1,2 set) -> Output: 3.

**Core Concept:** Population count algorithms and mask filtering.

---

### Question 015: Adjacent Cell Balancing Hazard Prevention

**BMS Context:**
To avoid thermal hot-spots on the BMS PCB, the firmware must never turn on balancing for two physically adjacent cells simultaneously (e.g. Cell 4 and Cell 5 balancing together is forbidden).

**Problem / Task:**
Write a function `bool bms_validate_balance_mask(uint32_t balance_mask)` that returns `true` if no two adjacent bits are both set, and `false` if any adjacent bits are set.

**Expected C Signature / Prototype:**
```c
bool bms_validate_balance_mask(uint32_t balance_mask);
```

**Test Case / Example:**
> Input: `0b010101` -> true; Input: `0b011000` -> false (bits 3 and 4 adjacent).

**Core Concept:** Bitwise adjacency check `(mask & (mask >> 1))`.

---

### Question 016: Hardware Register Volatile Pointer Mapping

**BMS Context:**
On the Nationstech N32G452 microcontroller, the Independent Watchdog Key Register (`IWDG->KR`) is memory-mapped at physical address `0x40003000`.

**Problem / Task:**
Write a C macro or static inline function `void hw_iwdg_reload(void)` that writes the magic value `0xAAAA` to this register. Explain why the pointer MUST be qualified with `volatile`.

**Expected C Signature / Prototype:**
```c
#define IWDG_KR (*(volatile uint32_t *)0x40003000UL)
void hw_iwdg_reload(void);
```

**Test Case / Example:**
> Assembly generation: `LDR r1, =0x40003000; MOVS r0, #0xaaaa; STR r0, [r1]`.

**Core Concept:** Memory-mapped I/O, volatile semantics, and compiler optimization prevention.

---

### Question 017: Read-Modify-Write Protection in GPIO Control Registers

**BMS Context:**
On ARM microcontrollers, modifying a single pin in a multi-pin port register using `*GPIOx_CR |= (1 << PIN)` can cause race conditions if an interrupt modifies an adjacent pin on the same port.

**Problem / Task:**
Explain the race condition and write a safe function `void bms_gpio_set_atomic(volatile uint32_t *bsrr_reg, uint8_t pin)` using the Bit Set/Reset Register (BSRR) approach.

**Expected C Signature / Prototype:**
```c
void bms_gpio_set_atomic(volatile uint32_t *bsrr_reg, uint8_t pin);
void bms_gpio_reset_atomic(volatile uint32_t *bsrr_reg, uint8_t pin);
```

**Test Case / Example:**
> Writing to lower 16 bits sets pin; writing to upper 16 bits clears pin atomically.

**Core Concept:** Atomic hardware bit-set-reset mechanics vs read-modify-write hazards.

---

### Question 018: Packing Discrete Status Flags into a 16-Bit Modbus Register

**BMS Context:**
Modbus register `0x0100` encodes system state: Bit 0 = Charging, Bit 1 = Discharging, Bit 2 = Precharge Active, Bit 3 = Heater Active, Bits 4..7 = Reserved (0), Bits 8..11 = State Machine State (0..15), Bits 12..15 = Error Level (0..3).

**Problem / Task:**
Write a function `uint16_t bms_pack_system_status(bool chg, bool dsg, bool prechg, bool heater, uint8_t sm_state, uint8_t err_level)` to construct this word.

**Expected C Signature / Prototype:**
```c
uint16_t bms_pack_system_status(bool chg, bool dsg, bool prechg, bool heater, uint8_t sm_state, uint8_t err_level);
```

**Test Case / Example:**
> Shift each field into place with appropriate masks: `(sm_state & 0x0F) << 8`.

**Core Concept:** Bitfield packing and field masking.

---

### Question 019: Unpacking CAN 12-Bit ADC Channel Signals

**BMS Context:**
In CAN frame `0x18F001F4`, three 12-bit cell voltage readings ($C_1, C_2, C_3$) are packed into 5 data bytes (40 bits) to save bus bandwidth:
- Byte 0: $C_1[7:0]$
- Byte 1: $C_1[11:8]$ in low nibble, $C_2[3:0]$ in high nibble
- Byte 2: $C_2[11:4]$
- Byte 3: $C_3[7:0]$
- Byte 4: $C_3[11:8]$ in low nibble.

**Problem / Task:**
Write a function `void bms_unpack_3cells(const uint8_t *payload, uint16_t *c1, uint16_t *c2, uint16_t *c3)` to extract all three voltages.

**Expected C Signature / Prototype:**
```c
void bms_unpack_3cells(const uint8_t *payload, uint16_t *c1, uint16_t *c2, uint16_t *c3);
```

**Test Case / Example:**
> Bit slicing and multi-byte reconstruction.

**Core Concept:** Arbitrary bit-width signal deserialization in CAN bus protocols.

---

### Question 020: Parity Bit Generation for Safety Communication

**BMS Context:**
A serial packet between the main MCU and the AFE chip uses odd parity on the command byte to guard against single-bit bus errors.

**Problem / Task:**
Write a function `uint8_t bms_add_odd_parity(uint8_t cmd_7bit)` that places an odd parity bit in bit 7 so that the total number of 1s in the byte is odd.

**Expected C Signature / Prototype:**
```c
uint8_t bms_add_odd_parity(uint8_t cmd_7bit);
```

**Test Case / Example:**
> Input: `0b0000011` (two 1s) -> Output: `0b10000011` (parity bit set to make three 1s).

**Core Concept:** Parity computation and bitwise XOR folding.

---

### Question 021: Bit Reversal for CRC Hardware Acceleration

**BMS Context:**
Some hardware CRC engines process data LSB-first, while software sends data MSB-first. Reversing the bits of a byte is required before feeding the peripheral.

**Problem / Task:**
Write a function `uint8_t bms_reverse_bits_u8(uint8_t b)` that reverses the order of bits in an 8-bit integer without using lookup tables.

**Expected C Signature / Prototype:**
```c
uint8_t bms_reverse_bits_u8(uint8_t b);
```

**Test Case / Example:**
> Input: `0b11010000` -> Output: `0b00001011`.

**Core Concept:** Divide-and-conquer bit swapping: swap nibbles, pairs, adjacent bits.

---

### Question 022: Detecting Power of Two for Buffer Sizing

**BMS Context:**
Embedded circular ring buffers are most efficient when their size is a power of 2 ($2^N$), allowing modulo operations (`idx % SIZE`) to be replaced with fast bitwise AND (`idx & (SIZE - 1)`).

**Problem / Task:**
Write a function `bool bms_is_power_of_two(uint32_t val)` and explain how to wrap an index `idx` using bitwise operations.

**Expected C Signature / Prototype:**
```c
bool bms_is_power_of_two(uint32_t val);
```

**Test Case / Example:**
> Expression: `(val > 0) && ((val & (val - 1)) == 0)`.

**Core Concept:** Bit trick `n & (n - 1)` and fast modulo optimization.

---

### Question 023: Finding the Extreme Cell Index Using Bit Scanning

**BMS Context:**
Given a 32-bit mask where each bit represents a cell experiencing an alert, find the lowest and highest active cell number (1-based index).

**Problem / Task:**
Write a function `void bms_get_alert_cell_range(uint32_t mask, uint8_t *first_cell, uint8_t *last_cell)`. Use GCC built-in primitives `__builtin_ctz` (count trailing zeros) and `__builtin_clz` (count leading zeros) or pure bit loops.

**Expected C Signature / Prototype:**
```c
void bms_get_alert_cell_range(uint32_t mask, uint8_t *first_cell, uint8_t *last_cell);
```

**Test Case / Example:**
> Input: mask with bits 3 and 17 set -> first_cell = 4, last_cell = 18.

**Core Concept:** Compiler intrinsics and bit scanning algorithms.

---

### Question 024: Bitfield Structs and Endianness/Portability Dangers

**BMS Context:**
Review this C struct:
```c
struct BmsFlags {
    uint16_t ovp:1;
    uint16_t uvp:1;
    uint16_t otp:1;
    uint16_t reserved:13;
};
```

**Problem / Task:**
Explain why using C bitfield structs to overlay directly onto hardware registers or incoming CAN bus byte arrays is dangerous and non-portable. What does the C standard say about bit allocation order?

**Expected C Signature / Prototype:**
```c
Provide a 3-point technical critique and the recommended explicit bitmask alternative.
```

**Test Case / Example:**
> Bitfield layout (MSB-first vs LSB-first) is implementation-defined by the compiler ABI.

**Core Concept:** Deep understanding of C standard ambiguities in safety-critical firmware.

---

### Question 025: Atomic Test-and-Clear Operation

**BMS Context:**
When a high-speed CAN frame interrupts the main loop, it sets a global event flag `g_can_rx_events`. The main loop must test if a specific flag is set, and if so, clear only that flag without losing other concurrent flags.

**Problem / Task:**
Write a function `bool bms_test_and_clear_flag(volatile uint32_t *flag_reg, uint32_t mask)` that safely performs this operation in a critical section.

**Expected C Signature / Prototype:**
```c
bool bms_test_and_clear_flag(volatile uint32_t *flag_reg, uint32_t mask);
```

**Test Case / Example:**
> Save interrupt state, read, check, clear `*flag_reg &= ~mask`, restore interrupt state.

**Core Concept:** Concurrency, race condition prevention, and atomic flag management.

---

### Question 026: IWDG Prescaler Register Calculation

**BMS Context:**
The Nationstech N32G452 Independent Watchdog (IWDG) uses an internal 40 kHz LSI clock. The prescaler register `IWDG->PR` accepts divider values: 0 = /4, 1 = /8, 2 = /16, 3 = /32, 4 = /64, 5 = /128, 6 = /256.

**Problem / Task:**
Write a function `uint8_t bms_calc_iwdg_prescaler(uint32_t timeout_ms)` that selects the smallest prescaler divider capable of reaching `timeout_ms` given a 12-bit reload counter ($RLR \le 4095$).

**Expected C Signature / Prototype:**
```c
uint8_t bms_calc_iwdg_prescaler(uint32_t timeout_ms);
```

**Test Case / Example:**
> Input: 4000 ms -> Prescaler 5 (/128 divider, max timeout = 13.1s).

**Core Concept:** Hardware peripheral timing calculations.

---

## Module 3: Pointers, Struct Layout, Alignment & Memory Buffers (Q27 - Q40)

*Focuses on pointer arithmetic, structure alignment and padding, `#pragma pack`, circular ring buffers, and buffer lifetime management.*

### Question 027: Memory Alignment and Structure Padding

**BMS Context:**
Consider this C struct in a 32-bit Cortex-M architecture:
```c
struct SensorData {
    uint8_t  sensor_id;
    uint32_t timestamp_ms;
    uint16_t voltage_mv;
    uint8_t  status_byte;
};
```

**Problem / Task:**
Calculate the `sizeof(struct SensorData)` including compiler padding bytes. Then rearrange the struct members to minimize padding and provide the new `sizeof`.

**Expected C Signature / Prototype:**
```c
struct SensorDataOptimized {
    /* Reordered fields */
};
```

**Test Case / Example:**
> Original size: 12 bytes (3 padding bytes after sensor_id, 1 padding byte after status_byte). Optimized size: 8 bytes.

**Core Concept:** Natural alignment boundaries (1, 2, 4 bytes) on ARM architectures.

---

### Question 028: Packed Structs for Wire Protocols (`#pragma pack`)

**BMS Context:**
When serializing battery telemetry over UART or CAN, padding bytes inserted by the compiler corrupt the wire protocol format.

**Problem / Task:**
Write a properly packed C structure `struct BmsTelemetryWire` matching this exact 9-byte layout: `uint8_t frame_id`, `uint16_t total_v_dv`, `int16_t current_da`, `uint16_t max_cell_mv`, `uint16_t min_cell_mv`. Use both `#pragma pack(push, 1)` and `__attribute__((packed))`.

**Expected C Signature / Prototype:**
```c
#pragma pack(push, 1)
typedef struct { ... } BmsTelemetryWire_t;
#pragma pack(pop)
```

**Test Case / Example:**
> `sizeof(BmsTelemetryWire_t)` must equal exactly 9 bytes.

**Core Concept:** Wire serialization, packed structs, and compiler portability.

---

### Question 029: Unaligned Memory Access on ARM Cortex-M

**BMS Context:**
Casting an unaligned `uint8_t*` buffer to `uint16_t*` or `uint32_t*` (e.g. `uint16_t *val = (uint16_t*)&buf[1]`) can trigger a HardFault on some ARM cores (Cortex-M0) or incur performance penalties on Cortex-M4.

**Problem / Task:**
Write two helper functions: `uint16_t bms_read_unaligned_le16(const uint8_t *ptr)` and `void bms_write_unaligned_le16(uint8_t *ptr, uint16_t val)` that safely read/write 16-bit values from any byte alignment using byte shifts.

**Expected C Signature / Prototype:**
```c
uint16_t bms_read_unaligned_le16(const uint8_t *ptr);
void bms_write_unaligned_le16(uint8_t *ptr, uint16_t val);
```

**Test Case / Example:**
> Reads `ptr[0] | (ptr[1] << 8)` safely regardless of memory address alignment.

**Core Concept:** Unaligned memory access hazards and portable deserialization.

---

### Question 030: Circular Ring Buffer Data Structure (UART RX Driver)

**BMS Context:**
In `bms_uart.c`, incoming serial bytes from the RS485 bus arrive inside an ISR and must be buffered for the main loop Modbus parser.

**Problem / Task:**
Define a ring buffer structure `typedef struct { ... } RingBuffer_t;` and implement: `void ring_buffer_init(RingBuffer_t *rb, uint8_t *buf, uint16_t size);`, `bool ring_buffer_put(RingBuffer_t *rb, uint8_t byte);`, and `bool ring_buffer_get(RingBuffer_t *rb, uint8_t *byte);`. Ensure thread-safety between ISR write and main loop read.

**Expected C Signature / Prototype:**
```c
void ring_buffer_init(RingBuffer_t *rb, uint8_t *buf, uint16_t size);
bool ring_buffer_put(RingBuffer_t *rb, uint8_t byte);
bool ring_buffer_get(RingBuffer_t *rb, uint8_t *byte);
```

**Test Case / Example:**
> Buffer of 64 bytes handles continuous FIFO operations with overflow rejection.

**Core Concept:** Lock-free single-producer single-consumer circular queue design.

---

### Question 031: Pointer Arithmetic vs Array Indexing in Cell Loops

**BMS Context:**
The BMS frequently loops through 21 cell voltages. In assembly, pointer incrementation can be more efficient than indexed offsets (`arr[i]`).

**Problem / Task:**
Write two implementations of a function finding the maximum cell voltage: one using index notation `cells[i]`, and one using pointer arithmetic `*ptr++`. Verify that both return identical results.

**Expected C Signature / Prototype:**
```c
uint16_t bms_find_max_cell_idx(const uint16_t cells[], uint8_t count);
uint16_t bms_find_max_cell_ptr(const uint16_t *cells, uint8_t count);
```

**Test Case / Example:**
> Input: array of 21 values -> returns maximum voltage.

**Core Concept:** Pointer dereferencing, autoincrement addressing modes on ARM (`LDRH.W r0, [r1], #2`).

---

### Question 032: Const Correctness in Safety Firmware

**BMS Context:**
Defensive C programming prevents accidental modification of critical calibration tables in RAM.

**Problem / Task:**
Explain the difference between:
1. `const uint16_t *ptr`
2. `uint16_t * const ptr`
3. `const uint16_t * const ptr`
Write an example demonstrating which one should be used for a pointer pointing to flash-based calibration constants.

**Expected C Signature / Prototype:**
```c
Code snippet demonstrating usage of each variant.
```

**Test Case / Example:**
> Flash configuration pointer must be `const Config_t * const g_bms_config`.

**Core Concept:** Const pointers, ROM placement, and defensive API signatures.

---

### Question 033: Generic Byte Swapping Without External Libraries

**BMS Context:**
Microcontroller code must often reverse byte order without relying on POSIX `<byteswap.h>` or Linux headers.

**Problem / Task:**
Implement `uint16_t bms_bswap16(uint16_t val)` and `uint32_t bms_bswap32(uint32_t val)` using pure C bitwise shifts. Then show how to write inline assembly using the ARM Cortex-M `REV` and `REV16` instructions.

**Expected C Signature / Prototype:**
```c
uint16_t bms_bswap16(uint16_t val);
uint32_t bms_bswap32(uint32_t val);
```

**Test Case / Example:**
> Input: `0x1234` -> `0x3412`; `0x12345678` -> `0x78563412`.

**Core Concept:** Byte-swapping algorithms and hardware intrinsic optimization.

---

### Question 034: Function Pointers for State Machine Transition Dispatch

**BMS Context:**
The BMS operational state machine transitions between `STANDBY`, `CHARGING`, `DISCHARGING`, `FAULT`, and `SLEEP`.

**Problem / Task:**
Define a state function pointer type: `typedef void (*bms_state_handler_t)(BmsContext_t *ctx);`. Create an array of function pointers indexed by state enum, and write a function `void bms_dispatch_state(BmsContext_t *ctx)` that dispatches the current state.

**Expected C Signature / Prototype:**
```c
typedef void (*bms_state_handler_t)(BmsContext_t *ctx);
void bms_dispatch_state(BmsContext_t *ctx);
```

**Test Case / Example:**
> Calling `state_table[ctx->current_state](ctx)` without large `switch` statements.

**Core Concept:** Function pointer dispatch tables vs large switch-case constructs.

---

### Question 035: Array-of-Structures vs Structure-of-Arrays for Cell Data

**BMS Context:**
Contrast two designs for storing 21 cell telemetry items (voltage, balance state, bypass temperature):
- Design A (AoS): `Cell_t cells[21];`
- Design B (SoA): `struct { uint16_t voltages[21]; bool balancing[21]; int8_t temps[21]; } pack;`.

**Problem / Task:**
Write a brief analysis discussing cache locality, DMA transfers from AFE chips, and memory alignment for both designs in the context of this BMS.

**Expected C Signature / Prototype:**
```c
Written analysis with code examples.
```

**Test Case / Example:**
> DMA burst reads favor Structure-of-Arrays; cell-centric logic favors Array-of-Structures.

**Core Concept:** Data layout optimization for embedded hardware interfaces.

---

### Question 036: Memory-Efficient Event Log Buffer (Static Allocation)

**BMS Context:**
The BMS logs up to 32 historical fault events in EEPROM (e.g. `0xD3` rapid thermal jump, `0xD4` cell collapse). Dynamic allocation (`malloc`) is strictly forbidden.

**Problem / Task:**
Implement a statically allocated circular event log: `typedef struct { uint32_t timestamp_s; uint8_t event_id; uint16_t param; } BmsEvent_t;`. Implement `void bms_log_event(uint8_t event_id, uint16_t param);` and `bool bms_get_event(uint8_t index, BmsEvent_t *out);`.

**Expected C Signature / Prototype:**
```c
void bms_log_event(uint8_t event_id, uint16_t param);
bool bms_get_event(uint8_t index, BmsEvent_t *out);
```

**Test Case / Example:**
> Ring log overwrites oldest entries when all 32 slots are full.

**Core Concept:** Static memory allocation and embedded audit logs.

---

### Question 037: Safe String Copy and Formatting Without `sprintf`

**BMS Context:**
Standard library `sprintf` pulls in floating point and large runtime overhead (several kilobytes of flash).

**Problem / Task:**
Write a lightweight function `uint8_t bms_format_version(char *dest, uint8_t dest_size, uint8_t major, uint8_t minor)` that formats `V<major>.<minor>` (e.g., `'V', '3', '.', '0', '\0'`) safely without exceeding `dest_size`. Return bytes written.

**Expected C Signature / Prototype:**
```c
uint8_t bms_format_version(char *dest, uint8_t dest_size, uint8_t major, uint8_t minor);
```

**Test Case / Example:**
> Input: major = 3, minor = 0 -> dest = "V3.0", returns 4.

**Core Concept:** Safe string handling and reducing C runtime footprint.

---

### Question 038: Struct Pointer Offsets and `offsetof` Macro

**BMS Context:**
In `bms_storage.c`, calibration parameters are read from EEPROM by mapping EEPROM addresses to struct offsets.

**Problem / Task:**
Explain how the standard `offsetof(type, member)` macro works in C. Write a custom version `MY_OFFSETOF(type, member)` using pointer casting to `((size_t)&(((type *)0)->member))`.

**Expected C Signature / Prototype:**
```c
#define MY_OFFSETOF(type, member) ...
```

**Test Case / Example:**
> Calculates byte offset of any struct field at compile time.

**Core Concept:** Compile-time struct layout reflection and macro metaprogramming.

---

### Question 039: Memory Zeroing and Security Cleansing

**BMS Context:**
When wiping calibration keys or sensitive battery telemetry from RAM before shutdown, compilers may optimize away standard `memset(buf, 0, len)` if the buffer is not read again.

**Problem / Task:**
Explain why `memset` can be eliminated by Dead Store Elimination (DSE) optimizations and write a secure memory clearing function `void bms_secure_zero(void *ptr, size_t len)` using `volatile` pointer access.

**Expected C Signature / Prototype:**
```c
void bms_secure_zero(void *ptr, size_t len);
```

**Test Case / Example:**
> Writes zeros via `volatile uint8_t *` so the compiler cannot remove the store.

**Core Concept:** Dead store elimination and compiler optimization hazards.

---

### Question 040: Double Buffering for AFE DMA Transfers

**BMS Context:**
The Analog Front End (AFE) transfers raw voltage readings into MCU memory using SPI DMA. If the main algorithm reads the buffer while DMA is writing, torn reads occur.

**Problem / Task:**
Implement a double-buffered structure: `typedef struct { uint16_t buf[2][21]; volatile uint8_t active_idx; } DmaDoubleBuf_t;`. Write `uint16_t* dma_get_write_buffer(DmaDoubleBuf_t *db);`, `void dma_swap_buffer(DmaDoubleBuf_t *db);`, and `const uint16_t* dma_get_read_buffer(const DmaDoubleBuf_t *db);`.

**Expected C Signature / Prototype:**
```c
uint16_t* dma_get_write_buffer(DmaDoubleBuf_t *db);
void dma_swap_buffer(DmaDoubleBuf_t *db);
const uint16_t* dma_get_read_buffer(const DmaDoubleBuf_t *db);
```

**Test Case / Example:**
> Allows simultaneous background DMA writing and foreground reading.

**Core Concept:** Torn read prevention and ping-pong buffering.

---

## Module 4: Communication Protocols — Modbus RTU & CAN 2.0B (Q41 - Q55)

*Focuses on wire protocol serialization, CRC calculations, Modbus RTU packet framing, CAN identifier filtering, and big-endian conversions.*

### Question 041: Modbus RTU Big-Endian Word Packing

**BMS Context:**
Modbus RTU protocol transmits 16-bit register values in Big-Endian order (MSB first), whereas ARM Cortex-M stores integers in Little-Endian order (LSB first).

**Problem / Task:**
Write two functions: `void bms_modbus_write_be16(uint8_t *buf, uint16_t val)` and `uint16_t bms_modbus_read_be16(const uint8_t *buf)` to serialize and deserialize 16-bit Modbus registers.

**Expected C Signature / Prototype:**
```c
void bms_modbus_write_be16(uint8_t *buf, uint16_t val);
uint16_t bms_modbus_read_be16(const uint8_t *buf);
```

**Test Case / Example:**
> Writing `0x1234` places `0x12` at `buf[0]` and `0x34` at `buf[1]`.

**Core Concept:** Endianness conversion for network and industrial protocols.

---

### Question 042: Modbus RTU CRC-16 Calculation (Bitwise Algorithm)

**BMS Context:**
Modbus RTU frames conclude with a 16-bit CRC using polynomial `0xA001` (initial value `0xFFFF`). The CRC bytes are appended in Little-Endian order (LSB first).

**Problem / Task:**
Write a function `uint16_t bms_calc_modbus_crc16(const uint8_t *data, uint16_t len)` implementing the standard Modbus CRC-16 bit-by-bit calculation.

**Expected C Signature / Prototype:**
```c
uint16_t bms_calc_modbus_crc16(const uint8_t *data, uint16_t len);
```

**Test Case / Example:**
> Input: `[0x01, 0x03, 0x00, 0x00, 0x00, 0x0A]` -> Output: `0xC5CD`.

**Core Concept:** CRC polynomial division and bit shifting.

---

### Question 043: Table-Driven Fast CRC-16 Acceleration

**BMS Context:**
In high-speed communication loops, the bit-by-bit CRC algorithm takes too many CPU cycles. It can be accelerated using a 256-entry lookup table.

**Problem / Task:**
Write a function `uint16_t bms_fast_modbus_crc16(const uint8_t *data, uint16_t len)` that utilizes precomputed high and low CRC lookup tables. Compare performance against the bitwise version.

**Expected C Signature / Prototype:**
```c
uint16_t bms_fast_modbus_crc16(const uint8_t *data, uint16_t len);
```

**Test Case / Example:**
> Identical output to Q42, executed in $O(N)$ table lookups.

**Core Concept:** Time-memory trade-offs in embedded firmware.

---

### Question 044: Modbus Frame Validator (Length and CRC Check)

**BMS Context:**
A complete Modbus RTU request frame consists of: `[Slave Address (1B)][Function Code (1B)][Data (NB)][CRC Low (1B)][CRC High (1B)]`.

**Problem / Task:**
Write a function `bool bms_modbus_validate_frame(const uint8_t *frame, uint16_t frame_len, uint8_t expected_slave_addr)` that checks minimum frame length (>= 4 bytes), verifies the slave address, and verifies that the CRC matches.

**Expected C Signature / Prototype:**
```c
bool bms_modbus_validate_frame(const uint8_t *frame, uint16_t frame_len, uint8_t expected_slave_addr);
```

**Test Case / Example:**
> Valid frame returns `true`; corrupted CRC returns `false`.

**Core Concept:** Packet framing, protocol validation, and error detection.

---

### Question 045: Modbus Function Code 0x03 (Read Holding Registers) Handler

**BMS Context:**
When receiving function code `0x03`, the master requests $N$ registers starting at address $A$. The BMS holds 64 virtual registers in an array `uint16_t g_holding_regs[64]`.

**Problem / Task:**
Write a function `int16_t bms_modbus_handle_read_holding(const uint8_t *req, uint16_t req_len, uint8_t *resp, uint16_t max_resp_len)` that validates the start address and count, constructs the response payload with byte count, copies Big-Endian register values, and appends the CRC. Return response length or negative error code.

**Expected C Signature / Prototype:**
```c
int16_t bms_modbus_handle_read_holding(const uint8_t *req, uint16_t req_len, uint8_t *resp, uint16_t max_resp_len);
```

**Test Case / Example:**
> Requesting 2 registers from 0x0000 returns `[Slave][0x03][0x04][Reg0_H][Reg0_L][Reg1_H][Reg1_L][CRC_L][CRC_H]`.

**Core Concept:** Implementing industrial server protocol state machines.

---

### Question 046: Modbus Exception Response Builder

**BMS Context:**
If a master sends an invalid register address or illegal register count, the slave must return an Exception Response: Function Code `| 0x80` followed by an Exception Code (e.g., `0x01` Illegal Function, `0x02` Illegal Data Address, `0x03` Illegal Data Value).

**Problem / Task:**
Write a function `uint16_t bms_modbus_build_exception(uint8_t slave_addr, uint8_t func_code, uint8_t exc_code, uint8_t *resp)` that formats the 5-byte exception response including CRC.

**Expected C Signature / Prototype:**
```c
uint16_t bms_modbus_build_exception(uint8_t slave_addr, uint8_t func_code, uint8_t exc_code, uint8_t *resp);
```

**Test Case / Example:**
> Input: slave=1, func=0x03, exception=0x02 -> `[0x01, 0x83, 0x02, CRC_L, CRC_H]` (5 bytes).

**Core Concept:** Error framing and standard-compliant error handling.

---

### Question 047: CAN 2.0B Identifier Decomposition (29-Bit Extended ID)

**BMS Context:**
The BMS uses SAE J1939-style 29-bit extended CAN IDs: Priority (3 bits, bits 28..26), Parameter Group Number (PGN, 18 bits, bits 25..8), Source Address (8 bits, bits 7..0).

**Problem / Task:**
Write a function `void bms_can_parse_ext_id(uint32_t can_id, uint8_t *priority, uint32_t *pgn, uint8_t *source_addr)` to unpack these three components.

**Expected C Signature / Prototype:**
```c
void bms_can_parse_ext_id(uint32_t can_id, uint8_t *priority, uint32_t *pgn, uint8_t *source_addr);
```

**Test Case / Example:**
> Input ID: `0x18F001F4` -> Priority = 6, PGN = `0x00F001`, Source = `0xF4`.

**Core Concept:** CAN identifier masking and bitfield protocol decoding.

---

### Question 048: CAN 2.0B Extended ID Construction

**BMS Context:**
When transmitting pack telemetry to the vehicle dashboard or motor controller, the BMS must construct 29-bit identifiers encoding priority and source address.

**Problem / Task:**
Write the reverse function of Q47: `uint32_t bms_can_build_ext_id(uint8_t priority, uint32_t pgn, uint8_t source_addr)` that constructs a valid 29-bit CAN ID from its components.

**Expected C Signature / Prototype:**
```c
uint32_t bms_can_build_ext_id(uint8_t priority, uint32_t pgn, uint8_t source_addr);
```

**Test Case / Example:**
> Input: Priority = 6, PGN = 0xF001, Source = 0xF4 -> Output: `0x18F001F4`.

**Core Concept:** CAN bus frame construction for vehicle networks.

---

### Question 049: CAN Hardware Acceptance Filter Configuration

**BMS Context:**
The Nationstech CAN controller uses Filter ID and Filter Mask registers to accept only relevant incoming messages, filtering out unwanted vehicle traffic in hardware.

**Problem / Task:**
Write a function `void bms_can_calc_filter(uint32_t target_id, uint32_t match_mask, uint32_t *out_filter_id, uint32_t *out_filter_mask)` that formats the registers so the hardware accepts only messages where matching bits match `target_id`.

**Expected C Signature / Prototype:**
```c
void bms_can_calc_filter(uint32_t target_id, uint32_t match_mask, uint32_t *out_filter_id, uint32_t *out_filter_mask);
```

**Test Case / Example:**
> Filtering for PGN `0x00F001` ignores Priority and Source Address.

**Core Concept:** CAN controller hardware filtering to save MCU CPU load.

---

### Question 050: CAN Telemetry Frame Serialization: Pack Status Frame

**BMS Context:**
CAN Frame `0x18FF50E5` broadcasts basic pack telemetry at 10 Hz (8 data bytes):
- Bytes 0..1: Total Voltage in 0.1V (Little-Endian)
- Bytes 2..3: Current in 0.1A signed with +3000A offset
- Byte 4: State of Charge (0..100%)
- Byte 5: State of Health (0..100%)
- Byte 6: Status Flags (Bit 0: CHG allowed, Bit 1: DSG allowed)
- Byte 7: Rolling Alive Counter (0..15).

**Problem / Task:**
Write a function `void bms_can_pack_status_frame(uint8_t data[8], uint32_t pack_mv, int32_t current_ma, uint8_t soc, uint8_t soh, bool chg_ok, bool dsg_ok, uint8_t counter)`.

**Expected C Signature / Prototype:**
```c
void bms_can_pack_status_frame(uint8_t data[8], uint32_t pack_mv, int32_t current_ma, uint8_t soc, uint8_t soh, bool chg_ok, bool dsg_ok, uint8_t counter);
```

**Test Case / Example:**
> Pack values into exact byte positions matching vehicle cluster requirements.

**Core Concept:** Vehicle CAN telemetry broadcasting.

---

### Question 051: Rolling Alive Counter and Checksum in Automotive CAN

**BMS Context:**
Automotive safety standards (ISO 26262) mandate that critical CAN frames include a rolling counter (0..15) and an end-to-end checksum byte (Byte 7) calculated as: `checksum = (data[0] ^ data[1] ^ ... ^ data[6]) + rolling_counter`.

**Problem / Task:**
Write a function `void bms_can_apply_e2e_protection(uint8_t data[8], uint8_t rolling_counter)` that inserts the counter into the high nibble of byte 6 and the calculated checksum into byte 7.

**Expected C Signature / Prototype:**
```c
void bms_can_apply_e2e_protection(uint8_t data[8], uint8_t rolling_counter);
```

**Test Case / Example:**
> Verifies data integrity and detects frozen or repeated message faults.

**Core Concept:** End-to-End (E2E) communication safety mechanisms in ASIL systems.

---

### Question 052: CAN Bus Timeout Monitoring (Watchdog Timer for Vehicle VCU)

**BMS Context:**
The BMS expects a heartbeat message from the Vehicle Control Unit (VCU) every 100 ms. If no heartbeat arrives for 500 ms, the BMS must drop contactors for safety.

**Problem / Task:**
Implement a timeout monitor structure: `typedef struct { uint32_t last_rx_timestamp_ms; uint32_t timeout_limit_ms; bool timed_out; } CanTimeout_t;`. Write `void bms_can_heartbeat_rx(CanTimeout_t *mon, uint32_t now_ms);` and `void bms_can_check_timeout(CanTimeout_t *mon, uint32_t now_ms);`.

**Expected C Signature / Prototype:**
```c
void bms_can_heartbeat_rx(CanTimeout_t *mon, uint32_t now_ms);
void bms_can_check_timeout(CanTimeout_t *mon, uint32_t now_ms);
```

**Test Case / Example:**
> When `now_ms - last_rx >= 500`, sets `timed_out = true`.

**Core Concept:** Communication loss fault detection and failsafe action.

---

### Question 053: Handling Modbus Inter-Character Timing (T1.5 and T3.5)

**BMS Context:**
Modbus RTU uses silent line intervals to frame packets: $T_{3.5}$ (time to transmit 3.5 characters at the current baud rate) marks the end of a message.

**Problem / Task:**
Write a function `uint32_t bms_modbus_calc_t35_us(uint32_t baud_rate)` that calculates the $T_{3.5}$ silence duration in microseconds. For 9600 baud, 1 character = 11 bits (1 start, 8 data, 1 parity, 1 stop).

**Expected C Signature / Prototype:**
```c
uint32_t bms_modbus_calc_t35_us(uint32_t baud_rate);
```

**Test Case / Example:**
> At 9600 baud: $(11 \times 3.5 / 9600) \times 10^6 \approx 4010\,\mu\text{s}$.

**Core Concept:** Physical layer serial timing and hardware timer interval generation.

---

### Question 054: CAN Mailbox Queueing and Priority Inversion Prevention

**BMS Context:**
The microcontroller has 3 hardware transmit mailboxes. If all mailboxes are occupied, attempting to send a low-priority telemetry frame can block high-priority emergency fault frames.

**Problem / Task:**
Write a function `int8_t bms_can_select_tx_mailbox(uint32_t priority, bool is_emergency, uint32_t mailbox_states)` that reserves Mailbox 0 exclusively for emergency frames and shares Mailboxes 1 and 2 for general telemetry.

**Expected C Signature / Prototype:**
```c
int8_t bms_can_select_tx_mailbox(uint32_t priority, bool is_emergency, uint32_t mailbox_states);
```

**Test Case / Example:**
> Returns mailbox index `0..2` or `-1` if no eligible mailbox is free.

**Core Concept:** Hardware transmission queuing and priority inversion avoidance.

---

### Question 055: Multi-Packet CAN Message Reassembly (ISO-TP / J1939 Transport Protocol)

**BMS Context:**
Cell voltage telemetry for 21 cells requires 42 bytes, exceeding the 8-byte CAN classic limit. It is split across six consecutive frames with a sequence number in byte 0 (`0x01` through `0x06`).

**Problem / Task:**
Write a state machine function `bool bms_can_reassemble_cell_data(uint8_t seq_byte, const uint8_t *chunk_data, uint8_t *full_payload, uint8_t *received_chunks_mask)` that places the 7 payload bytes from each frame into their exact positions in `full_payload[42]` and returns `true` when all 6 frames have arrived.

**Expected C Signature / Prototype:**
```c
bool bms_can_reassemble_cell_data(uint8_t seq_byte, const uint8_t *chunk_data, uint8_t *full_payload, uint8_t *received_chunks_mask);
```

**Test Case / Example:**
> Handles out-of-order frames and tracks arrival using bitmask.

**Core Concept:** Segmented transport protocol design for constrained bus architectures.

---

## Module 5: Sensor Acquisition, ADC Math, Calibration & Filtering (Q56 - Q70)

*Focuses on analog voltage/current calibration, linear interpolation, moving average filters, bubble sort median filtering, and outlier spike rejection.*

### Question 056: Shunt Resistor Current Measurement Math

**BMS Context:**
Pack current is measured via a high-precision $0.5\text{ m}\Omega$ ($0.0005\,\Omega$) shunt resistor fed into an instrumentation amplifier with gain $A_v = 50.0$. The amplified voltage is read by a 12-bit ADC ($V_{\text{ref}} = 3300\text{ mV}$, offset at mid-rail $1650\text{ mV} = 0\text{ A}$).

**Problem / Task:**
Write a function `int32_t bms_adc_to_current_ma(uint16_t adc_raw)` that calculates pack current in milliamperes. Current above 1650 mV is positive (charging), and below is negative (discharging).

**Expected C Signature / Prototype:**
```c
int32_t bms_adc_to_current_ma(uint16_t adc_raw);
```

**Test Case / Example:**
> Calculate differential voltage $\Delta V$ and apply Ohm's law: $I = \Delta V / (R \times A_v)$.

**Core Concept:** Analog signal chain conversion and bidirectional current calculation.

---

### Question 057: Two-Point Linear ADC Calibration (Gain and Offset Correction)

**BMS Context:**
Due to resistor tolerance and ADC gain errors, raw measurements require two-point calibration: $V_{\text{cal}} = \text{round}\left(V_{\text{raw}} \times \frac{\text{gain}}{1000}\right) + \text{offset}$.

**Problem / Task:**
Write a function `uint16_t bms_apply_calibration(uint16_t raw_val, int16_t gain_factor_1000, int16_t offset_mv)` with safeguards against overflow and underflow (clamp to `0..65535`).

**Expected C Signature / Prototype:**
```c
uint16_t bms_apply_calibration(uint16_t raw_val, int16_t gain_factor_1000, int16_t offset_mv);
```

**Test Case / Example:**
> Input: raw = 4000, gain = 1005 (1.005), offset = -10 -> Output: 4010 mV.

**Core Concept:** Factory calibration mathematics and error compensation.

---

### Question 058: Piecewise Linear Interpolation (NTC Look-Up Table)

**BMS Context:**
An NTC resistance lookup table stores 16 calibration pairs `(R_ohms, Temp_C)`. Sensor resistance falls between two table points.

**Problem / Task:**
Write a function `int16_t bms_interpolate_ntc_temp(const uint32_t r_table[], const int16_t t_table[], uint8_t table_len, uint32_t measured_r)` that performs piecewise linear interpolation to determine temperature in $0.1^\circ\text{C}$ units.

**Expected C Signature / Prototype:**
```c
int16_t bms_interpolate_ntc_temp(const uint32_t r_table[], const int16_t t_table[], uint8_t table_len, uint32_t measured_r);
```

**Test Case / Example:**
> Equation: $T = T_1 + \frac{(T_2 - T_1) \times (R_{\text{meas}} - R_1)}{R_2 - R_1}$.

**Core Concept:** Piecewise linear interpolation on non-linear sensor curves.

---

### Question 059: Simple Moving Average Filter (Circular Buffer)

**BMS Context:**
To reduce electrical noise on pack voltage, a moving average filter over the last 8 samples is applied: $V_{\text{avg}} = \frac{1}{8} \sum_{i=0}^7 V_i$.

**Problem / Task:**
Implement `typedef struct { uint16_t samples[8]; uint32_t sum; uint8_t index; uint8_t count; } MovingAvg8_t;`. Write `void bms_moving_avg_init(MovingAvg8_t *f);` and `uint16_t bms_moving_avg_update(MovingAvg8_t *f, uint16_t new_sample);` that updates the running sum in $O(1)$ time without re-summing all elements.

**Expected C Signature / Prototype:**
```c
void bms_moving_avg_init(MovingAvg8_t *f);
uint16_t bms_moving_avg_update(MovingAvg8_t *f, uint16_t new_sample);
```

**Test Case / Example:**
> $O(1)$ update: `sum = sum - old_sample + new_sample; average = sum / count;`.

**Core Concept:** Digital signal smoothing and constant-time buffer updates.

---

### Question 060: Exponential Moving Average (EMA) with Fixed-Point Alpha

**BMS Context:**
An Exponential Moving Average filter requires no buffer memory: $y[n] = \alpha x[n] + (1 - \alpha) y[n-1]$. To avoid floating point, define $\alpha = k / 256$.

**Problem / Task:**
Write a function `uint16_t bms_ema_filter_u16(uint16_t current_filtered, uint16_t new_sample, uint8_t alpha_256)` that executes this equation using integer math with rounding.

**Expected C Signature / Prototype:**
```c
uint16_t bms_ema_filter_u16(uint16_t current_filtered, uint16_t new_sample, uint8_t alpha_256);
```

**Test Case / Example:**
> Input: filtered = 4000, new = 4100, alpha = 64 (0.25) -> Output: 4025.

**Core Concept:** Low-memory digital filtering using fixed-point power-of-two arithmetic.

---

### Question 061: In-Place Bubble Sort for NTC Outlier Filtering (Recreating `NEW_FUN_08023C0C`)

**BMS Context:**
In Firmware V3.0, function `NEW_FUN_08023C0C` sorts valid thermistor readings ascending before median selection.

**Problem / Task:**
Write a function `void bms_sort_temperatures(int8_t *temp_array, uint8_t count)` implementing an in-place bubble sort algorithm matching the disassembly.

**Expected C Signature / Prototype:**
```c
void bms_sort_temperatures(int8_t *temp_array, uint8_t count);
```

**Test Case / Example:**
> Input: `[45, 23, 67, 30]` -> Output: `[23, 30, 45, 67]`.

**Core Concept:** Sorting algorithms in firmware without recursion or dynamic stack growth.

---

### Question 062: Thermistor Sanity Check Bounds Filter

**BMS Context:**
Before sorting, the BMS discards disconnected or damaged NTC channels. Any reading $\le -40^\circ\text{C}$ or $\ge +120^\circ\text{C}$ is discarded.

**Problem / Task:**
Write a function `uint8_t bms_filter_valid_ntcs(const int8_t *raw_temps, uint8_t num_sensors, int8_t *valid_temps)` that filters out invalid sensors, populates `valid_temps`, and returns the count of valid sensors.

**Expected C Signature / Prototype:**
```c
uint8_t bms_filter_valid_ntcs(const int8_t *raw_temps, uint8_t num_sensors, int8_t *valid_temps);
```

**Test Case / Example:**
> Input: `[-45, 25, 28, 125]` -> Populates `[25, 28]`, returns 2.

**Core Concept:** Sensor validation and dynamic filtering pipeline.

---

### Question 063: Isolated Single-Sensor Spike Rejection (Recreating `SUB_0800976C`)

**BMS Context:**
Once valid readings are sorted in ascending order (`valid[0] <= valid[1] <= ... <= valid[N-1]`), if $N \ge 3$:
- If `valid[1] - valid[0] >= 20°C`, drop `valid[0]`.
- If `valid[hi] - valid[hi-1] >= 20°C`, drop `valid[hi]`.

**Problem / Task:**
Write a function `void bms_reject_temp_outliers(const int8_t *sorted_temps, uint8_t count, int8_t *min_temp, int8_t *max_temp)` that returns the sanitized minimum and maximum pack temperatures.

**Expected C Signature / Prototype:**
```c
void bms_reject_temp_outliers(const int8_t *sorted_temps, uint8_t count, int8_t *min_temp, int8_t *max_temp);
```

**Test Case / Example:**
> Input sorted: `[22, 23, 55]` -> 55 is discarded (55 - 23 >= 20), min = 22, max = 23.

**Core Concept:** Outlier detection logic reverse-engineered from V3.0 firmware.

---

### Question 064: Sliding Window Temperature Jump Detector (Event 0xD3)

**BMS Context:**
In V3.0 (`0x08011694`), a 4-sample FIFO sliding window tracks each thermistor channel. If $T_{\text{new}} - T_{\text{oldest}} \ge 3^\circ\text{C}$, event `0xD3` is triggered.

**Problem / Task:**
Write a function `bool bms_detect_thermal_jump(int8_t history[4], int8_t new_temp, uint8_t *sample_count)` that inserts `new_temp` into the 4-sample window, advances the window, and returns `true` if a jump $\ge 3^\circ\text{C}$ occurred.

**Expected C Signature / Prototype:**
```c
bool bms_detect_thermal_jump(int8_t history[4], int8_t new_temp, uint8_t *sample_count);
```

**Test Case / Example:**
> Window: `[25, 25, 26, 28]` -> $28 - 25 = 3 \ge 3$ -> returns `true`.

**Core Concept:** Thermal acceleration detection for early safety intervention.

---

### Question 065: Cell Voltage Sudden Drop Detector (Event 0xD4)

**BMS Context:**
In V3.0, a 6-sample circular window tracks cell voltages. If $V_{\text{new}} < 0.75 \times V_{\text{oldest}}$ (a sudden $>25\%$ drop) across the window, it indicates an internal micro-short.

**Problem / Task:**
Write a function `bool bms_detect_cell_voltage_collapse(const uint16_t v_history[6], uint16_t v_new)` that checks this condition using pure integer math (no floating point multiplication).

**Expected C Signature / Prototype:**
```c
bool bms_detect_cell_voltage_collapse(const uint16_t v_history[6], uint16_t v_new);
```

**Test Case / Example:**
> Condition: `v_new < (v_history[oldest_idx] * 3) / 4`.

**Core Concept:** Electrochemical cell short detection algorithms without float latency.

---

### Question 066: ADC Deadband Filter for Zero-Current Offset

**BMS Context:**
When the vehicle is parked, ADC noise might cause the shunt current to oscillate between $-150\text{ mA}$ and $+150\text{ mA}$, causing Coulomb counting drift.

**Problem / Task:**
Write a function `int32_t bms_apply_current_deadband(int32_t current_ma, int32_t deadband_ma)` that forces the reading to `0` if $|\text{current}| \le \text{deadband_ma}$, and leaves it untouched outside that window.

**Expected C Signature / Prototype:**
```c
int32_t bms_apply_current_deadband(int32_t current_ma, int32_t deadband_ma);
```

**Test Case / Example:**
> Input: current = 120 mA, deadband = 200 mA -> Output: 0 mA.

**Core Concept:** Deadband filtering in vehicle instrumentation.

---

### Question 067: Multi-Channel Min/Max/Average Extraction

**BMS Context:**
In every 100 ms cycle, the BMS scans all 21 cell voltages to extract: minimum voltage, maximum voltage, cell delta, and pack average voltage.

**Problem / Task:**
Write a function `void bms_analyze_cells(const uint16_t cells[21], uint16_t *min_v, uint16_t *max_v, uint16_t *delta_v, uint16_t *avg_v, uint8_t *min_idx, uint8_t *max_idx)` in a single traversal.

**Expected C Signature / Prototype:**
```c
void bms_analyze_cells(const uint16_t cells[21], uint16_t *min_v, uint16_t *max_v, uint16_t *delta_v, uint16_t *avg_v, uint8_t *min_idx, uint8_t *max_idx);
```

**Test Case / Example:**
> Traverse array once: maintain min, max, sum, and indices.

**Core Concept:** Efficient single-pass data analysis on resource-limited MCUs.

---

### Question 068: Thermistor Beta Parameter Temperature Formula

**BMS Context:**
The simplified Beta equation is $\frac{1}{T} = \frac{1}{T_0} + \frac{1}{\beta} \ln\left(\frac{R}{R_0}\right)$.

**Problem / Task:**
Write a function `float bms_calc_steinhart_beta(float r_measured, float r0, float t0_kelvin, float beta)` that computes temperature in Celsius using the standard math library (`<math.h>`).

**Expected C Signature / Prototype:**
```c
float bms_calc_steinhart_beta(float r_measured, float r0, float t0_kelvin, float beta);
```

**Test Case / Example:**
> Input: r_measured = 10000, r0 = 10000, t0 = 298.15K (25°C), beta = 3950 -> Output: 25.0°C.

**Core Concept:** Floating-point sensor models and mathematical library integration.

---

### Question 069: Sensor Fault Timeout and Recovery Counter

**BMS Context:**
If an AFE communication packet fails (CRC error or SPI timeout), the BMS increments a fault counter. If the counter reaches 5 consecutive failures, it declares AFE failure. If a valid packet arrives, the counter decrements by 1 (leak rate recovery).

**Problem / Task:**
Write a function `bool bms_update_comm_health(bool packet_success, uint8_t *error_counter, uint8_t max_threshold)` that returns `true` if communications are healthy and `false` if tripped.

**Expected C Signature / Prototype:**
```c
bool bms_update_comm_health(bool packet_success, uint8_t *error_counter, uint8_t max_threshold);
```

**Test Case / Example:**
> Leaky bucket error counter implementation.

**Core Concept:** Leaky-bucket fault filters in automotive electronics.

---

### Question 070: Rolling Median Filter of 3 Samples Without Sorting

**BMS Context:**
For a continuous signal stream, a 3-sample median filter effectively eliminates single-sample spikes. For 3 values $(a, b, c)$, the median can be found with at most 3 comparisons without sorting.

**Problem / Task:**
Write a function `uint16_t bms_median3_fast(uint16_t a, uint16_t b, uint16_t c)` that finds the median using the minimum number of ternary operators or `if/else` checks.

**Expected C Signature / Prototype:**
```c
uint16_t bms_median3_fast(uint16_t a, uint16_t b, uint16_t c);
```

**Test Case / Example:**
> Input: (10, 50, 20) -> Output: 20.

**Core Concept:** Fast branch-minimized median selection.

---

## Module 6: Battery Safety Protections, Hysteresis & Failsafe State Machines (Q71 - Q84)

*Focuses on safety limits (OVP, UVP, OTP, UTP, OCPC, OCPD), trip/recovery hysteresis, debounce timers, latching faults, and contactor actuation.*

### Question 071: Over-Voltage Protection (OVP) with Trip and Recovery Hysteresis

**BMS Context:**
A cell trips Over-Voltage Protection if $V_{\text{cell}} \ge 4250\text{ mV}$. It recovers only when all cells drop below $V_{\text{cell}} \le 4150\text{ mV}$ (100 mV hysteresis to prevent contactor chatter).

**Problem / Task:**
Write a function `bool bms_check_ovp_hysteresis(uint16_t max_cell_mv, bool current_ovp_state)` that returns the new OVP state.

**Expected C Signature / Prototype:**
```c
bool bms_check_ovp_hysteresis(uint16_t max_cell_mv, bool current_ovp_state);
```

**Test Case / Example:**
> When not tripped, trip at >= 4250. When tripped, clear only at <= 4150.

**Core Concept:** Hysteresis state machines in safety protection circuits.

---

### Question 072: Under-Voltage Protection (UVP) with Debounce Timer

**BMS Context:**
Heavy acceleration can cause a momentary voltage sag. UVP ($V_{\text{cell}} \le 2800\text{ mV}$) must not trip unless the condition persists continuously for at least 2000 ms (2.0 seconds).

**Problem / Task:**
Implement `typedef struct { uint32_t start_time_ms; bool timing_active; bool fault_tripped; } DebounceTimer_t;`. Write `bool bms_debounce_uvp(DebounceTimer_t *timer, uint16_t min_cell_mv, uint32_t now_ms, uint32_t delay_ms)`.

**Expected C Signature / Prototype:**
```c
bool bms_debounce_uvp(DebounceTimer_t *timer, uint16_t min_cell_mv, uint32_t now_ms, uint32_t delay_ms);
```

**Test Case / Example:**
> Transients < 2000 ms reset the timer without tripping.

**Core Concept:** Time-delay integration in vehicle fault monitors.

---

### Question 073: Two-Tier Over-Current Protection (Instant Short-Circuit vs Timed Overload)

**BMS Context:**
Discharge overcurrent has two tiers:
- Tier 1 (Overload): Current > 120A for > 5000 ms -> Trip.
- Tier 2 (Short Circuit): Current > 300A for > 10 ms -> Trip immediately.

**Problem / Task:**
Write a function `uint8_t bms_check_ocp_tiers(int32_t current_ma, uint32_t dt_ms, uint32_t *overload_timer_ms)` that returns `0` = OK, `1` = Overload Trip, `2` = Short Circuit Trip.

**Expected C Signature / Prototype:**
```c
uint8_t bms_check_ocp_tiers(int32_t current_ma, uint32_t dt_ms, uint32_t *overload_timer_ms);
```

**Test Case / Example:**
> Current at -350A trips Tier 2 instantly; -150A increments timer towards Tier 1.

**Core Concept:** Multi-tier energy protection curves.

---

### Question 074: Charge Temperature Inhibit State Machine

**BMS Context:**
Charging lithium NCM cells below 0°C causes lithium plating and catastrophic fire risk. Charging is permitted only when $0^\circ\text{C} \le T_{\text{min}} \le 45^\circ\text{C}$.

**Problem / Task:**
Write a function `bool bms_is_charge_permitted(int8_t min_temp_c, int8_t max_temp_c, bool currently_charging)` including a 2°C recovery margin ($T_{\text{min}} \ge 2^\circ\text{C}$ to resume after cold trip).

**Expected C Signature / Prototype:**
```c
bool bms_is_charge_permitted(int8_t min_temp_c, int8_t max_temp_c, bool currently_charging);
```

**Test Case / Example:**
> Trips at < 0°C; cannot resume until warming to >= +2°C.

**Core Concept:** Lithium cell electrochemistry protection envelopes.

---

### Question 075: MOSFET Driver Safety Interlock (Safe Actuation)

**BMS Context:**
The BMS controls a Charge FET (`CHG_EN`) and a Discharge FET (`DSG_EN`). When an emergency fault occurs, both FETs must be turned off immediately in a single function.

**Problem / Task:**
Write two functions: `void bms_power_stage_emergency_shutdown(void)` and `void bms_power_stage_set_drive(bool chg_on, bool dsg_on)`. Explain why hardware pull-down resistors are required on MOSFET gates.

**Expected C Signature / Prototype:**
```c
void bms_power_stage_emergency_shutdown(void);
void bms_power_stage_set_drive(bool chg_on, bool dsg_on);
```

**Test Case / Example:**
> Drives GPIO pins LOW to disable gate drivers immediately.

**Core Concept:** Hardware failsafe states during MCU reset or brownout.

---

### Question 076: Thermal Runaway Critical Trip (Event 0xD5 Implementation)

**BMS Context:**
In V3.0 (`0x080119A0`), if the second thermistor bank rises by $\ge +3^\circ\text{C}$ across 4 samples AND peak pack temperature is already $\ge 65^\circ\text{C}$, trigger Event `0xD5` and force an emergency shutdown.

**Problem / Task:**
Write a function `bool bms_check_thermal_runaway_surge(int8_t temp_history[4], int8_t max_pack_temp)` that returns `true` when these conditions are met.

**Expected C Signature / Prototype:**
```c
bool bms_check_thermal_runaway_surge(int8_t temp_history[4], int8_t max_pack_temp);
```

**Test Case / Example:**
> High pack temperature + rapid positive derivative trips emergency shutdown.

**Core Concept:** Multi-variable sensor fusion in functional safety.

---

### Question 077: Cell Balancing Threshold and Mask Computation

**BMS Context:**
Passive cell balancing bleeds energy from the highest cells through shunt resistors. Balancing is enabled only when:
1. Battery is charging (`current_ma > 500`)
2. Highest cell $V_{\text{max}} \ge 3900\text{ mV}$
3. Individual cell voltage $V_i > V_{\text{min}} + 30\text{ mV}$.

**Problem / Task:**
Write a function `uint32_t bms_calculate_balance_mask(const uint16_t cells[21], int32_t current_ma)` that returns a 32-bit mask where bit $i$ is `1` if cell $i$ should balance.

**Expected C Signature / Prototype:**
```c
uint32_t bms_calculate_balance_mask(const uint16_t cells[21], int32_t current_ma);
```

**Test Case / Example:**
> Returns bitmask targeting only cells exceeding minimum by > 30 mV during charging.

**Core Concept:** Cell balancing algorithms in high-voltage battery systems.

---

### Question 078: Cell Balancing Duty Cycle Controller

**BMS Context:**
To prevent balance resistors from overheating on the PCB, balancing must not run at 100% duty cycle. The firmware alternates: 8 seconds ON, 2 seconds OFF (80% duty cycle).

**Problem / Task:**
Write a function `bool bms_get_balance_duty_state(uint32_t uptime_seconds)` that returns `true` (ON) for seconds 0..7 and `false` (OFF) for seconds 8..9 in every 10-second window.

**Expected C Signature / Prototype:**
```c
bool bms_get_balance_duty_state(uint32_t uptime_seconds);
```

**Test Case / Example:**
> Equation: `(uptime_seconds % 10) < 8`.

**Core Concept:** Thermal management of dissipative balancing circuits.

---

### Question 079: Contactor Precharge Sequence State Machine

**BMS Context:**
Connecting a 90V battery directly to a motor controller with $2000\,\mu\text{F}$ capacitive input causes huge inrush current (> 1000A) that welds contactors. The BMS must close a Precharge Contactor through a current-limiting resistor until bus voltage reaches 95% of pack voltage before closing the Main Contactor.

**Problem / Task:**
Implement a state machine: `typedef enum { PRECHARGE_OFF, PRECHARGE_CHARGING, PRECHARGE_SUCCESS, PRECHARGE_TIMEOUT_FAULT } PrechargeState_t;`. Write `PrechargeState_t bms_step_precharge(uint32_t pack_mv, uint32_t inverter_bus_mv, uint32_t elapsed_ms);`.

**Expected C Signature / Prototype:**
```c
PrechargeState_t bms_step_precharge(uint32_t pack_mv, uint32_t inverter_bus_mv, uint32_t elapsed_ms);
```

**Test Case / Example:**
> Closes main contactor when bus voltage reaches 95% within 1000 ms; faults if timed out.

**Core Concept:** Inrush current protection and high-voltage sequencing.

---

### Question 080: Contactor Weld Detection Algorithm

**BMS Context:**
If a contactor's contacts weld together from high current arcing, opening the gate drive will not disconnect the high voltage.

**Problem / Task:**
Write a function `bool bms_detect_contactor_weld(bool contactor_drive_pin_state, uint32_t pack_v, uint32_t bus_v)` that tests if `bus_v > 0.8 * pack_v` when the contactor is commanded OFF.

**Expected C Signature / Prototype:**
```c
bool bms_detect_contactor_weld(bool contactor_drive_pin_state, uint32_t pack_v, uint32_t bus_v);
```

**Test Case / Example:**
> Command is OFF, but bus remains energized -> Contactor is welded shut.

**Core Concept:** High-voltage contactor safety diagnostics.

---

### Question 081: Latching Faults vs Auto-Recovering Faults

**BMS Context:**
Certain faults (like minor over-temperature) can auto-recover when cool. Severe faults (like Short Circuit or Thermal Runaway `0xD5`) must latch permanently until an external service reset command is received.

**Problem / Task:**
Write a function `void bms_register_fault(uint32_t *active_faults, uint32_t *latched_faults, uint32_t fault_mask, bool is_critical)` and `bool bms_service_clear_latched(uint32_t *latched_faults, uint32_t security_key)`.

**Expected C Signature / Prototype:**
```c
void bms_register_fault(uint32_t *active_faults, uint32_t *latched_faults, uint32_t fault_mask, bool is_critical);
bool bms_service_clear_latched(uint32_t *latched_faults, uint32_t security_key);
```

**Test Case / Example:**
> Clearing latched faults requires a valid security key (`0x5A5A1234`).

**Core Concept:** Automotive safety latching mechanics and diagnostics.

---

### Question 082: State of Charge (SOC) Look-Up Table with OCV Relaxation

**BMS Context:**
Open Circuit Voltage (OCV) reflects true SOC only when the pack has been resting (current $\approx 0$) for at least 30 minutes.

**Problem / Task:**
Write a function `bool bms_can_update_ocv_soc(int32_t current_ma, uint32_t rest_duration_ms)` requiring $|I| < 100\text{ mA}$ for $\ge 1,800,000\text{ ms}$ (30 minutes).

**Expected C Signature / Prototype:**
```c
bool bms_can_update_ocv_soc(int32_t current_ma, uint32_t rest_duration_ms);
```

**Test Case / Example:**
> Rest condition qualification for OCV-SOC recalibration.

**Core Concept:** Battery chemistry relaxation dynamics and state estimation.

---

### Question 083: State of Health (SOH) Capacity Degradation Estimation

**BMS Context:**
Battery capacity degrades over time: $\text{SOH} = \frac{\text{Actual Capacity (Ah)}}{\text{Nominal Capacity (70 Ah)}} \times 100\%$.

**Problem / Task:**
Write a function `uint8_t bms_calc_soh(uint32_t actual_capacity_mah, uint32_t nominal_capacity_mah)` that computes SOH percentage, clamped to `0..100`.

**Expected C Signature / Prototype:**
```c
uint8_t bms_calc_soh(uint32_t actual_capacity_mah, uint32_t nominal_capacity_mah);
```

**Test Case / Example:**
> Input: actual = 63000 mAh, nominal = 70000 mAh -> Output: 90%.

**Core Concept:** Battery life cycle analysis and capacity tracking.

---

### Question 084: Maximum Discharge Current Derating Based on Temperature and SOC

**BMS Context:**
At low SOC ($< 20\%$) or cold temperatures ($< 10^\circ\text{C}$), the pack cannot deliver full 150A power without cell damage. The BMS derates maximum allowed discharge current.

**Problem / Task:**
Write a function `uint16_t bms_calc_derated_discharge_limit_a(uint8_t soc, int8_t temp_c)`: full 150A when SOC > 30% and Temp > 20°C; scale down linearly to 30A under extreme conditions.

**Expected C Signature / Prototype:**
```c
uint16_t bms_calc_derated_discharge_limit_a(uint8_t soc, int8_t temp_c);
```

**Test Case / Example:**
> Generates dynamic discharge limits for motor inverter control over CAN.

**Core Concept:** Dynamic vehicle performance derating and protection.

---

## Module 7: Multi-Pack Parallel Battery Management (`bms_parallel.c`) (Q85 - Q92)

*Focuses on dual-pack parallel operation, circulating cross-currents, master/slave arbitration, SOC synchronization, and safe connection rules.*

### Question 085: Circulating Cross-Current Calculation Between Parallel Packs

**BMS Context:**
When two battery packs are paralleled, if Pack 1 is at 88V and Pack 2 is at 82V with an internal interconnect resistance of $R = 40\text{ m}\Omega$, connecting them causes a huge cross-current: $I = \frac{\Delta V}{R} = \frac{6.0\text{V}}{0.040\,\Omega} = 150\text{ A}$ flowing uncontrolled between packs.

**Problem / Task:**
Write a function `int32_t bms_calc_circulating_current_ma(uint32_t pack1_mv, uint32_t pack2_mv, uint32_t r_loop_mohm)` that calculates this cross-current in milliamperes.

**Expected C Signature / Prototype:**
```c
int32_t bms_calc_circulating_current_ma(uint32_t pack1_mv, uint32_t pack2_mv, uint32_t r_loop_mohm);
```

**Test Case / Example:**
> Input: 88000 mV, 82000 mV, 40 mOhm -> Output: 150000 mA (150A).

**Core Concept:** Parallel battery pack physics and interconnect analysis.

---

### Question 086: Parallel Connection Voltage Permissibility Rule

**BMS Context:**
In `bms_parallel.c`, Pack 2 is permitted to close its parallel contactor to join Pack 1 on the DC bus ONLY if the voltage difference $|V_{\text{pack1}} - V_{\text{pack2}}| \le 2000\text{ mV}$ (2.0V delta limit).

**Problem / Task:**
Write a function `bool bms_can_connect_parallel(uint32_t bus_voltage_mv, uint32_t pack_voltage_mv, uint16_t max_allowed_delta_mv)`.

**Expected C Signature / Prototype:**
```c
bool bms_can_connect_parallel(uint32_t bus_voltage_mv, uint32_t pack_voltage_mv, uint16_t max_allowed_delta_mv);
```

**Test Case / Example:**
> Delta <= 2000 mV -> `true`; Delta > 2000 mV -> `false`.

**Core Concept:** Safe parallel pack connection rules.

---

### Question 087: Master/Slave Dynamic Pack ID Arbitration

**BMS Context:**
In dual-pack systems, packs negotiate roles over CAN. The pack with the higher serial number or designated hardware strapping pin becomes the Master (ID `0x01`); the other becomes Slave (ID `0x02`).

**Problem / Task:**
Write a function `uint8_t bms_arbitrate_pack_role(uint32_t my_uid, uint32_t peer_uid, bool hw_pin_master)` that determines whether this pack is Master or Slave.

**Expected C Signature / Prototype:**
```c
uint8_t bms_arbitrate_pack_role(uint32_t my_uid, uint32_t peer_uid, bool hw_pin_master);
```

**Test Case / Example:**
> Hardware pin takes priority; ties broken by unique 32-bit MCU UID.

**Core Concept:** Distributed role negotiation in multi-module systems.

---

### Question 088: Parallel Pack Combined Current Balancing

**BMS Context:**
When two packs are paralleled, the total vehicle motor current $I_{\text{total}} = 100\text{A}$ is divided based on pack internal impedances.

**Problem / Task:**
Write a function `void bms_parallel_sum_currents(int32_t pack1_ma, int32_t pack2_ma, int32_t *combined_ma, int32_t *imbalance_ma)` that computes total load current and pack-to-pack current discrepancy.

**Expected C Signature / Prototype:**
```c
void bms_parallel_sum_currents(int32_t pack1_ma, int32_t pack2_ma, int32_t *combined_ma, int32_t *imbalance_ma);
```

**Test Case / Example:**
> Sum = Pack1 + Pack2; Imbalance = Pack1 - Pack2.

**Core Concept:** Parallel pack load sharing analysis.

---

### Question 089: Parallel Disconnect Sequence Under Single Pack Fault

**BMS Context:**
If Pack 1 experiences an Over-Temperature fault while paralleled with Pack 2, Pack 1 must open its contactors without causing an over-voltage inductive kick to Pack 2.

**Problem / Task:**
Write a function `void bms_parallel_handle_subpack_fault(uint8_t faulted_pack_id, bool *pack1_contactors, bool *pack2_contactors)` that isolates the faulted pack while maintaining vehicle propulsion on the healthy pack if permissible.

**Expected C Signature / Prototype:**
```c
void bms_parallel_handle_subpack_fault(uint8_t faulted_pack_id, bool *pack1_contactors, bool *pack2_contactors);
```

**Test Case / Example:**
> Isolates faulted pack while keeping healthy pack online.

**Core Concept:** Fault isolation and graceful power degradation in dual-pack systems.

---

### Question 090: SOC Divergence Mitigation in Parallel Packs

**BMS Context:**
Due to cell aging, one pack may discharge faster than the other. If the SOC divergence $|\text{SOC}_1 - \text{SOC}_2| > 15\%$, the BMS flags a service warning.

**Problem / Task:**
Write a function `bool bms_parallel_check_soc_divergence(uint8_t soc_pack1, uint8_t soc_pack2, uint8_t max_allowed_divergence)`.

**Expected C Signature / Prototype:**
```c
bool bms_parallel_check_soc_divergence(uint8_t soc_pack1, uint8_t soc_pack2, uint8_t max_allowed_divergence);
```

**Test Case / Example:**
> Returns `true` if divergence exceeds allowable margin.

**Core Concept:** Fleet pack aging and balance diagnostics.

---

### Question 091: CAN Inter-Pack Heartbeat Monitor (`bms_parallel.c`)

**BMS Context:**
The Master BMS broadcasts a synchronization frame every 50 ms. If the Slave does not hear the Master for 250 ms, the Slave transitions to standalone failsafe mode.

**Problem / Task:**
Write a state update function `void bms_parallel_slave_tick(uint32_t now_ms, uint32_t last_master_rx_ms, bool *standalone_mode)`.

**Expected C Signature / Prototype:**
```c
void bms_parallel_slave_tick(uint32_t now_ms, uint32_t last_master_rx_ms, bool *standalone_mode);
```

**Test Case / Example:**
> Loss of master transitions slave to independent failsafe operation.

**Core Concept:** Heartbeat supervision in distributed automotive ECUs.

---

### Question 092: Parallel System Combined CAN Telemetry Aggregator

**BMS Context:**
The Master BMS aggregates telemetry from both packs and presents a single virtual 140 Ah battery pack to the vehicle motor controller over CAN.

**Problem / Task:**
Write a function `void bms_parallel_aggregate_telemetry(const PackData_t *p1, const PackData_t *p2, VirtualPack_t *out)` that computes: lowest cell of both packs, highest cell of both packs, total current, and average SOC.

**Expected C Signature / Prototype:**
```c
void bms_parallel_aggregate_telemetry(const PackData_t *p1, const PackData_t *p2, VirtualPack_t *out);
```

**Test Case / Example:**
> Calculates combined minimum, maximum, total current, and weighted SOC.

**Core Concept:** Vehicle telemetry aggregation and abstraction layers.

---

## Module 8: Concurrency, Interrupt Safety, Memory Barriers & Architecture (Q93 - Q100)

*Focuses on the `volatile` keyword, critical sections (`__disable_irq`), interrupt handlers, watchdog architecture, and unit testing strategies.*

### Question 093: The `volatile` Keyword in Shared ISR Variables

**BMS Context:**
A hardware timer ISR increments a global tick counter `uint32_t g_system_ticks;`. The main loop waits for a delay:
```c
while (g_system_ticks < target_ticks);
```

**Problem / Task:**
Explain what a compiler optimizing with `-O2` or `-O3` does to this loop if `g_system_ticks` is NOT declared `volatile`. Rewrite the code correctly.

**Expected C Signature / Prototype:**
```c
volatile uint32_t g_system_ticks;
/* Correct usage in main loop */
```

**Test Case / Example:**
> Compiler caches variable in CPU register `r0` and creates an infinite loop `b .`.

**Core Concept:** Understanding compiler code generation and volatile semantics.

---

### Question 094: Atomic Access to Multi-Byte Variables on 32-Bit ARM

**BMS Context:**
On a 32-bit Cortex-M4, reading or writing a 64-bit integer (`uint64_t g_total_energy_wh`) takes two instructions (`LDRD` or two `LDR`s). If an interrupt fires between the two 32-bit reads, a torn read occurs.

**Problem / Task:**
Write a safe accessor function `uint64_t bms_get_energy_atomic(const volatile uint64_t *energy_ptr)` that disables and restores interrupts around the read.

**Expected C Signature / Prototype:**
```c
uint64_t bms_get_energy_atomic(const volatile uint64_t *energy_ptr);
```

**Test Case / Example:**
> Uses `__get_PRIMASK()`, `__disable_irq()`, read, `__set_PRIMASK()`.

**Core Concept:** Torn reads, multi-word atomic operations, and PRIMASK preservation.

---

### Question 095: PRIMASK Preservation vs Direct `__enable_irq()`

**BMS Context:**
Calling `__enable_irq()` inside a nested utility function unconditionally re-enables interrupts even if the caller had deliberately disabled them.

**Problem / Task:**
Explain the danger of unconditional `__enable_irq()` and write standard `ENTER_CRITICAL()` and `EXIT_CRITICAL()` macros that save and restore the Cortex-M `PRIMASK` register.

**Expected C Signature / Prototype:**
```c
#define ENTER_CRITICAL()  uint32_t primask = __get_PRIMASK(); __disable_irq()
#define EXIT_CRITICAL()   __set_PRIMASK(primask)
```

**Test Case / Example:**
> Ensures nested critical sections do not prematurely re-enable interrupts.

**Core Concept:** Reentrant critical sections in embedded systems.

---

### Question 096: Interrupt Service Routine (ISR) Golden Rules

**BMS Context:**
In `bms_uart.c` and `bms_can.c`, incoming hardware interrupts fire at high frequencies.

**Problem / Task:**
List the 4 cardinal rules of writing ISRs in embedded C (execution time, blocking calls, dynamic allocation, library functions) and critique this bad ISR snippet:
```c
void USART1_IRQHandler(void) {
    char buf[128];
    sprintf(buf, "Got byte: %c\n", USART1->DR);
    printf("%s", buf);
    delay_ms(10);
}
```

**Expected C Signature / Prototype:**
```c
Written critique identifying every safety violation and providing the proper replacement.
```

**Test Case / Example:**
> ISRs must be fast, non-blocking, never call `printf`/`malloc`/`delay`, and only set flags or push to ring buffers.

**Core Concept:** Safe real-time interrupt programming practices.

---

### Question 097: Hardware Watchdog Architecture: Preventing Ineffective Kicking

**BMS Context:**
If the watchdog refresh call `*0x40003000 = 0xAAAA` is placed inside a 1 ms hardware timer ISR, explain why this completely defeats the purpose of the watchdog. Where SHOULD the watchdog be kicked?

**Problem / Task:**
Provide a 3-paragraph architectural explanation and implement a "Task Token Watchdog Supervisor" where 3 distinct tasks (AFE task, CAN task, Protection task) must each report healthy completion before the main loop issues `0xAAAA`.

**Expected C Signature / Prototype:**
```c
void bms_watchdog_report_task(uint8_t task_id);
void bms_watchdog_supervisor_tick(void);
```

**Test Case / Example:**
> If any task hangs, its token is missing, and the watchdog resets the MCU.

**Core Concept:** Watchdog architecture, task liveness supervision, and crash prevention.

---

### Question 098: Non-Volatile EEPROM Emulation Wear-Leveling

**BMS Context:**
The microcontroller's internal flash has an endurance of 10,000 erase cycles. Writing cycle count or fault logs to the same flash page every minute will destroy the flash within 7 days.

**Problem / Task:**
Write a brief explanation of how an EEPROM emulation wear-leveling algorithm distributes 16-byte records sequentially across a 2048-byte flash page before performing a page erase.

**Expected C Signature / Prototype:**
```c
struct FlashRecord { uint16_t seq; uint16_t data; };
/* Code or design explanation */
```

**Test Case / Example:**
> Sequential slot writing with sequence number headers.

**Core Concept:** Flash memory constraints, endurance limits, and wear leveling.

---

### Question 099: Mocking Hardware Registers for Host Unit Testing

**BMS Context:**
In our `test_bms_v30.c` unit test suite, code runs on an x86 host computer using GCC where physical address `0x40003000` is invalid memory and causes a segmentation fault.

**Problem / Task:**
Show how to use preprocessor conditional compilation (`#ifdef UNIT_TEST`) or pointer indirection to redirect hardware registers to simulated RAM variables for automated testing.

**Expected C Signature / Prototype:**
```c
#ifdef HOST_UNIT_TEST
extern uint32_t mock_iwdg_kr;
#define IWDG_KR mock_iwdg_kr
#else
#define IWDG_KR (*(volatile uint32_t *)0x40003000UL)
#endif
```

**Test Case / Example:**
> Enables 100% test coverage of embedded drivers on desktop PCs.

**Core Concept:** Hardware abstraction and test-driven development (TDD) for firmware.

---

### Question 100: Firmware Binary Patch Verification and Checksums

**BMS Context:**
When compiling V3.0, the firmware binary includes a Header Sum32 (`0x00BB6586`) and an IEEE 802.3 CRC32 (`0xDBA562CB`) verified by our Python scripts.

**Problem / Task:**
Write a C function `uint32_t bms_calc_flash_sum32(const uint32_t *app_start_addr, uint32_t word_count)` that computes the 32-bit arithmetic sum of all firmware words, skipping the checksum location itself. Explain how the bootloader uses this to verify application integrity before jumping to `main()`.

**Expected C Signature / Prototype:**
```c
uint32_t bms_calc_flash_sum32(const uint32_t *app_start_addr, uint32_t word_count);
```

**Test Case / Example:**
> Computes sum of words to verify flash integrity against corruption.

**Core Concept:** Secure boot, image integrity verification, and bootloader mechanics.

---

