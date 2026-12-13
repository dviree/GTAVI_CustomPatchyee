/* cp_watersun.h -- Water Sun Fix: dims the sun path on water under clouds (GPU shader patch). */
#ifndef CP_WATERSUN_H
#define CP_WATERSUN_H

#include <stdint.h>

/* Call every main-loop pass while GTA VI runs (pid != 0) or with pid == 0 when it is closed.
 * enabled == 0 restores the original shader bytes. Cheap when idle; scans in small slices. */
void cp_watersun_tick(uint32_t pid, int enabled, unsigned long now_ms);

#endif /* CP_WATERSUN_H */
