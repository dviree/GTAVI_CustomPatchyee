/* cp_web.h -- Lightweight offline HTTP Web UI server (TCP port 47972). */
#ifndef CP_WEB_H
#define CP_WEB_H

#include <stdint.h>

#define CP_WEB_PORT 47972u

struct cp_web_runtime {
    volatile uint32_t active_pid;
    volatile uint64_t active_base;
};

int  cp_web_start(uint16_t port, const struct cp_web_runtime *rt);
int  cp_web_is_running(void);
void cp_web_launch_browser(const char *url);
void cp_web_stop(void);

#endif /* CP_WEB_H */
