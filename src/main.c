/* main.c -- GTAVI CustomPatch lightweight standalone PS5 daemon.
 *
 * Design rules:
 *   - Dedicated LOCK_PORT 47971 UDP + Web UI port 47972 TCP (never touches 47961/47261/47991/8099 -> v9-Clean fonts safe).
 *   - ZERO SIGSTOP/SIGCONT, ZERO Web UI/FrameGen/LFC/ReShade/FPS/Resolution patches in game eboot.
 *   - Reloads /data/gtavi_custom/config.txt on every PPSA38500 launch.
 *   - Single-shot patcher (sky_fix uses immutable .rodata @ 0x09c88ea0, zero watchdog) & close_fix. */
#define _DEFAULT_SOURCE
#include "core/ps5_sys.h"
#include "core/proc_io.h"
#include "patch/cp_offsets.h"
#include "patch/cp_config.h"
#include "patch/cp_patches.h"
#include "patch/cp_runtime.h"
#include "patch/cp_watersun.h"
#include "vt/vt_thread.h"
#include "web/cp_web.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef CP_APP_VERSION
#define CP_APP_VERSION CP_VERSION
#endif

static volatile sig_atomic_t g_running = 1;

static void on_sig(int sig) {
    (void)sig;
    g_running = 0;
}

static uint32_t find_gtavi(void) {
    struct eboot_proc procs[MAX_EBOOTS];
    unsigned count = 0, i;
    if (list_eboot_procs(procs, &count) != 0)
        return 0u;
    for (i = 0; i < count; i++) {
        if (strcmp(procs[i].titleid, CP_TARGET_TITLE) == 0)
            return procs[i].pid;
    }
    return 0u;
}

int main(void) {
    struct cp_config cfg;
    struct cp_web_runtime web_rt;
    uint32_t active_pid = 0u;
    uint64_t active_base = 0ull;
    int patches_done = 0;
    int own_done = 0;
    int replaced = 0;
    unsigned long last_scan_ms = 0ul;
    unsigned long last_own_try_ms = 0ul;
    unsigned long attach_ms = 0ul;
    int vt_running = 0;

    web_rt.active_pid = 0u;
    web_rt.active_base = 0ull;

    ps5_sys_init_clock();
    ps5_log_open(CP_DATA_DIR, CP_LOG_PATH);

    signal(SIGTERM, on_sig);
    signal(SIGINT,  on_sig);
    signal(SIGPIPE, SIG_IGN);

    if (lock_instance("gtavi-custompatch", (uint16_t)CP_LOCK_PORT, &replaced) != 0) {
        logmsg("ERR", "lock port %u busy; exiting", CP_LOCK_PORT);
        ps5_sys_cleanup();
        return 1;
    }

    if (cp_config_load(&cfg, CP_CONFIG_PATH) != 0) {
        cp_config_defaults(&cfg);
        if (cp_config_save(&cfg, CP_CONFIG_PATH) == 0) {
            logmsg("INFO", "created default config at %s", CP_CONFIG_PATH);
        } else {
            logmsg("ERR", "failed to create config at %s", CP_CONFIG_PATH);
            notify("GTAVI CustomPatch | config write failed");
        }
    }

    if (cfg.vicetuner) {
        cp_vt_write_conf(&cfg);
        vt_running = (cp_vt_start() == 0);
        if (vt_running)
            logmsg("INFO", "ViceTuner v1.21 thread started (log: /data/gtavi-unlockfps/gtavi-unlockfps.log)");
        else
            logmsg("ERR", "ViceTuner v1.21 thread failed to start");
    }

    cp_web_start((uint16_t)CP_WEB_PORT, &web_rt);

    /* Clean UTF-8 notification without emoji variation selectors (no U+FE0F) */
    notify_raw("GTAVI CustomPatch v" CP_APP_VERSION " | By P\xc3\xb5\xc3\xb9\xc3\xbd\xc3\xa6... | ready");
    logmsg("INFO", "daemon started (pid=%ld, lock_port=%u, web_port=%u, replaced=%d)",
           (long)getpid(), CP_LOCK_PORT, CP_WEB_PORT, replaced);

    if (cfg.web_auto_open && cp_web_is_running() && find_gtavi() == 0u)
        cp_web_launch_browser("http://127.0.0.1:47972/");

    while (g_running) {
        unsigned long now = elapsed_ms();

        if (!active_pid || now - last_scan_ms >= (active_pid ? 500ul : 1000ul)) {
            uint32_t pid = find_gtavi();
            last_scan_ms = now;

            if (pid != active_pid) {
                if (active_pid) {
                    logmsg("INFO", "GTA VI pid %u exited", active_pid);
                    active_pid = 0u;
                    active_base = 0ull;
                    web_rt.active_pid = 0u;
                    web_rt.active_base = 0ull;
                    patches_done = 0;
                    own_done = 0;
                    cp_runtime_reset();
                }
                if (pid) {
                    uint64_t base = 0ull;
                    if (eboot_base(pid, &base) == 0 && base) {
                        active_pid = pid;
                        active_base = base;
                        attach_ms = elapsed_ms();
                        web_rt.active_pid = pid;
                        web_rt.active_base = base;
                        patches_done = 0;
                        own_done = 0;
                        cp_runtime_reset();

                        if (cp_config_load(&cfg, CP_CONFIG_PATH) != 0) {
                            cp_config_defaults(&cfg);
                            cp_config_save(&cfg, CP_CONFIG_PATH);
                        }
                        logmsg("INFO", "attached PPSA38500 pid=%u base=0x%llx (config reloaded)",
                               active_pid, (unsigned long long)active_base);
                    }
                }
            }
        }

        if (cp_runtime_take_dirty()) {
            if (cp_config_load(&cfg, CP_CONFIG_PATH) == 0) {
                if (active_pid && active_base)
                    cp_runtime_sync_params(active_pid, active_base, &cfg, own_done);
                if (cfg.custom_radio)
                    cp_radio_prepare_player(&cfg);
            }
        }

        /* ViceTuner freezes GTA VI at boot for its own patches: wait until it is done
         * with this launch (at most 30 s) so the two never write at the same time. */
        if (active_pid && active_base && !patches_done && vt_running &&
            cp_vt_done_pid() != active_pid && now - attach_ms < 30000ul) {
            usleep(20000);
            continue;
        }

        if (active_pid && active_base && !patches_done) {
            int applied = cp_apply_all_patches(active_pid, active_base, &cfg);
            logmsg("INFO", "patch pass complete: %d group(s) applied/active", applied);
            notify_raw("GTAVI Patch v" CP_APP_VERSION " | By P\xc3\xb5\xc3\xb9\xc3\xbd\xc3\xa6 [VP]");
            patches_done = 1;
            last_own_try_ms = 0ul;
        }

        if (active_pid && active_base && patches_done) {
            if (cp_needs_own_block(&cfg) && !own_done && (now - last_own_try_ms >= 500ul)) {
                last_own_try_ms = now;
                if (cp_own_block_ensure(active_pid, active_base)) {
                    int ob_ok = cp_apply_ownblock_patches(active_pid, active_base, &cfg);
                    own_done = 1;
                    logmsg("INFO", "own_block patch pass complete: %d group(s) active", ob_ok);
                }
            }
            cp_runtime_tick(active_pid, active_base, &cfg, own_done);
        }

        cp_watersun_tick(active_pid, (int)cfg.water_sun_fix, now);

        usleep(200000);
    }

    logmsg("INFO", "daemon shutting down cleanly");
    cp_web_stop();
    ps5_sys_cleanup();
    return 0;
}
