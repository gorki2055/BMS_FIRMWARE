#!/usr/bin/env python3
"""
V3.0 BMS Firmware Container Extractor & Scatterload Decompressor
================================================================
Strictly isolated to `v3.0 firmware project/`. Does not modify any V28 files.

Extracts:
  - output/firmware_v30_full.bin (117,504 B = 64 B header + 117,440 B app)
  - output/firmware_v30_app_0x08008000.bin (117,440 B @ 0x08008000)
  - output/firmware_v30_app_0x08008000.ihex (Intel HEX @ 0x08008000)
  - analysis/region0_v30.bin (3,000 B decompressed @ 0x20020000)
  - analysis/region1_v30.bin (6,040 B decompressed @ 0x20000000)
  - analysis/region0_v28.bin (2,960 B V28 baseline read-only for diffing)
  - analysis/container_report.json (metadata, checksums, vectors, RegionTable, strings)
"""

import json
import re
import struct
import zlib
from pathlib import Path

APP_BASE_ADDR = 0x08008000
V28_REGION_TABLE_ADDR = 0x08023154
N32G45X_IRQ_NAMES = {
    0: "Initial_MSP",
    1: "Reset_Handler",
    2: "NMI_Handler",
    3: "HardFault_Handler",
    4: "MemManage_Handler",
    5: "BusFault_Handler",
    6: "UsageFault_Handler",
    11: "SVC_Handler",
    12: "DebugMon_Handler",
    14: "PendSV_Handler",
    15: "SysTick_Handler",
    16: "WWDG_IRQHandler",
    17: "PVD_IRQHandler",
    18: "TAMPER_IRQHandler",
    19: "RTC_IRQHandler",
    20: "FLASH_IRQHandler",
    21: "RCC_IRQHandler",
    22: "EXTI0_IRQHandler",
    23: "EXTI1_IRQHandler",
    24: "EXTI2_IRQHandler",
    25: "EXTI3_IRQHandler",
    26: "EXTI4_IRQHandler",
    36: "CAN1_TX_IRQHandler",
    37: "CAN1_RX0_IRQHandler",
    38: "CAN1_RX1_IRQHandler",
    39: "CAN1_SCE_IRQHandler",
    40: "EXTI9_5_IRQHandler",
    41: "TIM1_BRK_IRQHandler",
    42: "TIM1_UP_IRQHandler",
    43: "TIM1_TRG_COM_IRQHandler",
    44: "TIM1_CC_IRQHandler",
    45: "TIM2_IRQHandler",
    46: "TIM3_IRQHandler",
    53: "SPI2_IRQHandler",
    54: "USART1_IRQHandler",
    55: "USART2_IRQHandler",
    56: "USART3_IRQHandler",
    57: "EXTI15_10_IRQHandler",
    58: "RTCAlarm_IRQHandler",
    68: "UART5_IRQHandler",
    80: "CAN2_RX1_IRQHandler",
}


def decompress_keil(buf: bytes, src_addr: int, dst_len: int, base_addr: int = APP_BASE_ADDR) -> bytes:
    """Exact replica of Keil __decompress_keil (0x08008820) LZ77/zero-run decoder."""
    out = bytearray()
    p = src_addr - base_addr
    while len(out) < dst_len:
        u6 = buf[p]
        u4 = u6 & 7
        pb1 = p + 1
        if u4 == 0:
            pb1 = p + 2
            u4 = buf[p + 1]
        u2 = u6 >> 4
        if u2 == 0:
            u2 = buf[pb1]
            pb1 += 1
        lit = u4 - 1
        while lit > 0:
            out.append(buf[pb1])
            pb1 += 1
            lit -= 1
        if (u6 & 0x08) != 0:
            dist = buf[pb1]
            p = pb1 + 1
            for _ in range(u2 + 2):
                out.append(out[-dist])
        else:
            p = pb1
            for _ in range(u2):
                out.append(0)
    return bytes(out[:dst_len])


def write_intel_hex(app_bytes: bytes, out_path: Path, base_addr: int = APP_BASE_ADDR) -> None:
    """Write standard 32-bit Intel HEX file without external dependencies."""
    lines = []
    cur_upper = None
    for off in range(0, len(app_bytes), 16):
        addr = base_addr + off
        upper = (addr >> 16) & 0xFFFF
        if upper != cur_upper:
            cur_upper = upper
            rec = bytes([2, 0, 0, 4, (upper >> 8) & 0xFF, upper & 0xFF])
            csum = (-sum(rec)) & 0xFF
            lines.append(f":{rec.hex().upper()}{csum:02X}")
        chunk = app_bytes[off : off + 16]
        low = addr & 0xFFFF
        rec = bytes([len(chunk), (low >> 8) & 0xFF, low & 0xFF, 0]) + chunk
        csum = (-sum(rec)) & 0xFF
        lines.append(f":{rec.hex().upper()}{csum:02X}")
    lines.append(":00000001FF")
    out_path.write_text("\n".join(lines) + "\n", encoding="ascii")


def find_region_table(app_bytes: bytes, base_addr: int = APP_BASE_ADDR) -> tuple:
    """Locate 3-entry Keil __scatterload RegionTable (dst0 == 0x20020000)."""
    for off in range(len(app_bytes) - 48, 0x1000, -4):
        src, dst, sz, fn = struct.unpack_from("<4I", app_bytes, off)
        if dst == 0x20020000 and base_addr <= src < base_addr + len(app_bytes) and base_addr <= fn < base_addr + len(app_bytes):
            regions = []
            for i in range(3):
                r_src, r_dst, r_sz, r_fn = struct.unpack_from("<4I", app_bytes, off + i * 16)
                regions.append({
                    "index": i,
                    "src_addr": f"0x{r_src:08X}",
                    "dst_addr": f"0x{r_dst:08X}",
                    "size_bytes": r_sz,
                    "size_hex": f"0x{r_sz:08X}",
                    "fn_addr": f"0x{r_fn:08X}",
                    "src_raw": r_src,
                    "dst_raw": r_dst,
                    "fn_raw": r_fn,
                })
            return base_addr + off, regions
    raise RuntimeError("Could not locate Keil RegionTable in binary!")


def parse_vectors(app_bytes: bytes, base_addr: int = APP_BASE_ADDR, count: int = 102) -> dict:
    vecs = struct.unpack_from(f"<{count}I", app_bytes, 0)
    irq_vecs = vecs[16:]
    default_irq = max(set(irq_vecs), key=irq_vecs.count)
    entries = []
    for idx, val in enumerate(vecs):
        if idx < 16 or (val != 0 and val != default_irq):
            entries.append({
                "slot": idx,
                "offset": f"0x{idx*4:03X}",
                "name": N32G45X_IRQ_NAMES.get(idx, f"IRQ_{idx-16}"),
                "raw": f"0x{val:08X}",
                "addr": f"0x{val & ~1:08X}" if idx > 0 and val else f"0x{val:08X}",
                "addr_int": (val & ~1) if idx > 0 and val else val,
            })
    return {
        "initial_msp": f"0x{vecs[0]:08X}",
        "reset_handler": f"0x{vecs[1]:08X}",
        "default_irq_handler": f"0x{default_irq:08X}",
        "active_vectors": entries,
    }


def repack_roundtrip_check(raw_hex_bytes: bytes, header_bytes: bytes, app_bytes: bytes) -> bool:
    """Verify repacking full container reproduces original vendor .hex byte-for-byte."""
    total_len = len(header_bytes) + len(app_bytes)
    line1 = f"{total_len:X}\r\n".encode("ascii")
    payload = header_bytes + app_bytes
    body = b"".join(payload[i : i + 64].hex().upper().encode("ascii") + b"\r\n" for i in range(0, len(payload), 64))
    rebuilt = line1 + body
    if rebuilt == raw_hex_bytes:
        return True
    # Also check lowercase hex variant
    body_lo = b"".join(payload[i : i + 64].hex().lower().encode("ascii") + b"\r\n" for i in range(0, len(payload), 64))
    return (line1 + body_lo) == raw_hex_bytes or rebuilt.rstrip(b"\r\n") == raw_hex_bytes.rstrip(b"\r\n")


def main() -> None:
    proj_dir = Path(__file__).resolve().parent.parent
    root_dir = proj_dir.parent

    for sub in ["output", "scripts", "analysis", "decompiled", "firmware_source", "docs"]:
        (proj_dir / sub).mkdir(parents=True, exist_ok=True)

    hex_files = sorted((proj_dir / "input").glob("*.hex"))
    if not hex_files:
        raise FileNotFoundError(f"No .hex files found in {proj_dir / 'input'}")
    in_hex = hex_files[0]

    raw_bytes = in_hex.read_bytes()
    actual_crc32 = zlib.crc32(raw_bytes) & 0xFFFFFFFF
    parts = in_hex.name.split(".")
    expected_crc32_str = parts[-2] if len(parts) >= 2 else ""

    text = raw_bytes.decode("ascii", errors="strict")
    lines = [ln.strip() for ln in text.splitlines() if ln.strip()]
    declared_len = int(lines[0], 16)
    full_bytes = bytes.fromhex("".join(lines[1:]))
    if len(full_bytes) != declared_len:
        raise ValueError(f"Declared length 0x{declared_len:X} != decoded {len(full_bytes)}")

    header_bytes = full_bytes[:64]
    app_bytes = full_bytes[64:]
    null_idx = header_bytes.find(b"\x00")
    model_id = header_bytes[:null_idx].decode("ascii", errors="replace") if null_idx != -1 else ""
    hdr_sum32 = int.from_bytes(header_bytes[0x29:0x2D], "big")
    calc_sum32 = sum(app_bytes) & 0xFFFFFFFF

    roundtrip_ok = repack_roundtrip_check(raw_bytes, header_bytes, app_bytes)

    # Write extracted binaries & ihex inside v3.0 project folder ONLY
    out_dir = proj_dir / "output"
    (out_dir / "firmware_v30_full.bin").write_bytes(full_bytes)
    (out_dir / "firmware_v30_app_0x08008000.bin").write_bytes(app_bytes)
    write_intel_hex(app_bytes, out_dir / "firmware_v30_app_0x08008000.ihex", APP_BASE_ADDR)

    # Parse vectors and scatterload RegionTable
    vecs_v30 = parse_vectors(app_bytes, APP_BASE_ADDR)
    rt_addr_v30, regions_v30 = find_region_table(app_bytes, APP_BASE_ADDR)

    # Decompress V30 regions
    ana_dir = proj_dir / "analysis"
    r0_v30 = decompress_keil(app_bytes, regions_v30[0]["src_raw"], regions_v30[0]["size_bytes"])
    r1_v30 = decompress_keil(app_bytes, regions_v30[1]["src_raw"], regions_v30[1]["size_bytes"])
    (ana_dir / "region0_v30.bin").write_bytes(r0_v30)
    (ana_dir / "region1_v30.bin").write_bytes(r1_v30)

    # Read-only V28 comparison if available
    v28_bin_path = root_dir / "output" / "firmware_app_0x08008000.bin"
    strings_v30 = sorted(set(m.group(0).decode("ascii") for m in re.finditer(rb"[\x20-\x7e]{6,}", app_bytes)))
    strings_diff = {}
    if v28_bin_path.exists():
        v28_bytes = v28_bin_path.read_bytes()
        rt_addr_v28, regions_v28 = find_region_table(v28_bytes, APP_BASE_ADDR)
        r0_v28 = decompress_keil(v28_bytes, regions_v28[0]["src_raw"], regions_v28[0]["size_bytes"])
        (ana_dir / "region0_v28.bin").write_bytes(r0_v28)
        strings_v28 = sorted(set(m.group(0).decode("ascii") for m in re.finditer(rb"[\x20-\x7e]{6,}", v28_bytes)))
        s30, s28 = set(strings_v30), set(strings_v28)
        strings_diff = {
            "v30_only": sorted(s30 - s28),
            "v28_only": sorted(s28 - s30),
        }

    report = {
        "input_filename": in_hex.name,
        "input_size_bytes": len(raw_bytes),
        "file_crc32": f"0x{actual_crc32:08X}",
        "expected_crc32_token": expected_crc32_str,
        "crc32_match": f"{actual_crc32:08X}" == expected_crc32_str.upper(),
        "declared_payload_size": declared_len,
        "app_size_bytes": len(app_bytes),
        "app_flash_range": f"0x{APP_BASE_ADDR:08X}..0x{APP_BASE_ADDR + len(app_bytes) - 1:08X}",
        "free_flash_gap": f"0x{APP_BASE_ADDR + len(app_bytes):08X}..0x08027FFF",
        "free_flash_bytes": 0x08028000 - (APP_BASE_ADDR + len(app_bytes)),
        "header_model_id": model_id,
        "header_sum32": f"0x{hdr_sum32:08X}",
        "calc_sum32": f"0x{calc_sum32:08X}",
        "sum32_match": hdr_sum32 == calc_sum32,
        "roundtrip_repack_exact": roundtrip_ok,
        "vectors": vecs_v30,
        "region_table_addr": f"0x{rt_addr_v30:08X}",
        "regions": [{k: v for k, v in r.items() if not k.endswith("_raw")} for r in regions_v30],
        "strings_diff": strings_diff,
    }
    (ana_dir / "container_report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")

    print(f"[OK] Extracted {in_hex.name}")
    print(f"     CRC32 match : {report['crc32_match']} ({report['file_crc32']})")
    print(f"     Sum32 match : {report['sum32_match']} ({report['calc_sum32']})")
    print(f"     Round-trip  : {report['roundtrip_repack_exact']}")
    print(f"     App Range   : {report['app_flash_range']} ({report['app_size_bytes']} B)")
    print(f"     Free Flash  : {report['free_flash_gap']} ({report['free_flash_bytes']} B)")
    print(f"     Initial MSP : {vecs_v30['initial_msp']} | Reset: {vecs_v30['reset_handler']}")
    print(f"     RegionTable : {report['region_table_addr']}")
    for r in report["regions"]:
        print(f"       Region {r['index']}: {r['src_addr']} -> {r['dst_addr']} ({r['size_bytes']} B) via {r['fn_addr']}")


if __name__ == "__main__":
    main()
