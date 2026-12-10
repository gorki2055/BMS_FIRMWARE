#!/usr/bin/env python3
"""
Read BMS EEPROM configuration parameters over PEAK-CAN (PCAN-USB) using the
factory 0xEA 0xD1 protocol tunneled on Standard 11-bit CAN IDs 0x001/0x002/0x003,
and export the decoded parameters + raw hex blocks to a .txt file.

Requirements:
    pip install python-can
    PEAK-CAN PCAN-Basic driver installed (PCANBasic.dll on Windows)

Usage:
    python scripts/read_bms_config_pcan.py
    python scripts/read_bms_config_pcan.py --channel PCAN_USBBUS1 --bitrate 250000 --out bms_config.txt
    python scripts/read_bms_config_pcan.py --self-test
"""

from __future__ import annotations

import argparse
import datetime as dt
import struct
import sys
import time
from typing import Dict, List, Optional, Tuple

try:
    import can  # type: ignore
except ImportError:
    can = None


CAN_TUNNEL_START_ID = 0x001
CAN_TUNNEL_DATA_ID = 0x002
CAN_TUNNEL_END_ID = 0x003


def xor_checksum(data: bytes) -> int:
    """Compute BMS 0xEA 0xD1 XOR checksum (XOR of all bytes in slice)."""
    acc = 0
    for b in data:
        acc ^= b
    return acc & 0xFF


def build_ead1_frame(cmd: int, payload: bytes = b"", addr: int = 0x01) -> bytes:
    """
    Build an 0xEA 0xD1 request frame for FUN_0801cd64.

    Firmware layout (verified in FUN_0801832c / FUN_0800c0d0 / FUN_0801e980):
      [0]     = 0xEA
      [1]     = 0xD1
      [2]     = addr (0x01)
      [3]     = length = 4 + len(payload)
      [4]     = 0xFF
      [5]     = cmd
      [6..]   = payload
      [len+2] = XOR(frame[3 : len + 2])
      [len+3] = 0xF5
    """
    length = 4 + len(payload)
    body = bytes([0xEA, 0xD1, addr & 0xFF, length, 0xFF, cmd & 0xFF]) + payload
    csum = xor_checksum(body[3:])
    return body + bytes([csum, 0xF5])


def verify_ead1_frame(frame: bytes) -> Tuple[bool, str, Optional[int], bytes]:
    """
    Validate an 0xEA 0xD1 response frame.
    Returns: (ok, error_msg, cmd, payload_bytes)
    """
    if len(frame) < 8:
        return False, f"frame too short ({len(frame)} bytes)", None, b""
    if frame[0] != 0xEA or frame[1] != 0xD1:
        return False, f"unexpected header {frame[0]:02X} {frame[1]:02X}", None, b""

    length = frame[3]
    expected_total = length + 4
    if len(frame) < expected_total:
        return (
            False,
            f"truncated frame: got {len(frame)} bytes, expected {expected_total}",
            None,
            b"",
        )

    frame = frame[:expected_total]
    if frame[-1] != 0xF5:
        return False, f"missing 0xF5 trailer (got 0x{frame[-1]:02X})", None, b""

    expected_csum = xor_checksum(frame[3 : length + 2])
    actual_csum = frame[length + 2]
    if expected_csum != actual_csum:
        return (
            False,
            f"checksum mismatch: got 0x{actual_csum:02X}, expected 0x{expected_csum:02X}",
            None,
            b"",
        )

    if frame[4] != 0xFF:
        return False, f"unexpected subheader byte[4]=0x{frame[4]:02X}", None, b""

    cmd = frame[5]
    payload = frame[6 : length + 2]
    return True, "", cmd, payload


def chunk_can_tunnel(frame: bytes) -> List[Tuple[int, bytes]]:
    """
    Split an 0xEA 0xD1 frame into Standard 11-bit CAN tunnel messages:
      - 0x001: Start (0 bytes)
      - 0x002: 8-byte data chunks (last chunk <= 8 bytes)
      - 0x003: End (0 bytes)
    """
    msgs: List[Tuple[int, bytes]] = [(CAN_TUNNEL_START_ID, b"")]
    for offset in range(0, len(frame), 8):
        msgs.append((CAN_TUNNEL_DATA_ID, frame[offset : offset + 8]))
    msgs.append((CAN_TUNNEL_END_ID, b""))
    return msgs


class TunnelReassembler:
    """Reassembles Standard 11-bit CAN 0x001 / 0x002 / 0x003 tunnel frames."""

    def __init__(self) -> None:
        self._active = False
        self._buf = bytearray()

    def feed(self, arb_id: int, is_extended: bool, data: bytes) -> Optional[bytes]:
        if is_extended:
            return None
        if arb_id == CAN_TUNNEL_START_ID:
            self._active = True
            self._buf.clear()
            return None
        if arb_id == CAN_TUNNEL_DATA_ID:
            if self._active:
                self._buf.extend(data)
            return None
        if arb_id == CAN_TUNNEL_END_ID:
            if self._active:
                self._active = False
                completed = bytes(self._buf)
                self._buf.clear()
                return completed
            return None
        return None


def send_tunnel_command(
    bus: "can.BusABC",
    cmd: int,
    timeout_s: float = 2.0,
    inter_frame_delay_s: float = 0.002,
) -> Tuple[bool, str, bytes]:
    """Send an 0xEA 0xD1 command over PCAN and wait for the reassembled reply."""
    req = build_ead1_frame(cmd)
    chunks = chunk_can_tunnel(req)

    for arb_id, data in chunks:
        msg = can.Message(
            arbitration_id=arb_id,
            is_extended_id=False,
            data=data,
        )
        bus.send(msg)
        if inter_frame_delay_s > 0:
            time.sleep(inter_frame_delay_s)

    reassembler = TunnelReassembler()
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        remaining = max(0.01, deadline - time.monotonic())
        rx = bus.recv(timeout=remaining)
        if rx is None:
            continue
        frame = reassembler.feed(rx.arbitration_id, rx.is_extended_id, bytes(rx.data))
        if frame is None:
            continue
        ok, err, rx_cmd, payload = verify_ead1_frame(frame)
        if not ok:
            return False, err, frame
        if rx_cmd != cmd:
            return False, f"unexpected reply cmd 0x{rx_cmd:02X} (expected 0x{cmd:02X})", payload
        return True, "", payload

    return False, f"timeout after {timeout_s:.1f}s waiting for cmd 0x{cmd:02X}", b""


def decode_eeprom_0x20(b: bytes) -> List[Tuple[str, str]]:
    """
    Decode EEPROM 0x20 block returned by cmd 0x07 (27 bytes: b[0..26]).
    Formulas verified in v3.0 firmware project/analysis/calibration_diff.md.
    """
    rows: List[Tuple[str, str]] = []
    if len(b) < 27:
        rows.append(("Warning", f"Expected 27 bytes, got {len(b)}"))

    def has(idx: int) -> bool:
        return idx < len(b)

    if has(2) and has(6):
        ovp_trip = b[2] / 100.0 + 2.0
        ovp_rel = ovp_trip - b[6] * 0.01
        rows.append(("Cell OVP Trip", f"{ovp_trip:.2f} V (raw 0x{b[2]:02X})"))
        rows.append(("Cell OVP Release", f"{ovp_rel:.2f} V (hyst raw 0x{b[6]:02X})"))
    if has(3):
        ovp_delay = (b[3] & 0x7F) * 100 - 300
        rows.append(("Cell OVP Delay", f"{ovp_delay} ms (raw 0x{b[3]:02X})"))

    if has(4) and has(7):
        uvp_trip = b[4] / 20.0 + 0.7
        uvp_rel = uvp_trip + b[7] * 0.01
        rows.append(("Cell UVP Trip", f"{uvp_trip:.2f} V (raw 0x{b[4]:02X})"))
        rows.append(("Cell UVP Release", f"{uvp_rel:.2f} V (hyst raw 0x{b[7]:02X})"))
    if has(5):
        uvp_delay = (b[5] & 0x7F) * 100 - 300
        rows.append(("Cell UVP Delay", f"{uvp_delay} ms (raw 0x{b[5]:02X})"))
    if has(26):
        uvp_rel_delay = (b[26] + 1) * 1000 - 300
        rows.append(("Cell UVP Release Delay", f"{uvp_rel_delay} ms (raw 0x{b[26]:02X})"))

    if has(1):
        rows.append(("Charge OCP Trip", f"{b[1] + 1} A (raw 0x{b[1]:02X})"))
    if has(22):
        rows.append(("Charge OCP Delay", f"{(b[22] + 1) * 10 - 4} ms (raw 0x{b[22]:02X})"))

    if has(20):
        rows.append(("Discharge OCP Trip", f"{b[20] + 1} A (raw 0x{b[20]:02X})"))
    if has(21):
        rows.append(("Discharge OCP Delay", f"{(b[21] + 1) * 10 - 5} ms (raw 0x{b[21]:02X})"))

    if has(10):
        rows.append(("Discharge OT Trip", f"{b[10] + 30} C (raw 0x{b[10]:02X})"))
    if has(11):
        rows.append(("Discharge OT Release", f"{b[11] + 30} C (raw 0x{b[11]:02X})"))
    if has(12):
        rows.append(("Discharge UT Trip", f"{b[12] - 40} C (raw 0x{b[12]:02X})"))
    if has(13):
        rows.append(("Discharge UT Release", f"{b[13] - 40} C (raw 0x{b[13]:02X})"))
    if has(14):
        rows.append(("Charge OT Trip", f"{b[14] + 30} C (raw 0x{b[14]:02X})"))
    if has(15):
        rows.append(("Charge OT Release", f"{b[15] + 30} C (raw 0x{b[15]:02X})"))

    if has(18):
        rows.append(("Balance Start Voltage", f"{b[18] * 0.05 + 2.0:.2f} V (raw 0x{b[18]:02X})"))

    if has(23):
        rows.append(("AFE SCD Level Code", f"{b[23]} (0x{b[23]:02X})"))
    if has(24):
        rows.append(("AFE SCD Delay Code", f"{b[24]} (0x{b[24]:02X})"))

    return rows


def decode_eeprom_0x120(b: bytes) -> List[Tuple[str, str]]:
    """
    Decode EEPROM 0x120 block returned by cmd 0x0B.
    Big-endian uint16 fields verified in calibration_diff.md.
    """
    rows: List[Tuple[str, str]] = []
    if len(b) >= 4:
        val = struct.unpack(">H", b[2:4])[0] / 100.0
        rows.append(("Pack OVP Trip", f"{val:.2f} V"))
    if len(b) >= 6:
        val = struct.unpack(">H", b[4:6])[0] / 100.0
        rows.append(("Pack OVP Release", f"{val:.2f} V"))
    if len(b) >= 8:
        val = struct.unpack(">H", b[6:8])[0] / 100.0
        rows.append(("Pack UVP Trip", f"{val:.2f} V"))
    if len(b) >= 10:
        val = struct.unpack(">H", b[8:10])[0] / 100.0
        rows.append(("Pack UVP Release", f"{val:.2f} V"))
    if len(b) >= 30:
        val_mv = struct.unpack(">H", b[28:30])[0]
        rows.append(("Cell Sleep / UVP Cutoff", f"{val_mv} mV"))
    return rows


def format_ascii_or_hex(data: bytes) -> str:
    cleaned = bytes(c for c in data if 0x20 <= c <= 0x7E)
    if cleaned and len(cleaned) >= max(1, len(data.rstrip(b"\x00")) // 2):
        return f"{cleaned.decode('ascii', errors='replace')} (hex: {data.hex(' ')})"
    return f"hex: {data.hex(' ')}"


def format_report(
    channel: str,
    bitrate: int,
    results: Dict[int, Tuple[bool, str, bytes]],
) -> str:
    lines: List[str] = []
    now = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    lines.append("=" * 72)
    lines.append("BMS CONFIGURATION DUMP (PEAK-CAN 0xEA 0xD1 TUNNEL)")
    lines.append(f"Timestamp : {now}")
    lines.append(f"Interface : python-can (pcan) / {channel} @ {bitrate} bps")
    lines.append("=" * 72)
    lines.append("")

    # Device Identity (0x88 Serial, 0x8A Model/HW)
    lines.append("[DEVICE IDENTITY]")
    for cmd, label in [(0x88, "Serial Number (0x88)"), (0x8A, "Model / HW    (0x8A)")]:
        ok, err, payload = results.get(cmd, (False, "not queried", b""))
        if ok:
            lines.append(f"  {label}: {format_ascii_or_hex(payload)}")
        else:
            lines.append(f"  {label}: <unavailable: {err}>")
    lines.append("")

    # Protection & Balance Parameters (cmd 0x07 -> EEPROM 0x20)
    lines.append("[PROTECTION & BALANCE PARAMETERS - EEPROM 0x20 (cmd 0x07)]")
    ok, err, payload = results.get(0x07, (False, "not queried", b""))
    if ok:
        for k, v in decode_eeprom_0x20(payload):
            lines.append(f"  {k:<26}: {v}")
    else:
        lines.append(f"  <unavailable: {err}>")
    lines.append("")

    # Pack Voltage Parameters (cmd 0x0B -> EEPROM 0x120)
    lines.append("[PACK VOLTAGE PARAMETERS - EEPROM 0x120 (cmd 0x0B)]")
    ok, err, payload = results.get(0x0B, (False, "not queried", b""))
    if ok:
        decoded = decode_eeprom_0x120(payload)
        if decoded:
            for k, v in decoded:
                lines.append(f"  {k:<26}: {v}")
        else:
            lines.append(f"  <payload too short ({len(payload)} bytes)>")
    else:
        lines.append(f"  <unavailable: {err}>")
    lines.append("")

    # Raw Hex Blocks
    lines.append("[RAW EEPROM / CONFIG BLOCKS]")
    block_names = [
        (0x07, "cmd 0x07 (EEPROM 0x20, 27B)"),
        (0x0B, "cmd 0x0B (EEPROM 0x120)"),
        (0x0D, "cmd 0x0D (EEPROM 0x140)"),
        (0x28, "cmd 0x28 (EEPROM 0x4E, V3.0)"),
        (0x83, "cmd 0x83 (15B config block)"),
        (0x88, "cmd 0x88 (Serial Number)"),
        (0x8A, "cmd 0x8A (Model / HW)"),
    ]
    for cmd, desc in block_names:
        ok, err, payload = results.get(cmd, (False, "not queried", b""))
        if ok:
            lines.append(f"  {desc} [{len(payload)}B]: {payload.hex(' ')}")
        else:
            lines.append(f"  {desc}: <failed: {err}>")
    lines.append("")
    return "\n".join(lines)


def run_self_test() -> int:
    """Offline self-test for framing, XOR checksum, CAN chunking, and decoding."""
    # 1. Request framing & checksum
    req = build_ead1_frame(0x07)
    assert req == bytes([0xEA, 0xD1, 0x01, 0x04, 0xFF, 0x07, 0x04 ^ 0xFF ^ 0x07, 0xF5]), req

    # 2. Chunking & reassembly
    fake_payload_07 = bytearray(27)
    fake_payload_07[1] = 199    # 200 A CHG OCP
    fake_payload_07[2] = 165    # 3.65 V Cell OVP
    fake_payload_07[3] = 0x8D   # (13)*100 - 300 = 1000 ms
    fake_payload_07[4] = 36     # 2.50 V Cell UVP
    fake_payload_07[5] = 0x8D   # 1000 ms
    fake_payload_07[6] = 15     # 3.50 V OVP Release
    fake_payload_07[7] = 30     # 2.80 V UVP Release
    fake_payload_07[10] = 45    # 75 C DSG OT Trip
    fake_payload_07[11] = 35    # 65 C DSG OT Release
    fake_payload_07[12] = 20    # -20 C DSG UT Trip
    fake_payload_07[13] = 30    # -10 C DSG UT Release
    fake_payload_07[14] = 35    # 65 C CHG OT Trip
    fake_payload_07[15] = 25    # 55 C CHG OT Release
    fake_payload_07[18] = 28    # 3.40 V Balance Start
    fake_payload_07[20] = 249   # 250 A DSG OCP
    fake_payload_07[21] = 10    # 105 ms DSG OCP Delay
    fake_payload_07[22] = 10    # 106 ms CHG OCP Delay
    fake_payload_07[26] = 2     # 2700 ms UVP Release Delay

    resp_len = 4 + len(fake_payload_07)
    resp_body = bytes([0xEA, 0xD1, 0x01, resp_len, 0xFF, 0x07]) + bytes(fake_payload_07)
    resp_frame = resp_body + bytes([xor_checksum(resp_body[3:]), 0xF5])

    reasm = TunnelReassembler()
    reassembled = None
    for arb_id, chunk in chunk_can_tunnel(resp_frame):
        out = reasm.feed(arb_id, False, chunk)
        if out is not None:
            reassembled = out
    assert reassembled == resp_frame

    ok, err, cmd, payload = verify_ead1_frame(reassembled)
    assert ok and err == "" and cmd == 0x07 and payload == bytes(fake_payload_07)

    decoded_20 = dict(decode_eeprom_0x20(payload))
    assert decoded_20["Cell OVP Trip"].startswith("3.65 V"), decoded_20
    assert decoded_20["Cell UVP Trip"].startswith("2.50 V"), decoded_20
    assert decoded_20["Charge OCP Trip"].startswith("200 A"), decoded_20
    assert decoded_20["Discharge OCP Trip"].startswith("250 A"), decoded_20
    assert decoded_20["Balance Start Voltage"].startswith("3.40 V"), decoded_20

    # 3. EEPROM 0x120 decode
    fake_120 = bytearray(30)
    struct.pack_into(">HHHH", fake_120, 2, 5840, 5600, 4000, 4480)
    struct.pack_into(">H", fake_120, 28, 2500)
    decoded_120 = dict(decode_eeprom_0x120(bytes(fake_120)))
    assert decoded_120["Pack OVP Trip"] == "58.40 V", decoded_120
    assert decoded_120["Pack UVP Release"] == "44.80 V", decoded_120
    assert decoded_120["Cell Sleep / UVP Cutoff"] == "2500 mV", decoded_120

    print("SELF-TEST PASSED: framing, checksum, tunnel reassembly, and EEPROM decoders OK.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Read running BMS configuration over PEAK-CAN and save to .txt"
    )
    parser.add_argument(
        "--channel",
        default="PCAN_USBBUS1",
        help="PEAK-CAN channel name (default: PCAN_USBBUS1)",
    )
    parser.add_argument(
        "--bitrate",
        type=int,
        default=250000,
        help="CAN bus bitrate in bps (default: 250000)",
    )
    parser.add_argument(
        "--out",
        default="bms_config.txt",
        help="Output .txt file path (default: bms_config.txt)",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=2.0,
        help="Per-command response timeout in seconds (default: 2.0)",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run offline protocol/decoder self-test without CAN hardware",
    )
    args = parser.parse_args()

    if args.self_test:
        return run_self_test()

    if can is None:
        print("Error: python-can is not installed. Run: pip install python-can", file=sys.stderr)
        return 1

    commands = [0x88, 0x8A, 0x07, 0x0B, 0x0D, 0x83, 0x28]
    results: Dict[int, Tuple[bool, str, bytes]] = {}

    print(f"Opening PEAK-CAN {args.channel} @ {args.bitrate} bps...")
    try:
        bus = can.Bus(interface="pcan", channel=args.channel, bitrate=args.bitrate)
    except Exception as exc:
        print(f"Failed to open PEAK-CAN device ({args.channel}): {exc}", file=sys.stderr)
        return 1

    try:
        for cmd in commands:
            ok, err, payload = send_tunnel_command(bus, cmd, timeout_s=args.timeout)
            results[cmd] = (ok, err, payload)
            status = f"OK ({len(payload)} bytes)" if ok else f"FAIL ({err})"
            print(f"  cmd 0x{cmd:02X}: {status}")
    finally:
        bus.shutdown()

    report = format_report(args.channel, args.bitrate, results)
    with open(args.out, "w", encoding="utf-8") as f:
        f.write(report)

    print(f"\nSaved BMS configuration to: {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
