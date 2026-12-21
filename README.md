<p align="right"><b>English</b> | <a href="README.zh-CN.md">简体中文</a></p>

# zf-keyboard — Mode-Gated QWERTY On-Screen Keyboard for the Nikon Zf

A standalone [Fenestra](https://github.com/WonderLantern/Fenestra) `.wlm` module for the **Nikon Zf, firmware C 3.01** (module file `zf-keyboard.wlm`, module id `zf-keyboard`). It replaces Nikon's alphabetical (`ABCD...`) uppercase and lowercase on-screen keyboards with a standard **QWERTY** layout — moving `_` up to Row 2, Col 9 so the 7-letter bottom row (`Z X C V B N M`) fits cleanly inside the stock 4×10 grid alongside Space and the unchanged `Aa&` page-switch button, while automatically keeping restricted keyboards (File Naming, IPv6 Hex, IPv4) on the stock layout.

| Option (menu **QWERTY Keyboard**) | Full-Text Keyboards (Image Comment, Copyright, Picture Control, Wi-Fi/FTP, IPTC) & Storage Folder | Symbols Page & `Aa&` Button | Restricted Keyboards (File Naming, IPv6 Hex, IPv4) |
| :--- | :--- | :--- | :--- |
| `QWERTY` *(default)* | Uppercase & lowercase **QWERTY**, `1–9, 0` on Row 0, `_` at Row 2 Col 9, `ZXCVBNM` on Row 3 | 100% Stock | 100% Stock (mode-gated) |
| `Stock (ABCD)` | 100% Stock (`0–9 A–Z`) — all 4 hooks restored | 100% Stock | 100% Stock |

```text
Row 0:  1  2  3  4  5  6  7  8  9  0
Row 1:  Q  W  E  R  T  Y  U  I  O  P     (q w e r t y u i o p)
Row 2:  A  S  D  F  G  H  J  K  L  _     (a s d f g h j k l _)
Row 3:  Z  X  C  V  B  N  M [ ] [Aa&]    (z x c v b n m [ ] [Aa&])
```

> [!WARNING]
> Firmware modules run with full privileges inside the camera firmware. A fault can freeze or
> crash the camera, corrupt a memory card, or require removing the battery. You use it at your
> own risk; see [Disclaimer](#disclaimer).

## Features

- **Uppercase & lowercase QWERTY without UI geometry changes:** Converts both letter pages from `A–Z` / `a–z` to `QWERTY`, places `0` at the right end of the number row (`1 2 3 4 5 6 7 8 9 0` like a physical keyboard), and moves `_` up to Row 2 Col 9 (right of `L`/`l`) so `Z X C V B N M` aligns naturally next to Space and `Aa&` with zero button-box, font, or hit-test geometry changes.
- **Symbols and `Aa&` untouched:** The entire symbols page and the `Aa&` button's position, label, D-pad navigation, `OK` handling, and touch hit-testing remain 100% stock.
- **Mode-gated for zero regressions:** Inspects `g_kbd.mode` (`0x0A0350D548`) at runtime so full-text keyboards (Modes `1`, `3`, `4`) and 5-character Storage Folder (Mode `2`) use QWERTY, while restricted prefix-sliced keyboards — **File Naming** (`0–9 A–Z` without `_`, Mode `0`), **IPv6 Hex** (`0–9 A–F`, Mode `5`), and **IPv4** (`0–9`, Mode `6`) — automatically fall back to the stock character table.
- **Complete input coverage:** Covers every consumer of the keyboard character table (`0x42A2CAC2`) — key-label rendering (`0x4061DE70`), `OK`/Input character insertion (`0x4061E740`), and both touchscreen preview/commit branches (`0x4061F9B0`).
- **Live toggle, clean restoration & coexistence:** Switch between `QWERTY` and `Stock (ABCD)` on-camera without rebooting; selection persists in `FENESTRA/zfkb.sel`. Selecting `Stock (ABCD)` or stopping the module restores all 4 stock instruction words and flushes instruction cache. Uses only 248 bytes inside DRAM page `0x412D4000..0x412D4FFF` and coexists cleanly with [zf-topscreen](https://github.com/QHXWL/zf-topscreen), [zf-battery](https://github.com/QHXWL/zf-battery), [zf-burst-precapture](https://github.com/QHXWL/zf-burst-precapture), [zf-crop](https://github.com/QHXWL/zf-crop), [zf-overheat](https://github.com/QHXWL/zf-overheat), and [zf-lumixVR](https://github.com/QHXWL/zf-lumixVR).

## Requirements

- Nikon Zf with firmware **C 3.01**.
- Fenestra from [WonderLantern/Fenestra](https://github.com/WonderLantern/Fenestra), version `v0.1.0-2-g67ca45f` (commit [`67ca45f`](https://github.com/WonderLantern/Fenestra/commit/67ca45f4a6d49a095ddf7ddb1dccd5954a56c780)), target `zf-c301`.
- An exFAT memory card with the `FENESTRA` folder Fenestra uses.

Before modifying any runtime memory, the module probes translation (`AT S1E1R` / `AT S1E1W`) for the cave and all four hook addresses, verifies four read-only ASCII table fingerprints, and checks every hook word against the exact C 3.01 preimage. On any mismatch it displays `Preflight guard (stock)` and leaves the camera untouched.

## Install

1. Download `zf-keyboard.wlm` from the [Releases](../../releases) page (or build it below).
2. Copy **only** `zf-keyboard.wlm` to `FENESTRA/zf-keyboard.wlm` on the card (do not copy `module.json`).
   On macOS, copy without extended attributes and remove AppleDouble files — Fenestra treats a `._zf-keyboard.wlm` file as a module and refuses to load modules if one is present:
   ```sh
   COPYFILE_DISABLE=1 cp -X zf-keyboard.wlm "/Volumes/<CARD>/FENESTRA/zf-keyboard.wlm"
   find "/Volumes/<CARD>/FENESTRA" -name '._*' -delete
   ```
3. Enable `zf-keyboard` in Fenestra, activate Fenestra, and restart if enablement changed after activation.

To disable it, select `Stock (ABCD)` in **WonderLantern → QWERTY Keyboard**, disable it in Fenestra's module manager, or rename the file to `zf-keyboard.wlm.disabled`.

## Menu

Open **WonderLantern → QWERTY Keyboard** (camera UI text is in English and restricted to CJK-font-safe ASCII characters):

- **Keyboard layout**: `Stock (ABCD)` / `QWERTY` *(default: `QWERTY`)*.
- **Status**: reports live hook count (`QWERTY (4/4)`, `Stock ABCD (0/4)`, `Sync err (N/4)`, or `Preflight guard (stock)`) with `.sel` save indicator (`(saved)` / `(save err)`).

The selected layout persists across power cycles in `FENESTRA/zfkb.sel` (`zf-keyboard qw=N`), rewritten cleanly in place on each change.

## How it works

All 77 on-screen text-input callers on the Nikon Zf share one keyboard engine (`0x4061C588..0x406201B4`) backed by a single `char[3][39]` table at `0x42A2CAC2` (uppercase, lowercase, symbols). At startup, `zf-keyboard` uploads a 248-byte freestanding AArch64 stub + `3×39` QWERTY/symbols table into DRAM cave `0x412D4000` (with zero FP/SIMD/`x18` instructions), flushes D-cache/I-cache, and installs four single-instruction `B`/`BL` hooks covering every consumer of `0x42A2CAC2`. Each stub checks `g_kbd.mode` in 3 instructions and selects either the embedded QWERTY table (Modes `1–4`) or stock `0x42A2CAC2` (Modes `0`, `5`, `6`). See [docs/qwerty-keyboard.md](docs/qwerty-keyboard.md) for the complete address map, register contracts, and restoration lifecycle.

## Build & Host Tests

Build with the Fenestra version above and an AArch64 cross compiler (`aarch64-linux-gnu-gcc` / binutils):

```sh
# 1. Verify C 3.01 preimages, fingerprints, and zero cave against your own EG payload
python3 tools/generate_payload.py --eg /path/to/zf-c301.eg.bin --check

# 2. Build zf-keyboard.wlm inside the Fenestra checkout
mkdir -p /path/to/Fenestra/modules/zf-keyboard
cp src/module.c src/zf_keyboard_payload.h src/zf_sel.h /path/to/Fenestra/modules/zf-keyboard/
python3 /path/to/Fenestra/host/build_sdk_module.py \
    /path/to/Fenestra/modules/zf-keyboard/module.c \
    --id zf-keyboard --target zf-c301 --output-dir /path/to/Fenestra/build/zf-keyboard
```

`--eg` takes a decrypted Zf C 3.01 EG payload that you extracted from your own firmware; no Nikon firmware is included here.

Run the standalone host unit tests (no camera or emulator required):

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    tests/test_keyboard.c -o build/test_keyboard
./build/test_keyboard
```

## Test status

| Check | Status |
| :--- | :--- |
| Static C 3.01 preimages (`4/4` hooks, `4/4` ASCII fingerprints, `2/2` card-remove pins) & zero cave (`0x412D4000..0x412D4FFF`) via `tools/generate_payload.py --eg …` | Passed |
| `.wlm` package preflight for `zf-c301` (`relocations = 0`, `entry_abi = 1`, `simd = false`) | Passed |
| Standalone host unit tests (`tests/test_keyboard.c`, ASan + UBSan + `-Werror`, CJK-font-safe UI strings) | Passed |
| `zf-qemu` live emulation (activation, `4/4` hooks, WonderLantern menu, QWERTY upper/lower render, `_` & `Aa&` cycling, typing, Mode 0 stock fallback, live toggle to `Stock (ABCD)` + `.sel` save) | Passed |
| Real Nikon Zf (firmware C 3.01) camera hardware | **Not yet tested on real hardware** |

## Disclaimer

This is an unofficial, independent project. It is **not affiliated with, authorised, or endorsed
by Nikon Corporation** or by the Fenestra / WonderLantern authors. "Nikon" and "Zf" are trademarks
of their owners and are used only to describe compatibility.

This repository contains no Nikon firmware, no decrypted or modified firmware images, and no
Nikon code; it contains only original source code, the minimal instruction words and addresses
needed to verify the bound sites, and documentation. You must supply your own camera and firmware.

The software is provided **as is, without warranty of any kind**. Modifying camera firmware
behaviour can void your warranty, damage data, or make the camera malfunction. You are solely
responsible for any use. Do not use it on a camera you cannot afford to have fail.

## License

[CC BY-NC-SA 4.0](LICENSE), the same license as Fenestra, with the
[commercial photography permission](EXCEPTIONS.md) that Fenestra also applies: you may use the module
for paid photo and video work with your own cameras, but you may not sell it or charge for
installing it. See [NOTICE.md](NOTICE.md).
