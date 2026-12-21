# Notice

zf-keyboard (module file `zf-keyboard.wlm`, module id `zf-keyboard`) — Copyright (C) 2026 QHXWL.

Licensed under Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International
(CC BY-NC-SA 4.0, unmodified text in `LICENSE`), with the additional commercial photography
permission in `EXCEPTIONS.md`, which the licensor applies to this project.

This module is built against the Fenestra SDK headers (WonderLantern/Fenestra, CC BY-NC-SA 4.0
with the same permission). Those headers are not included here; they keep their own license and
attribution. The module's state machine follows the pattern of the Fenestra Zf C 3.01 modules.

No rights to Nikon firmware, trademarks, or third-party materials are granted. The project is
not affiliated with or endorsed by Nikon or by the Fenestra authors, and the Fenestra authors
have not reviewed this module.

The repository contains no Nikon firmware, decrypted or modified firmware images, extracted
modules, or vendor resources. The four-byte instruction words and read-only ASCII fingerprint words
in `src/zf_keyboard_payload.h`, `src/zf_sel.h`, and `tools/generate_payload.py` (hook preimages at
`0x4061DE9C`, `0x4061E77C`, `0x4061FA70`, `0x4061FB38`; read-only ASCII fingerprints at `0x42A2CAC4`,
`0x42A2CAD0`, `0x42A2CAF4`, `0x42A2E794`; and card-remove wrapper pins at `0x402E6B78` and
`0x402E6BA0`) are the minimum needed to verify that the target firmware matches Nikon Zf C 3.01
before touching any runtime memory. Users supply their own camera and firmware.

The software is provided without warranty, as stated in `LICENSE`. Firmware modules
can cause data loss, card corruption, or camera malfunction; a successful test on one camera is
not a guarantee of safe operation on every camera.
