/* cp_web.c -- Background pthread HTTP server on 0.0.0.0:47972 (TCP) + PS5 browser launcher. */
#define _DEFAULT_SOURCE
#include "cp_web.h"
#include "cp_web_ui.h"
#include "cp_config.h"
#include "cp_offsets.h"
#include "cp_runtime.h"
#include "proc_io.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef CP_APP_VERSION
#define CP_APP_VERSION CP_VERSION
#endif

#ifndef HOST_TEST
int sceUserServiceInitialize(void *);
int sceUserServiceTerminate(void);
int sceSystemServiceLaunchWebBrowser(const char *uri, void *);
#endif

static int                          g_srv_fd = -1;
static volatile sig_atomic_t        g_web_running = 0;
static int                          g_thread_started = 0;
static pthread_t                    g_web_thread;
static const struct cp_web_runtime *g_rt = NULL;
static int                          g_user_svc_init = 0;

static void get_local_ip(char *buf, size_t cap) {
    int fd;
    struct sockaddr_in dst;
    snprintf(buf, cap, "127.0.0.1");
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    dst.sin_addr.s_addr = htonl(0x01010101u);
    if (connect(fd, (struct sockaddr *)&dst, sizeof(dst)) == 0) {
        struct sockaddr_in local;
        socklen_t len = sizeof(local);
        if (getsockname(fd, (struct sockaddr *)&local, &len) == 0) {
            const char *ip = inet_ntoa(local.sin_addr);
            if (ip && strcmp(ip, "0.0.0.0") != 0 && strcmp(ip, "127.0.0.1") != 0)
                snprintf(buf, cap, "%s", ip);
        }
    }
    close(fd);
}

static void send_all(int fd, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void send_response(int fd, const char *status, const char *ctype,
                          const char *body, size_t body_len) {
    char hdr[256];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n",
        status, ctype, body_len);
    if (hlen > 0) send_all(fd, hdr, (size_t)hlen);
    if (body && body_len > 0) send_all(fd, body, body_len);
}

struct log_patch_entry {
    char key[40];
    char status[64];
};

struct log_run_state {
    int                    has_run;
    uint32_t               pid;
    int                    applied_count;
    int                    exited;
    size_t                 count;
    struct log_patch_entry items[96];
};

static void sanitize_token(char *s) {
    size_t i;
    for (i = 0; s[i]; i++) {
        if (s[i] == '"' || s[i] == '\\' || (unsigned char)s[i] < 0x20u)
            s[i] = '_';
    }
}

static void record_log_patch(struct log_run_state *st, const char *key, const char *status) {
    size_t i;
    for (i = 0; i < st->count; i++) {
        if (strcmp(st->items[i].key, key) == 0) {
            snprintf(st->items[i].status, sizeof(st->items[i].status), "%s", status);
            sanitize_token(st->items[i].status);
            return;
        }
    }
    if (st->count < sizeof(st->items) / sizeof(st->items[0])) {
        snprintf(st->items[st->count].key, sizeof(st->items[st->count].key), "%s", key);
        snprintf(st->items[st->count].status, sizeof(st->items[st->count].status), "%s", status);
        sanitize_token(st->items[st->count].key);
        sanitize_token(st->items[st->count].status);
        st->count++;
    }
}

static void parse_custompatch_log(struct log_run_state *st) {
    FILE *f;
    char line[512];
    int base_applied = 0, own_applied = 0;
    memset(st, 0, sizeof(*st));

    f = fopen(CP_LOG_PATH, "r");
    if (!f) return;

    while (fgets(line, sizeof(line), f)) {
        char *p;
        if ((p = strstr(line, "attached PPSA38500 pid=")) != NULL) {
            memset(st, 0, sizeof(*st));
            base_applied = 0;
            own_applied = 0;
            st->has_run = 1;
            st->pid = (uint32_t)strtoul(p + 23, NULL, 10);
        } else if ((p = strstr(line, "patch=")) != NULL) {
            char key[40];
            char status[64];
            size_t ki = 0, si = 0;
            const char *kp = p + 6;
            const char *sp;
            while (*kp && !isspace((unsigned char)*kp) && *kp != '(' && ki + 1 < sizeof(key))
                key[ki++] = *kp++;
            key[ki] = '\0';
            sp = strstr(line, "status=");
            if (sp && key[0]) {
                sp += 7;
                while (*sp && !isspace((unsigned char)*sp) && si + 1 < sizeof(status))
                    status[si++] = *sp++;
                status[si] = '\0';
                if (strcmp(status, "CONFLICT") == 0) {
                    if (strstr(line, "(cave_busy)"))
                        snprintf(status, sizeof(status), "CONFLICT(cave_busy)");
                    else if (strstr(line, "(subtitle_blacklist)"))
                        snprintf(status, sizeof(status), "CONFLICT(subtitle_blacklist)");
                }
                if (!st->has_run) st->has_run = 1;
                record_log_patch(st, key, status);
            }
        } else if ((p = strstr(line, "own_block patch pass complete: ")) != NULL) {
            own_applied = atoi(p + 31);
            st->applied_count = base_applied + own_applied;
        } else if ((p = strstr(line, "patch pass complete: ")) != NULL) {
            base_applied = atoi(p + 21);
            st->applied_count = base_applied + own_applied;
        } else if ((p = strstr(line, "GTA VI pid ")) != NULL && strstr(p, " exited")) {
            st->exited = 1;
        }
    }
    fclose(f);
}

static int parse_save_body(char *body, struct cp_config *cfg) {
    char *p = body;
    int parsed = 0;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p == '{') {
        while (*p) {
            char *q1 = strchr(p, '"');
            char *q2, *col;
            char key[48], val[16];
            size_t klen, vi = 0;
            if (!q1) break;
            q2 = strchr(q1 + 1, '"');
            if (!q2) break;
            klen = (size_t)(q2 - (q1 + 1));
            if (klen >= sizeof(key)) klen = sizeof(key) - 1;
            memcpy(key, q1 + 1, klen);
            key[klen] = '\0';
            col = strchr(q2 + 1, ':');
            if (!col) break;
            p = col + 1;
            while (*p && isspace((unsigned char)*p)) p++;
            if (*p == '"') {
                p++;
                while (*p && *p != '"' && vi + 1 < sizeof(val)) val[vi++] = *p++;
                if (*p == '"') p++;
            } else {
                while (*p && *p != ',' && *p != '}' && !isspace((unsigned char)*p) && vi + 1 < sizeof(val))
                    val[vi++] = *p++;
            }
            val[vi] = '\0';
            if (cp_config_set_kv(cfg, key, val) == 0)
                parsed++;
        }
    } else {
        while (p && *p) {
            char *amp = strchr(p, '&');
            char *eq;
            if (amp) *amp = '\0';
            eq = strchr(p, '=');
            if (eq) {
                *eq = '\0';
                if (cp_config_set_kv(cfg, p, eq + 1) == 0)
                    parsed++;
            }
            p = amp ? (amp + 1) : NULL;
        }
    }
    cp_config_clamp(cfg);
    return parsed;
}

static void handle_state(int cfd) {
    struct cp_config cfg;
    struct log_run_state lr;
    char cfg_json[4096];
    char patches_json[6144];
    char out[12288];
    char ip[64];
    size_t pos = 0, i;
    int n;
    uint32_t apid = g_rt ? g_rt->active_pid : 0u;
    uint64_t abase = g_rt ? g_rt->active_base : 0ull;

    if (cp_config_load(&cfg, CP_CONFIG_PATH) != 0)
        cp_config_defaults(&cfg);
    if (cp_config_to_json(&cfg, cfg_json, sizeof(cfg_json)) < 0)
        snprintf(cfg_json, sizeof(cfg_json), "{}");

    parse_custompatch_log(&lr);
    get_local_ip(ip, sizeof(ip));

    n = snprintf(patches_json + pos, sizeof(patches_json) - pos, "{");
    if (n > 0) pos += (size_t)n;
    for (i = 0; i < lr.count && pos + 8 < sizeof(patches_json); i++) {
        n = snprintf(patches_json + pos, sizeof(patches_json) - pos, "%s\"%s\":\"%s\"",
                     (i == 0) ? "" : ",", lr.items[i].key, lr.items[i].status);
        if (n < 0 || (size_t)n >= sizeof(patches_json) - pos) break;
        pos += (size_t)n;
    }
    snprintf(patches_json + pos, sizeof(patches_json) - pos, "}");

    n = snprintf(out, sizeof(out),
        "{\"version\":\"%s\",\"port\":%u,\"ps5_ip\":\"%s\","
        "\"game_running\":%d,\"pid\":%u,\"base\":\"0x%llx\","
        "\"last_run\":{\"has_run\":%d,\"pid\":%u,\"applied_count\":%d,\"exited\":%d},"
        "\"config\":%s,\"patches\":%s}",
        CP_APP_VERSION, CP_WEB_PORT, ip,
        apid ? 1 : 0, apid, (unsigned long long)abase,
        lr.has_run, lr.pid, lr.applied_count, lr.exited,
        cfg_json, patches_json);
    if (n < 0) {
        send_response(cfd, "500 Internal Server Error", "application/json", "{\"ok\":false}", 12);
        return;
    }
    if ((size_t)n >= sizeof(out)) n = (int)sizeof(out) - 1;
    send_response(cfd, "200 OK", "application/json; charset=utf-8", out, (size_t)n);
}

static void handle_save(int cfd, char *body) {
    struct cp_config cfg;
    char cfg_json[4096];
    char out[4608];
    uint32_t apid = g_rt ? g_rt->active_pid : 0u;
    int n, parsed;

    if (cp_config_load(&cfg, CP_CONFIG_PATH) != 0)
        cp_config_defaults(&cfg);
    parsed = parse_save_body(body, &cfg);
    if (parsed <= 0) {
        send_response(cfd, "400 Bad Request", "application/json",
                      "{\"ok\":false,\"error\":\"empty_body\"}", 33);
        return;
    }

    if (cp_config_save_atomic_preserve(&cfg, CP_CONFIG_PATH) != 0) {
        send_response(cfd, "500 Internal Server Error", "application/json",
                      "{\"ok\":false,\"error\":\"save_failed\"}", 32);
        return;
    }

    cp_runtime_mark_config_dirty();
    logmsg("INFO", "web UI saved config (%s; game_running=%d)", CP_CONFIG_PATH, apid ? 1 : 0);
    if (cp_config_to_json(&cfg, cfg_json, sizeof(cfg_json)) < 0)
        snprintf(cfg_json, sizeof(cfg_json), "{}");

    n = snprintf(out, sizeof(out),
        "{\"ok\":true,\"game_running\":%d,\"restart_needed\":%d,\"config\":%s}",
        apid ? 1 : 0, apid ? 1 : 0, cfg_json);
    if (n < 0) n = 0;
    if ((size_t)n >= sizeof(out)) n = (int)sizeof(out) - 1;
    send_response(cfd, "200 OK", "application/json; charset=utf-8", out, (size_t)n);
}

static void handle_client(int cfd) {
    char req[8192];
    struct timeval tv;
    ssize_t n;
    size_t total;
    char *hdr_end, *body;
    char method[16] = {0}, path[128] = {0};
    char *q;

    tv.tv_sec = 2;
    tv.tv_usec = 0;
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    total = 0;
    hdr_end = NULL;
    while (total < sizeof(req) - 1) {
        n = recv(cfd, req + total, sizeof(req) - 1 - total, 0);
        if (n <= 0) break;
        total += (size_t)n;
        req[total] = '\0';
        hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (total == 0) return;

    if (hdr_end) {
        size_t hdr_len = (size_t)(hdr_end + 4 - req);
        size_t clen = 0;
        const char *lh = req;
        while (lh < hdr_end) {
            const char *eol = strstr(lh, "\r\n");
            if (!eol || eol > hdr_end) break;
            if ((size_t)(eol - lh) >= 15u && strncasecmp(lh, "Content-Length:", 15) == 0) {
                clen = (size_t)strtoul(lh + 15, NULL, 10);
                break;
            }
            lh = eol + 2;
        }
        while (clen > 0 && (total - hdr_len) < clen && total < sizeof(req) - 1) {
            ssize_t r = recv(cfd, req + total, sizeof(req) - 1 - total, 0);
            if (r <= 0) break;
            total += (size_t)r;
            req[total] = '\0';
        }
        if (clen > 0 && (total - hdr_len) < clen) {
            send_response(cfd, "400 Bad Request", "application/json",
                          "{\"ok\":false,\"error\":\"incomplete_body\"}", 38);
            return;
        }
    }

    if (sscanf(req, "%15s %127s", method, path) != 2) {
        send_response(cfd, "400 Bad Request", "text/plain", "Bad Request", 11);
        return;
    }
    q = strchr(path, '?');
    if (q) *q = '\0';
    body = hdr_end ? (hdr_end + 4) : (req + total);

    if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
        send_response(cfd, "200 OK", "text/html; charset=utf-8",
                      (const char *)CP_WEB_HTML, sizeof(CP_WEB_HTML));
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/state") == 0) {
        handle_state(cfd);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/save") == 0) {
        handle_save(cfd, body);
        return;
    }

    send_response(cfd, "404 Not Found", "text/plain", "Not Found", 9);
}

static void *web_thread_main(void *arg) {
    (void)arg;
    while (g_web_running && g_srv_fd >= 0) {
        fd_set rfds;
        struct timeval tv;
        int srv = g_srv_fd;
        if (srv < 0) break;
        FD_ZERO(&rfds);
        FD_SET(srv, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        if (select(srv + 1, &rfds, NULL, NULL, &tv) > 0 && FD_ISSET(srv, &rfds)) {
            int cfd = accept(srv, NULL, NULL);
            if (cfd >= 0) {
                handle_client(cfd);
                close(cfd);
            }
        }
    }
    return NULL;
}

int cp_web_start(uint16_t port, const struct cp_web_runtime *rt) {
    int fd, opt = 1;
    struct sockaddr_in sa;

    g_rt = rt;
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        logmsg("WARN", "web UI socket() failed (errno=%d); continuing without web UI", errno);
        return -1;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons(port);

    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        logmsg("WARN", "web UI bind port %u failed (errno=%d); continuing without web UI", port, errno);
        close(fd);
        return -1;
    }
    if (listen(fd, 8) < 0) {
        logmsg("WARN", "web UI listen port %u failed (errno=%d); continuing without web UI", port, errno);
        close(fd);
        return -1;
    }

    g_srv_fd = fd;
    g_web_running = 1;
    if (pthread_create(&g_web_thread, NULL, web_thread_main, NULL) != 0) {
        logmsg("WARN", "web UI pthread_create failed; continuing without web UI");
        g_web_running = 0;
        close(g_srv_fd);
        g_srv_fd = -1;
        return -1;
    }
    g_thread_started = 1;

    {
        char ip[64];
        get_local_ip(ip, sizeof(ip));
        logmsg("INFO", "web UI listening on http://%s:%u/ (0.0.0.0:%u)", ip, port, port);
    }
    return 0;
}

int cp_web_is_running(void) {
    return g_web_running && g_srv_fd >= 0;
}

void cp_web_launch_browser(const char *url) {
#ifndef HOST_TEST
    int rc_u, rc_b;
    if (!url) return;
    rc_u = sceUserServiceInitialize(0);
    if (rc_u == 0) {
        g_user_svc_init = 1;
    } else {
        logmsg("INFO", "sceUserServiceInitialize returned 0x%x (continuing)", (unsigned)rc_u);
    }
    rc_b = sceSystemServiceLaunchWebBrowser(url, 0);
    if (rc_b == 0)
        logmsg("INFO", "opened PS5 web browser at %s", url);
    else
        logmsg("WARN", "sceSystemServiceLaunchWebBrowser(%s) returned 0x%x", url, (unsigned)rc_b);
#else
    (void)url;
#endif
}

void cp_web_stop(void) {
    g_web_running = 0;
    if (g_srv_fd >= 0) {
        shutdown(g_srv_fd, SHUT_RDWR);
        close(g_srv_fd);
        g_srv_fd = -1;
    }
    if (g_thread_started) {
        pthread_join(g_web_thread, NULL);
        g_thread_started = 0;
    }
#ifndef HOST_TEST
    if (g_user_svc_init) {
        sceUserServiceTerminate();
        g_user_svc_init = 0;
    }
#endif
}
