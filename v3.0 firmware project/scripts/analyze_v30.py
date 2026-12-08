#!/usr/bin/env python3
"""
V28 <-> V3.0 Accurate Function Mapper, Literal-Pool Resolver & Disassembler
===========================================================================
Uses known literal-pool & data-table tracking so Thumb-2 disassembly never halts
on embedded data, accurately isolating the truly changed / new / removed code.
"""

import csv
import difflib
import json
import math
import re
import struct
from pathlib import Path
from capstone import CS_ARCH_ARM, CS_MODE_THUMB, Cs

APP_BASE = 0x08008000

PERIPH_NAMES = {
    0x40000000: "TIM2", 0x40000400: "TIM3", 0x40000800: "TIM4", 0x40000C00: "TIM5",
    0x40002800: "RTC", 0x40002C00: "WWDG", 0x40003000: "IWDG", 0x40003800: "SPI2",
    0x40004400: "USART2", 0x40004800: "USART3", 0x40004C00: "UART4", 0x40005000: "UART5",
    0x40005400: "I2C1", 0x40005800: "I2C2", 0x40006400: "CAN1", 0x40006800: "CAN2",
    0x40006C00: "BKP", 0x40007000: "PWR",
    0x40010000: "AFIO", 0x40010400: "EXTI", 0x40010800: "GPIOA", 0x40010C00: "GPIOB",
    0x40011000: "GPIOC", 0x40011400: "GPIOD", 0x40011800: "GPIOE",
    0x40012C00: "TIM1", 0x40013800: "USART1", 0x40015000: "UART6", 0x40015400: "UART7",
    0x40020000: "DMA1", 0x40020400: "DMA2", 0x40020800: "ADC1", 0x40020C00: "ADC2",
    0x40021000: "RCC", 0x40022000: "FLASH_CTRL",
    0x1FFFF7F0: "MCU_UID_96BIT", 0x1FFFF298: "NATIONS_BKRI_TRIM",
    0xE000E100: "NVIC", 0xE000ED00: "SCB",
}


def annot_val(val: int, v30: bytes, r0: bytes, r1: bytes) -> str:
    if 0x20020000 <= val < 0x20020000 + len(r0):
        off = val - 0x20020000
        f32 = struct.unpack_from("<f", r0, off)[0] if off + 4 <= len(r0) else 0.0
        extra = f", f32={f32:g}" if (math.isfinite(f32) and 1e-4 <= abs(f32) <= 1e7) else ""
        return f"R0[+0x{off:03X}]={r0[off:off+8].hex()}{extra}"
    if 0x20020BB8 <= val < 0x20024000:
        return f"BSS_RET+0x{val-0x20020BB8:04X}"
    if 0x20000000 <= val < 0x20000000 + len(r1):
        off = val - 0x20000000
        return f"DATA[+0x{off:04X}]={r1[off:off+4].hex()}"
    if 0x20001798 <= val < 0x20020000:
        return "SRAM_MAIN"
    if APP_BASE <= val < APP_BASE + len(v30):
        off = val - APP_BASE
        s = re.match(rb"^[\x20-\x7e]{4,40}", v30[off:off+40])
        if s:
            return f"STR \"{s.group(0).decode('ascii')}\""
        f32 = struct.unpack_from("<f", v30, off)[0] if off + 4 <= len(v30) else 0.0
        if math.isfinite(f32) and 1e-5 <= abs(f32) <= 1e7:
            return f"FLASH_PTR/f32={f32:g}"
        return "FLASH_PTR"
    for base, name in PERIPH_NAMES.items():
        if base <= val < base + 0x400:
            return f"{name}+0x{val-base:03X}"
    f32 = struct.unpack("<f", struct.pack("<I", val))[0]
    if math.isfinite(f32) and 1e-5 <= abs(f32) <= 1e7 and (val & 0x7F800000) not in (0, 0x7F800000):
        return f"f32={f32:g}"
    return ""


def norm_hw(buf: bytes) -> list:
    hws = struct.unpack(f"<{len(buf)//2}H", buf[: (len(buf) // 2) * 2])
    out = []
    i = 0
    while i < len(hws):
        w = hws[i]
        if (w & 0xF800) == 0xF000 and i + 1 < len(hws) and (hws[i + 1] & 0xD000) == 0xD000:
            out.append(0xF000); out.append(0xD000); i += 2
        elif (w & 0xF800) == 0x4800:
            out.append(w & 0xFF00); i += 1
        elif (w & 0xFF7F) == 0xED9F and i + 1 < len(hws) and (hws[i + 1] & 0x0E00) in (0x0A00, 0x0B00):
            out.append(w); out.append(hws[i + 1] & 0xFF00); i += 2
        else:
            out.append(w); i += 1
    return out


def find_bl_targets(buf: bytes, code_end: int) -> dict:
    """Return {target_addr: [caller_addrs]} for all Thumb-2 BL instructions."""
    calls = {}
    limit = code_end - APP_BASE
    hws = struct.unpack(f"<{limit//2}H", buf[: (limit // 2) * 2])
    i = 0
    while i + 1 < len(hws):
        hw1, hw2 = hws[i], hws[i + 1]
        if (hw1 & 0xF800) == 0xF000 and (hw2 & 0xD000) == 0xD000:
            s = (hw1 >> 10) & 1
            imm10 = hw1 & 0x3FF
            j1 = (hw2 >> 13) & 1
            j2 = (hw2 >> 11) & 1
            imm11 = hw2 & 0x7FF
            i1 = ~(j1 ^ s) & 1
            i2 = ~(j2 ^ s) & 1
            off = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
            if s:
                off -= 1 << 25
            src = APP_BASE + i * 2
            tgt = (src + 4 + off) & 0xFFFFFFFF
            if APP_BASE + 0x198 <= tgt < code_end and (tgt & 1) == 0:
                calls.setdefault(tgt, []).append(src)
            i += 2
        else:
            i += 1
    return calls


def disasm_robust(md: Cs, buf: bytes, start_addr: int, end_addr: int, name_by_addr: dict, r0: bytes, r1: bytes) -> list:
    """Disassemble across literal pools without stopping prematurely."""
    lines = []
    pool_addrs = set()
    addr = start_addr
    while addr < end_addr:
        if addr in pool_addrs:
            if addr + 4 <= end_addr:
                val = struct.unpack_from("<I", buf, addr - APP_BASE)[0]
                av = annot_val(val, buf, r0, r1)
                lines.append(f"  0x{addr:08X}: .word      0x{val:08X}                   ; {av}")
                addr += 4
                continue
        off = addr - APP_BASE
        chunk = buf[off : end_addr - APP_BASE]
        insns = list(md.disasm(chunk, addr))
        if not insns:
            if (addr & 3) == 0 and addr + 4 <= end_addr:
                val = struct.unpack_from("<I", buf, off)[0]
                av = annot_val(val, buf, r0, r1)
                lines.append(f"  0x{addr:08X}: .word?     0x{val:08X}                   ; {av}")
                addr += 4
            else:
                hw = struct.unpack_from("<H", buf, off)[0]
                lines.append(f"  0x{addr:08X}: .hword     0x{hw:04X}")
                addr += 2
            continue
        for insn in insns:
            if insn.address in pool_addrs:
                addr = insn.address
                break
            if insn.address in name_by_addr:
                lines.append(f"  <ENTRY {name_by_addr[insn.address]} @ 0x{insn.address:08X}>")
            comment = ""
            m_lit = re.search(r"\[pc,\s*#(?:0x)?([0-9a-fA-F]+)\]", insn.op_str)
            if insn.mnemonic.startswith("ldr") and m_lit:
                imm = int(m_lit.group(1), 16) if "0x" in insn.op_str else int(m_lit.group(1))
                pa = ((insn.address + 4) & ~3) + imm
                pool_addrs.add(pa)
                if APP_BASE <= pa <= APP_BASE + len(buf) - 4:
                    val = struct.unpack_from("<I", buf, pa - APP_BASE)[0]
                    av = annot_val(val, buf, r0, r1)
                    comment = f" ; [0x{pa:08X}]=0x{val:08X}" + (f" ({av})" if av else "")
            elif insn.mnemonic.startswith("vldr") and m_lit:
                imm = int(m_lit.group(1), 16) if "0x" in insn.op_str else int(m_lit.group(1))
                pa = ((insn.address + 4) & ~3) + imm
                pool_addrs.add(pa)
                if insn.op_str.startswith("d") and APP_BASE <= pa <= APP_BASE + len(buf) - 8:
                    pool_addrs.add(pa + 4)
                    dval = struct.unpack_from("<d", buf, pa - APP_BASE)[0]
                    comment = f" ; [0x{pa:08X}] double={dval}"
                elif APP_BASE <= pa <= APP_BASE + len(buf) - 4:
                    fval = struct.unpack_from("<f", buf, pa - APP_BASE)[0]
                    comment = f" ; [0x{pa:08X}] float={fval}"
            elif insn.mnemonic in ("bl", "bl.w", "blx") and "#" in insn.op_str:
                m_t = re.search(r"#(?:0x)?([0-9a-fA-F]+)", insn.op_str)
                if m_t:
                    tgt = int(m_t.group(1), 16)
                    if tgt in name_by_addr:
                        comment = f" ; -> {name_by_addr[tgt]}"
            elif insn.mnemonic.startswith(("b", "cb")) and "#" in insn.op_str:
                m_t = re.search(r"#(?:0x)?([0-9a-fA-F]+)", insn.op_str)
                if m_t:
                    tgt = int(m_t.group(1), 16)
                    if tgt in name_by_addr:
                        comment = f" ; br -> {name_by_addr[tgt]}"
            lines.append(f"  0x{insn.address:08X}: {insn.mnemonic:<10s} {insn.op_str:<28s}{comment}")
            addr = insn.address + insn.size
    return lines


def main() -> None:
    proj_dir = Path(__file__).resolve().parent.parent
    root_dir = proj_dir.parent

    v28 = (root_dir / "output" / "firmware_app_0x08008000.bin").read_bytes()
    v30 = (proj_dir / "output" / "firmware_v30_app_0x08008000.bin").read_bytes()
    r0_v30 = (proj_dir / "analysis" / "region0_v30.bin").read_bytes()
    r1_v30 = (proj_dir / "analysis" / "region1_v30.bin").read_bytes()
    r0_v28 = (proj_dir / "analysis" / "region0_v28.bin").read_bytes()
    report = json.loads((proj_dir / "analysis" / "container_report.json").read_text(encoding="utf-8"))

    v28_code_end = 0x08023154
    v30_code_end = int(report["region_table_addr"], 16)

    dec_text = (root_dir / "decompiled" / "bms_firmware_decompiled.c").read_text(encoding="utf-8", errors="ignore")
    v28_funcs = sorted(set((int(m.group(2), 16), m.group(1)) for m in re.finditer(r"// Function: (\S+) at 0x([0-9a-fA-F]+)", dec_text)))
    v28_spans = []
    for idx, (addr, name) in enumerate(v28_funcs):
        if addr < APP_BASE or addr >= v28_code_end:
            continue
        nxt = min(v28_funcs[idx + 1][0], v28_code_end) if idx + 1 < len(v28_funcs) else v28_code_end
        v28_spans.append((addr, nxt, name))

    n28 = norm_hw(v28[: v28_code_end - APP_BASE])
    n30 = norm_hw(v30[: v30_code_end - APP_BASE])
    sm = difflib.SequenceMatcher(None, n28, n30, autojunk=False)
    opcodes = sm.get_opcodes()

    changed_hunks = []
    for tag, i1, i2, j1, j2 in opcodes:
        if tag != "equal" and max(i2 - i1, j2 - j1) >= 4:
            a1, a2 = APP_BASE + i1 * 2, APP_BASE + i2 * 2
            b1, b2 = APP_BASE + j1 * 2, APP_BASE + j2 * 2
            prec = [(s, nm) for s, e, nm in v28_spans if s <= a1]
            fn = prec[-1][1] if prec else "PRE"
            changed_hunks.append((tag, a1, a2, b1, b2, fn))

    def map_v28_span(addr, end):
        i1, i2 = (addr - APP_BASE) // 2, (end - APP_BASE) // 2
        ov = [op for op in opcodes if op[2] > i1 and op[1] < i2]
        js, je, chg_b = [], [], 0
        for tag, o1, o2, p1, p2 in ov:
            a, b = max(o1, i1), min(o2, i2)
            if tag == "equal":
                js.append(p1 + (a - o1)); je.append(p1 + (b - o1))
            else:
                js.append(p1); je.append(p2)
                if max(o2 - o1, p2 - p1) >= 4:
                    chg_b += max(b - a, p2 - p1) * 2
        if not js:
            return None, None, "REMOVED"
        s30, e30 = APP_BASE + min(js) * 2, APP_BASE + max(je) * 2
        if e30 <= s30:
            return s30, e30, "REMOVED"
        if chg_b == 0:
            return s30, e30, ("IDENTICAL_SAME" if s30 == addr else "RELOCATED_IDENTICAL")
        return s30, e30, "MODIFIED"

    map_rows = []
    v30_name_by_addr = {}
    v30_intervals = []
    for addr, end, name in v28_spans:
        s30, e30, status = map_v28_span(addr, end)
        map_rows.append({
            "v28_addr": f"0x{addr:08X}", "v28_end": f"0x{end:08X}", "v28_size": end - addr, "v28_name": name,
            "v30_addr": f"0x{s30:08X}" if s30 else "-", "v30_end": f"0x{e30:08X}" if e30 else "-",
            "v30_size": (e30 - s30) if (s30 and e30) else 0, "status": status,
        })
        if s30 and e30 > s30:
            v30_name_by_addr[s30] = f"{name}_v30"
            v30_intervals.append((s30, e30, name, status))

    for v in report["vectors"]["active_vectors"]:
        a = v["addr_int"]
        if APP_BASE <= a < v30_code_end:
            prev = v30_name_by_addr.get(a, "")
            v30_name_by_addr[a] = f"{prev}[{v['name']}]" if prev else v["name"]

    bl_calls = find_bl_targets(v30, v30_code_end)
    for tgt in sorted(bl_calls):
        if tgt not in v30_name_by_addr:
            enc = [nm for s, e, nm, st in v30_intervals if s <= tgt < e]
            v30_name_by_addr[tgt] = f"SUB_0x{tgt:08X}_near_{enc[-1]}" if enc else f"NEW_FUN_0x{tgt:08X}"

    csv_path = proj_dir / "analysis" / "function_map.csv"
    with csv_path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=["v28_addr", "v28_end", "v28_size", "v28_name", "v30_addr", "v30_end", "v30_size", "status"])
        w.writeheader()
        w.writerows(map_rows)

    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
    md.detail = False
    to_disasm = []
    covered = []
    for row in map_rows:
        if row["status"] == "MODIFIED":
            s, e = int(row["v30_addr"], 16), min(v30_code_end, int(row["v30_end"], 16))
            to_disasm.append((s, e, f"{row['v28_name']} (V28 {row['v28_addr']}..{row['v28_end']} -> V30 0x{s:08X}..0x{e:08X})"))
            covered.append((s, e))
    for tag, a1, a2, b1, b2, fn in changed_hunks:
        if b2 - b1 >= 16 and not any(s <= b1 and b2 <= e for s, e in covered):
            e = min(v30_code_end, b2 + 48)
            to_disasm.append((b1, e, f"NEW_HUNK_{tag.upper()} near {fn} (V30 0x{b1:08X}..0x{e:08X})"))

    to_disasm.sort(key=lambda x: x[0])
    out_lines = [
        "// V3.0 Annotated Thumb-2 Disassembly of All Modified & New Code Blocks",
        f"// Code range: 0x{APP_BASE:08X}..0x{v30_code_end:08X}\n",
    ]
    for s, e, title in to_disasm:
        out_lines.append("=" * 88)
        out_lines.append(f"// {title}")
        out_lines.append("=" * 88)
        out_lines.extend(disasm_robust(md, v30, s, e, v30_name_by_addr, r0_v30, r1_v30))
        out_lines.append("")

    (proj_dir / "decompiled" / "v30_changed_and_new_disasm.txt").write_text("\n".join(out_lines), encoding="utf-8")

    sm_r0 = difflib.SequenceMatcher(None, r0_v28, r0_v30, autojunk=False)
    diff_r0_spans = [(0x20020000 + j1, 0x20020000 + j2, tag) for tag, i1, i2, j1, j2 in sm_r0.get_opcodes() if tag != "equal"]
    xref_lines = ["=== Literal Pool Words in V3.0 Referencing SRAM 0x20020450..0x20020BC0 ===\n"]
    for off in range(0x198, v30_code_end - APP_BASE, 4):
        val = struct.unpack_from("<I", v30, off)[0]
        if 0x20020450 <= val <= 0x20020BC0:
            addr = APP_BASE + off
            enc = [f"{nm}({st})" for s, e, nm, st in v30_intervals if s <= addr < e]
            fn_lbl = enc[-1] if enc else f"0x{addr:08X}"
            r0_off = val - 0x20020000
            chg_tag = ""
            for lo, hi, tag in diff_r0_spans:
                if lo - 16 <= val < hi + 16:
                    chg_tag = f" [NEAR {tag.upper()} 0x{lo:08X}]"
                    break
            xref_lines.append(f"0x{addr:08X} in {fn_lbl:42s} -> 0x{val:08X} (R0+0x{r0_off:03X}, {r0_v30[r0_off:r0_off+8].hex()}){chg_tag}")

    (proj_dir / "analysis" / "sram_config_xrefs.txt").write_text("\n".join(xref_lines), encoding="utf-8")

    counts = {}
    for r in map_rows:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    print("[OK] Updated analysis complete:")
    for k, v in sorted(counts.items()):
        print(f"     {k:22s}: {v}")
    print(f"     Disassembled regions  : {len(to_disasm)}")
    print(f"     R0 literal-pool refs  : {len(xref_lines)-1}")


if __name__ == "__main__":
    main()
