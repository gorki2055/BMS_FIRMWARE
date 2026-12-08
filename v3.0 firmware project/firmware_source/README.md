# BMS Firmware V3.0 Clean C Reconstruction

Strictly binary-faithful C11 reconstruction of vendor BMS firmware **V3.0** (`7494.005311.SPB24-DVC24-006-1010-A05.唯电双电21s70AhNCM.CAN(250k).V3.0.DL.260729.DBA562CB.hex`, container CRC32 `0xDBA562CB`, Sum32 `0x00BB6586`).

Every threshold, LUT (`OCV_MV[100]`, `NTC_KOHM[161]`, `TABLE1_DSG[21][12]`, `TABLE2_CHG[21][13]`), and behavioral state machine reflects only routines verified directly inside the V3.0 `.hex` binary, omitting V28 synthetic additions and removed LED/GPIO functions.

## Build & Host Unit Tests

```bash
gcc -std=c11 -Wall -Wextra -Werror -fsyntax-only -Iinclude -Icmsis src/main.c
gcc -std=c11 -Wall -Wextra -Werror -DHOST_TEST -Iinclude -Icmsis \
    src/bms_ocv.c src/bms_core.c src/dvc1124_afe.c src/bms_parallel.c \
    src/bms_can.c src/bms_modbus.c src/bms_storage.c src/bms_hal.c \
    tests/test_bms_v30.c -lm -o test_bms_v30.exe
./test_bms_v30.exe
```
