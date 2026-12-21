/* zf-keyboard.wlm — Mode-gated QWERTY on-screen keyboard for Nikon Zf (C 3.01).
 *
 * Converts the uppercase and lowercase on-screen keyboards from alphabetical (ABCD)
 * to QWERTY, moving '_' up to Row 2 Col 9 so the 7-letter bottom row (ZXCVBNM) fits
 * cleanly beside Space and the unchanged Aa& button:
 *   Row 0: 0 1 2 3 4 5 6 7 8 9
 *   Row 1: Q W E R T Y U I O P   /   q w e r t y u i o p
 *   Row 2: A S D F G H J K L _   /   a s d f g h j k l _
 *   Row 3: Z X C V B N M [ ] [Aa&]
 *
 * Mode-gated via g_kbd.mode (0x0A0350D548):
 *   - Modes 1, 2, 3, 4 (Image Comment, Copyright, Custom Picture Control, Storage
 *     Folder, Wi-Fi/FTP, IPTC): QWERTY upper & lower, stock symbols.
 *   - Modes 0 (3-char/10-char File Naming), 5 (IPv6 hex), 6 (IPv4): untouched stock.
 *
 * Runtime patching:
 *   - Uploads a 248-byte stub + 3x39 QWERTY table into DRAM cave 0x412D4000.
 *   - Installs 4 single-word hooks (0x4061DE9C, 0x4061E77C, 0x4061FA70, 0x4061FB38)
 *     via core.translation + core.machine with D-cache clean and I-cache invalidation.
 *   - Preflight rejects non-stock / conflicting hook words so built-in firmware patches
 *     are never overwritten.
 *   - FX_EVENT_STOP cleanly restores all 4 stock instruction words.
 *   - Selection remembered in /FENESTRA/zfkb.sel ("zf-keyboard qw=N"); defaults to QWERTY (1).
 */
#include "fenestra_sdk.h"
#include "fenestra_translation.h"
#include "fenestra_machine.h"
#include "zf_keyboard_payload.h"
#define ZF_SEL_ONE_FILE
#include "zf_sel.h"

enum {
    UI_PAGE_ID   = 1u,
    UI_LAYOUT_ID = 2u,
    UI_STATUS_ID = 3u
};

#define LAYOUT_OPT_COUNT 2u
#define ZF_DRAM_MIN      UINT64_C(0x0a00000000)
#define ZF_DRAM_MAX      UINT64_C(0x0a40000000)
#define ZF_PAR_PA_MASK   UINT64_C(0x0000fffffffff000)

enum {
    ST_SEL_LOAD = 0u,
    ST_OPEN_TRANS,
    ST_OPEN_MACH,
    ST_PROBE_CAVE_R,
    ST_PROBE_CAVE_W,
    ST_PROBE_HOOK_R,
    ST_PROBE_HOOK_W,
    ST_READ_FP,
    ST_READ_HOOKS,
    ST_UPLOAD_CAVE,
    ST_CLEAN_CAVE,
    ST_SYNC_CAVE,
    ST_RECON_WRITE_HOOK,
    ST_RECON_CLEAN_HOOK,
    ST_RECON_SYNC_HOOK,
    ST_UI_QUERY,
    ST_UI_PAGE,
    ST_UI_LAYOUT,
    ST_UI_STATUS,
    ST_IDLE_POLL,
    ST_SYNC_LAYOUT,
    ST_REFRESH_STATUS,
    ST_SEL_SAVE,
    ST_DISABLED
};

static FxSdkClient client;
static uint32_t stage;
static uint32_t stopping;
static uint32_t stop_rescan_needed;
static uint32_t ui_caps;

static uint64_t trans_handle;
static uint64_t mach_handle;

static uint64_t cave_pa;
static uint64_t hook_pas[ZF_KB_HOOK_COUNT];
static uint32_t cur_insns[ZF_KB_HOOK_COUNT];
static uint32_t sub_idx;
static uint32_t inflight_hook_val;

static uint32_t qw_enabled = 1u;     /* 0 = Stock (ABCD), 1 = QWERTY (default) */
static uint32_t ready;
static uint32_t preflight_err;
static uint32_t recon_err;
static uint32_t hook_dirty_mask;
static uint32_t initial_ui_done;

static ZfSel    sel;
static uint32_t sel_have;
static uint32_t sel_qw;
static uint32_t sel_save_pending;

static void sel_load_done(void) {
    uint32_t qw = 1u;
    if (sel.rd_n && zf_sel_kv(&sel, "qw", &qw) && qw <= 1u) {
        sel_have = 1u;
        sel_qw = qw;
        zf_sel_restored(&sel);
    }
}

static uint32_t sel_format(char *out, uint32_t cap) {
    uint32_t p = zf_sel_put_str(out, 0u, cap, "zf-keyboard");
    p = zf_sel_put_str(out, p, cap, " qw=");
    p = zf_sel_put_u32(out, p, cap, qw_enabled);
    return zf_sel_put_str(out, p, cap, "\n");
}

static void copy_str(char *dst, uint32_t cap, const char *src) {
    if (!dst || !cap) return;
    uint32_t i = 0u;
    while (src && src[i] && i + 1u < cap) { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}

static uint32_t append_str(char *dst, uint32_t pos, uint32_t cap, const char *src) {
    if (!dst || pos + 1u >= cap) return pos;
    while (src && *src && pos + 1u < cap) dst[pos++] = *src++;
    dst[pos] = '\0';
    return pos;
}

static uint32_t append_u32(char *dst, uint32_t pos, uint32_t cap, uint32_t val) {
    char d[12];
    uint32_t n = 0u;
    do { d[n++] = (char)('0' + (val % 10u)); val /= 10u; } while (val && n < sizeof(d));
    while (n && pos + 1u < cap) dst[pos++] = d[--n];
    if (pos < cap) dst[pos] = '\0';
    return pos;
}

static int valid_dram_pa(uint64_t par, uint64_t va, uint64_t *out_pa) {
    if (par == UINT64_MAX || (par & 1u) != 0u) return 0;
    uint64_t pa = (par & ZF_PAR_PA_MASK) | (va & UINT64_C(0xfff));
    if (pa < ZF_DRAM_MIN || pa >= ZF_DRAM_MAX - 0x1000u) return 0;
    *out_pa = pa;
    return 1;
}

static uint64_t payload_qword(uint32_t idx) {
    const uint8_t *p = &zf_kb_payload[idx * 8u];
    return (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
           ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) | ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static uint32_t desired_insn(uint32_t idx, uint32_t want_qw) {
    return want_qw ? zf_kb_hook_new[idx] : zf_kb_hook_orig[idx];
}

static uint32_t count_live_hooks(void) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < ZF_KB_HOOK_COUNT; ++i) {
        if (cur_insns[i] == zf_kb_hook_new[i]) ++n;
    }
    return n;
}

static int hook_needs_sync(uint32_t idx, uint32_t want_qw) {
    return cur_insns[idx] != desired_insn(idx, want_qw) || (hook_dirty_mask & (1u << idx)) != 0u;
}

static int hooks_in_sync(uint32_t want_qw) {
    if (recon_err || hook_dirty_mask != 0u) return 0;
    for (uint32_t i = 0u; i < ZF_KB_HOOK_COUNT; ++i) {
        if (cur_insns[i] != desired_insn(i, want_qw)) return 0;
    }
    return 1;
}

static uint32_t post_reconcile_stage(void) {
    return initial_ui_done ? ST_SYNC_LAYOUT : ST_UI_QUERY;
}

static void start_reconcile(void) {
    uint32_t want = stopping ? 0u : qw_enabled;
    if (!stopping) recon_err = 0u;
    if (ready && mach_handle && !preflight_err) {
        for (uint32_t i = 0u; i < ZF_KB_HOOK_COUNT; ++i) {
            if (hook_needs_sync(i, want)) {
                sub_idx = i;
                stage = ST_RECON_WRITE_HOOK;
                return;
            }
        }
    }
    stage = stopping ? ST_DISABLED : post_reconcile_stage();
}

static void format_status_text(char *out, uint32_t cap) {
    uint32_t pos = 0u;
    out[0] = '\0';
    if (preflight_err || !ready) {
        append_str(out, pos, cap, "Preflight guard (stock)");
        return;
    }
    uint32_t live = count_live_hooks();
    if (!hooks_in_sync(qw_enabled)) {
        pos = append_str(out, pos, cap, "Sync err (");
        pos = append_u32(out, pos, cap, live);
        pos = append_str(out, pos, cap, "/");
        pos = append_u32(out, pos, cap, ZF_KB_HOOK_COUNT);
        append_str(out, pos, cap, ")");
        return;
    }
    if (!qw_enabled && live == 0u) {
        pos = append_str(out, pos, cap, "Stock ABCD (0/4)");
        append_str(out, pos, cap, zf_sel_save_suffix(&sel));
        return;
    }
    pos = append_str(out, pos, cap, "QWERTY (");
    pos = append_u32(out, pos, cap, live);
    pos = append_str(out, pos, cap, "/");
    pos = append_u32(out, pos, cap, ZF_KB_HOOK_COUNT);
    pos = append_str(out, pos, cap, ")");
    append_str(out, pos, cap, zf_sel_save_suffix(&sel));
}

static FxResult submit_ui(const FxServiceModule *api, uint32_t st) {
    FxUiControl c = {
        .abi = FX_PLATFORM_ABI,
        .bytes = (uint32_t)sizeof(c),
        .flags = FX_UI_VISIBLE | FX_UI_ENABLED
    };
    if (st == ST_UI_PAGE) {
        c.id = UI_PAGE_ID;
        c.kind = FX_UI_PAGE;
        if (ui_caps & FX_UI_CAP_ROOT) c.flags |= FX_UI_ROOT;
        copy_str(c.label, (uint32_t)sizeof(c.label), "QWERTY Keyboard");
        copy_str(c.text, (uint32_t)sizeof(c.text), "Upper/lower QWERTY layout");
    } else if (st == ST_UI_LAYOUT || st == ST_SYNC_LAYOUT) {
        c.id = UI_LAYOUT_ID;
        c.parent = UI_PAGE_ID;
        c.kind = FX_UI_CHOICE;
        c.option_count = LAYOUT_OPT_COUNT;
        c.value = qw_enabled ? 1u : 0u;
        if (preflight_err || !ready) c.flags &= ~(uint32_t)FX_UI_ENABLED;
        copy_str(c.label, (uint32_t)sizeof(c.label), "Keyboard layout");
        copy_str(c.text, (uint32_t)sizeof(c.text), "Keeps symbols, File/IPv6 stock");
        copy_str(c.options[0], (uint32_t)sizeof(c.options[0]), "Stock (ABCD)");
        copy_str(c.options[1], (uint32_t)sizeof(c.options[1]), "QWERTY");
    } else {
        c.id = UI_STATUS_ID;
        c.parent = UI_PAGE_ID;
        c.kind = FX_UI_ACTION;
        copy_str(c.label, (uint32_t)sizeof(c.label), "Status");
        format_status_text(c.text, (uint32_t)sizeof(c.text));
    }
    return fx_sdk_ui(&client, api, &c);
}

int fenestra_module_entry(const FxModuleServices *base) {
    if (!base || base->bytes != sizeof(FxServiceModule)) return 1;
    const FxServiceModule *api = (const FxServiceModule *)base;
    if (api->service_abi != FX_SERVICE_ABI) return 2;
    const uint32_t req = FX_SDK_MENU | FX_SDK_BINDING | FX_SDK_NATIVE;
    if ((api->capabilities & req) != req) return 0;

    if (api->event == FX_EVENT_STOP && !stopping) {
        stopping = 1u;
        sel_save_pending = 0u;
        if (client.pending) {
            stop_rescan_needed = 1u;
            if (stage == ST_SEL_LOAD || stage == ST_SEL_SAVE) {
                sel.aborting = 1u;
                sel.migrate = 0u;
                sel.leg_n = 0u;
            }
        } else {
            if ((stage == ST_SEL_LOAD || stage == ST_SEL_SAVE) && zf_sel_abort(&sel)) {
                /* Wait for cleanup RPCs. */
            } else {
                start_reconcile();
                if (stage == ST_DISABLED) return 0;
            }
        }
    }

    if (client.pending) {
        FxServiceReply reply;
        FxResult taken = fx_sdk_take(&client, api, &reply);
        if (taken == FX_BUSY) return 0;
        if (taken != FX_OK) { stage = ST_DISABLED; return 0; }
        if (reply.result != FX_BUSY) {
            switch (stage) {
            case ST_SEL_LOAD:
                if (!zf_sel_reply(&sel, &reply)) {
                    if (stopping) { stage = ST_DISABLED; return 0; }
                    sel_load_done();
                    stage = ST_OPEN_TRANS;
                }
                break;
            case ST_SEL_SAVE:
                if (!zf_sel_reply(&sel, &reply)) {
                    if (stopping) {
                        stop_rescan_needed = 0u;
                        start_reconcile();
                        if (stage == ST_DISABLED) return 0;
                    } else {
                        stage = ST_REFRESH_STATUS;
                    }
                }
                break;
            case ST_OPEN_TRANS:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result == FX_OK && reply.value[0]) {
                    trans_handle = reply.value[0];
                    stage = ST_OPEN_MACH;
                } else {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                }
                break;
            case ST_OPEN_MACH:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result == FX_OK && reply.value[0]) {
                    mach_handle = reply.value[0];
                    stage = ST_PROBE_CAVE_R;
                } else {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                }
                break;
            case ST_PROBE_CAVE_R:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result != FX_OK || !valid_dram_pa(reply.value[0], ZF_KB_CAVE_VA, &cave_pa)) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    stage = ST_PROBE_CAVE_W;
                }
                break;
            case ST_PROBE_CAVE_W: {
                if (stopping) { stage = ST_DISABLED; return 0; }
                uint64_t pa = 0u;
                if (reply.result != FX_OK || !valid_dram_pa(reply.value[0], cave_pa, &pa) || pa != cave_pa) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    sub_idx = 0u;
                    stage = ST_PROBE_HOOK_R;
                }
                break;
            }
            case ST_PROBE_HOOK_R: {
                if (stopping) { stage = ST_DISABLED; return 0; }
                uint64_t pa = 0u;
                if (reply.result != FX_OK || !valid_dram_pa(reply.value[0], zf_kb_hook_vas[sub_idx], &pa)) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    hook_pas[sub_idx] = pa;
                    ++sub_idx;
                    if (sub_idx >= ZF_KB_HOOK_COUNT) {
                        sub_idx = 0u;
                        stage = ST_PROBE_HOOK_W;
                    }
                }
                break;
            }
            case ST_PROBE_HOOK_W: {
                if (stopping) { stage = ST_DISABLED; return 0; }
                uint64_t pa = 0u;
                if (reply.result != FX_OK || !valid_dram_pa(reply.value[0], hook_pas[sub_idx], &pa) || pa != hook_pas[sub_idx]) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    ++sub_idx;
                    if (sub_idx >= ZF_KB_HOOK_COUNT) {
                        sub_idx = 0u;
                        stage = ST_READ_FP;
                    }
                }
                break;
            }
            case ST_READ_FP:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result != FX_OK || (uint32_t)reply.value[0] != zf_kb_fp_vals[sub_idx]) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    ++sub_idx;
                    if (sub_idx >= ZF_KB_FP_COUNT) {
                        sub_idx = 0u;
                        stage = ST_READ_HOOKS;
                    }
                }
                break;
            case ST_READ_HOOKS: {
                uint32_t insn = (uint32_t)reply.value[0];
                if (reply.result != FX_OK ||
                    (insn != zf_kb_hook_orig[sub_idx] && insn != zf_kb_hook_new[sub_idx])) {
                    preflight_err = 1u;
                    if (stopping) { stage = ST_DISABLED; return 0; }
                    stage = ST_UI_QUERY;
                } else {
                    cur_insns[sub_idx] = insn;
                    ++sub_idx;
                    if (sub_idx >= ZF_KB_HOOK_COUNT) {
                        if (stopping) {
                            ready = 1u;
                            stop_rescan_needed = 0u;
                            start_reconcile();
                            if (stage == ST_DISABLED) return 0;
                            break;
                        }
                        if (count_live_hooks() != 0u) {
                            qw_enabled = 1u;
                        } else if (sel_have) {
                            qw_enabled = sel_qw;
                        }
                        sub_idx = 0u;
                        stage = ST_UPLOAD_CAVE;
                    } else if (stopping) {
                        stage = ST_DISABLED;
                        return 0;
                    }
                }
                break;
            }
            case ST_UPLOAD_CAVE:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result != FX_OK) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    ++sub_idx;
                    if (sub_idx >= ZF_KB_PAYLOAD_QWORDS) {
                        stage = ST_CLEAN_CAVE;
                    }
                }
                break;
            case ST_CLEAN_CAVE:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result != FX_OK) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    stage = ST_SYNC_CAVE;
                }
                break;
            case ST_SYNC_CAVE:
                if (stopping) { stage = ST_DISABLED; return 0; }
                if (reply.result != FX_OK) {
                    preflight_err = 1u;
                    stage = ST_UI_QUERY;
                } else {
                    ready = 1u;
                    stop_rescan_needed = 0u;
                    start_reconcile();
                    if (stage == ST_DISABLED) return 0;
                }
                break;

            case ST_RECON_WRITE_HOOK:
                if (reply.result == FX_OK) {
                    cur_insns[sub_idx] = inflight_hook_val;
                    hook_dirty_mask |= (1u << sub_idx);
                    stage = ST_RECON_CLEAN_HOOK;
                } else if (stopping) {
                    if (stop_rescan_needed) {
                        stop_rescan_needed = 0u;
                        start_reconcile();
                        if (stage == ST_DISABLED) return 0;
                        break;
                    }
                    uint32_t next_i = sub_idx + 1u;
                    while (next_i < ZF_KB_HOOK_COUNT && !hook_needs_sync(next_i, 0u)) ++next_i;
                    if (next_i < ZF_KB_HOOK_COUNT) {
                        sub_idx = next_i;
                        stage = ST_RECON_WRITE_HOOK;
                    } else {
                        stage = ST_DISABLED;
                        return 0;
                    }
                } else {
                    recon_err = 1u;
                    sel_save_pending = 0u;
                    stage = post_reconcile_stage();
                }
                break;
            case ST_RECON_CLEAN_HOOK:
                if (reply.result == FX_OK || stopping) {
                    stage = ST_RECON_SYNC_HOOK;
                } else {
                    recon_err = 1u;
                    sel_save_pending = 0u;
                    stage = post_reconcile_stage();
                }
                break;
            case ST_RECON_SYNC_HOOK: {
                if (reply.result == FX_OK) {
                    hook_dirty_mask &= ~(1u << sub_idx);
                }
                if (stop_rescan_needed) {
                    stop_rescan_needed = 0u;
                    start_reconcile();
                    if (stage == ST_DISABLED) return 0;
                    break;
                }
                if (reply.result != FX_OK && !stopping) {
                    recon_err = 1u;
                    sel_save_pending = 0u;
                    stage = post_reconcile_stage();
                    break;
                }
                uint32_t want = stopping ? 0u : qw_enabled;
                uint32_t next_i = sub_idx + 1u;
                while (next_i < ZF_KB_HOOK_COUNT && !hook_needs_sync(next_i, want)) ++next_i;
                if (next_i < ZF_KB_HOOK_COUNT) {
                    sub_idx = next_i;
                    stage = ST_RECON_WRITE_HOOK;
                } else if (stopping) {
                    stage = ST_DISABLED;
                    return 0;
                } else {
                    stage = post_reconcile_stage();
                }
                break;
            }

            case ST_UI_QUERY:
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                if (reply.result == FX_OK && reply.bytes == sizeof(FxUiInfo)) {
                    FxUiInfo info;
                    for (uint32_t i = 0u; i < sizeof(info); ++i) ((uint8_t *)&info)[i] = reply.data[i];
                    if (info.abi == 1u && info.bytes == sizeof(info)) ui_caps = info.capabilities;
                }
                stage = ST_UI_PAGE;
                break;
            case ST_UI_PAGE:
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                stage = ST_UI_LAYOUT;
                break;
            case ST_UI_LAYOUT:
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                stage = ST_UI_STATUS;
                break;
            case ST_UI_STATUS:
                initial_ui_done = 1u;
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                stage = ST_IDLE_POLL;
                break;
            case ST_SYNC_LAYOUT:
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                stage = ST_REFRESH_STATUS;
                break;
            case ST_REFRESH_STATUS:
                if (stopping) { stop_rescan_needed = 0u; start_reconcile(); if (stage == ST_DISABLED) return 0; break; }
                stage = ST_IDLE_POLL;
                break;

            case ST_IDLE_POLL:
                if (stopping) {
                    stop_rescan_needed = 0u;
                    start_reconcile();
                    if (stage == ST_DISABLED) return 0;
                    break;
                }
                if (reply.result == FX_OK && reply.bytes == sizeof(FxUiEvent)) {
                    FxUiEvent ev;
                    for (uint32_t i = 0u; i < sizeof(ev); ++i) ((uint8_t *)&ev)[i] = reply.data[i];
                    if (ev.event == FX_INPUT_CHANGE && ev.control == UI_LAYOUT_ID && !preflight_err && ready) {
                        if (ev.value < LAYOUT_OPT_COUNT && (ev.value != qw_enabled || !hooks_in_sync(qw_enabled))) {
                            qw_enabled = ev.value;
                            sel_save_pending = 1u;
                            start_reconcile();
                        }
                    } else if (ev.event == FX_INPUT_ACTIVATE && ev.control == UI_STATUS_ID) {
                        stage = ST_REFRESH_STATUS;
                    }
                }
                break;
            default:
                stage = ST_IDLE_POLL;
                break;
            }
            if (stage == ST_IDLE_POLL && sel_save_pending && !stopping) {
                char t[ZF_SEL_TEXT_CAP];
                uint32_t n = sel_format(t, (uint32_t)sizeof(t));
                sel_save_pending = 0u;
                zf_sel_begin_save(&sel, t, n);
                stage = ST_SEL_SAVE;
            } else if (stage == ST_IDLE_POLL && !stopping && zf_sel_maint_pending(&sel)) {
                zf_sel_begin_maint(&sel);
                stage = ST_SEL_SAVE;
            }
        }
    }

    if (stage == ST_DISABLED || client.pending) return 0;

    switch (stage) {
    case ST_SEL_LOAD:
        if (sel.op == ZF_SEL_OP_IDLE) zf_sel_begin_load(&sel, "zfkb");
        (void)zf_sel_submit(&sel, &client, api);
        break;
    case ST_SEL_SAVE:
        (void)zf_sel_submit(&sel, &client, api);
        break;
    case ST_OPEN_TRANS:
        (void)fx_sdk_open(&client, api, "core.translation", 1u);
        break;
    case ST_OPEN_MACH:
        (void)fx_sdk_open(&client, api, "core.machine", 1u);
        break;
    case ST_PROBE_CAVE_R: {
        const uint64_t a[8] = { ZF_KB_CAVE_VA, FX_TRANSLATE_EL1_READ, 0u, 0u, 0u, 0u, 0u, 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, trans_handle, 0u, 0u, a, sizeof(a));
        break;
    }
    case ST_PROBE_CAVE_W: {
        const uint64_t a[8] = { cave_pa, FX_TRANSLATE_EL1_WRITE, 0u, 0u, 0u, 0u, 0u, 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, trans_handle, 0u, 0u, a, sizeof(a));
        break;
    }
    case ST_PROBE_HOOK_R: {
        const uint64_t a[8] = { zf_kb_hook_vas[sub_idx], FX_TRANSLATE_EL1_READ, 0u, 0u, 0u, 0u, 0u, 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, trans_handle, 0u, 0u, a, sizeof(a));
        break;
    }
    case ST_PROBE_HOOK_W: {
        const uint64_t a[8] = { hook_pas[sub_idx], FX_TRANSLATE_EL1_WRITE, 0u, 0u, 0u, 0u, 0u, 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, trans_handle, 0u, 0u, a, sizeof(a));
        break;
    }
    case ST_READ_FP: {
        FxMachineRequest r = { .address = zf_kb_fp_vas[sub_idx], .value = 0u, .bytes = 4u, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_READ, 0u, &r, sizeof(r));
        break;
    }
    case ST_READ_HOOKS: {
        FxMachineRequest r = { .address = zf_kb_hook_vas[sub_idx], .value = 0u, .bytes = 4u, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_READ, 0u, &r, sizeof(r));
        break;
    }
    case ST_UPLOAD_CAVE: {
        FxMachineRequest r = {
            .address = cave_pa + (uint64_t)sub_idx * 8u,
            .value = payload_qword(sub_idx),
            .bytes = 8u,
            .reserved = 0u
        };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_WRITE, 0u, &r, sizeof(r));
        break;
    }
    case ST_CLEAN_CAVE: {
        FxMachineRequest r = { .address = cave_pa, .value = 0u, .bytes = ZF_KB_PAYLOAD_BYTES, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_CLEAN, 0u, &r, sizeof(r));
        break;
    }
    case ST_SYNC_CAVE: {
        FxMachineRequest r = { .address = ZF_KB_CAVE_VA, .value = 0u, .bytes = ZF_KB_PAYLOAD_BYTES, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_INSTRUCTIONS, 0u, &r, sizeof(r));
        break;
    }
    case ST_RECON_WRITE_HOOK: {
        uint32_t want = desired_insn(sub_idx, stopping ? 0u : qw_enabled);
        inflight_hook_val = want;
        FxMachineRequest r = { .address = hook_pas[sub_idx], .value = want, .bytes = 4u, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_WRITE, 0u, &r, sizeof(r));
        break;
    }
    case ST_RECON_CLEAN_HOOK: {
        FxMachineRequest r = { .address = hook_pas[sub_idx], .value = 0u, .bytes = 4u, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_CLEAN, 0u, &r, sizeof(r));
        break;
    }
    case ST_RECON_SYNC_HOOK: {
        FxMachineRequest r = { .address = zf_kb_hook_vas[sub_idx], .value = 0u, .bytes = 4u, .reserved = 0u };
        (void)fx_sdk_platform(&client, api, FX_BIND_CALL, mach_handle, FX_MACHINE_INSTRUCTIONS, 0u, &r, sizeof(r));
        break;
    }
    case ST_UI_QUERY:
        (void)fx_sdk_ui_query(&client, api, 0u);
        break;
    case ST_UI_PAGE:
    case ST_UI_LAYOUT:
    case ST_UI_STATUS:
    case ST_SYNC_LAYOUT:
    case ST_REFRESH_STATUS:
        (void)submit_ui(api, stage);
        break;
    case ST_IDLE_POLL:
        (void)fx_sdk_events(&client, api);
        break;
    default:
        break;
    }
    return 0;
}
