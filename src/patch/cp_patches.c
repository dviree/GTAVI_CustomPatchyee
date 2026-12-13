/* cp_patches.c -- Weather Fix (181-cycle + forecast skip), Sky Fix (rodata-backed),
 * Close Fix, and all 22 PPSA38500 (01.002.002) XML/cheat patch groups. */
#include "cp_patches.h"
#include "cp_offsets.h"
#include "cp_patch_tables.h"
#include "cp_patch_tables_v120.h"
#include "cp_wanted_v121.h"
#include "cp_patch_tables_extra.h"
#include "cp_runtime.h"
#include "proc_io.h"

#include <stdlib.h>
#include <string.h>

/* ---------------- Safety Blacklists ---------------- */

static int ranges_overlap(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) {
    return a0 < b1 && a1 > b0;
}

static int is_cave_blacklisted_mode(uint32_t rva, size_t len, int allow_reloc) {
    uint32_t end = rva + (uint32_t)len;
    if (ranges_overlap(rva, end, VT_SUBTITLE_RTL_START_RVA, VT_SUBTITLE_RTL_END_RVA))
        return 1;
    if (ranges_overlap(rva, end, VT_SUBTITLE_FINAL_JUMPS_START_RVA, VT_SUBTITLE_FINAL_JUMPS_END_RVA))
        return 1;
    if (allow_reloc) {
        /* Strictly protect active v9/Final jump tables; relocated caves in
         * 0x08f69400..0x08f6aa60 fall through to live cave_busy check. */
        if (ranges_overlap(rva, end, VT_SUBTITLE_JUMPS_LO_START_RVA, VT_SUBTITLE_JUMPS_LO_END_RVA))
            return 1;
        if (ranges_overlap(rva, end, VT_SUBTITLE_JUMPS_HI_START_RVA, VT_SUBTITLE_JUMPS_HI_END_RVA))
            return 1;
        return 0;
    }
    if (ranges_overlap(rva, end, VT_SUBTITLE_MAIN_START_RVA, VT_SUBTITLE_MAIN_END_RVA))
        return 1;
    return 0;
}

int cp_is_cave_blacklisted(uint32_t rva, size_t len) {
    return is_cave_blacklisted_mode(rva, len, 0);
}

int cp_is_profix_stub_got(uint32_t rva) {
    return rva == PROFIX_STUB_GOT_1_RVA || rva == PROFIX_STUB_GOT_2_RVA;
}

/* ---------------- Sky Fix Constants & Sites (5 sites) ---------------- */

struct cp_sky_site {
    uint32_t rva;
    uint8_t  len;
    uint8_t  orig[10];
    uint8_t  patched[10];
};

static const struct cp_sky_site CP_SKY_FIX_SITES[VT_SKY_FIX_COUNT] = {
    { 0x64b7466u, 8, {0xc5,0xf8,0x10,0x05,0xfe,0x2b,0x2e,0x07},      {0xc5,0xf8,0x10,0x05,0x32,0x1a,0x7d,0x03} },
    { 0x64b7481u, 8, {0xc5,0xfa,0x10,0x05,0xff,0x2b,0x2e,0x07},      {0xc5,0xfa,0x10,0x05,0x27,0x1a,0x7d,0x03} },
    { 0x64b748fu, 9, {0xc5,0xf8,0xc6,0x05,0xf4,0x2b,0x2e,0x07,0x4c}, {0xc5,0xf8,0xc6,0x05,0x18,0x1a,0x7d,0x03,0x4c} },
    { 0x64b754bu, 8, {0xc5,0xfa,0x10,0x05,0x8d,0x2b,0x2e,0x07},      {0xc5,0xfa,0x10,0x05,0x5d,0x19,0x7d,0x03} },
    { 0x64b7559u, 9, {0xc5,0xf8,0xc6,0x05,0x82,0x2b,0x2e,0x07,0x4c}, {0xc5,0xf8,0xc6,0x05,0x4e,0x19,0x7d,0x03,0x4c} }
};

/* 32 bytes in immutable .rodata @ 0x09c88ea0: { 1.0f x4, 0.0f x4 } */
static const float CP_SKY_CONST[8] = { 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };

static int apply_sky_fix(uint32_t pid, uint64_t base, uint32_t cfg_val) {
    uint8_t ro[32];
    uint32_t i;
    int all_already = 1;

    if (!cfg_val) {
        logmsg("INFO", "patch=sky_fix cfg=0 RVA=0x%08x status=SKIPPED", CP_SKY_FIX_SITES[0].rva);
        return 0;
    }
    if (proc_read(pid, base + VT_SKY_CONST_RVA, ro, sizeof(ro)) ||
        memcmp(ro, CP_SKY_CONST, sizeof(ro)) != 0) {
        logmsg("WARN", "patch=sky_fix RVA=0x%08x stock_check=MISMATCH(rodata) status=SKIPPED",
               VT_SKY_CONST_RVA);
        return 0;
    }

    for (i = 0; i < VT_SKY_FIX_COUNT; i++) {
        uint8_t cur[10];
        if (cp_is_profix_stub_got(CP_SKY_FIX_SITES[i].rva) ||
            cp_is_cave_blacklisted(CP_SKY_FIX_SITES[i].rva, CP_SKY_FIX_SITES[i].len) ||
            proc_read(pid, base + CP_SKY_FIX_SITES[i].rva, cur, CP_SKY_FIX_SITES[i].len)) {
            logmsg("WARN", "patch=sky_fix RVA=0x%08x stock_check=MISMATCH(read_err) status=SKIPPED",
                   CP_SKY_FIX_SITES[i].rva);
            return 0;
        }
        if (memcmp(cur, CP_SKY_FIX_SITES[i].patched, CP_SKY_FIX_SITES[i].len) == 0)
            continue;
        all_already = 0;
        if (memcmp(cur, CP_SKY_FIX_SITES[i].orig, CP_SKY_FIX_SITES[i].len) != 0) {
            logmsg("WARN", "patch=sky_fix RVA=0x%08x stock_check=MISMATCH status=SKIPPED",
                   CP_SKY_FIX_SITES[i].rva);
            return 0;
        }
    }
    if (all_already) {
        logmsg("OK", "patch=sky_fix cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED(already)",
               CP_SKY_FIX_SITES[0].rva, (unsigned long long)(base + CP_SKY_FIX_SITES[0].rva));
        return 1;
    }
    for (i = 0; i < VT_SKY_FIX_COUNT; i++) {
        uint8_t cur[10];
        if (proc_write(pid, base + CP_SKY_FIX_SITES[i].rva,
                       CP_SKY_FIX_SITES[i].patched, CP_SKY_FIX_SITES[i].len) ||
            proc_read(pid, base + CP_SKY_FIX_SITES[i].rva, cur, CP_SKY_FIX_SITES[i].len) ||
            memcmp(cur, CP_SKY_FIX_SITES[i].patched, CP_SKY_FIX_SITES[i].len) != 0) {
            logmsg("WARN", "patch=sky_fix RVA=0x%08x status=SKIPPED(write_fail)",
                   CP_SKY_FIX_SITES[i].rva);
            return 0;
        }
    }
    logmsg("OK", "patch=sky_fix cfg=1 RVA=0x%08x..0x%08x rodata=0x%08x stock_check=MATCH status=APPLIED(5_sites)",
           CP_SKY_FIX_SITES[0].rva, CP_SKY_FIX_SITES[VT_SKY_FIX_COUNT - 1u].rva, VT_SKY_CONST_RVA);
    return 1;
}

/* ---------------- Clean Exit / Close Fix (0x065742c0) ---------------- */

static const uint8_t CLOSE_FIX_CTX[64] = {
    0x88,0x01,0x00,0x00,0x4c,0x8b,0x25,0xfd,0x5c,0xe7,0x03,0x49,0x8b,0x04,0x24,0x48,
    0x89,0x45,0xd0,0x80,0x3d,0xfa,0x7d,0xae,0x05,0x00,0x0f,0x84,0x89,0x02,0x00,0x00,
    0x48,0x8d,0x9d,0x54,0xfe,0xff,0xff,0x48,0x89,0xdf,0xe8,0x71,0x27,0x9f,0x02,0x8b,
    0x03,0x4c,0x8d,0xbd,0x5c,0xfe,0xff,0xff,0x49,0xbd,0x53,0x41,0x56,0x45,0x44,0x41
};

static int apply_close_fix(uint32_t pid, uint64_t base, uint32_t cfg_val) {
    static const uint8_t patch7[CLOSE_FIX_LEN] = { 0x31, 0xdb, 0xe9, 0x49, 0x04, 0x00, 0x00 };
    uint8_t cur[64], chk[CLOSE_FIX_LEN];
    if (!cfg_val) {
        logmsg("INFO", "patch=close_fix cfg=0 RVA=0x%08x status=SKIPPED", CLOSE_FIX_RVA);
        return 0;
    }
    if (cp_is_profix_stub_got(CLOSE_FIX_RVA) ||
        cp_is_cave_blacklisted(CLOSE_FIX_RVA, CLOSE_FIX_LEN)) {
        logmsg("WARN", "patch=close_fix RVA=0x%08x status=SKIPPED(blacklisted)", CLOSE_FIX_RVA);
        return 0;
    }
    if (proc_read(pid, base + (CLOSE_FIX_RVA - 32u), cur, sizeof(cur))) {
        logmsg("WARN", "patch=close_fix RVA=0x%08x stock_check=MISMATCH(read_err) status=SKIPPED",
               CLOSE_FIX_RVA);
        return 0;
    }
    if (memcmp(cur + 32, patch7, CLOSE_FIX_LEN) == 0) {
        logmsg("OK", "patch=close_fix cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED(already)",
               CLOSE_FIX_RVA, (unsigned long long)(base + CLOSE_FIX_RVA));
        return 1;
    }
    if (memcmp(cur, CLOSE_FIX_CTX, sizeof(CLOSE_FIX_CTX)) != 0) {
        logmsg("WARN", "patch=close_fix RVA=0x%08x stock_check=MISMATCH status=SKIPPED",
               CLOSE_FIX_RVA);
        return 0;
    }
    if (proc_write(pid, base + CLOSE_FIX_RVA, patch7, CLOSE_FIX_LEN) ||
        proc_read(pid, base + CLOSE_FIX_RVA, chk, CLOSE_FIX_LEN) ||
        memcmp(chk, patch7, CLOSE_FIX_LEN) != 0) {
        logmsg("WARN", "patch=close_fix RVA=0x%08x status=SKIPPED(write_fail)", CLOSE_FIX_RVA);
        return 0;
    }
    logmsg("OK", "patch=close_fix cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED",
           CLOSE_FIX_RVA, (unsigned long long)(base + CLOSE_FIX_RVA));
    return 1;
}

/* ---------------- Dynamic Weather Fix (181-cycle + 0x53bb0f0) ---------------- */

static const uint8_t WEATHER_FIX_CTX[64] = {
    0x45,0x31,0xed,0xe9,0xbe,0xfd,0xff,0xff,0x45,0x31,0xff,0xe9,0x12,0xff,0xff,0xff,
    0xe8,0x1b,0xd9,0xba,0x03,0x0f,0x0b,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,
    0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x8b,0x05,0xc8,0xbf,0x3d,0x08,
    0x48,0x89,0xd1,0x4c,0x8b,0x05,0xae,0xbf,0x3d,0x08,0x8b,0x15,0xbc,0xbf,0x3d,0x08
};

static int apply_weather_fix(uint32_t pid, uint64_t base, uint32_t cfg_val) {
    static const uint8_t orig47[47] = {
        0x48,0x8b,0x74,0xd6,0x08,0x48,0x8d,0x3c,0xbf,0x31,0xd2,0x44,0x0f,0xb7,0x4c,0xfe,
        0x10,0x41,0xf7,0xf1,0x41,0x89,0x57,0x08,0x4c,0x8b,0x44,0xfe,0x08,0x48,0x8b,0x3d,
        0x63,0xfc,0x2a,0x0c,0x41,0x8b,0x04,0x90,0x48,0x8d,0x34,0x80,0x8d,0x42,0xff
    };
    static const uint8_t patch47[47] = {
        0x6b,0xc0,0x43,0x66,0x0f,0x1f,0x44,0x00,0x00,0x31,0xd2,0x41,0xb9,0xb5,0x00,0x00,
        0x00,0x41,0xf7,0xf1,0x0f,0x1f,0x40,0x00,0x0f,0x1f,0x44,0x00,0x00,0x48,0x8b,0x3d,
        0x63,0xfc,0x2a,0x0c,0x89,0xd0,0x66,0x90,0x48,0x8d,0x34,0x80,0x8d,0x42,0x72
    };
    static const uint8_t orig4[4]     = { 0x41,0x8b,0x0c,0x90 };
    static const uint8_t patch4[4]    = { 0x89,0xd1,0x66,0x90 };
    static const uint8_t fcast_patch[3] = { 0x31,0xc0,0xc3 }; /* xor eax, eax; ret */

    uint8_t cur47[47], cur4[4], ctx[64];
    int cycle_alr = 0, fcast_alr = 0;

    if (!cfg_val) {
        logmsg("INFO", "patch=weather_fix cfg=0 RVA=0x014e7421 status=SKIPPED");
        return 0;
    }

    if (proc_read(pid, base + 0x014e7421u, cur47, sizeof(cur47)) ||
        proc_read(pid, base + 0x014e749fu, cur4, sizeof(cur4)) ||
        proc_read(pid, base + WEATHER_FIX_RVA - 32u, ctx, sizeof(ctx))) {
        logmsg("WARN", "patch=weather_fix cfg=1 RVA=0x014e7421 stock_check=MISMATCH(read_err) status=SKIPPED");
        return 0;
    }

    cycle_alr = (memcmp(cur47, patch47, sizeof(patch47)) == 0 &&
                 memcmp(cur4, patch4, sizeof(patch4)) == 0);
    fcast_alr = (memcmp(ctx, WEATHER_FIX_CTX, 32) == 0 &&
                 memcmp(ctx + 32, fcast_patch, WEATHER_FIX_LEN) == 0 &&
                 memcmp(ctx + 35, WEATHER_FIX_CTX + 35, 29) == 0);

    if (cycle_alr && fcast_alr) {
        logmsg("OK", "patch=weather_fix cfg=1 RVA=0x014e7421+0x%08x stock_check=MATCH status=APPLIED(already)",
               WEATHER_FIX_RVA);
        return 1;
    }

    if (!cycle_alr && (memcmp(cur47, orig47, sizeof(orig47)) != 0 ||
                       memcmp(cur4, orig4, sizeof(orig4)) != 0)) {
        logmsg("WARN", "patch=weather_fix cfg=1 RVA=0x014e7421 stock_check=MISMATCH status=SKIPPED");
        return 0;
    }
    if (!fcast_alr && memcmp(ctx, WEATHER_FIX_CTX, sizeof(ctx)) != 0) {
        logmsg("WARN", "patch=weather_fix cfg=1 RVA=0x%08x stock_check=MISMATCH status=SKIPPED",
               WEATHER_FIX_RVA);
        return 0;
    }

    if (!cycle_alr) {
        if (proc_write(pid, base + 0x014e7421u, patch47, sizeof(patch47)) ||
            proc_write(pid, base + 0x014e749fu, patch4, sizeof(patch4)) ||
            proc_read(pid, base + 0x014e7421u, cur47, sizeof(cur47)) ||
            proc_read(pid, base + 0x014e749fu, cur4, sizeof(cur4)) ||
            memcmp(cur47, patch47, sizeof(patch47)) != 0 ||
            memcmp(cur4, patch4, sizeof(patch4)) != 0) {
            logmsg("WARN", "patch=weather_fix RVA=0x014e7421 status=SKIPPED(write_fail)");
            return 0;
        }
    }
    if (!fcast_alr) {
        uint8_t cur3[3];
        if (proc_write(pid, base + WEATHER_FIX_RVA, fcast_patch, WEATHER_FIX_LEN) ||
            proc_read(pid, base + WEATHER_FIX_RVA, cur3, 3) ||
            memcmp(cur3, fcast_patch, 3) != 0) {
            logmsg("WARN", "patch=weather_fix RVA=0x%08x status=SKIPPED(write_fail)",
                   WEATHER_FIX_RVA);
            return 0;
        }
    }

    logmsg("OK", "patch=weather_fix cfg=1 RVA=0x014e7421+0x%08x stock_check=MATCH status=APPLIED(181_cycle)",
           WEATHER_FIX_RVA);
    return 1;
}

/* ---------------- Generic Custom Group Application ---------------- */

static int is_buf_all(const uint8_t *b, uint32_t len, uint8_t val) {
    uint32_t i;
    for (i = 0; i < len; i++)
        if (b[i] != val) return 0;
    return 1;
}

static int apply_custom_group(uint32_t pid, uint64_t base,
                              const char *key, const char *name, uint32_t cfg_val,
                              const struct cp_patch_line *lines, uint32_t count,
                              const char *conflict_reason, int allow_mandy_reloc) {
    uint32_t i;
    uint32_t primary_rva = count ? lines[count - 1u].rva : 0u;
    uint64_t primary_va  = base + primary_rva;
    int all_already = 1;

    if (conflict_reason && conflict_reason[0]) {
        logmsg("WARN", "patch=%s cfg=%u RVA=0x%08x VA=0x%llx stock_check=N/A status=CONFLICT(%s)",
               key, cfg_val, primary_rva, (unsigned long long)primary_va, conflict_reason);
        return 0;
    }
    if (!cfg_val) {
        logmsg("INFO", "patch=%s cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
               key, primary_rva, (unsigned long long)primary_va);
        return 0;
    }

    for (i = 0; i < count; i++) {
        uint8_t *cur;
        if (cp_is_profix_stub_got(lines[i].rva)) {
            logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x status=CONFLICT(profix_stub_got)", key, lines[i].rva);
            return 0;
        }
        cur = (uint8_t *)malloc(lines[i].len);
        if (!cur) return 0;
        if (proc_read(pid, base + lines[i].rva, cur, lines[i].len)) {
            free(cur);
            logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MISMATCH(read_err) status=SKIPPED",
                   key, lines[i].rva, (unsigned long long)(base + lines[i].rva));
            return 0;
        }
        if (memcmp(cur, lines[i].patch, lines[i].len) == 0) {
            free(cur);
            continue;
        }
        all_already = 0;
        if (lines[i].is_cave) {
            if (is_cave_blacklisted_mode(lines[i].rva, lines[i].len, allow_mandy_reloc)) {
                free(cur);
                logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MISMATCH(subtitle_blacklist) status=CONFLICT",
                       key, lines[i].rva, (unsigned long long)(base + lines[i].rva));
                return 0;
            }
            if (!is_buf_all(cur, lines[i].len, 0x00u) && !is_buf_all(cur, lines[i].len, 0xccu)) {
                free(cur);
                logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MISMATCH(cave_busy) status=CONFLICT",
                       key, lines[i].rva, (unsigned long long)(base + lines[i].rva));
                return 0;
            }
        } else if (memcmp(cur, lines[i].orig, lines[i].len) != 0) {
            free(cur);
            logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MISMATCH status=SKIPPED",
                   key, lines[i].rva, (unsigned long long)(base + lines[i].rva));
            return 0;
        }
        free(cur);
    }

    if (all_already) {
        logmsg("OK", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED(already)",
               key, primary_rva, (unsigned long long)primary_va);
        return 1;
    }

    for (i = 0; i < count; i++) {
        uint8_t *cur = (uint8_t *)malloc(lines[i].len);
        if (!cur) return 0;
        if (proc_read(pid, base + lines[i].rva, cur, lines[i].len) == 0 &&
            memcmp(cur, lines[i].patch, lines[i].len) == 0) {
            free(cur);
            continue;
        }
        if (proc_write(pid, base + lines[i].rva, lines[i].patch, lines[i].len) ||
            proc_read(pid, base + lines[i].rva, cur, lines[i].len) ||
            memcmp(cur, lines[i].patch, lines[i].len) != 0) {
            free(cur);
            logmsg("WARN", "patch=%s cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=SKIPPED(write_fail)",
                   key, lines[i].rva, (unsigned long long)(base + lines[i].rva));
            return 0;
        }
        free(cur);
    }

    logmsg("OK", "patch=%s (%s) cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED",
           key, name, primary_rva, (unsigned long long)primary_va);
    return 1;
}

int cp_apply_all_patches(uint32_t pid, uint64_t base, struct cp_config *cfg) {
    int ok = 0;
    const char *c_dark_edge;
    const char *c_wclassic;
    const char *c_wxml;
    const char *c_vicky;
    const char *c_no_crim;
    const char *c_fps40;
    const char *c_res720;
    const char *c_pro_taa;

    if (!cfg || !pid || !base)
        return 0;

    /* Enforce ONLY true logical mutual exclusions (zero cave/hook conflicts remain). */
    c_dark_edge = (cfg->sky_fix && cfg->no_dark_edges) ? "sky_fix=1" : NULL;
    c_wclassic  = (cfg->weather_fix && cfg->weather_fix_classic) ? "weather_fix=1" : NULL;
    c_wxml      = (cfg->weather_fix && cfg->weather_fix_xml) ? "weather_fix=1" :
                  ((cfg->weather_fix_classic && cfg->weather_fix_xml) ? "weather_fix_classic=1" : NULL);
    c_vicky     = (cfg->mandy_lucia && cfg->vicky_lucia) ? "mandy_lucia=1" : NULL;
    c_no_crim   = (cfg->max_criminal && cfg->no_criminal) ? "max_criminal=1" : NULL;
    c_fps40     = (cfg->fps_40 && (cfg->fps_60 || cfg->fps_120)) ? (cfg->fps_120 ? "fps_120=1" : "fps_60=1") : NULL;
    c_res720    = (cfg->res_1080p && cfg->res_720p) ? "res_1080p=1" : NULL;
    c_pro_taa   = (cfg->ps5_pro_pssr && cfg->ps5_pro_taa) ? "ps5_pro_pssr=1" : NULL;

    if (c_dark_edge) cfg->no_dark_edges = 0u;
    if (c_wclassic)  cfg->weather_fix_classic = 0u;
    if (c_wxml)      cfg->weather_fix_xml = 0u;
    if (c_vicky)     cfg->vicky_lucia = 0u;
    if (c_no_crim)   cfg->no_criminal = 0u;
    if (c_fps40)     cfg->fps_40 = 0u;
    if (c_res720)    cfg->res_720p = 0u;
    if (c_pro_taa)   cfg->ps5_pro_taa = 0u;

    ok += apply_weather_fix(pid, base, cfg->weather_fix);
    ok += apply_sky_fix(pid, base, cfg->sky_fix);
    ok += apply_close_fix(pid, base, cfg->close_fix);

    ok += apply_custom_group(pid, base, "uncensored", "Uncensored", cfg->uncensored, uncensored_lines, 1u, NULL, 0);

    if (cfg->unlimited_cash_20k && cfg->no_money_decrease) {
        int both_ok = apply_custom_group(pid, base, "unlimited_cash_20k", "Unlimited Cash ($20,000 + No Decrease)",
                                         1u, cash20k_nomoney_combined_lines, 4u, NULL, 0);
        if (both_ok) {
            logmsg("OK", "patch=no_money_decrease (Chained) cfg=1 RVA=0x026a1504 VA=0x%llx stock_check=MATCH status=APPLIED",
                   (unsigned long long)(base + 0x026a1504u));
            ok += 2;
        } else {
            logmsg("WARN", "patch=no_money_decrease cfg=1 RVA=0x026a1504 status=SKIPPED");
        }
    } else {
        ok += apply_custom_group(pid, base, "unlimited_cash_20k", "Unlimited Cash ($20,000)",
                                 cfg->unlimited_cash_20k, unlimited_cash_20k_lines, 2u, NULL, 0);
        ok += apply_custom_group(pid, base, "no_money_decrease", "No Money Decrease",
                                 cfg->no_money_decrease, no_money_decrease_lines, 4u, NULL, 0);
    }

    ok += apply_custom_group(pid, base, "max_relationship", "Max Relationship", cfg->max_relationship, max_relationship_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "max_criminal", "Max Criminal Profile", cfg->max_criminal, max_criminal_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_criminal", "No Criminal Profile", cfg->no_criminal, no_criminal_lines, 4u, c_no_crim, 0);
    ok += apply_custom_group(pid, base, "autosave", "Autosave Every 5 Minutes", cfg->autosave, autosave_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_motion_blur", "No Motion Blur", cfg->no_motion_blur, no_motion_blur_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_depth_of_field", "No Depth of Field", cfg->no_depth_of_field, no_depth_of_field_lines, 1u, NULL, 0);
    ok += apply_custom_group(pid, base, "skip_intro", "Skip Intro Logos", cfg->skip_intro, skip_intro_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_vignette", "No Vignette", cfg->no_vignette, no_vignette_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_dark_edges", "No Dark Edges", cfg->no_dark_edges, no_dark_edges_lines, 5u, c_dark_edge, 0);
    ok += apply_custom_group(pid, base, "no_bloom", "No Bloom", cfg->no_bloom, no_bloom_lines, 3u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_lens_flare", "No Lens Flare", cfg->no_lens_flare, no_lens_flare_lines, 3u, NULL, 0);
    ok += apply_custom_group(pid, base, "weather_fix_classic", "Weather Fix Classic", cfg->weather_fix_classic, weather_fix_classic_lines, 7u, c_wclassic, 0);
    ok += apply_custom_group(pid, base, "weather_fix_xml", "Weather Fix (XML Story)", cfg->weather_fix_xml, weather_fix_xml_lines, 2u, c_wxml, 1);
    ok += apply_custom_group(pid, base, "max_strength", "Max Strength", cfg->max_strength, max_strength_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "max_cardio", "Max Cardio", cfg->max_cardio, max_cardio_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "max_focus", "Max Focus", cfg->max_focus, max_focus_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "first_person", "First Person", cfg->first_person, first_person_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_clothing", "No Clothing", cfg->no_clothing, no_clothing_lines, 7u, NULL, 1);
    ok += apply_custom_group(pid, base, "mandy_lucia", "Mandy Replaces Lucia", cfg->mandy_lucia, mandy_lucia_lines, 5u, NULL, 1);
    ok += apply_custom_group(pid, base, "vicky_lucia", "Vicky Replaces Lucia", cfg->vicky_lucia, vicky_lucia_lines, 5u, c_vicky, 0);

    ok += apply_custom_group(pid, base, "fps_60", "60 FPS", cfg->fps_60, fps_60_lines, 5u, cfg->fps_120 ? "fps_120" : NULL, 0);
    ok += apply_custom_group(pid, base, "fps_120", "120 FPS", cfg->fps_120, fps_120_lines, 5u, NULL, 0);
    ok += apply_custom_group(pid, base, "fps_40", "40 FPS", cfg->fps_40, fps_40_lines, 7u, c_fps40, 0);
    ok += apply_custom_group(pid, base, "res_1080p", "1080p", cfg->res_1080p, res_1080p_lines, 1u, NULL, 0);
    ok += apply_custom_group(pid, base, "res_720p", "720p", cfg->res_720p, res_720p_lines, 1u, c_res720, 0);
    ok += apply_custom_group(pid, base, "ps5_pro_pssr", "PS5 Pro PSSR Preset", cfg->ps5_pro_pssr, ps5_pro_pssr_lines, 22u, NULL, 0);
    ok += apply_custom_group(pid, base, "ps5_pro_taa", "PS5 Pro TAA Preset", cfg->ps5_pro_taa, ps5_pro_taa_lines, 44u, c_pro_taa, 0);
    ok += apply_custom_group(pid, base, "gore_dead", "Gore Dead Bodies", cfg->gore_dead, gore_dead_lines, 1u, NULL, 0);
    ok += apply_custom_group(pid, base, "no_camera_shake", "No Camera Shake", cfg->no_camera_shake, no_camera_shake_lines, 3u, NULL, 0);
    ok += apply_custom_group(pid, base, "dismemberment", "Explosion Dismemberment", cfg->dismemberment, dismemberment_unlock_lines, 1u, NULL, 0);

    cp_runtime_sync_params(pid, base, cfg, 0);
    if (cfg->custom_radio)
        cp_radio_prepare_player(cfg);

    return ok;
}

int cp_apply_ownblock_patches(uint32_t pid, uint64_t base, struct cp_config *cfg) {
    int ok = 0;
    const char *c_uw32;
    uint32_t fov_on;

    if (!cfg || !pid || !base)
        return 0;

    c_uw32 = (cfg->ultrawide_21_9 && cfg->ultrawide_32_9) ? "ultrawide_21_9=1" : NULL;
    if (c_uw32) cfg->ultrawide_32_9 = 0u;

    cp_runtime_sync_params(pid, base, cfg, 1);

    ok += apply_custom_group(pid, base, "freecam", "Freecam", cfg->freecam, freecam_lines, 3u, NULL, 0);
    if (cfg->dismemberment) {
        ok += apply_custom_group(pid, base, "dismemberment_force", "Dismemberment Force",
                                 1u, dismemberment_force_lines, 3u, NULL, 0);
    }
    ok += apply_custom_group(pid, base, "gyro_aim", "Gyro Aim", cfg->gyro_aim, gyro_aim_lines, 6u, NULL, 0);
    ok += apply_custom_group(pid, base, "custom_radio", "Custom Radio", cfg->custom_radio, custom_radio_lines, 12u, NULL, 0);
    ok += apply_custom_group(pid, base, "unlock_hidden", "Unlock Hidden Settings", cfg->unlock_hidden, unlock_hidden_lines, 81u, NULL, 0);

    ok += apply_custom_group(pid, base, "ultrawide_21_9", "Ultrawide 21:9", cfg->ultrawide_21_9, ultrawide_21_9_lines, 2u, NULL, 0);
    ok += apply_custom_group(pid, base, "ultrawide_32_9", "Ultrawide 32:9", cfg->ultrawide_32_9, ultrawide_32_9_lines, 2u, c_uw32, 0);

    fov_on = (cfg->fov_pct > 0u && cfg->fov_pct != 100u) ? 1u : 0u;
    ok += apply_custom_group(pid, base, "fov_pct", "Custom FOV", fov_on, fov_lines, 5u, NULL, 0);

    if (cfg->ultrawide_21_9 || cfg->ultrawide_32_9 || fov_on) {
        ok += apply_custom_group(pid, base, "uw_fov_chain", "Ultrawide+FOV Chain",
                                 1u, uw_fov_chain_lines, 2u, NULL, 0);
    }
    if (cfg->custom_radio || cfg->unlock_hidden) {
        ok += apply_custom_group(pid, base, "ui_chain", "CustomRadio+HiddenUI Chain",
                                 1u, ui_chain_lines, 2u, NULL, 0);
    }

    /* Wanted level cheats (v1.2.1, relocated to 0x0e812000..0x0e812820 in own_block) */
    {
        const char *c_winc = (cfg->never_wanted && cfg->wanted_increase) ? "never_wanted=1" : NULL;
        const char *c_wdec = (cfg->never_wanted && cfg->wanted_decrease) ? "never_wanted=1" : NULL;
        uint32_t eff_nw  = cfg->never_wanted ? 1u : 0u;
        uint32_t eff_inc = (!eff_nw && cfg->wanted_increase) ? 1u : 0u;
        uint32_t eff_dec = (!eff_nw && cfg->wanted_decrease) ? 1u : 0u;

        if (c_winc) {
            cfg->wanted_increase = 0u;
            logmsg("WARN", "patch=wanted_increase cfg=1 RVA=0x%08x VA=0x%llx stock_check=N/A status=CONFLICT(%s)",
                   CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA), c_winc);
        }
        if (c_wdec) {
            cfg->wanted_decrease = 0u;
            logmsg("WARN", "patch=wanted_decrease cfg=1 RVA=0x%08x VA=0x%llx stock_check=N/A status=CONFLICT(%s)",
                   CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA), c_wdec);
        }

        if (eff_nw || eff_inc || eff_dec) {
            if (cp_wanted_ensure_installed(pid, base, cfg)) {
                if (eff_nw) {
                    logmsg("OK", "patch=never_wanted (Never Wanted) cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                    ok++;
                } else {
                    logmsg("INFO", "patch=never_wanted cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                }
                if (eff_inc) {
                    logmsg("OK", "patch=wanted_increase (Increase Wanted L3+Up) cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                    ok++;
                } else if (!c_winc) {
                    logmsg("INFO", "patch=wanted_increase cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                }
                if (eff_dec) {
                    logmsg("OK", "patch=wanted_decrease (Decrease Wanted L3+Down) cfg=1 RVA=0x%08x VA=0x%llx stock_check=MATCH status=APPLIED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                    ok++;
                } else if (!c_wdec) {
                    logmsg("INFO", "patch=wanted_decrease cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                           CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
                }
            }
        } else {
            logmsg("INFO", "patch=never_wanted cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                   CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
            logmsg("INFO", "patch=wanted_increase cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                   CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
            logmsg("INFO", "patch=wanted_decrease cfg=0 RVA=0x%08x VA=0x%llx stock_check=N/A status=SKIPPED",
                   CP_WANTED_HOOK_RVA, (unsigned long long)(base + CP_WANTED_HOOK_RVA));
        }
    }

    return ok;
}
