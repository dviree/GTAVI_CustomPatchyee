/* hz120.h -- 120 Hz output for fps_120, using only the HDMI 120 Hz part of HSgod's
 * ViceTuner / GTAVI Unlock FPS v1.21 (vt/gtavi-unlockfps.c, tag v1.21, commit fd6394e, unmodified). */
#ifndef HZ120_H
#define HZ120_H

#include <stdint.h>

/* Start the 120 Hz negotiation for a freshly launched GTA VI in its own thread.
 * It freezes the game briefly, hooks sceVideoOutOpen, resumes it and, once the display
 * accepts 120 Hz, applies the 120 Hz flip-rate dividers. Returns 0 if the thread started. */
int cp_hz120_start(uint32_t pid, uint64_t base);

/* 1 while the thread for this pid is still running (CustomPatch must not patch yet). */
int cp_hz120_busy(void);

#endif /* HZ120_H */
