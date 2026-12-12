/* cp_runtime.c -- Runtime own_block mapper, Custom Radio (VI-Patch v1.9.5 port),
 * Color Filters (11 presets + custom overrides), FOV, Dismemberment %, and Gyro config. */
#define _DEFAULT_SOURCE
#include "cp_runtime.h"
#include "cp_offsets.h"
#include "cp_patches.h"
#include "cp_patch_tables_v120.h"
#include "cp_wanted_v121.h"
#include "cp_radio_elf.h"
#include "proc_io.h"
#include "ps5_sys.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef HOST_TEST
#include <ps5/kernel.h>
#endif

static int          g_own_ready = 0;
static int          g_own_failed = 0;
static int          g_radio_inited = 0;
static int          g_radio_station_added = 0;
static uint64_t     g_radio_last_mgr = 0ull;
static uint32_t     g_radio_recheck_ticks = 0u;
static uint32_t     g_radio_stable_ticks = 0u;
static int          g_radio_player_tried = 0;
static int          g_radio_playing = -1;
static int          g_radio_last_vol = -1;
static int          g_radio_last_mode = -1;
static int          g_ri_state = 0;
static uint64_t     g_ri_malloc = 0ull;
static uint64_t     g_ri_st = 0ull;
static uint32_t     g_ri_target = 0xFFFFu;
static int          g_ri_blank_done = 0;
static int          g_ri_ring_logged = 0;
static int          g_lbl_vt_ready = 0;
static int          g_lbl_probed = 0;
static int          g_lbl_bound_logged = 0;
static char         g_lbl_last[128];
static uint32_t     g_pad_last_held = 0u;
static int          g_cf_resolved = 0;
static uint32_t     g_cf_last_id = 0xFFFFFFFFu;
static uint32_t     g_cf_last_str = 0xFFFFFFFFu;
static int32_t      g_cf_idx[12];
static uint64_t     g_cf_hobj = 0ull;
static int32_t      g_cf_host = -1;
static volatile int g_cfg_dirty = 0;
static int          g_wanted_installed = 0;
static int          g_wanted_last_nw = -1;
static uint32_t     g_wanted_pad_last = 0u;
static unsigned long g_wanted_last_fire_ms = 0ul;

void cp_runtime_mark_config_dirty(void) {
    g_cfg_dirty = 1;
}

int cp_runtime_take_dirty(void) {
    int v = g_cfg_dirty;
    g_cfg_dirty = 0;
    return v;
}

void cp_runtime_reset(void) {
    g_own_ready = 0;
    g_own_failed = 0;
    g_radio_inited = 0;
    g_radio_station_added = 0;
    g_radio_last_mgr = 0ull;
    g_radio_recheck_ticks = 0u;
    g_radio_stable_ticks = 0u;
    g_radio_player_tried = 0;
    g_radio_playing = -1;
    g_ri_state = 0;
    g_ri_malloc = 0ull;
    g_ri_st = 0ull;
    g_ri_target = 0xFFFFu;
    g_ri_blank_done = 0;
    g_ri_ring_logged = 0;
    g_lbl_vt_ready = 0;
    g_lbl_probed = 0;
    g_lbl_bound_logged = 0;
    g_lbl_last[0] = '\0';
    g_pad_last_held = 0u;
    g_cf_resolved = 0;
    g_cf_last_id = 0xFFFFFFFFu;
    g_cf_last_str = 0xFFFFFFFFu;
    g_cf_hobj = 0ull;
    g_cf_host = -1;
    memset(g_cf_idx, -1, sizeof(g_cf_idx));
    g_wanted_installed = 0;
    g_wanted_last_nw = -1;
    g_wanted_pad_last = 0u;
    g_wanted_last_fire_ms = 0ul;
}

int cp_needs_own_block(const struct cp_config *cfg) {
    if (!cfg) return 0;
    return (cfg->freecam || cfg->custom_radio || cfg->gyro_aim ||
            cfg->dismemberment || cfg->unlock_hidden ||
            cfg->ultrawide_21_9 || cfg->ultrawide_32_9 || cfg->fov_pct > 0u ||
            cfg->never_wanted || cfg->wanted_increase || cfg->wanted_decrease);
}

static int rd_mem(uint32_t pid, uint64_t addr, void *out, uint32_t len) {
    return proc_read(pid, addr, (uint8_t *)out, len);
}

static int wr_mem(uint32_t pid, uint64_t addr, const void *data, uint32_t len) {
    return proc_write(pid, addr, (const uint8_t *)data, len);
}

static int is_buf_zero(const uint8_t *b, size_t len) {
    size_t i;
    for (i = 0; i < len; i++) {
        if (b[i] != 0u) return 0;
    }
    return 1;
}

/* ---------------- own_block (0x0e800000..0x0e840000) Loader ---------------- */

int cp_own_block_ensure(uint32_t pid, uint64_t base) {
#ifdef HOST_TEST
    (void)pid; (void)base;
    return 0;
#else
    uint8_t probe[16];
    uint8_t zeros[128];
    uint8_t cur_hook[7];
    uint8_t ol_cave_cur[sizeof(cp_ol_cave_bytes)];
    uint64_t mmap_fn = 0ull;
    const char *libs[3] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    struct {
        uint64_t mmap_addr;
        uint32_t state;
        uint32_t prot;
        uint64_t mapped_addr;
    } ol_bss;
    uint32_t state = 0u;
    int i, elapsed = 0;

    if (!pid || !base) return 0;
    if (g_own_ready) return 1;
    if (g_own_failed) return 0;

    static const uint8_t own_magic[16] = "CP_OWNBLK_V120\0\0";
    /* Already mapped by an earlier daemon run? (Verify BOTH marker AND writability;
     * PH[8] in eboot.bin occupies 0x0e7c54f0..0x0f60e048 with flags=0 and readable bytes!) */
    if (rd_mem(pid, base + CP_OWN_BLOCK_RVA + 0x3fff0u, probe, sizeof(probe)) == 0 &&
        memcmp(probe, own_magic, sizeof(own_magic)) == 0 &&
        wr_mem(pid, base + CP_OWN_BLOCK_RVA + 0x3fff0u, own_magic, sizeof(own_magic)) == 0) {
        g_own_ready = 1;
        logmsg("OK", "own_block already present at VA=0x%llx", (unsigned long long)(base + CP_OWN_BLOCK_RVA));
        return 1;
    }

    for (i = 0; i < 3; i++) {
        uint32_t h = 0;
        if (kernel_dynlib_handle(pid, libs[i], &h) == 0 && h) {
            intptr_t fn = kernel_dynlib_dlsym(pid, h, "mmap");
            if (fn > 0) { mmap_fn = (uint64_t)fn; break; }
        }
    }
    if (!mmap_fn) {
        logmsg("WARN", "own_block: mmap dlsym not ready yet (retry)");
        return 0;
    }

    if (rd_mem(pid, base + CP_OL_CAVE_RVA, ol_cave_cur, sizeof(ol_cave_cur)) ||
        !is_buf_zero(ol_cave_cur, sizeof(ol_cave_cur))) {
        logmsg("WARN", "own_block: loader cave 0x%08x not free; abort", CP_OL_CAVE_RVA);
        g_own_failed = 1;
        return 0;
    }
    if (rd_mem(pid, base + CP_OL_HOOK_RVA, cur_hook, sizeof(cur_hook)) ||
        memcmp(cur_hook, cp_ol_orig_bytes, sizeof(cp_ol_orig_bytes)) != 0) {
        logmsg("WARN", "own_block: hook site 0x%08x not stock (will retry)", CP_OL_HOOK_RVA);
        return 0;
    }

    memset(&ol_bss, 0, sizeof(ol_bss));
    ol_bss.mmap_addr = mmap_fn;
    ol_bss.state     = 1u;
    ol_bss.prot      = 3u; /* PROT_READ | PROT_WRITE first so mdbg_copyin faults/zeroes cleanly */

    if (wr_mem(pid, base + CP_OL_CAVE_RVA, cp_ol_cave_bytes, sizeof(cp_ol_cave_bytes)) ||
        wr_mem(pid, base + CP_OL_BSS_RVA, &ol_bss, sizeof(ol_bss)) ||
        wr_mem(pid, base + CP_OL_HOOK_RVA, cp_ol_hook_bytes, sizeof(cp_ol_hook_bytes))) {
        /* Roll back cleanly */
        wr_mem(pid, base + CP_OL_HOOK_RVA, cp_ol_orig_bytes, sizeof(cp_ol_orig_bytes));
        memset(zeros, 0, sizeof(zeros));
        wr_mem(pid, base + CP_OL_CAVE_RVA, zeros, sizeof(cp_ol_cave_bytes));
        logmsg("ERR", "own_block: loader write failed");
        return 0;
    }

    while (elapsed < 3500) {
        if (rd_mem(pid, base + CP_OL_BSS_RVA + 8u, &state, 4u) == 0 && state == 2u)
            break;
        usleep(20000);
        elapsed += 20;
    }

    /* Always restore hook site 0x08412402 & clear temporary cave + bss before touching anything else */
    wr_mem(pid, base + CP_OL_HOOK_RVA, cp_ol_orig_bytes, sizeof(cp_ol_orig_bytes));
    usleep(50000);
    rd_mem(pid, base + CP_OL_BSS_RVA, &ol_bss, sizeof(ol_bss));
    memset(zeros, 0, sizeof(zeros));
    wr_mem(pid, base + CP_OL_CAVE_RVA, zeros, sizeof(cp_ol_cave_bytes));
    wr_mem(pid, base + CP_OL_BSS_RVA, zeros, sizeof(ol_bss));

    if (ol_bss.state != 2u || ol_bss.mapped_addr != base + CP_OWN_BLOCK_RVA) {
        logmsg("INFO", "own_block: game loop not ready (state=%u mapped=0x%llx), will retry",
               ol_bss.state, (unsigned long long)ol_bss.mapped_addr);
        return 0;
    }

    /* Touch & zero-fill all 16 x 16 KB pages while PROT_RW so mdbg_copyin faults every PTE */
    {
        uint8_t *pg = (uint8_t *)calloc(1, 0x4000u);
        int zfail = 0;
        if (pg) {
            uint32_t off;
            for (off = 0u; off < CP_OWN_BLOCK_SIZE; off += 0x4000u) {
                if (wr_mem(pid, base + CP_OWN_BLOCK_RVA + off, pg, 0x4000u) != 0) {
                    zfail = 1;
                    break;
                }
            }
            free(pg);
        }
        if (zfail) {
            logmsg("ERR", "own_block: RW zero-fill failed at 0x%llx", (unsigned long long)(base + CP_OWN_BLOCK_RVA));
            return 0;
        }
    }

    {
        int mp_rc = kernel_mprotect(pid, base + CP_OWN_BLOCK_RVA, CP_OWN_BLOCK_SIZE, 7);
        uint8_t rb[16];
        memset(rb, 0, sizeof(rb));
        if (mp_rc != 0 ||
            wr_mem(pid, base + CP_OWN_BLOCK_RVA + 0x3fff0u, own_magic, sizeof(own_magic)) != 0 ||
            rd_mem(pid, base + CP_OWN_BLOCK_RVA + 0x3fff0u, rb, sizeof(rb)) != 0 ||
            memcmp(rb, own_magic, sizeof(own_magic)) != 0) {
            logmsg("ERR", "own_block: RWX write verify failed (mp_rc=%d)", mp_rc);
            return 0;
        }
    }

    g_own_ready = 1;
    logmsg("OK", "own_block mapped at 0x%llx..0x%llx (RWX, 256KB) in %dms",
           (unsigned long long)(base + CP_OWN_BLOCK_RVA),
           (unsigned long long)(base + CP_OWN_BLOCK_RVA + CP_OWN_BLOCK_SIZE),
           elapsed);
    return 1;
#endif
}

/* ---------------- Custom Radio (vi-radio.elf + In-Game Station) ---------------- */

static int has_audio_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return (strcasecmp(dot, ".mp3") == 0 || strcasecmp(dot, ".flac") == 0 ||
            strcasecmp(dot, ".wav") == 0 || strcasecmp(dot, ".ogg") == 0);
}

static int dir_has_audio(const char *path, int depth) {
    DIR *d;
    struct dirent *de;
    if (depth > 2) return 0;
    d = opendir(path);
    if (!d) return 0;
    while ((de = readdir(d)) != NULL) {
        char sub[512];
        struct stat st;
        if (de->d_name[0] == '.') continue;
        if (has_audio_ext(de->d_name)) {
            closedir(d);
            return 1;
        }
        if (snprintf(sub, sizeof(sub), "%s/%s", path, de->d_name) < (int)sizeof(sub) &&
            stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (dir_has_audio(sub, depth + 1)) {
                closedir(d);
                return 1;
            }
        }
    }
    closedir(d);
    return 0;
}

static int find_radio_music(int *out_custom_dir_only) {
    int usb;
    if (out_custom_dir_only) *out_custom_dir_only = 0;
    if (dir_has_audio("/data/vi-patch/radio", 0)) return 1;
    for (usb = 0; usb < 8; usb++) {
        char p[32];
        snprintf(p, sizeof(p), "/mnt/usb%d/radio", usb);
        if (dir_has_audio(p, 0)) return 1;
    }
    if (dir_has_audio("/data/gtavi_custom/radio", 0)) {
        if (out_custom_dir_only) *out_custom_dir_only = 1;
        return 1;
    }
    return 0;
}

static void write_radio_txt(const struct cp_config *cfg) {
    FILE *f;
    uint32_t vol = (cfg->custom_radio_vol <= 10u) ? (cfg->custom_radio_vol * 10u) : 100u;
    const char *mode = cfg->custom_radio_car_only ? "car" : "always";
    mkdir("/data/vi-patch", 0777);
    mkdir("/data/vi-patch/radio", 0777);
    f = fopen("/data/vi-patch/radio/radio.txt", "w");
    if (!f) return;
    fprintf(f,
        "# GTAVI CustomPatch / VI-Patch Custom Radio config\n"
        "# Put .mp3 / .flac / .wav / .ogg files in /data/vi-patch/radio/ or /mnt/usb0/radio/\n"
        "mode=%s\n"
        "volume=%u\n"
        "shuffle=1\n"
        "autostart=0\n",
        mode, vol);
    fclose(f);
}

static void send_radio_udp(uint16_t port, const char *msg) {
    int fd;
    struct sockaddr_in dst;
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(port);
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(fd, msg, strlen(msg), 0, (struct sockaddr *)&dst, sizeof(dst));
    close(fd);
}

static int is_radio_player_running(void) {
    int fd, rc;
    struct sockaddr_in addr;
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9118u);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    rc = bind(fd, (struct sockaddr *)&addr, sizeof(addr));
    close(fd);
    return (rc != 0); /* port 9118 bound => vi-radio.elf active */
}

static int send_elf_to_loader(const uint8_t *buf, size_t len) {
    int fd;
    struct sockaddr_in dst;
    struct timeval tv;
    size_t sent = 0;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    tv.tv_sec = 2; tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(9021u);
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&dst, sizeof(dst)) != 0) {
        close(fd);
        return -1;
    }
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, 0);
        if (n <= 0) { close(fd); return -1; }
        sent += (size_t)n;
    }
    close(fd);
    return 0;
}

void cp_radio_prepare_player(const struct cp_config *cfg) {
    int custom_only = 0;
    int has_music;
    uint32_t vol;
    int car_only;

    if (!cfg || !cfg->custom_radio) return;

    vol = (cfg->custom_radio_vol <= 10u) ? (cfg->custom_radio_vol * 10u) : 100u;
    car_only = cfg->custom_radio_car_only ? 1 : 0;

    write_radio_txt(cfg);
    has_music = find_radio_music(&custom_only);
    if (custom_only) {
        logmsg("WARN", "Radio: tracks found in /data/gtavi_custom/radio; move to /data/vi-patch/radio or /mnt/usb0/radio");
    }

    if (is_radio_player_running()) {
        char cmd[32];
        if ((int)vol != g_radio_last_vol) {
            snprintf(cmd, sizeof(cmd), "vol %u", vol);
            send_radio_udp(9112u, cmd);
            g_radio_last_vol = (int)vol;
        }
        if (car_only != g_radio_last_mode) {
            send_radio_udp(9112u, car_only ? "mode car" : "mode always");
            g_radio_last_mode = car_only;
        }
        return;
    }

    if (g_radio_player_tried) return;
    g_radio_player_tried = 1;

    if (!has_music) {
        logmsg("INFO", "Radio: no tracks in /data/vi-patch/radio or /mnt/usb0..7/radio yet (player standby)");
        return;
    }

    /* Export companion ELF to /data/gtavi_custom/vi-radio.elf if missing, and inject via 127.0.0.1:9021 */
    {
        struct stat st;
        if (stat("/data/gtavi_custom/vi-radio.elf", &st) != 0) {
            FILE *ef = fopen("/data/gtavi_custom/vi-radio.elf", "wb");
            if (ef) {
                fwrite(cp_vi_radio_elf, 1, sizeof(cp_vi_radio_elf), ef);
                fclose(ef);
            }
        }
    }

    if (send_elf_to_loader(cp_vi_radio_elf, sizeof(cp_vi_radio_elf)) == 0) {
        g_radio_last_vol = (int)vol;
        g_radio_last_mode = car_only;
        logmsg("OK", "Radio: launched embedded vi-radio.elf via 127.0.0.1:9021");
    } else {
        logmsg("WARN", "Radio: elfldr port 9021 closed; add /data/gtavi_custom/vi-radio.elf to autoload.txt");
    }
}

/* Wave-player inject & hidden station 0xFD094486 unlock (VI-Patch v1.9.5 architecture + Farsisaz-safe label) */
#define CP_RI_VT_RVA        0x0a395598u
#define CP_RI_GENF_RVA      0x006049f0u
#define CP_RI_BM_RVA        0x0e802c00u
#define CP_RI_BLANK_ST_RVA  0x0e7c6e78u
#define CP_RI_BLANK_HOP_RVA 0x0e802438u
#define CP_RI_NOTRACK_SITE  0x01b482b0u
#define CP_RI_STG_RVA       0x0e7c6cc0u
#define CP_RI_MAGIC         0x44415249u
#define CP_RI_HASH          0xfd094486u
#define CP_RI_ICON_DONOR    0x914c61b6u
#define CP_RI_FX_REF        0x0020283cu
#define CP_TEXT_VT_SRC_RVA  0x0a3b7d00u
#define CP_TEXT_VT_RVA      0x0a3b7d20u
#define CP_TEXT_DTOR0_NOP   0x00011550u
#define CP_TEXT_GETSTR_RVA  0x08bcdbe0u
#define CP_MY_VT_COPY_RVA   0x0e810000u
#define CP_MY_VT_PTR_RVA    0x0e810020u
#define CP_MY_DTOR_STUB_RVA 0x0e810080u
#define CP_RI_LBL_A_RVA     0x0e810100u
#define CP_RI_LBL_B_RVA     0x0e810180u
#define CP_PAD0_HELD_RVA    0x0e063660u

static uint64_t buf_rd64(const uint8_t *p) {
    uint64_t v = 0ull;
    memcpy(&v, p, sizeof(v));
    return v;
}

static void buf_wr64(uint8_t *p, uint64_t v) {
    memcpy(p, &v, sizeof(v));
}

static uint64_t cp_radio_resolve_malloc(uint32_t pid, const char **out_lib) {
#ifdef HOST_TEST
    (void)pid;
    if (out_lib) *out_lib = "";
    return 0ull;
#else
    static const char *const libs[4] = {
        "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx", "libc.sprx"
    };
    int i;
    if (out_lib) *out_lib = "";
    for (i = 0; i < 4; i++) {
        uint32_t h = 0u;
        if (kernel_dynlib_handle((pid_t)pid, libs[i], &h) == 0 && h) {
            intptr_t fn = kernel_dynlib_dlsym((pid_t)pid, h, "malloc");
            if (fn > 0) {
                if (out_lib) *out_lib = libs[i];
                return (uint64_t)fn;
            }
        }
    }
    return 0ull;
#endif
}

static int cp_radio_write_state(uint32_t pid, uint64_t base) {
    uint32_t ver = 0u;
    uint32_t magic = CP_RI_MAGIC;
    uint32_t gain_bits = 0x38000000u; /* IEEE-754 1.0f / 32768.0f */

    rd_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x2cu, &ver, 4u);
    if (ver != CP_RI_MAGIC) {
        uint8_t z[0x80];
        memset(z, 0, sizeof(z));
        if (wr_mem(pid, base + CP_RADIO_ST_BSS_RVA, z, sizeof(z)) != 0 ||
            wr_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x20u, &gain_bits, 4u) != 0) {
            return -1;
        }
    }
    if (wr_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x00u, &g_ri_malloc, 8u) != 0 ||
        wr_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x18u, &g_ri_target, 4u) != 0 ||
        wr_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x2cu, &magic, 4u) != 0) {
        return -1;
    }
    return 0;
}

static int cp_radio_inject_install(uint32_t pid, uint64_t base) {
    const char *lib_name = "";
    uint64_t slot = 0ull, chk_slot = 0ull;
    uint64_t genf_va = base + CP_RI_GENF_RVA;
    uint64_t cave_va = base + CP_RADIO_CAVE_RVA;

    if (g_ri_state != 0) return (g_ri_state == 1);

    if (!g_ri_malloc) {
        g_ri_malloc = cp_radio_resolve_malloc(pid, &lib_name);
        if (!g_ri_malloc) return 0; /* retry next tick once libc is loaded */
    }

    if (rd_mem(pid, base + CP_RI_VT_RVA, &slot, 8u) != 0 || slot == 0ull)
        return 0;

    if (slot != genf_va && slot != cave_va) {
        logmsg("WARN", "Radio: wave player vtable 0x%llx != expected 0x%llx; wave inject disabled",
               (unsigned long long)slot, (unsigned long long)genf_va);
        g_ri_state = -1;
        return 0;
    }

    if (!g_radio_inited) {
        static const char custom_str[8] = "Custom";
        uint8_t bm_zero[128];
        uint8_t cap_zero[0x80];
        uint64_t hop_zero = 0ull;
        uint8_t cave_chk[16];

        memset(bm_zero, 0, sizeof(bm_zero));
        memset(cap_zero, 0, sizeof(cap_zero));
        if (wr_mem(pid, base + CP_RADIO_STR_RVA, custom_str, 7u) != 0 ||
            wr_mem(pid, base + CP_RADIO_CAP_RVA, cp_cap_hex_bytes, sizeof(cp_cap_hex_bytes)) != 0 ||
            wr_mem(pid, base + CP_RADIO_BLANK_RVA, cp_ri_blank_bytes, sizeof(cp_ri_blank_bytes)) != 0 ||
            wr_mem(pid, base + CP_RI_BLANK_HOP_RVA, &hop_zero, 8u) != 0 ||
            wr_mem(pid, base + CP_RADIO_CAVE_RVA, cp_ri_cave_bytes, sizeof(cp_ri_cave_bytes)) != 0 ||
            wr_mem(pid, base + CP_RI_BM_RVA, bm_zero, sizeof(bm_zero)) != 0 ||
            wr_mem(pid, base + CP_RADIO_ICONHOOK_RVA, cp_ri_iconhook_bytes, sizeof(cp_ri_iconhook_bytes)) != 0 ||
            wr_mem(pid, base + CP_RADIO_CAP_BSS_RVA, cap_zero, sizeof(cap_zero)) != 0 ||
            rd_mem(pid, base + CP_RADIO_CAVE_RVA, cave_chk, sizeof(cave_chk)) != 0 ||
            memcmp(cave_chk, cp_ri_cave_bytes, sizeof(cave_chk)) != 0) {
            logmsg("ERR", "Radio: runtime cave write/verify failed");
            return 0;
        }
        g_radio_inited = 1;
    }

    if (cp_radio_write_state(pid, base) != 0) {
        logmsg("ERR", "Radio: IRAD state write failed");
        return 0;
    }

    if (slot != cave_va) {
        if (wr_mem(pid, base + CP_RI_VT_RVA, &cave_va, 8u) != 0 ||
            rd_mem(pid, base + CP_RI_VT_RVA, &chk_slot, 8u) != 0 ||
            chk_slot != cave_va) {
            logmsg("ERR", "Radio: wave player vtable hook write failed");
            g_ri_state = -1;
            return 0;
        }
    }

    g_ri_state = 1;
    logmsg("OK", "Radio: wave player inject installed (malloc=0x%llx %s cave=0x%llx vtable=0x%llx)",
           (unsigned long long)g_ri_malloc, lib_name,
           (unsigned long long)cave_va, (unsigned long long)(base + CP_RI_VT_RVA));
    return 1;
}

static void cp_radio_unlock_hidden_station(uint32_t pid, uint64_t base, uint64_t audio_mgr) {
    uint32_t count = 0u, wheel = 0u, i;
    uint64_t ped = 0ull;
    uint64_t list[256];
    uint32_t max_ord = 0u, st_idx = 0u;
    uint64_t st = 0ull, as = 0ull;
    uint32_t fl = 0u, ord = 0u, nfl, nord, fx = 0u;
    uint64_t tab = 0ull, dk = 0ull;
    uint16_t tab_cnt = 0u;
    int ci = -1;

    if (!audio_mgr) return;
    if (rd_mem(pid, base + 0x0dcdbcB0u, &ped, 8u) != 0 || !ped) {
        g_radio_stable_ticks = 0u;
        return;
    }
    if (rd_mem(pid, audio_mgr + 0x840u, &count, 4u) != 0 ||
        rd_mem(pid, audio_mgr + 0x964u, &wheel, 4u) != 0) {
        return;
    }
    if (count < 141u || count > 255u || (wheel != 22u && wheel != 23u) || wheel >= count) {
        g_radio_stable_ticks = 0u;
        return;
    }
    if (++g_radio_stable_ticks < 6u)
        return;

    memset(list, 0, sizeof(list));
    if (rd_mem(pid, audio_mgr + 0x40u, list, count * 8u) != 0)
        return;

    for (i = 0u; i < count; i++) {
        uint64_t a = 0ull;
        uint32_t h = 0u, o = 0u;
        if (!list[i] || rd_mem(pid, list[i] + 0x368u, &a, 8u) != 0 || !a) continue;
        if (rd_mem(pid, a + 0x08u, &h, 4u) != 0) continue;
        if (i < wheel && h != CP_RI_HASH && rd_mem(pid, a + 0x0cu, &o, 4u) == 0) {
            if (o > max_ord && o < 1000000u) max_ord = o;
        }
        if (h == CP_RI_HASH) {
            st = list[i];
            as = a;
            st_idx = i;
        }
    }

    if (!st || !as)
        return;

    if (rd_mem(pid, as + 0x01u, &fl, 4u) != 0 ||
        rd_mem(pid, as + 0x0cu, &ord, 4u) != 0) {
        return;
    }

    nfl  = fl & ~0x30u;
    nord = (ord <= max_ord) ? (max_ord + 1000u) : ord;

    if (nfl != fl && wr_mem(pid, as + 0x01u, &nfl, 4u) != 0)
        return;
    if (nord != ord && wr_mem(pid, as + 0x0cu, &nord, 4u) != 0)
        return;

    /* Remove mono submix radio effect (0x0020283c -> 0xffffffff) so Custom plays true stereo */
    if (rd_mem(pid, as + 0x2cu, &fx, 4u) == 0 && fx == CP_RI_FX_REF) {
        uint32_t nofx = 0xffffffffu;
        wr_mem(pid, as + 0x2cu, &nofx, 4u);
    }

    /* Borrow a valid wheel icon from non-wheel hidden donor station 0x914c61b6 (The Vault) */
    if (rd_mem(pid, audio_mgr + 0x08u, &tab, 8u) == 0 &&
        rd_mem(pid, audio_mgr + 0x10u, &tab_cnt, 2u) == 0 &&
        tab && tab_cnt > 0u && tab_cnt <= 64u) {
        uint16_t ti;
        for (ti = 0u; ti < tab_cnt; ti++) {
            uint32_t h = 0u;
            if (rd_mem(pid, tab + (uint64_t)ti * 0x18ull, &h, 4u) != 0) continue;
            if (h == CP_RI_HASH) ci = (int)ti;
            else if (h == CP_RI_ICON_DONOR)
                rd_mem(pid, tab + (uint64_t)ti * 0x18ull + 8ull, &dk, 8u);
        }
        for (i = 0u; dk && i < wheel; i++) {
            uint64_t a = 0ull;
            uint32_t h = 0u;
            if (list[i] && rd_mem(pid, list[i] + 0x368u, &a, 8u) == 0 && a &&
                rd_mem(pid, a + 0x08u, &h, 4u) == 0 && h == CP_RI_ICON_DONOR) {
                dk = 0ull;
            }
        }
        if (ci >= 0 && dk) {
            uint64_t cur_ik = 0ull;
            if (rd_mem(pid, tab + (uint64_t)ci * 0x18ull + 8ull, &cur_ik, 8u) == 0 && cur_ik != dk)
                wr_mem(pid, tab + (uint64_t)ci * 0x18ull + 8ull, &dk, 8u);
        }
    }

    if (st_idx >= wheel || nfl != fl) {
        uint8_t one = 1u;
        if (wr_mem(pid, audio_mgr + 0x978u, &one, 1u) != 0)
            return;
    }

    g_ri_st = st;
    g_radio_station_added = 1;
    g_radio_last_mgr = audio_mgr;
    logmsg("OK", "Radio: hidden station 0xfd094486 unlocked onto wheel (idx=%u/%u wheel=%u st=0x%llx asset=0x%llx flags=0x%x->0x%x ord=%u->%u)",
           st_idx, count, wheel, (unsigned long long)st, (unsigned long long)as, fl, nfl, ord, nord);
}

static void cp_radio_blank_song_tick(uint32_t pid, uint64_t base) {
    uint64_t cur_st = 0ull;
    uint8_t site[7];

    if (!g_ri_st) return;

    if (rd_mem(pid, base + CP_RI_BLANK_ST_RVA, &cur_st, 8u) == 0 && cur_st != g_ri_st)
        wr_mem(pid, base + CP_RI_BLANK_ST_RVA, &g_ri_st, 8u);

    if (g_ri_blank_done) return;
    if (rd_mem(pid, base + CP_RI_NOTRACK_SITE, site, 7u) != 0) return;

    if (memcmp(site, cp_ri_blank_jmp, 7u) == 0) {
        g_ri_blank_done = 1;
        return;
    }
    if (memcmp(site, custom_radio_lines_9_patch, 7u) == 0) {
        if (wr_mem(pid, base + CP_RI_NOTRACK_SITE, cp_ri_blank_jmp, 7u) == 0)
            g_ri_blank_done = 1;
    }
}

static void cp_radio_label_tick(uint32_t pid, uint64_t base, uint64_t audio_mgr) {
    /* 13-byte safe deleting destructor stub @ 0x0e810080:
     *   mov qword ptr [rdi + 8], 0
     *   jmp 0x08bcdbb0 */
    static const uint8_t dtor_stub[13] = {
        0x48, 0xc7, 0x47, 0x08, 0x00, 0x00, 0x00, 0x00,
        0xe9, 0x23, 0xdb, 0x3b, 0xfa
    };
    static const char orig_name[] = "Thrillbilly Mud Club Radio";
    static const char cap_name[]  = "Custom\0illy Mud Club Radio";

    uint64_t stock_vt = base + CP_TEXT_VT_RVA;
    uint64_t my_vt    = base + CP_MY_VT_PTR_RVA;
    uint64_t buf_a    = base + CP_RI_LBL_A_RVA;
    uint64_t buf_b    = base + CP_RI_LBL_B_RVA;
    uint32_t hits     = 0u;
    uint64_t obj      = 0ull, vt = 0ull, str_ptr = 0ull;
    int is_ours;
    uint8_t radio_on  = 0u;
    char song[128];
    char want[128];

    if (!g_lbl_vt_ready) {
        uint8_t vt_copy[96];
        uint8_t chk[13];
        if (rd_mem(pid, base + CP_TEXT_VT_SRC_RVA, vt_copy, sizeof(vt_copy)) == 0 &&
            buf_rd64(vt_copy + 0x20u) == (base + 0x08bcdba0ull)) {
            buf_wr64(vt_copy + 0x20u, base + CP_TEXT_DTOR0_NOP);   /* slot 0: ~CTextEntry no-op */
            buf_wr64(vt_copy + 0x28u, base + CP_MY_DTOR_STUB_RVA); /* slot 1: clear str, free(this) */
            buf_wr64(vt_copy + 0x30u, base + CP_TEXT_GETSTR_RVA);  /* slot 2: stock GetString (bypass TR dict) */
            if (wr_mem(pid, base + CP_MY_DTOR_STUB_RVA, dtor_stub, sizeof(dtor_stub)) == 0 &&
                wr_mem(pid, base + CP_MY_VT_COPY_RVA, vt_copy, sizeof(vt_copy)) == 0 &&
                rd_mem(pid, base + CP_MY_DTOR_STUB_RVA, chk, sizeof(chk)) == 0 &&
                memcmp(chk, dtor_stub, sizeof(dtor_stub)) == 0) {
                g_lbl_vt_ready = 1;
            }
        }
    }

    rd_mem(pid, base + CP_RADIO_CAP_BSS_RVA + 8u, &hits, 4u);
    rd_mem(pid, base + CP_RADIO_CAP_BSS_RVA, &obj, 8u);

    /* Pre-fill deterministic heap slot 0x80616726D10 if valid so even the very first wheel open shows "Custom" */
    if ((!hits || !obj) && !g_lbl_probed) {
        uint64_t cand = 0x80616726D10ull;
        uint64_t cvt = 0ull, cstr = 0ull;
        char tail[20];
        g_lbl_probed = 1;
        memset(tail, 0, sizeof(tail));
        if (rd_mem(pid, cand, &cvt, 8u) == 0 && cvt == stock_vt &&
            rd_mem(pid, cand + 8ull, &cstr, 8u) == 0 && cstr &&
            rd_mem(pid, cstr + 7ull, tail, 19u) == 0 &&
            memcmp(tail, "illy Mud Club Radio", 19u) == 0) {
            uint32_t one = 1u;
            wr_mem(pid, base + CP_RADIO_CAP_BSS_RVA, &cand, 8u);
            wr_mem(pid, base + CP_RADIO_CAP_BSS_RVA + 8u, &one, 4u);
            obj = cand;
            hits = 1u;
        }
    }

    if (!obj) return;
    if (rd_mem(pid, obj, &vt, 8u) != 0 || (vt != stock_vt && vt != my_vt)) return;
    if (rd_mem(pid, obj + 8ull, &str_ptr, 8u) != 0 || !str_ptr) return;

    is_ours = (str_ptr == buf_a || str_ptr == buf_b);
    if (!is_ours) {
        char cur_txt[32];
        memset(cur_txt, 0, sizeof(cur_txt));
        if (rd_mem(pid, str_ptr, cur_txt, 26u) != 0) return;
        if (memcmp(cur_txt, orig_name, 26u) != 0 &&
            memcmp(cur_txt, cap_name, 26u) != 0) {
            return;
        }
    }

    if (audio_mgr)
        rd_mem(pid, audio_mgr + 0x1008u, &radio_on, 1u);
    memset(song, 0, sizeof(song));
    rd_mem(pid, base + CP_RI_STG_RVA, song, sizeof(song) - 1u);
    song[sizeof(song) - 1u] = '\0';

    if (radio_on == 1u && song[0] != '\0') {
        int has_nl = (strstr(song, "~n~") != NULL);
        size_t max_song = has_nl ? 118u : 109u;
        size_t slen = strlen(song);
        if (slen > max_song) {
            slen = max_song;
            while (slen > 0u && ((unsigned char)song[slen] & 0xC0u) == 0x80u) slen--;
            while (slen > 0u && song[slen - 1u] == '~') slen--;
            song[slen] = '\0';
        }
        snprintf(want, sizeof(want), has_nl ? "%s" : "Custom~n~%s", song);
    } else {
        snprintf(want, sizeof(want), "Custom");
    }

    if (is_ours && vt == (g_lbl_vt_ready ? my_vt : stock_vt) && strcmp(want, g_lbl_last) == 0)
        return;

    {
        uint64_t dst_buf = (str_ptr == buf_a) ? buf_b : buf_a;
        size_t wlen = strlen(want) + 1u;
        if (wr_mem(pid, dst_buf, want, (uint32_t)wlen) != 0)
            return;
        if (wr_mem(pid, obj + 8ull, &dst_buf, 8u) != 0)
            return;
        if (is_ours)
            wr_mem(pid, str_ptr, want, (uint32_t)wlen);
        if (g_lbl_vt_ready && vt != my_vt)
            wr_mem(pid, obj, &my_vt, 8u);
        snprintf(g_lbl_last, sizeof(g_lbl_last), "%s", want);
        if (!g_lbl_bound_logged) {
            g_lbl_bound_logged = 1;
            logmsg("OK", "Radio: wheel label bound (obj=0x%llx vt=0x%llx text=\"%s\")",
                   (unsigned long long)obj, (unsigned long long)(g_lbl_vt_ready ? my_vt : vt), want);
        }
    }
}

static void radio_runtime_init_and_tick(uint32_t pid, uint64_t base, const struct cp_config *cfg) {
    uint64_t audio_mgr = 0ull;
    uint32_t ver = 0u;

    if (!cfg->custom_radio) return;

    if (!cp_radio_inject_install(pid, base))
        return;

    /* Re-apply IRAD state if game cleared .bss */
    if (rd_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x2cu, &ver, 4u) == 0 && ver != CP_RI_MAGIC)
        cp_radio_write_state(pid, base);

    if (rd_mem(pid, base + 0x0dcec6c0u, &audio_mgr, 8u) != 0 || !audio_mgr)
        return;

    if (audio_mgr != g_radio_last_mgr) {
        g_radio_last_mgr = audio_mgr;
        g_radio_station_added = 0;
        g_radio_stable_ticks = 0u;
        g_radio_recheck_ticks = 0u;
        g_ri_st = 0ull;
        g_ri_target = 0xFFFFu;
    }

    if (!g_radio_station_added) {
        cp_radio_unlock_hidden_station(pid, base, audio_mgr);
    } else if (++g_radio_recheck_ticks >= 10u) {
        uint32_t cur_wheel = 0u;
        g_radio_recheck_ticks = 0u;
        if (rd_mem(pid, audio_mgr + 0x964u, &cur_wheel, 4u) == 0 && cur_wheel == 22u) {
            g_radio_station_added = 0;
            g_radio_stable_ticks = 6u;
            cp_radio_unlock_hidden_station(pid, base, audio_mgr);
        }
    }

    cp_radio_blank_song_tick(pid, base);
    cp_radio_label_tick(pid, base, audio_mgr);

    if (g_ri_st) {
        uint16_t sid = 0xFFFFu;
        uint64_t ring_va = 0ull;

        if (rd_mem(pid, g_ri_st + 0x08u, &sid, 2u) == 0 && sid != 0xFFFFu && (uint32_t)sid != g_ri_target) {
            g_ri_target = (uint32_t)sid;
            wr_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x18u, &g_ri_target, 4u);
            logmsg("OK", "Radio: wave target sound_id=%u (station=0x%llx)",
                   g_ri_target, (unsigned long long)g_ri_st);
        }

        if (!g_ri_ring_logged &&
            rd_mem(pid, base + CP_RADIO_ST_BSS_RVA + 0x08u, &ring_va, 8u) == 0 &&
            ring_va != 0ull) {
            g_ri_ring_logged = 1;
            logmsg("OK", "Radio: wave ring buffer allocated at 0x%llx (target=%u)",
                   (unsigned long long)ring_va, g_ri_target);
        }

        /* In wave-player inject mode, keep vi-radio.elf feeding the ring buffer; GTA VI's radio engine
         * naturally routes/mutes audio only when tuned to Custom inside/near a vehicle! */
        if (g_radio_playing != 1) {
            send_radio_udp(9112u, "resume");
            g_radio_playing = 1;
        }

        /* Read-only DualSense shortcut: L3 + D-pad Right = next song, L3 + D-pad Left = prev song */
        {
            uint32_t held = 0u;
            if (rd_mem(pid, base + CP_PAD0_HELD_RVA, &held, 4u) == 0) {
                int nx = ((held & 0x2200u) == 0x2200u);
                int pv = ((held & 0x8200u) == 0x8200u);
                int was_nx = ((g_pad_last_held & 0x2200u) == 0x2200u);
                int was_pv = ((g_pad_last_held & 0x8200u) == 0x8200u);
                if (nx && !was_nx) send_radio_udp(9112u, "next");
                if (pv && !was_pv) send_radio_udp(9112u, "prev");
                g_pad_last_held = held;
            }
        }
    }
}

/* ---------------- Color Filters (11 Presets + Custom Modifiers) ---------------- */

static void cf_resolve_all(uint32_t pid, uint64_t base) {
    uint64_t arr_ptr = 0ull, host_arr_ptr = 0ull;
    uint16_t cnt = 0u, host_cnt = 0u;
    uint32_t i;

    memset(g_cf_idx, -1, sizeof(g_cf_idx));
    g_cf_hobj = 0ull;
    g_cf_host = -1;

    if (rd_mem(pid, base + 0x0d797188u, &arr_ptr, 8u) || !arr_ptr ||
        rd_mem(pid, base + 0x0d797190u, &cnt, 2u) || !cnt) {
        return;
    }

    /* Binary search game's sorted (hash, ptr) pairs (16B per entry) */
    for (i = 1u; i < 12u; i++) {
        uint32_t lo, hi, mid;
        if (cp_cf_presets[i].is_custom) continue;
        lo = 0u; hi = (uint32_t)cnt;
        while (lo < hi) {
            uint32_t h = 0u;
            mid = lo + ((hi - lo) >> 1);
            if (rd_mem(pid, arr_ptr + (uint64_t)mid * 16ull, &h, 4u)) { lo = hi; break; }
            if (h < cp_cf_presets[i].hash) lo = mid + 1u;
            else hi = mid;
        }
        if (lo < (uint32_t)cnt) {
            uint32_t h = 0u;
            if (rd_mem(pid, arr_ptr + (uint64_t)lo * 16ull, &h, 4u) == 0 && h == cp_cf_presets[i].hash)
                g_cf_idx[i] = (int32_t)lo;
        }
    }

    /* Find an empty/reusable modifier object slot for custom presets (Mexico, Bleach, Cold Blue, Matrix) */
    if (rd_mem(pid, base + 0x0d797170u, &host_arr_ptr, 8u) == 0 && host_arr_ptr &&
        rd_mem(pid, base + 0x0d797178u, &host_cnt, 2u) == 0 && host_cnt) {
        uint16_t limit = (host_cnt > 256u) ? 256u : host_cnt;
        uint16_t k;
        for (k = 0u; k < limit; k++) {
            uint64_t obj = 0ull;
            uint8_t head[0x50];
            if (rd_mem(pid, host_arr_ptr + (uint64_t)k * 8ull, &obj, 8u) || !obj) continue;
            if (rd_mem(pid, obj, head, sizeof(head))) continue;
            {
                uint32_t f04, f20, f48;
                uint64_t f08, f28;
                memcpy(&f04, head + 0x04, 4);
                memcpy(&f08, head + 0x08, 8);
                memcpy(&f20, head + 0x20, 4);
                memcpy(&f28, head + 0x28, 8);
                memcpy(&f48, head + 0x48, 4);
                if (f20 == 0u && f28 == 0ull && f48 == 0u &&
                    (f08 == (base + CP_CF_OBJ_RVA) ||
                     f08 == (base + 0x0e7c7c00ull) ||
                     (f04 == 0u && f08 == (obj + 0x10ull)))) {
                    g_cf_hobj = obj;
                    g_cf_host = (int32_t)k;
                    break;
                }
            }
        }
    }

    g_cf_resolved = 1;
    logmsg("OK", "ColorFilter resolved (native_cnt=%u host_idx=%d)", cnt, g_cf_host);
}

static void cp_color_filter_tick(uint32_t pid, uint64_t base, uint32_t cf_id, uint32_t cf_str) {
    int32_t target_idx = -1;
    float fstr;
    uint8_t en = 0u;

    if (cf_id >= 12u) cf_id = 0u;
    if (cf_str > 10u) cf_str = 10u;

    if (cf_id == 0u && g_cf_last_id == 0xFFFFFFFFu) {
        g_cf_last_id = 0u;
        g_cf_last_str = cf_str;
        return;
    }

    if (!g_cf_resolved && cf_id > 0u)
        cf_resolve_all(pid, base);

    if (cf_id == g_cf_last_id && cf_str == g_cf_last_str)
        return;

    if (cf_id == 0u) {
        int32_t neg = -1;
        float zf = 0.0f;
        uint8_t off = 0u;
        wr_mem(pid, base + 0x0d79c5acu, &off, 1u);
        wr_mem(pid, base + 0x0d79c5a4u, &neg, 4u);
        wr_mem(pid, base + 0x0d79c5a8u, &zf, 4u);
        g_cf_last_id = 0u;
        g_cf_last_str = cf_str;
        logmsg("OK", "patch=color_filter id=0(Off) status=APPLIED");
        return;
    }

    if (cp_cf_presets[cf_id].is_custom) {
        if (g_cf_host < 0 || !g_cf_hobj || !cp_cf_presets[cf_id].vars || !g_own_ready)
            return;
        {
            uint32_t zero = 0u, tp = 0x15u, prio = 5000u;
            uint32_t cnt = cp_cf_presets[cf_id].var_cnt;
            uint64_t vbuf_va = base + CP_CF_OBJ_RVA;
            wr_mem(pid, g_cf_hobj + 4ull, &zero, 4u);
            wr_mem(pid, vbuf_va, cp_cf_presets[cf_id].vars, cnt * (uint32_t)sizeof(struct cp_cf_var));
            wr_mem(pid, g_cf_hobj + 8ull, &vbuf_va, 8u);
            wr_mem(pid, g_cf_hobj + 0ull, &tp, 4u);
            wr_mem(pid, g_cf_hobj + 0x50ull, &prio, 4u);
            wr_mem(pid, g_cf_hobj + 4ull, &cnt, 4u);
            target_idx = g_cf_host;
        }
    } else {
        target_idx = g_cf_idx[cf_id];
        if (target_idx < 0) return;
    }

    {
        uint32_t raw_str = (cf_str > 0u) ? cf_str : cp_cf_presets[cf_id].def_str;
        fstr = (float)raw_str / 10.0f;
        en = 1u;
    }
    if (wr_mem(pid, base + 0x0d79c5a4u, &target_idx, 4u) == 0 &&
        wr_mem(pid, base + 0x0d79c5a8u, &fstr, 4u) == 0 &&
        wr_mem(pid, base + 0x0d79c5acu, &en, 1u) == 0) {
        g_cf_last_id = cf_id;
        g_cf_last_str = cf_str;
        logmsg("OK", "patch=color_filter id=%u(%s) str=%u idx=%d status=APPLIED",
               cf_id, cp_cf_presets[cf_id].name, cf_str, target_idx);
    }
}

/* ---------------- Wanted Level Control (v1.2.1, own_block 0x0e812000) ---------------- */

static void cp_wanted_sync_flags(uint32_t pid, uint64_t base, const struct cp_config *cfg) {
    uint8_t nw;
    if (!g_wanted_installed || !pid || !base || !cfg) return;
    nw = cfg->never_wanted ? 1u : 0u;
    if ((int)nw != g_wanted_last_nw) {
        if (nw) {
            uint8_t z2[2] = { 0u, 0u };
            wr_mem(pid, base + CP_WANTED_DATA_RVA + CP_WANTED_OFF_INC, z2, 2u);
        }
        if (wr_mem(pid, base + CP_WANTED_DATA_RVA + CP_WANTED_OFF_NEVER, &nw, 1u) == 0) {
            g_wanted_last_nw = (int)nw;
            logmsg("INFO", "Wanted: never_wanted flag synced -> %u", (unsigned)nw);
        }
    }
}

int cp_wanted_ensure_installed(uint32_t pid, uint64_t base, const struct cp_config *cfg) {
    uint8_t cur_hook[CP_WANTED_HOOK_LEN];
    uint8_t chk_cave[32];
    uint8_t chk_hook[CP_WANTED_HOOK_LEN];
    uint8_t data_z[CP_WANTED_DATA_SIZE];

    if (!pid || !base || !cfg) return 0;
    if (g_wanted_installed) {
        cp_wanted_sync_flags(pid, base, cfg);
        return 1;
    }

    if (cp_is_profix_stub_got(CP_WANTED_HOOK_RVA) ||
        cp_is_cave_blacklisted(CP_WANTED_HOOK_RVA, CP_WANTED_HOOK_LEN) ||
        cp_is_cave_blacklisted(CP_WANTED_CAVE_RVA, CP_WANTED_CAVE_LEN)) {
        logmsg("WARN", "Wanted: blacklisted range guard triggered; skipped");
        return 0;
    }

    if (rd_mem(pid, base + CP_WANTED_HOOK_RVA, cur_hook, sizeof(cur_hook)) != 0) {
        logmsg("WARN", "Wanted: read_err at hook 0x%08x; skipped", CP_WANTED_HOOK_RVA);
        return 0;
    }

    if (memcmp(cur_hook, cp_wanted_hook_patch, sizeof(cur_hook)) == 0) {
        if (rd_mem(pid, base + CP_WANTED_CAVE_RVA, chk_cave, sizeof(chk_cave)) == 0 &&
            memcmp(chk_cave, cp_wanted_cave_bytes, sizeof(chk_cave)) == 0) {
            g_wanted_installed = 1;
            g_wanted_last_nw = -1;
            cp_wanted_sync_flags(pid, base, cfg);
            logmsg("OK", "Wanted: master hook already active at RVA=0x%08x -> cave=0x%08x",
                   CP_WANTED_HOOK_RVA, CP_WANTED_CAVE_RVA);
            return 1;
        }
        logmsg("WARN", "Wanted: hook already patched with foreign cave; skipped");
        return 0;
    }

    if (memcmp(cur_hook, cp_wanted_hook_orig, sizeof(cur_hook)) != 0) {
        logmsg("WARN", "Wanted: stock_check=MISMATCH at RVA=0x%08x; skipped", CP_WANTED_HOOK_RVA);
        return 0;
    }

    memset(data_z, 0, sizeof(data_z));
    data_z[CP_WANTED_OFF_NEVER] = cfg->never_wanted ? 1u : 0u;

    if (wr_mem(pid, base + CP_WANTED_DATA_RVA, data_z, sizeof(data_z)) != 0 ||
        wr_mem(pid, base + CP_WANTED_CAVE_RVA, cp_wanted_cave_bytes, sizeof(cp_wanted_cave_bytes)) != 0 ||
        rd_mem(pid, base + CP_WANTED_CAVE_RVA, chk_cave, sizeof(chk_cave)) != 0 ||
        memcmp(chk_cave, cp_wanted_cave_bytes, sizeof(chk_cave)) != 0) {
        logmsg("ERR", "Wanted: cave write/verify failed at 0x%08x", CP_WANTED_CAVE_RVA);
        return 0;
    }

    if (wr_mem(pid, base + CP_WANTED_HOOK_RVA, cp_wanted_hook_patch, sizeof(cp_wanted_hook_patch)) != 0 ||
        rd_mem(pid, base + CP_WANTED_HOOK_RVA, chk_hook, sizeof(chk_hook)) != 0 ||
        memcmp(chk_hook, cp_wanted_hook_patch, sizeof(cp_wanted_hook_patch)) != 0) {
        logmsg("ERR", "Wanted: hook write/verify failed at 0x%08x", CP_WANTED_HOOK_RVA);
        return 0;
    }

    g_wanted_installed = 1;
    g_wanted_last_nw = cfg->never_wanted ? 1 : 0;
    logmsg("OK", "Wanted: master cave installed (hook=0x%08x cave=0x%08x..0x%08x data=0x%08x nw=%d)",
           CP_WANTED_HOOK_RVA, CP_WANTED_CAVE_RVA, CP_WANTED_CAVE_RVA + CP_WANTED_CAVE_LEN,
           CP_WANTED_DATA_RVA, g_wanted_last_nw);
    return 1;
}

static void cp_wanted_tick(uint32_t pid, uint64_t base, const struct cp_config *cfg, int own_ready) {
    int eff_nw, eff_inc, eff_dec;
    uint32_t held = 0u;

    if (!own_ready || !pid || !base || !cfg) return;

    eff_nw  = cfg->never_wanted ? 1 : 0;
    eff_inc = (!eff_nw && cfg->wanted_increase) ? 1 : 0;
    eff_dec = (!eff_nw && cfg->wanted_decrease) ? 1 : 0;

    if ((eff_nw || eff_inc || eff_dec) && !g_wanted_installed) {
        if (!cp_wanted_ensure_installed(pid, base, cfg))
            return;
    }
    if (!g_wanted_installed) return;

    cp_wanted_sync_flags(pid, base, cfg);

    if (eff_nw || (!eff_inc && !eff_dec))
        return;

    /* Read-only DualSense shortcuts:
     *   L3 + D-pad Up   (0x1200) -> +1 wanted star (up to 5)
     *   L3 + D-pad Down (0x4200) -> -1 wanted star (down to 0) */
    if (rd_mem(pid, base + CP_PAD0_HELD_RVA, &held, 4u) == 0) {
        int want_up   = ((held & 0x1200u) == 0x1200u);
        int want_down = ((held & 0x4200u) == 0x4200u);
        int was_up    = ((g_wanted_pad_last & 0x1200u) == 0x1200u);
        int was_down  = ((g_wanted_pad_last & 0x4200u) == 0x4200u);
        unsigned long now = elapsed_ms();

        if (((want_up && !was_up && eff_inc) || (want_down && !was_down && eff_dec)) &&
            (g_wanted_last_fire_ms == 0ul || (now - g_wanted_last_fire_ms) >= 600ul)) {
            uint64_t ped = 0ull;
            if (rd_mem(pid, base + CP_WANTED_PLAYER_PTR_RVA, &ped, 8u) == 0 && ped != 0ull) {
                uint8_t one = 1u;
                if (want_up && !was_up && eff_inc) {
                    if (wr_mem(pid, base + CP_WANTED_DATA_RVA + CP_WANTED_OFF_INC, &one, 1u) == 0) {
                        g_wanted_last_fire_ms = now;
                        logmsg("INFO", "Wanted: queued +1 star (L3 + D-pad Up)");
                    }
                } else if (want_down && !was_down && eff_dec) {
                    if (wr_mem(pid, base + CP_WANTED_DATA_RVA + CP_WANTED_OFF_DEC, &one, 1u) == 0) {
                        g_wanted_last_fire_ms = now;
                        logmsg("INFO", "Wanted: queued -1 star (L3 + D-pad Down)");
                    }
                }
            }
        }
        g_wanted_pad_last = held;
    }
}

/* ---------------- Sync Runtime Parameters (.bss & own_block) ---------------- */

void cp_runtime_sync_params(uint32_t pid, uint64_t base, const struct cp_config *cfg, int own_ready) {
    uint8_t f_uw, f_fov, f_rad, f_ulk;
    uint32_t fov_v;

    if (!pid || !base || !cfg) return;

    f_uw  = cfg->ultrawide_32_9 ? 2u : (cfg->ultrawide_21_9 ? 1u : 0u);
    f_fov = (cfg->fov_pct > 0u && cfg->fov_pct != 100u) ? 1u : 0u;
    f_rad = cfg->custom_radio ? 1u : 0u;
    f_ulk = cfg->unlock_hidden ? 1u : 0u;

    wr_mem(pid, base + CP_BSS_FLAG_UW_RVA, &f_uw, 1u);
    wr_mem(pid, base + CP_BSS_FLAG_FOV_RVA, &f_fov, 1u);
    wr_mem(pid, base + CP_BSS_FLAG_RADIO_RVA, &f_rad, 1u);
    wr_mem(pid, base + CP_BSS_FLAG_UNLOCK_RVA, &f_ulk, 1u);

    fov_v = (cfg->fov_pct > 0u) ? cfg->fov_pct : 100u;
    wr_mem(pid, base + CP_FOV_BSS_3RD_RVA, &fov_v, 4u);
    wr_mem(pid, base + CP_FOV_BSS_1ST_RVA, &fov_v, 4u);

    if (own_ready && cfg->dismemberment) {
        float ch = (float)cfg->dismemberment_chance / 100.0f;
        wr_mem(pid, base + CP_DISM_FLOAT_RVA, &ch, 4u);
    }

    if (own_ready && g_wanted_installed)
        cp_wanted_sync_flags(pid, base, cfg);
}

void cp_runtime_tick(uint32_t pid, uint64_t base, const struct cp_config *cfg, int own_ready) {
    if (!pid || !base || !cfg) return;

    if (g_cfg_dirty) {
        g_cfg_dirty = 0;
        cp_runtime_sync_params(pid, base, cfg, own_ready);
        if (cfg->custom_radio)
            cp_radio_prepare_player(cfg);
    }

    if (own_ready && cfg->custom_radio)
        radio_runtime_init_and_tick(pid, base, cfg);

    cp_color_filter_tick(pid, base, cfg->color_filter, cfg->color_filter_strength);
    cp_wanted_tick(pid, base, cfg, own_ready);
}
