/* vt_thread.c -- runs HSgod's GTAVI Unlock FPS v1.21 (vt/gtavi-unlockfps.c, unmodified upstream
 * tag v1.21, commit fd6394e, plus one hook line) as a thread of CustomPatch, so one ELF does both.
 * Its settings come from the vt_* keys in /data/gtavi_custom/config.txt (Web UI); they are written
 * to its own /data/gtavi-unlockfps/fps.txt, which it reloads at every GTA VI launch.
 * One line was added upstream: VT_SESSION_DONE(pid) after a launch is fully handled, so CustomPatch
 * can wait for it before patching (both writing while ViceTuner holds the game frozen broke patches).
 * close_fix is always 0 here: CustomPatch's close_fix patches the same site (0x065742c0). */
#include <stdatomic.h>
#include <stdint.h>

static _Atomic uint32_t g_vt_done_pid;
#define VT_SESSION_DONE(p) atomic_store(&g_vt_done_pid, (uint32_t)(p))

#define main vt_unlockfps_main
#include "gtavi-unlockfps.c"
#undef main

#include "vt_thread.h"
#include <pthread.h>

uint32_t cp_vt_done_pid(void) {
    return atomic_load(&g_vt_done_pid);
}

void cp_vt_write_conf(const struct cp_config *cfg) {
    char hz[8];
    FILE *f;
    mkdir("/data/gtavi-unlockfps", 0777);
    f = fopen("/data/gtavi-unlockfps/fps.txt.tmp", "w");
    if (!f) return;
    if (cfg->vt_refresh_hz == 0u) snprintf(hz, sizeof(hz), "auto");
    else snprintf(hz, sizeof(hz), "%u", cfg->vt_refresh_hz);
    fprintf(f,
            "# Written by GTAVI CustomPatch from the vt_* keys in /data/gtavi_custom/config.txt.\n"
            "fps=%u\nres_pct=%u\nrefresh_hz=%s\npro_rt_half=%u\npro_highres=%u\npro_taa2u=%u\n"
            "low_bvh=%u\nlow_shadows=%u\nlow_reflections=%u\nclose_fix=0\ndaemon=1\n",
            cfg->vt_fps, cfg->vt_res_pct, hz, cfg->vt_pro_rt_half, cfg->vt_pro_highres,
            cfg->vt_pro_taa2u, cfg->vt_low_bvh, cfg->vt_low_shadows, cfg->vt_low_reflections);
    fclose(f);
    rename("/data/gtavi-unlockfps/fps.txt.tmp", "/data/gtavi-unlockfps/fps.txt");
}

static void *vt_thread_main(void *arg) {
    (void)arg;
    vt_unlockfps_main();
    return NULL;
}

int cp_vt_start(void) {
    pthread_t th;
    pthread_attr_t at;
    int rc;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 2u << 20);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    rc = pthread_create(&th, &at, vt_thread_main, NULL);
    pthread_attr_destroy(&at);
    return rc;
}
