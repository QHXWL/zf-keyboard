/* zf-keyboard DRAM cave stubs (Nikon Zf C 3.01, linked at 0x412D4000).
 *
 * Mode-gated QWERTY layout for the Nikon Zf on-screen keyboard:
 *   - Modes 1, 2, 3, 4 (all full-text keyboards + 5-char Storage Folder) use
 *     qwerty_table (3 x 39 B: QWERTY upper, QWERTY lower, stock symbols).
 *   - Modes 0 (3-char/10-char File Naming without '_'), 5 (IPv6 hex 0-9 A-F),
 *     and 6 (IPv4 0-9) fall back to stock KBD_CHAR_TABLE (0x42A2CAC2).
 *
 * Entry points (all 4-byte aligned, zero FP/SIMD/x18 instructions):
 *   +0x000  sel_x9    BL from 0x4061DE9C (kbd_load_key_labels 0x4061DE70)
 *   +0x024  sel_x10   BL from 0x4061FA70 & 0x4061FB38 (kbd_touch_grid 0x4061F9B0)
 *   +0x03C  ok_input  B  from 0x4061E77C (leaf/tail-call kbd_ok_input 0x4061E740)
 *   +0x080  qwerty_table (117 B, aligned at +0x80 -> 248 B total payload)
 */
        .extern KBD_INSERT_CHAR         /* 0x4061FC24 (ld --defsym) */

        .text
        .balign 4

        .global _start
        .global sel_x9
_start:
sel_x9:
        movz    x11, #0xd538
        movk    x11, #0x0350, lsl #16
        movk    x11, #0x000a, lsl #32   /* x11 = 0x0A0350D538 (&g_kbd) */
        ldrb    w11, [x11, #0x10]       /* w11 = g_kbd.mode */
        sub     w11, w11, #1
        cmp     w11, #3                 /* mode in {1, 2, 3, 4}? */
        b.hi    1f
        adr     x9, qwerty_table
1:      ret

        .global sel_x10
sel_x10:
        ldrb    w11, [x19, #0x10]       /* x19 = &g_kbd; w11 = g_kbd.mode */
        sub     w11, w11, #1
        cmp     w11, #3                 /* mode in {1, 2, 3, 4}? */
        b.hi    2f
        adr     x10, qwerty_table
2:      ret

        .global ok_input
ok_input:
        ldrb    w11, [x8, #0x10]        /* x8 = &g_kbd; LR is live (tail-call fn) */
        sub     w11, w11, #1
        cmp     w11, #3                 /* mode in {1, 2, 3, 4}? */
        adr     x8, qwerty_table
        b.ls    3f
        movz    x8, #0xcac2
        movk    x8, #0x42a2, lsl #16    /* stock 0x42A2CAC2 */
3:      mov     w11, #0x27              /* stride = 39 */
        umaddl  x8, w10, w11, x8
        ldrb    w0, [x8, x9]
        b       KBD_INSERT_CHAR         /* tail-call 0x4061FC24 */

        .balign 128
        .global qwerty_table
qwerty_table:
        .asciz  "0123456789QWERTYUIOPASDFGHJKL_ZXCVBNM "
        .asciz  "0123456789qwertyuiopasdfghjkl_zxcvbnm "
        .ascii  " []_{}!\"#$%&'()*+,-./:;<=>?@\\^`|~\n    \0"
        .balign 8
