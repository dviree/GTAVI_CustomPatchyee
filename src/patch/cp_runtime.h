/* cp_runtime.h -- Runtime own_block loader, Custom Radio, Color Filters, Gyro & Live Tweaks. */
#ifndef CP_RUNTIME_H
#define CP_RUNTIME_H

#include "cp_config.h"
#include <stdint.h>

/* Reset runtime session tracking (call on GTA VI attach/exit). */
void cp_runtime_reset(void);

/* True if config enables any feature that needs the 256 KB own_block (0x0e800000). */
int  cp_needs_own_block(const struct cp_config *cfg);

/* Map and initialize base + 0x0e800000..0x0e840000 inside GTA VI if not already mapped.
 * Temporarily hooks 0x08412402 using cave 0x08f6aad0, then restores 0x08412402 & zeros cave.
 * Returns 1 if mapped and ready, 0 if still pending (caller retries on next tick). */
int  cp_own_block_ensure(uint32_t pid, uint64_t base);

/* Sync runtime flags in .bss (0x0e7c6482..0x0e7c6498), gyro/dism/fov parameters, and radio.txt. */
void cp_runtime_sync_params(uint32_t pid, uint64_t base, const struct cp_config *cfg, int own_ready);

/* Periodic tick called while GTA VI is active (or idle for radio setup). */
void cp_runtime_tick(uint32_t pid, uint64_t base, const struct cp_config *cfg, int own_ready);

/* Start vi-radio companion ELF (127.0.0.1:9021) if custom_radio=1 and tracks are present. */
void cp_radio_prepare_player(const struct cp_config *cfg);

/* Install relocated Wanted cave (0x0e812000) & hook (0x06aad960) once own_block is ready.
 * Returns 1 if active/installed, 0 on stock mismatch or failure. */
int  cp_wanted_ensure_installed(uint32_t pid, uint64_t base, const struct cp_config *cfg);

/* Check if Web UI updated config live while running. */
void cp_runtime_mark_config_dirty(void);
int  cp_runtime_take_dirty(void);

#endif /* CP_RUNTIME_H */
