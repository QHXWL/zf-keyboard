#!/usr/bin/env python3
"""Generate src/zf_keyboard_payload.h for zf-keyboard.wlm (Nikon Zf C 3.01).

Assembles src/stub.S at DRAM cave 0x412D4000 with aarch64 binutils and, for
every EG image given with --eg (your own decrypted Zf C 3.01 EG payload),
verifies:
  - all 4 keyboard character-table hook sites (0x4061DE9C, 0x4061E77C,
    0x4061FA70, 0x4061FB38) match stock C 3.01 preimages;
  - stock KBD_CHAR_TABLE (0x42A2CAC2..0x42A2CB36) and "Aa&" (0x42A2E795);
  - 4 aligned read-only fingerprint words used at runtime preflight;
  - zf_sel.h card-remove wrapper pins (0x402E6B78 / 0x402E6BA0);
  - cave page 0x412D4000..0x412D4FFF is all zero.
"""
from __future__ import annotations

import argparse
import struct
import subprocess
import tempfile
from pathlib import Path

BASE = 0x40160000
CAVE_VA = 0x412D4000
KBD_INSERT_CHAR = 0x4061FC24

STOCK_CHAR_TABLE = 0x42A2CAC2
STOCK_UPPER = b"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_ \x00"
STOCK_LOWER = b"0123456789abcdefghijklmnopqrstuvwxyz_ \x00"
STOCK_SYM = b" []_{}!\"#$%&'()*+,-./:;<=>?@\\^`|~\n    \x00"
STOCK_AA_VA = 0x42A2E795
STOCK_AA = b"Aa&\x00"

QWERTY_UPPER = b"0123456789QWERTYUIOPASDFGHJKL_ZXCVBNM \x00"
QWERTY_LOWER = b"0123456789qwertyuiopasdfghjkl_zxcvbnm \x00"

# (va, orig_word, op, entry_sym, desc)
HOOKS = (
    (0x4061DE9C, 0xF2E00009, "bl", "sel_x9",   "kbd_load_key_labels: movk x9,#0,lsl#48 -> bl sel_x9"),
    (0x4061E77C, 0xD2995848, "b",  "ok_input", "kbd_ok_input (leaf): mov x8,#0xcac2 -> b ok_input"),
    (0x4061FA70, 0xF2E0000A, "bl", "sel_x10",  "kbd_touch_grid same: movk x10,#0,lsl#48 -> bl sel_x10"),
    (0x4061FB38, 0xF2E0000A, "bl", "sel_x10",  "kbd_touch_grid new:  movk x10,#0,lsl#48 -> bl sel_x10"),
)

# 4-byte aligned read-only .rodata fingerprint words checked on camera preflight
FINGERPRINTS = (
    (0x42A2CAC4, 0x35343332, "upper '2345'"),
    (0x42A2CAD0, 0x48474645, "upper 'EFGH'"),
    (0x42A2CAF4, 0x65646362, "lower 'bcde'"),
    (0x42A2E794, 0x26614100, "'\\0Aa&'"),
)

# zf_sel.h single-file card-remove wrapper pins (checked statically here)
SEL_RM_PINS = (
    (0x402E6B78, 0xF81E0FF4, "card-remove prologue str x20, [sp, #-0x20]!"),
    (0x402E6BA0, 0x941799B8, "card-remove inner bl"),
)

SRC_DIR = Path(__file__).resolve().parents[1] / "src"
BINUTILS_PREFIX = "aarch64-linux-gnu-"


def enc_branch(src: int, dst: int, link: bool) -> int:
    delta = dst - src
    assert delta % 4 == 0 and -(1 << 27) <= delta < (1 << 27), (hex(src), hex(dst))
    op = 0x94000000 if link else 0x14000000
    return op | ((delta >> 2) & 0x03FFFFFF)


def assemble(prefix: str) -> tuple[bytes, dict[str, int]]:
    with tempfile.TemporaryDirectory() as td:
        t = Path(td)
        o, e, b = t / "stub.o", t / "stub.elf", t / "stub.bin"
        subprocess.run([f"{prefix}as", "-o", str(o), str(SRC_DIR / "stub.S")], check=True)
        subprocess.run(
            [
                f"{prefix}ld", "-Ttext", hex(CAVE_VA),
                f"--defsym=KBD_INSERT_CHAR={KBD_INSERT_CHAR:#x}",
                "-e", "_start", "-o", str(e), str(o),
            ],
            check=True,
        )
        subprocess.run([f"{prefix}objcopy", "-O", "binary", "-j", ".text", str(e), str(b)], check=True)
        nm_out = subprocess.check_output([f"{prefix}nm", "-g", "--defined-only", str(e)], text=True)
        syms = {}
        for line in nm_out.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] == "T":
                syms[parts[2]] = int(parts[0], 16)
        return b.read_bytes(), syms


def verify_eg(eg: bytes) -> None:
    word = lambda va: struct.unpack_from("<I", eg, va - BASE)[0]
    for va, orig, _, _, desc in HOOKS:
        got = word(va)
        assert got == orig, f"{desc}: at {va:#x} got {got:#010x}, expected {orig:#010x}"
    for va, want, desc in FINGERPRINTS:
        got = word(va)
        assert got == want, f"fingerprint {desc}: at {va:#x} got {got:#010x}, expected {want:#010x}"
    for va, want, desc in SEL_RM_PINS:
        got = word(va)
        assert got == want, f"sel pin {desc}: at {va:#x} got {got:#010x}, expected {want:#010x}"
    assert eg[STOCK_CHAR_TABLE - BASE : STOCK_CHAR_TABLE - BASE + 117] == STOCK_UPPER + STOCK_LOWER + STOCK_SYM
    assert eg[STOCK_AA_VA - BASE : STOCK_AA_VA - BASE + 4] == STOCK_AA
    assert eg[CAVE_VA - BASE : CAVE_VA - BASE + 0x1000] == bytes(0x1000), "cave page not zero"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--eg", action="append", default=[], type=Path,
                    help="decrypted Zf C 3.01 EG payload to verify against (repeatable; optional)")
    ap.add_argument("--binutils-prefix", default=BINUTILS_PREFIX,
                    help="prefix of aarch64 as/ld/objcopy/nm (default %(default)s)")
    ap.add_argument("--check", action="store_true", help="fail if src/zf_keyboard_payload.h would change")
    ap.add_argument("--verify-only", action="store_true", help="verify EG pins only without rewriting header")
    args = ap.parse_args()

    if not args.eg:
        print("note: no --eg given; firmware checks skipped (the module re-checks all 4 hook words on the camera)")
    for path in args.eg:
        verify_eg(path.read_bytes())
        print(f"EG ok: {path.name}")
    if args.verify_only:
        return 0

    blob, syms = assemble(args.binutils_prefix)
    assert len(blob) % 8 == 0 and len(blob) <= 0x1000, f"bad payload size {len(blob)}"
    tbl_off = syms["qwerty_table"] - CAVE_VA
    assert blob[tbl_off : tbl_off + 117] == QWERTY_UPPER + QWERTY_LOWER + STOCK_SYM

    hook_new = [enc_branch(va, syms[sym], op == "bl") for va, _, op, sym, _ in HOOKS]

    lines = [
        "/* Auto-generated by tools/generate_payload.py from src/stub.S -- DO NOT EDIT. */",
        "#ifndef ZF_KEYBOARD_PAYLOAD_H",
        "#define ZF_KEYBOARD_PAYLOAD_H",
        "#include <stdint.h>",
        "",
        f"#define ZF_KB_CAVE_VA        UINT64_C(0x{CAVE_VA:x})",
        f"#define ZF_KB_PAYLOAD_BYTES  {len(blob)}u",
        f"#define ZF_KB_PAYLOAD_QWORDS {len(blob) // 8}u",
        f"#define ZF_KB_HOOK_COUNT     {len(HOOKS)}u",
        f"#define ZF_KB_FP_COUNT       {len(FINGERPRINTS)}u",
        "",
        "static const uint64_t zf_kb_hook_vas[ZF_KB_HOOK_COUNT] = {",
        "    " + ", ".join(f"UINT64_C(0x{va:x})" for va, *_ in HOOKS) + ",",
        "};",
        "static const uint32_t zf_kb_hook_orig[ZF_KB_HOOK_COUNT] = {",
        "    " + ", ".join(f"UINT32_C(0x{orig:08x})" for _, orig, *_ in HOOKS) + ",",
        "};",
        "static const uint32_t zf_kb_hook_new[ZF_KB_HOOK_COUNT] = {",
        "    " + ", ".join(f"UINT32_C(0x{w:08x})" for w in hook_new) + ",",
        "};",
        "",
        "static const uint64_t zf_kb_fp_vas[ZF_KB_FP_COUNT] = {",
        "    " + ", ".join(f"UINT64_C(0x{va:x})" for va, *_ in FINGERPRINTS) + ",",
        "};",
        "static const uint32_t zf_kb_fp_vals[ZF_KB_FP_COUNT] = {",
        "    " + ", ".join(f"UINT32_C(0x{val:08x})" for _, val, _ in FINGERPRINTS) + ",",
        "};",
        "",
        "static const uint8_t zf_kb_payload[ZF_KB_PAYLOAD_BYTES] __attribute__((aligned(8))) = {",
    ]
    for i in range(0, len(blob), 16):
        lines.append("    " + ", ".join(f"0x{x:02x}" for x in blob[i : i + 16]) + ",")
    lines += ["};", "", "#endif", ""]
    text = "\n".join(lines)

    header = SRC_DIR / "zf_keyboard_payload.h"
    if args.check:
        if not header.is_file() or header.read_text() != text:
            print("src/zf_keyboard_payload.h is stale")
            return 1
    else:
        header.write_text(text)

    print(
        f"payload {len(blob)} B @ 0x{CAVE_VA:08X} "
        f"(sel_x9=0x{syms['sel_x9']:08X}, sel_x10=0x{syms['sel_x10']:08X}, "
        f"ok_input=0x{syms['ok_input']:08X}, table=0x{syms['qwerty_table']:08X})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
