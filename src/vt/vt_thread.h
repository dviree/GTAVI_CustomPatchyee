/* vt_thread.h -- ViceTuner / GTAVI Unlock FPS v1.21 (HSgod) running inside CustomPatch. */
#ifndef VT_THREAD_H
#define VT_THREAD_H

#include "cp_config.h"
#include <stdint.h>

/* Write /data/gtavi-unlockfps/fps.txt from the vt_* keys of the CustomPatch config. */
void cp_vt_write_conf(const struct cp_config *cfg);

/* Start the unmodified v1.21 main loop in its own thread (daemon mode). Returns 0 on success. */
int cp_vt_start(void);

/* pid of the last GTA VI launch ViceTuner has finished with (game running again), 0 if none. */
uint32_t cp_vt_done_pid(void);

#endif /* VT_THREAD_H */
