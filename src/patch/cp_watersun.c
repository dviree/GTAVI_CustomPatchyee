/* cp_watersun.c -- Water Sun Fix.
 *
 * The water lighting shaders PS_ResolveDeferred_0..3 get the sun shadow (.x) and the cloud cover toward the sun (.y)
 * per pixel but only use .y to widen the highlight, so the sun path on water stays at full strength under clouds.
 * In each of the 4 shaders one 8-byte instruction is replaced by an equivalent 4-byte encoding and the freed 4 bytes
 * hold shadow = shadow * cloud. Under a clear sky cloud is 1, so nothing changes there.
 *
 * The shaders live in GPU memory, so they are found at run time by a 32-byte signature (16 bytes before the site,
 * the 8 site bytes, 8 bytes after). Sites are only written when they hold exactly the original bytes. The second dword
 * is written first so that no half-written instruction is ever executed.
 * Idea and byte patterns: Diner0l/GTA6-Water-Sun-Fix. This is an independent implementation. */
#include "cp_watersun.h"
#include "proc_io.h"

#include <stdlib.h>
#include <string.h>

#define WS_SITES   4
#define WS_CHUNK   (1u << 20)
#define WS_SLICE   12u            /* chunks read per tick (about 12 MB) */

static const char *const NAMES[WS_SITES] = {
    "PS_ResolveDeferred_0", "PS_ResolveDeferred_1", "PS_ResolveDeferred_2", "PS_ResolveDeferred_3"
};
static const uint8_t SIG[WS_SITES][32] = {
    { 0x6a,0x06,0x86,0x86,0x03,0x00,0x41,0xd5,0x12,0x07,0xae,0x01,0x24,0x04,0xea,0xbe,
      0xf9,0x00,0x39,0x7c,0x03,0x00,0x06,0x86, 0x1e,0x00,0x88,0xbf,0x3f,0x07,0x08,0x06 },
    { 0x6a,0x06,0x86,0x86,0x00,0x00,0x41,0xd5,0x21,0x01,0xae,0x01,0x0c,0x04,0xea,0xbe,
      0xf9,0x00,0x39,0x7c,0x00,0x00,0x06,0x86, 0x1e,0x00,0x88,0xbf,0x23,0x01,0x02,0x06 },
    { 0x6a,0x06,0x86,0x86,0x05,0x00,0x41,0xd5,0x0f,0x0b,0xae,0x01,0x32,0x04,0xea,0xbe,
      0xf9,0x00,0x39,0x7c,0x05,0x00,0x06,0x86, 0x1e,0x00,0x88,0xbf,0x0d,0x0b,0x0c,0x06 },
    { 0x6a,0x06,0x86,0x86,0x00,0x00,0x41,0xd5,0x11,0x01,0xae,0x01,0x06,0x04,0xea,0xbe,
      0xf9,0x00,0x39,0x7c,0x00,0x00,0x06,0x86, 0x1e,0x00,0x88,0xbf,0x20,0x01,0x02,0x06 },
};
static const uint8_t ORIG[WS_SITES][8] = {
    { 0xf9,0x00,0x39,0x7c,0x03,0x00,0x06,0x86 }, { 0xf9,0x00,0x39,0x7c,0x00,0x00,0x06,0x86 },
    { 0xf9,0x00,0x39,0x7c,0x05,0x00,0x06,0x86 }, { 0xf9,0x00,0x39,0x7c,0x00,0x00,0x06,0x86 },
};
static const uint8_t NEWB[WS_SITES][8] = {
    { 0x11,0x25,0x22,0x10,0x80,0x06,0x32,0x7c }, { 0x20,0x43,0x40,0x10,0x80,0x00,0x32,0x7c },
    { 0x0e,0x1f,0x1c,0x10,0x80,0x0a,0x32,0x7c }, { 0x10,0x23,0x20,0x10,0x80,0x00,0x32,0x7c },
};
/* window where the shaders normally are, then the whole range the game's GPU heaps use */
static const uint64_t RANGES[2][2] = {
    { 0x1068000000ull, 0x1076000000ull }, { 0x1060000000ull, 0x10F4C00000ull }
};

static uint32_t g_pid;
#define WS_MAXS 16
static uint64_t g_site[WS_MAXS];        /* addresses of found sites */
static int      g_kind[WS_MAXS];        /* which shader (0..3) each site is */
static int      g_n;                    /* number of sites found */
static int      g_found;                /* bit mask of shader kinds found */
static int      g_range;                /* scan state: current range */
static uint64_t g_cursor;               /* scan state: next address */
static unsigned g_tries;
static unsigned long g_next_scan_ms, g_next_check_ms;
static int      g_applied, g_off_applied;
static uint8_t *g_buf;

static void reset_state(uint32_t pid, unsigned long now) {
    g_pid = pid;
    g_n = 0; g_found = 0; g_range = 0; g_cursor = 0; g_tries = 0;
    g_applied = 0; g_off_applied = 0;
    g_next_scan_ms = now + 20000ul;      /* the game needs time to build its shaders */
    g_next_check_ms = 0;
}

/* 0 = original, 1 = patched, -1 = anything else */
static int site_state(uint32_t pid, int s) {
    uint8_t b[8];
    int k = g_kind[s];
    if (proc_read(pid, g_site[s], b, 8) != 0) return -1;
    if (!memcmp(b, ORIG[k], 8)) return 0;
    if (!memcmp(b, NEWB[k], 8)) return 1;
    return -1;
}

static int put4(uint32_t pid, uint64_t a, const uint8_t *v) {
    uint8_t chk[4];
    if (proc_write(pid, a, v, 4) != 0) return -1;
    if (proc_read(pid, a, chk, 4) != 0 || memcmp(chk, v, 4) != 0) return -1;
    return 0;
}

static int set_site(uint32_t pid, int s, int on) {
    int k = g_kind[s];
    int st = site_state(pid, s);
    if (st < 0) return -1;
    if (on && st == 0) {
        if (put4(pid, g_site[s] + 4, NEWB[k] + 4) || put4(pid, g_site[s], NEWB[k])) return -1;
    } else if (!on && st == 1) {
        if (put4(pid, g_site[s], ORIG[k]) || put4(pid, g_site[s] + 4, ORIG[k] + 4)) return -1;
    }
    return site_state(pid, s) == on ? 0 : -1;
}

/* Scan up to WS_SLICE chunks. Returns 1 when the whole scan finished. */
static int scan_slice(uint32_t pid) {
    unsigned n;
    if (!g_buf) {
        g_buf = (uint8_t *)malloc(WS_CHUNK + 32);
        if (!g_buf) return 1;
    }
    if (!g_cursor) g_cursor = RANGES[g_range][0];
    for (n = 0; n < WS_SLICE; n++) {
        uint64_t x = g_cursor;
        size_t i;
        if (x >= RANGES[g_range][1]) {
            if (g_range == 0 && g_found != 0xf) { g_range = 1; g_cursor = RANGES[1][0]; continue; }
            return 1;
        }
        g_cursor += WS_CHUNK;
        if (g_range == 1 && x >= RANGES[0][0] && x < RANGES[0][1]) continue;   /* already scanned */
        if (proc_read(pid, x, g_buf, WS_CHUNK + 32) != 0) {
            if (proc_read(pid, x, g_buf, WS_CHUNK) != 0) continue;              /* unmapped */
            memset(g_buf + WS_CHUNK, 0, 32);
        }
        for (i = 0; i < WS_CHUNK; i += 4) {
            int k;
            if (g_buf[i] != 0x6a || g_buf[i + 1] != 0x06) continue;
            for (k = 0; k < WS_SITES; k++) {
                if (memcmp(g_buf + i, SIG[k], 16) || memcmp(g_buf + i + 24, SIG[k] + 24, 8)) continue;
                if (memcmp(g_buf + i + 16, ORIG[k], 8) && memcmp(g_buf + i + 16, NEWB[k], 8)) continue;
                if (g_n < WS_MAXS) {
                    g_site[g_n] = x + i + 16;
                    g_kind[g_n] = k;
                    g_n++;
                    g_found |= 1 << k;
                    logmsg("INFO", "watersun: found %s at 0x%llx", NAMES[k], (unsigned long long)(x + i + 16));
                }
            }
        }
    }
    return g_found == 0xf;
}

void cp_watersun_tick(uint32_t pid, int enabled, unsigned long now) {
    int k, ok, gone;
    if (pid != g_pid) reset_state(pid, now);
    if (!pid) return;

    if (g_found != 0xf && now >= g_next_scan_ms) {
        int done = scan_slice(pid);
        if (done) {
            g_tries++;
            logmsg("INFO", "watersun: scan %u: %d of 4 shaders found", g_tries,
                   !!(g_found & 1) + !!(g_found & 2) + !!(g_found & 4) + !!(g_found & 8));
            if (g_found != 0xf) {
                g_n = 0; g_found = 0; g_range = 0; g_cursor = 0;
                g_next_scan_ms = now + (g_tries < 30u ? 20000ul : 300000ul);
            }
        }
        return;
    }
    if (g_found != 0xf) return;
    if (g_applied && g_off_applied == !enabled && now < g_next_check_ms) return;

    ok = 0; gone = 0;
    for (k = 0; k < g_n; k++) {
        int st = site_state(pid, k);
        if (st < 0) { gone = 1; continue; }
        if (st != !!enabled && set_site(pid, k, enabled) == 0)
            logmsg("INFO", "watersun: %s %s", enabled ? "fixed" : "restored", NAMES[g_kind[k]]);
        ok += site_state(pid, k) == !!enabled;
    }
    if (gone) {                                       /* a shader moved: scan again */
        logmsg("INFO", "watersun: a shader moved, scanning again");
        g_n = 0; g_found = 0; g_range = 0; g_cursor = 0;
        g_applied = 0; g_next_scan_ms = now + 5000ul;
        return;
    }
    if (!g_applied && enabled && ok == g_n) logmsg("OK", "watersun: %d site(s) fixed", ok);
    g_applied = 1; g_off_applied = !enabled;
    g_next_check_ms = now + 15000ul;
}
