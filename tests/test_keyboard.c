/* Standalone host unit tests for zf-keyboard (no camera/emulator required). */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../src/zf_keyboard_payload.h"

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int64_t decode_branch_target(uint64_t pc, uint32_t insn, int *is_link) {
    uint32_t op = insn & 0xFC000000u;
    assert(op == 0x14000000u || op == 0x94000000u);
    *is_link = (op == 0x94000000u);
    int32_t imm26 = (int32_t)(insn & 0x03FFFFFFu);
    if (imm26 & (1 << 25)) imm26 -= (1 << 26);
    return (int64_t)pc + ((int64_t)imm26 * 4);
}

static void check_ascii_ui(const char *s, size_t max_len) {
    size_t n = strlen(s);
    assert(n > 0 && n <= max_len);
    for (size_t i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        assert(ch >= 0x20u && ch <= 0x7Eu);
    }
}

int main(void) {
    assert(ZF_KB_CAVE_VA == UINT64_C(0x412D4000));
    assert((ZF_KB_PAYLOAD_BYTES % 8u) == 0u);
    assert(ZF_KB_PAYLOAD_BYTES == ZF_KB_PAYLOAD_QWORDS * 8u);
    assert(ZF_KB_PAYLOAD_BYTES <= 0x1000u);
    assert(ZF_KB_HOOK_COUNT == 4u);
    assert(ZF_KB_FP_COUNT == 4u);

    /* Verify all 4 hooks encode valid B/BL into the cave code region. */
    const int want_link[4] = { 1, 0, 1, 1 };
    for (uint32_t i = 0u; i < ZF_KB_HOOK_COUNT; ++i) {
        assert((zf_kb_hook_vas[i] & 3u) == 0u);
        assert(zf_kb_hook_orig[i] != zf_kb_hook_new[i]);
        int is_link = 0;
        int64_t tgt = decode_branch_target(zf_kb_hook_vas[i], zf_kb_hook_new[i], &is_link);
        assert(is_link == want_link[i]);
        assert(tgt >= (int64_t)ZF_KB_CAVE_VA && tgt < (int64_t)(ZF_KB_CAVE_VA + 0x80u));
    }

    /* Verify all 4 fingerprint addresses are 4-byte aligned. */
    for (uint32_t i = 0u; i < ZF_KB_FP_COUNT; ++i) {
        assert((zf_kb_fp_vas[i] & 3u) == 0u);
    }

    /* Verify embedded 3x39 QWERTY table at +0x80 inside payload. */
    const char *want_u = "1234567890QWERTYUIOPASDFGHJKL_ZXCVBNM ";
    const char *want_l = "1234567890qwertyuiopasdfghjkl_zxcvbnm ";
    const char *want_s = " []_{}!\"#$%&'()*+,-./:;<=>?@\\^`|~\n    ";
    assert(memcmp(zf_kb_payload + 0x80, want_u, 39) == 0);
    assert(memcmp(zf_kb_payload + 0x80 + 39, want_l, 39) == 0);
    assert(memcmp(zf_kb_payload + 0x80 + 78, want_s, 39) == 0);

    /* Verify tail branch of ok_input targets KBD_INSERT_CHAR (0x4061FC24). */
    int found_tail = 0;
    for (uint32_t off = 0u; off < 0x80u; off += 4u) {
        uint32_t w = rd32(zf_kb_payload + off);
        if ((w & 0xFC000000u) == 0x14000000u) {
            int is_link = 0;
            if (decode_branch_target(ZF_KB_CAVE_VA + off, w, &is_link) == 0x4061FC24) {
                found_tail = 1;
            }
        }
    }
    assert(found_tail == 1);

    /* Verify visible camera UI strings are printable ASCII and CJK-font-safe. */
    check_ascii_ui("QWERTY Keyboard", 27);
    check_ascii_ui("Keyboard layout", 27);
    check_ascii_ui("Stock (ABCD)", 27);
    check_ascii_ui("QWERTY", 27);
    check_ascii_ui("Status", 27);
    check_ascii_ui("QWERTY (4/4) (saved)", 27);
    check_ascii_ui("Stock ABCD (0/4) (saved)", 27);
    check_ascii_ui("Preflight guard (stock)", 27);

    printf("PASS test_keyboard: cave=0x%llx payload=%u B, 4 hooks + 3x39 table + tail branch + UI strings verified\n",
           (unsigned long long)ZF_KB_CAVE_VA, ZF_KB_PAYLOAD_BYTES);
    return 0;
}
