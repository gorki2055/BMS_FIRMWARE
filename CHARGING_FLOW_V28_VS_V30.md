# What Happens When You Plug In the Charger? (V28 vs. V3.0)

This guide explains **step by step, in simple language**, everything the BMS firmware does from the moment you plug in the charger until the battery (or both batteries) are 100% full and the charger stops — for **both V28 and V3.0**, with exact code references.

---

## Quick Summary: V28 vs. V3.0 at a Glance

- **Single Battery:** Both versions wake up, check safety limits, close the Discharge (DSG) + Charge (CHG) MOSFETs, tell the J1939 charger (`0x1806E5F4`) how much voltage and current to send, balance cells near the top, and send a **STOP** command when full.
- **Two Batteries (Parallel):** Both versions **charge only one battery at a time** using a safe **zero-current isolation handshake** so two batteries at different voltages never short into each other.
  - **V28:** Charges **Master (0% → 100%) first**, then **Slave (0% → 100%)**.
  - **V3.0:** Charges **Master up to `10%` (`param_b`)**, then switches to **Slave (→ 100%)**, then switches back to **Master (10% → 100%)** — and if **Slave is in UVP**, V3.0 **always rescues Slave to 10% first**.

---

## Step 1: Detecting That the Charger Is Plugged In

The BMS detects a charger in **two ways**:
1. **Hardware Charger Pin (`CIN`):** The charger pulls the physical `CIN` detection input active.
2. **CAN Charger Message:** A smart J1939 charger appears on the CAN bus and sets the `can_charger_present` flag.

If **either** one is active, the BMS enters Charging Mode.

| Version | Code Reference | Raw Binary Reference |
| :--- | :--- | :--- |
| **V28** | [`firmware_source/src/bms_core.c` (lines 437, 453)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_core.c#L437-L456) & [`bms_parallel.c` (line 245)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L245) | `CIN` = `0x20020670` (`FUN_0800b050`), CAN Charger = `0x20020718` (`FUN_0800bfd8`) |
| **V3.0** | [`v3.0 firmware project/firmware_source/src/bms_parallel.c` (line 145)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L145) & [`bms_can.c` (line 58)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_can.c#L58) | `CIN` = `0x20020662`, CAN Charger = `0x20020714` (`FUN_08011a60_v30` @ `0x080126C0`) |

---

## Step 2: Safety Checks Before Charging Is Allowed

Before allowing any current into a battery, the BMS checks if charging is **blocked** by any safety condition. If **any** of these is true, that battery is marked `master_blocked` (cannot charge):

| Check | V28 Limit / Condition | V3.0 Limit / Condition |
| :--- | :--- | :--- |
| **Cell Over-Voltage (OVP)** | `4.25 V` factory (`4.185 V` runtime cal) | Tightened to **`4.15 V`** (`1100 ms` delay) |
| **Pack Over-Voltage** | `88.83 V` (`87.15 V` full-charge) | Tightened to **`87.15 V`** (**`85.05 V`** full-charge) |
| **Charge Over-Current (OCP)** | `70 A` (`16 ms` delay) | Tightened to **`37 A`** (`96 ms` delay) |
| **Charge Over-Temperature (OT)** | `60°C` trip / `55°C` release (raw NTC) | Tightened to **`45°C` trip / `40°C` release** (median-filtered NTC) |
| **Charge Under-Temperature (UT)** | `0°C` (blocks charging below freezing) | `0°C` trip / `+5°C` release (filtered NTC) |
| **MOSFET Over-Temperature** | `90°C` trip / `75°C` release | `90°C` trip / `75°C` release |
| **Full-Charge / Prohibit Locks** | `chg_full_lock` (`0x200208B0`), `chg_inhibit` (`0x2002071A`) | `chg_full_lock` (`0x200208E0`), `chg_inhibit` (`0x20020716`) |
| **Secondary Temp / Thermal-Runaway Guard** | *(Not present in V28)* | **`sec_chg_guard_block` (`0x2002083A`)** — blocks charge on secondary temp fault or `0xD3`/`0xD4`/`0xD5` thermal-jump/voltage-drop fault |

- **V28 Code Ref:** [`master_charge_is_blocked()` in `bms_parallel.c` (lines 63–68)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L63-L68) & [`bms_core_check_protections()` in `bms_core.c` (lines 139–215)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_core.c#L139-L215).
- **V3.0 Code Ref:** [`v30_master_charge_blocked()` in `v3.0 firmware project/firmware_source/src/bms_parallel.c` (lines 36–42)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L36-L42) & [`bms_core.c`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_core.c).

---

## Step 3: If Only ONE Battery Is Connected (Standalone Mode)

When `parallel_count == 1` (no second battery on the bus):

1. **Close MOSFETs:** The BMS closes its CHG MOSFET (and promotes DSG MOSFET ON as soon as charge current $\ge 1.5\text{ A}$ via body-diode protection [`bms_core_apply_mosfet_control()`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_core.c#L117-L137)).
2. **Tell the Charger What to Send (`0x1806E5F4`):**
   - Looks up the safe charging C-rate from the **21×13 SOC × Temperature table** (100% identical table in V28 and V3.0).
   - **V28** uses raw NTC temperature; **V3.0** uses the **median-filtered** NTC temperature (`0x2002089C`/`0x200208A0`) so a single noisy/broken sensor cannot falsely stop charging.
   - Sends J1939 CAN frame `0x1806E5F4` with Target Voltage (Big-Endian `0.1 V`), Max Current (Big-Endian `0.1 A`), and `Byte 4 = 0` (**Allow Charge**).
3. **Cell Balancing Near Full:**
   - **V28** starts balancing cells when any cell reaches **`4.00 V`** (or `4.12 V` cal) with `> 30 mV` imbalance.
   - **V3.0** starts earlier at **`3.90 V`** with `> 30 mV` imbalance.
4. **Charging Time Estimation (Every 1 s):**
   - Computes $\text{minutes} = \frac{(\text{Total mAh} - \text{Remaining mAh}) \times 0.06}{\text{Charge Current (A)}}$ ([`bms_core_calculate_charging_time()`](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_core.c#L312-L332)).
5. **Full-Charge Stop:**
   - When the pack hits full voltage (`87.15 V` / `1.75 A` tail in V28; `85.05 V` / `3.50 A` tail in V3.0) or Cell OVP, the BMS opens CHG MOS and sends `0x1806E5F4` with **`0.0 A`** and **`Byte 4 = 1` (STOP)**.

---

## Step 4: If TWO Batteries Are Connected — Who Charges First?

Before charging starts in dual-battery mode, two setup steps happen automatically:

1. **Master vs. Slave Election (`FUN_0800c108`, identical in V28 & V3.0):**
   - Both packs compare serial numbers: larger capacity (bytes `[6..8]`) becomes **Master (`0x14`, Battery 1)**; if equal, smaller serial/date string becomes **Master**, and the other becomes **Slave (`0x1D`, Battery 2)**.
   - **Only the Master** makes switching decisions and talks to the J1939 charger.
   - **Code Ref:** [`bms_parallel_evaluate_role()` in `bms_parallel.c` (lines 19–61)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L19-L61).

2. **3-Frame Handshake Gate (`rx_handshake_mask == 7`):**
   - Master waits until it has received all 3 Slave frames: `0x102(0xC7)`, `0x102(0xC8)`, and `0x103`, confirming `parallel_count == 2`.
   - **Code Ref:** V28 [`bms_parallel.c` (lines 105–108, 326–358)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L105-L108) | V3.0 [`bms_parallel.c` (lines 106–137, 143–146)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L106-L146).

### Now, Who Gets Priority First?

#### In V28 ([`bms_parallel.c` lines 136–155](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L136-L155), `FUN_08011a60` @ `0x08011A60`):
1. **Master is full or faulted (`master_blocked`)** $\rightarrow$ **Slave charges first.**
2. **Normal case (or only ONE pack is in UVP)** $\rightarrow$ **Master charges first** all the way to **100%** (if Master alone is in UVP, Master clears its own UVP latch).
3. **BOTH packs are dead in UVP** $\rightarrow$ **Slave pre-charges first** (sets `uvp_rescue_flag = true`) **only until Slave reaches `10%` SOC**, then switches back to **Master (→ 100%)**, and finally finishes **Slave (10% → 100%)**.

#### In V3.0 ([`v3.0 firmware project/firmware_source/src/bms_parallel.c` lines 174–192](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L174-L192), `FUN_08011a60_v30` @ `0x08012248`):
1. **Slave is in UVP (`peer_in_uvp == true`)** — *even if Master is completely healthy!* $\rightarrow$ **Slave ALWAYS pre-charges first** (`slave_uvp_rescue_flag = true`) **until Slave reaches `10%` SOC**, then switches to **Master**.
2. **Master is full or faulted (`master_blocked`)** $\rightarrow$ **Slave charges first.**
3. **Normal case (neither in UVP, Master healthy)** $\rightarrow$ **Master starts charging first** (`master_to_slave_flag = true`).
   - **V3.0 Special Rule (`0x080128AC–0x080128CE`):** As soon as **Master reaches `spec.param_b`** (default **`10%` SOC**, stored in EEPROM `0x54`), Master does a **one-shot switch to Slave**!
   - **Slave then charges all the way to 100%**, and once Slave is full, Master switches back and finishes **Master (10% → 100%)**.

---

## Step 5: Safe Switching — The Break-Before-Make Isolation Handshake

Both **V28** and **V3.0** use the **exact same 3-step isolation handshake** (`0x82`–`0x87`) so two batteries at different voltages are **never** connected together and **no charging current ever flows through a MOSFET body diode**.

> **Safety Rules Enforced at Every Step:**
> 1. **Zero-Current Rule:** Open **both** CHG MOSFETs first so the J1939 charger drops to **`0.0 A`**.
> 2. **Closed-Loop Confirmation:** Master waits for Slave's CAN **`0x102`** reply confirming Slave's actual MOSFET state before moving to the next step.
> 3. **DSG Before CHG:** Always close the active pack's **DSG MOSFET before its CHG MOSFET** so charging current uses the low-resistance MOSFET channel instead of the body diode.

### Handshake A: Switching TO Master Charging (`chg_active_pack == 1`)

| Step | What Master Does | Command Sent to Slave (`0x101`) | Master Waits For (via `0x102`) | All 4 MOSFET States (After Step) |
| :--- | :--- | :--- | :--- | :--- |
| **`0x82`** | Turns **OFF** Master CHG MOS *(V3.0 also clears Master UVP latches here)* | `cmd = 4` (Slave CHG OFF) | `peer_chg_mos_on == false` | Master DSG: *prev* · Master CHG: **OFF**<br>Slave DSG: *prev* · Slave CHG: **OFF** |
| **`0x83`** | Turns **ON** Master DSG MOS | `cmd = 0` (Slave DSG + CHG OFF) | `peer_chg_mos_on == false` **AND** `peer_dsg_mos_on == false` | Master DSG: **ON** · Master CHG: **OFF**<br>Slave DSG: **OFF** · Slave CHG: **OFF** |
| **`0x84`** | Turns **ON** Master DSG + CHG MOS | `cmd = 0` (Keep Slave isolated) | *(Charging active)* | Master DSG: **ON** · Master CHG: **ON**<br>Slave DSG: **OFF** · Slave CHG: **OFF** |

### Handshake B: Switching TO Slave Charging (`chg_active_pack == 2`)

| Step | What Master Does | Command Sent to Slave (`0x101`) | Master Waits For (via `0x102`) | All 4 MOSFET States (After Step) |
| :--- | :--- | :--- | :--- | :--- |
| **`0x85`** | Turns **OFF** Master CHG MOS | `cmd = 4` (Slave CHG OFF) | `master_chg_mos == false` **AND** `peer_chg_mos_on == false` | Master DSG: *prev* · Master CHG: **OFF**<br>Slave DSG: *prev* · Slave CHG: **OFF** |
| **`0x86`** | Keeps Master CHG **OFF** | `cmd = 6` (Slave clears UVP + turns **ON** Slave DSG MOS) | `peer_dsg_mos_on == true` | Master DSG: **ON** *(if prev ON)* · Master CHG: **OFF**<br>Slave DSG: **ON** · Slave CHG: **OFF** |
| **Swap** | Turns **OFF** Master DSG MOS | — | Immediate once `peer_dsg_mos_on == true` | Master DSG: **OFF** · Master CHG: **OFF**<br>Slave DSG: **ON** · Slave CHG: **OFF** |
| **`0x87`** | Stays completely **OFF** | `cmd = 3` (Slave DSG + CHG ON) | *(Charging active)* | Master DSG: **OFF** · Master CHG: **OFF**<br>Slave DSG: **ON** · Slave CHG: **ON** |

- **V28 Code Ref:** [`bms_parallel.c` (lines 157–237)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L157-L237)
- **V3.0 Code Ref:** [`v3.0 firmware project/firmware_source/src/bms_parallel.c` (lines 194–291)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L194-L291)
- **Slave `0x101` Executor (identical in V28 & V3.0):** V28 [`bms_parallel.c` (lines 288–324)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_parallel.c#L288-L324) | V3.0 [`bms_parallel.c` (lines 71–104)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_parallel.c#L71-L104)

---

## Step 6: How the Charger Is Controlled (J1939 `0x1806E5F4`)

When two packs are connected (`parallel_count == 2`), **the Slave stays completely silent on `0x1806E5F4`**. Only the **Master** talks to the charger and adjusts the requested current dynamically:

| MOSFET State | What Master Sends on `0x1806E5F4` |
| :--- | :--- |
| **Both CHG MOSFETs OFF** *(during handover `0x82`/`0x85`/`0x86`)* | **`0.0 A`**, `Byte 4 = 0` (holds charger at zero current while switching) |
| **Only Master CHG MOS ON** | Master's safe current from `21×13` table (**V28:** raw temp; **V3.0:** filtered temp) |
| **Only Slave CHG MOS ON** | Slave's safe current from `21×13` table (using Slave SOC & temps received in `0x102`) |
| **Both CHG MOSFETs ON** *(if ever simultaneous)* | **Master current + Slave current** (summed) |
| **Both Packs Full or Faulted** | **`0.0 A`**, **`Byte 4 = 1` (STOP)** — shuts down the charger |

- **V28 Code Ref:** [`bms_can_send_charger_demand()` in `firmware_source/src/bms_can.c` (lines 473–553)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/firmware_source/src/bms_can.c#L473-L553) (`FUN_0801a848` @ `0x0801A848`).
- **V3.0 Code Ref:** [`bms_can_build_j1939_charger_frame()` in `v3.0 firmware project/firmware_source/src/bms_can.c` (lines 48–140)](file:///d:/kushal/projects/bms%20firmware%20reverse%20engineering/v3.0%20firmware%20project/firmware_source/src/bms_can.c#L48-L140) (`FUN_0801a848_v30` @ `0x0801B318`).

---

## Step 7: Real-World Example Timeline (Master at 5%, Slave at 5%, Neither in UVP)

### On V28 Firmware:
1. Plug in charger $\rightarrow$ Master (`0x14`) takes priority (`0x82` $\rightarrow$ `0x83` $\rightarrow$ `0x84`).
2. **Master charges `5% → 100%`** (up to `35 A`, cell limit `4.25 V`, balancing from `4.00 V`).
3. Master hits full / OVP $\rightarrow$ Isolation handover (`0x85` $\rightarrow$ `0x86` $\rightarrow$ `0x87`, charger drops to `0.0 A` during swap).
4. **Slave charges `5% → 100%`** (Master commands charger using Slave's SOC & temperature).
5. Slave hits full $\rightarrow$ Both packs full $\rightarrow$ Master sends **`0x1806E5F4` STOP (`Byte 4 = 1`)**. Done!

### On V3.0 Firmware:
1. Plug in charger $\rightarrow$ Master (`0x14`) starts first (`0x82` $\rightarrow$ `0x83` $\rightarrow$ `0x84`).
2. **Master charges `5% → 10%`** (hits `spec.param_b = 10%`).
3. **One-shot switch to Slave** (`0x85` $\rightarrow$ `0x86` $\rightarrow$ `0x87`, charger drops to `0.0 A` during swap).
4. **Slave charges `5% → 100%`** (up to `35 A` / `37 A` OCP, cell limit `4.15 V`, balancing from `3.90 V`, filtered temps).
5. Slave hits full $\rightarrow$ Isolation handover back to Master (`0x82` $\rightarrow$ `0x83` $\rightarrow$ `0x84`).
6. **Master finishes `10% → 100%`**.
7. Master hits full $\rightarrow$ Both packs full $\rightarrow$ Master sends **`0x1806E5F4` STOP (`Byte 4 = 1`)**. Done!
