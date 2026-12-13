/* hz120.c -- see hz120.h. Only install_force120hz(), wait_force120hz_result(), the refresh_hz_120
 * flip-rate sites and update_live_globals() of v1.21 are used; its main loop is never started.
 * Log: /data/gtavi_custom/gtavi-unlockfps.log */
#define LOG_DIR "/data/gtavi_custom"
#define main vt_unused_main
#include "gtavi-unlockfps.c"
#undef main

#include "hz120.h"
#include <pthread.h>
#include <stdatomic.h>

static _Atomic int g_busy;
static uint32_t g_pid;
static uint64_t g_base;

static void *hz120_thread(void *arg) {
    static struct patch_bundle b;
    int frozen = 0, already = 0, hz_alr = 0, hooked;
    uint32_t st = 0;
    (void)arg;

    if (!g_log) log_open();
    g_target_fps = 120u;
    g_refresh_hz = REFRESH_HZ_120;
    g_res_pct = 0u;               /* resolution is CustomPatch's res_1080p / PSSR */
    g_close_fix = 0u;             /* CustomPatch has its own close_fix */
    build_patches(&b);

    if (!kill((pid_t)g_pid, SIGSTOP)) frozen = 1;
    hooked = install_force120hz(g_pid, g_base, &frozen, &already);
    update_live_globals(g_pid, g_base);
    if (frozen && kill((pid_t)g_pid, SIGCONT))
        logmsg("WARN", "SIGCONT to pid %u failed", g_pid);

    if (hooked) {
        st = wait_force120hz_result(g_pid, g_base);
        if (st == 1u) {
            logmsg("OK", "force120hz: HDMI 120 Hz active; applying 120 Hz flip-rate dividers");
            if (apply_site_group(g_pid, g_base, b.hz, 6, "refresh_hz_120", &hz_alr))
                trigger_fliprate_recalc(g_pid, g_base);
        } else if (st == 2u) {
            logmsg("INFO", "force120hz: display does not support 120 Hz; staying at 60 Hz");
        } else {
            logmsg("WARN", "force120hz: timed out waiting for sceVideoOutOpen; staying at 60 Hz");
        }
    } else {
        logmsg("WARN", "force120hz: hook not installed (start the ELF before GTA VI)");
    }
    atomic_store(&g_busy, 0);
    return NULL;
}

int cp_hz120_start(uint32_t pid, uint64_t base) {
    pthread_t th;
    pthread_attr_t at;
    int rc;
    g_pid = pid;
    g_base = base;
    atomic_store(&g_busy, 1);
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1u << 20);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    rc = pthread_create(&th, &at, hz120_thread, NULL);
    pthread_attr_destroy(&at);
    if (rc) atomic_store(&g_busy, 0);
    return rc;
}

int cp_hz120_busy(void) {
    return atomic_load(&g_busy);
}
