<p align="right"><b>English</b> | <a href="qwerty-keyboard.zh-CN.md">简体中文</a></p>

# `zf-keyboard` Technical Architecture (Nikon Zf C 3.01)

This document summarizes the Nikon Zf C 3.01 on-screen keyboard engine, bound hook sites, mode-gating predicate, DRAM cave layout, and coexistence boundaries used by `zf-keyboard.wlm`.

## 1. On-Screen Keyboard Engine

All 77 on-screen text-input screens on the Nikon Zf share one keyboard engine (`0x4061C588..0x406201B4`) and one global `.bss` state structure `g_kbd` at **`0x0A0350D538`**:

| Offset (`0x0A0350D538 +`) | Type | Role |
| :--- | :--- | :--- |
| `+0x10` | `uint8_t` | `mode` (`0..6`, configured via jump table `0x42A2C9F0`) |
| `+0x50` | `uint8_t` | `cur_page` (`0` = Uppercase, `1` = Lowercase, `2` = Symbols) |
| `+0x52`, `+0x54`, `+0x56` | `uint16_t[3]` | Per-page active key counts (`key_count[0..2]`) |
| `+0x58` | `uint8_t` | `cur_key` (`0..37` character keys, or `0x27` = `Aa&`) |
| `+0x5C` | `uint8_t` | `has_aa_key` (`1` when `Aa&` page cycling is enabled) |

Every character key (`0..37`) reads its ASCII byte from a single read-only `char[3][39]` table at **`0x42A2CAC2`** (`stride = 39` bytes per page):

- Page 0 (`0x42A2CAC2`): `"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_ \0"`
- Page 1 (`0x42A2CAE9`): `"0123456789abcdefghijklmnopqrstuvwxyz_ \0"`
- Page 2 (`0x42A2CB10`): `" []_{}!\"#$%&'()*+,-./:;<=>?@\\^`|~\n    \0"`

The `Aa&` button (key ID `0x27`, spanning Row 3 Cols 8–9) loads its label independently from **`0x42A2E795`** (`"Aa&"`) and is handled separately in D-pad navigation, `OK`, and touch hit-testing (`0x40620014`). Because the grid layout (`g_kbd_grid` at `0x0A0350DB10`) maps indices `0..37` linearly across Rows `0..3`, placing `1..9, 0` at indices `0..9` (Row 0), moving `_` to index `29` (Row 2 Col 9), and placing `ZXCVBNM` at indices `30..36` (Row 3 Cols `0..6`) requires zero button geometry or hit-test changes.

## 2. Mode Gating (`g_kbd.mode`)

The keyboard supports 7 caller modes (`0..6`). Only Modes `1..4` include all 26 letters plus `_`; Modes `0`, `5`, and `6` slice shorter prefixes of Page 0:

| Mode | Callers | `key_count[0..2]` | `Aa&` | Layout under `zf-keyboard` | Reason |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `0` | File Naming (3-char / 10-char) | `[36, 0, 0]` | No | **Stock (`0x42A2CAC2`)** | Excludes `_`; QWERTY at index 29 would expose `_` and drop `M` (index 36) |
| `1` | General text (e.g. Wi-Fi / IPTC / Picture Control) | `[38, 38, 38]` | Yes | **QWERTY (`0x412D4080`)** | Full 38-key upper/lower + untouched symbols |
| `2` | Storage Folder (5-char) | `[37, 0, 0]` | No | **QWERTY (`0x412D4080`)** | Includes all 26 letters + `_` (indices `0..36`, no Space) |
| `3` | Image Comment / Copyright / Search | `[38, 38, 33]` | Yes | **QWERTY (`0x412D4080`)** | Full 38-key upper/lower + untouched 33-key symbols |
| `4` | Full text (32-key symbols) | `[38, 38, 32]` | Yes | **QWERTY (`0x412D4080`)** | Full 38-key upper/lower + untouched 32-key symbols |
| `5` | IPv6 Hex | `[16, 0, 0]` | No | **Stock (`0x42A2CAC2`)** | Slices indices `0..15` (`0–9 A–F`); must not become `0–9 Q W E R T Y` |
| `6` | IPv4 Numeric | `[10, 0, 0]` | No | **Stock (`0x42A2CAC2`)** | Digits `0–9` only |

Each stub evaluates `(uint32_t)(g_kbd.mode - 1u) <= 3u` (`sub w11, w11, #1; cmp w11, #3; b.hi/b.ls`).

## 3. Bound Hook Sites (Complete `0x42A2CAC2` Consumer Set)

Full-image cross-reference analysis confirms exactly four sites load `0x42A2CAC2`:

| # | Function | Hook VA | Stock Preimage | Replacement | ABI / Register Contract |
|---:|---|---|---|---|---|
| 0 | `0x4061DE70` (key-label loader) | `0x4061DE9C` | `0xF2E00009` (`movk x9, #0, lsl #48`) | `bl sel_x9` | `x30` saved on stack; `x9` holds `0x42A2CAC2` on entry; updates `x9` in Modes `1–4`; clobbers dead `x11` |
| 1 | `0x4061E740` (`OK`/Input commit) | `0x4061E77C` | `0xD2995848` (`mov x8, #0xcac2`) | `b ok_input` | **Leaf/tail-call (`x30` is live — must use `b`, never `bl`)**; `x8 = &g_kbd`, `w10 = cur_page`, `x9 = cur_key`; loads `w0 = table[page*39 + key]` and tail-branches to `0x4061FC24` (`kbd_insert_char`) |
| 2 | `0x4061F9B0` (touch same-key) | `0x4061FA70` | `0xF2E0000A` (`movk x10, #0, lsl #48`) | `bl sel_x10` | `x30` saved on stack; `x19 = &g_kbd`; updates `x10` in Modes `1–4`; clobbers dead `x11` |
| 3 | `0x4061F9B0` (touch new-key) | `0x4061FB38` | `0xF2E0000A` (`movk x10, #0, lsl #48`) | `bl sel_x10` | Shares `sel_x10` with site 2 |

## 4. DRAM Cave Layout, Preflight & Restoration

`zf-keyboard` owns one `4 KiB` DRAM-backed RX page at **`0x412D4000..0x412D4FFF`** (verified all-zero in stock C 3.01), uploading a `248 B` (`31` qwords) freestanding payload with `0` FP/SIMD/`x18` instructions:

| Cave Offset | Virtual Address | Size | Contents |
| :--- | :--- | :--- | :--- |
| `+0x000` | `0x412D4000` | `36 B` | `sel_x9` (`0x4061DE9C` target) |
| `+0x024` | `0x412D4024` | `24 B` | `sel_x10` (`0x4061FA70` & `0x4061FB38` target) |
| `+0x03C` | `0x412D403C` | `44 B` | `ok_input` (`0x4061E77C` tail-call target → `b 0x4061FC24`) |
| `+0x080` | `0x412D4080` | `120 B` | `qwerty_table` (`char[3][39]` + 8-byte alignment padding) |

**Preflight & Restore Lifecycle:**
1. Probes `AT S1E1R` and `AT S1E1W` on `0x412D4000` and all 4 hook addresses (`0x4061DE9C..0x4061FB38`), validating DRAM PA bounds (`0x0A00000000..0x0A3FFFF000`).
2. Reads four 4-byte-aligned `.rodata` ASCII fingerprints (`0x42A2CAC4`, `0x42A2CAD0`, `0x42A2CAF4`, `0x42A2E794`) and all four `.text` hook words. If any hook word is neither the stock C 3.01 instruction nor `zf-keyboard`'s own branch, the module enters `Preflight guard (stock)` and refuses to overwrite conflicting firmware patches.
3. Uploads all 31 qwords to `cave_pa`, cleans D-cache (`FX_MACHINE_CLEAN`), and invalidates I-cache (`FX_MACHINE_INSTRUCTIONS`) before installing any hook.
4. Patches each 32-bit hook word atomically with per-word `WRITE -> CLEAN -> ICACHE` ordering.
5. On switching to `Stock (ABCD)` or receiving `FX_EVENT_STOP`, restores all 4 stock instruction words with `WRITE -> CLEAN -> ICACHE`.

## 5. Coexistence

`zf-keyboard` touches only `0x412D4000..0x412D4FFF`, the 4 keyboard hook words (`0x4061DE9C..0x4061FB38`), and `FENESTRA/zfkb.sel`. It has zero address or file overlap with:

- [QHXWL/zf-burst-precapture](https://github.com/QHXWL/zf-burst-precapture) (`0x4126D000..0x4126FFFF`, `0x41274000..0x41276FFF`)
- [QHXWL/zf-battery](https://github.com/QHXWL/zf-battery) (`0x4127C000`)
- [QHXWL/zf-topscreen](https://github.com/QHXWL/zf-topscreen) (`0x4127E000`)
- [QHXWL/zf-crop](https://github.com/QHXWL/zf-crop) (`0x41280000..0x4128BFFF`)
- [QHXWL/zf-overheat](https://github.com/QHXWL/zf-overheat) (`0x412CC000`)
- [QHXWL/zf-lumixVR](https://github.com/QHXWL/zf-lumixVR) (`0x412D0000..0x412D3FFF`)
