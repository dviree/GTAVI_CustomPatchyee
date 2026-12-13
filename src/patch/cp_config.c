/* cp_config.c -- Load, validate, and atomically save /data/gtavi_custom/config.txt. */
#include "cp_config.h"
#include "vt_thread.h"
#include "cp_offsets.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef CP_APP_VERSION
#define CP_APP_VERSION CP_VERSION
#endif

static pthread_mutex_t g_cfg_mtx = PTHREAD_MUTEX_INITIALIZER;

struct cfg_field {
    const char *name;
    size_t      offset;
    uint32_t    min_val;
    uint32_t    max_val;
};

static const struct cfg_field CFG_FIELDS[] = {
    {"uncensored",            offsetof(struct cp_config, uncensored),            0u,   1u},
    {"unlimited_cash_20k",    offsetof(struct cp_config, unlimited_cash_20k),    0u,   1u},
    {"max_relationship",      offsetof(struct cp_config, max_relationship),      0u,   1u},
    {"max_criminal",          offsetof(struct cp_config, max_criminal),          0u,   1u},
    {"no_motion_blur",        offsetof(struct cp_config, no_motion_blur),        0u,   1u},
    {"no_depth_of_field",     offsetof(struct cp_config, no_depth_of_field),     0u,   1u},
    {"skip_intro",            offsetof(struct cp_config, skip_intro),            0u,   1u},
    {"no_vignette",           offsetof(struct cp_config, no_vignette),           0u,   1u},
    {"weather_fix",           offsetof(struct cp_config, weather_fix),           0u,   1u},
    {"sky_fix",               offsetof(struct cp_config, sky_fix),               0u,   1u},
    {"close_fix",             offsetof(struct cp_config, close_fix),             0u,   1u},
    {"no_money_decrease",     offsetof(struct cp_config, no_money_decrease),     0u,   1u},
    {"no_dark_edges",         offsetof(struct cp_config, no_dark_edges),         0u,   1u},
    {"no_bloom",              offsetof(struct cp_config, no_bloom),              0u,   1u},
    {"no_lens_flare",         offsetof(struct cp_config, no_lens_flare),         0u,   1u},
    {"weather_fix_classic",   offsetof(struct cp_config, weather_fix_classic),   0u,   1u},
    {"weather_fix_xml",       offsetof(struct cp_config, weather_fix_xml),       0u,   1u},
    {"max_strength",          offsetof(struct cp_config, max_strength),          0u,   1u},
    {"autosave",              offsetof(struct cp_config, autosave),              0u,   1u},
    {"water_sun_fix",         offsetof(struct cp_config, water_sun_fix),         0u,   1u},
    {"vicetuner",             offsetof(struct cp_config, vicetuner),             0u,   1u},
    {"vt_fps",                offsetof(struct cp_config, vt_fps),               30u, 120u},
    {"vt_res_pct",            offsetof(struct cp_config, vt_res_pct),            0u, 100u},
    {"vt_refresh_hz",         offsetof(struct cp_config, vt_refresh_hz),         0u, 120u},
    {"vt_pro_rt_half",        offsetof(struct cp_config, vt_pro_rt_half),        0u,   1u},
    {"vt_pro_highres",        offsetof(struct cp_config, vt_pro_highres),        0u,   1u},
    {"vt_pro_taa2u",          offsetof(struct cp_config, vt_pro_taa2u),          0u,   1u},
    {"vt_low_bvh",            offsetof(struct cp_config, vt_low_bvh),            0u,   1u},
    {"vt_low_shadows",        offsetof(struct cp_config, vt_low_shadows),        0u,   3u},
    {"vt_low_reflections",    offsetof(struct cp_config, vt_low_reflections),    0u,   1u},
    {"max_cardio",            offsetof(struct cp_config, max_cardio),            0u,   1u},
    {"max_focus",             offsetof(struct cp_config, max_focus),             0u,   1u},
    {"first_person",          offsetof(struct cp_config, first_person),          0u,   1u},
    {"freecam",               offsetof(struct cp_config, freecam),               0u,   1u},
    {"no_clothing",           offsetof(struct cp_config, no_clothing),           0u,   1u},
    {"mandy_lucia",           offsetof(struct cp_config, mandy_lucia),           0u,   1u},
    {"vicky_lucia",           offsetof(struct cp_config, vicky_lucia),           0u,   1u},
    {"web_auto_open",         offsetof(struct cp_config, web_auto_open),         0u,   1u},
    {"fps_60",                offsetof(struct cp_config, fps_60),                0u,   1u},
    {"fps_40",                offsetof(struct cp_config, fps_40),                0u,   1u},
    {"res_1080p",             offsetof(struct cp_config, res_1080p),             0u,   1u},
    {"res_720p",              offsetof(struct cp_config, res_720p),              0u,   1u},
    {"ps5_pro_pssr",          offsetof(struct cp_config, ps5_pro_pssr),          0u,   1u},
    {"ps5_pro_taa",           offsetof(struct cp_config, ps5_pro_taa),           0u,   1u},
    {"ultrawide_21_9",        offsetof(struct cp_config, ultrawide_21_9),        0u,   1u},
    {"ultrawide_32_9",        offsetof(struct cp_config, ultrawide_32_9),        0u,   1u},
    {"no_camera_shake",       offsetof(struct cp_config, no_camera_shake),       0u,   1u},
    {"gore_dead",             offsetof(struct cp_config, gore_dead),             0u,   1u},
    {"dismemberment",         offsetof(struct cp_config, dismemberment),         0u,   1u},
    {"dismemberment_chance",  offsetof(struct cp_config, dismemberment_chance),  0u, 100u},
    {"no_criminal",           offsetof(struct cp_config, no_criminal),           0u,   1u},
    {"unlock_hidden",         offsetof(struct cp_config, unlock_hidden),         0u,   1u},
    {"custom_radio",          offsetof(struct cp_config, custom_radio),          0u,   1u},
    {"custom_radio_vol",      offsetof(struct cp_config, custom_radio_vol),      0u,  10u},
    {"custom_radio_car_only", offsetof(struct cp_config, custom_radio_car_only), 0u,   1u},
    {"gyro_aim",              offsetof(struct cp_config, gyro_aim),              0u,   1u},
    {"fov_pct",               offsetof(struct cp_config, fov_pct),               0u, 400u},
    {"color_filter",          offsetof(struct cp_config, color_filter),          0u,  11u},
    {"color_filter_strength", offsetof(struct cp_config, color_filter_strength), 0u,  10u},
    {"never_wanted",          offsetof(struct cp_config, never_wanted),          0u,   1u},
    {"wanted_increase",       offsetof(struct cp_config, wanted_increase),       0u,   1u},
    {"wanted_decrease",       offsetof(struct cp_config, wanted_decrease),       0u,   1u}
};

#define CFG_FIELD_COUNT (sizeof(CFG_FIELDS) / sizeof(CFG_FIELDS[0]))

static uint32_t *field_ptr(struct cp_config *cfg, size_t idx) {
    return (uint32_t *)((char *)cfg + CFG_FIELDS[idx].offset);
}

static uint32_t field_get(const struct cp_config *cfg, size_t idx) {
    return *(const uint32_t *)((const char *)cfg + CFG_FIELDS[idx].offset);
}

void cp_config_defaults(struct cp_config *cfg) {
    /* Defaults = the user's profile (GTA-6-Patches002 profil/custompatch-config.txt). */
    memset(cfg, 0, sizeof(*cfg));
    cfg->weather_fix           = 1u;
    cfg->uncensored            = 1u;
    cfg->max_strength          = 1u;
    cfg->max_cardio            = 1u;
    cfg->max_focus             = 1u;
    cfg->max_relationship      = 1u;
    cfg->max_criminal          = 1u;
    cfg->close_fix             = 1u;
    cfg->skip_intro            = 1u;
    cfg->no_dark_edges         = 1u;   /* locks out sky_fix, so sky_fix stays 0 */
    cfg->no_motion_blur        = 1u;
    cfg->no_depth_of_field     = 1u;
    cfg->no_lens_flare         = 1u;
    cfg->autosave              = 1u;
    cfg->water_sun_fix         = 1u;
    cfg->vicetuner             = 1u;
    cfg->vt_fps                = 60u;
    cfg->vt_res_pct            = 55u;
    cfg->web_auto_open         = 1u;
    cfg->dismemberment_chance  = 100u;
    cfg->custom_radio_vol      = 10u;
    cfg->custom_radio_car_only = 1u;
}

void cp_config_clamp(struct cp_config *cfg) {
    size_t i;
    for (i = 0; i < CFG_FIELD_COUNT; i++) {
        uint32_t *p = field_ptr(cfg, i);
        if (*p < CFG_FIELDS[i].min_val) *p = CFG_FIELDS[i].min_val;
        if (*p > CFG_FIELDS[i].max_val) *p = CFG_FIELDS[i].max_val;
    }
    if (cfg->fov_pct != 0u) {
        if (cfg->fov_pct < 35u)  cfg->fov_pct = 35u;
        if (cfg->fov_pct > 400u) cfg->fov_pct = 400u;
    }
}

static char *trim_ws(char *s) {
    size_t n;
    while (*s && isspace((unsigned char)*s)) s++;
    n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1]))
        s[--n] = '\0';
    return s;
}

static int find_field_idx(const char *key) {
    size_t i;
    for (i = 0; i < CFG_FIELD_COUNT; i++) {
        if (strcmp(key, CFG_FIELDS[i].name) == 0)
            return (int)i;
    }
    return -1;
}

int cp_config_set_kv(struct cp_config *cfg, const char *key, const char *val) {
    int idx;
    int iv;
    if (!cfg || !key || !val)
        return -1;
    idx = find_field_idx(key);
    if (idx < 0)
        return -1;
    iv = (strcmp(val, "true") == 0 || strcmp(val, "TRUE") == 0) ? 1 : atoi(val);
    if (iv < 0) iv = 0;
    *field_ptr(cfg, (size_t)idx) = (uint32_t)iv;
    cp_config_clamp(cfg);
    return 0;
}

int cp_config_load(struct cp_config *cfg, const char *path) {
    FILE *f;
    char line[512];
    int saw_any = 0;

    cp_config_defaults(cfg);
    pthread_mutex_lock(&g_cfg_mtx);
    f = fopen(path, "r");
    if (!f) {
        pthread_mutex_unlock(&g_cfg_mtx);
        return -1;
    }

    while (fgets(line, sizeof(line), f)) {
        char *hash = strchr(line, '#');
        char *eq, *k, *v;
        if (hash) *hash = '\0';
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        k = trim_ws(line);
        v = trim_ws(eq + 1);
        if (*k && cp_config_set_kv(cfg, k, v) == 0)
            saw_any = 1;
    }
    fclose(f);
    pthread_mutex_unlock(&g_cfg_mtx);
    cp_config_clamp(cfg);
    return saw_any ? 0 : -1;
}

static void write_full_template(FILE *f, const struct cp_config *cfg) {
    fprintf(f,
        "# GTAVI CustomPatch v%s configuration (PPSA38500 01.002.002)\n"
        "# Edit 0/1 flags and launch (or relaunch) GTA VI -- config reloads every launch.\n\n"
        "# --- Default ON ---\n"
        "uncensored=%u\n"
        "unlimited_cash_20k=%u\n"
        "max_relationship=%u\n"
        "max_criminal=%u\n"
        "no_motion_blur=%u\n"
        "no_depth_of_field=%u\n"
        "skip_intro=%u\n"
        "no_vignette=%u\n"
        "weather_fix=%u\n"
        "sky_fix=%u\n"
        "close_fix=%u\n\n"
        "# --- Default OFF (toggles with conflict protection) ---\n"
        "no_money_decrease=%u\n"
        "no_dark_edges=%u\n"
        "no_bloom=%u\n"
        "no_lens_flare=%u\n"
        "weather_fix_classic=%u\n"
        "weather_fix_xml=%u\n"
        "max_strength=%u\n"
        "max_cardio=%u\n"
        "max_focus=%u\n"
        "first_person=%u\n"
        "freecam=%u\n"
        "no_clothing=%u\n"
        "mandy_lucia=%u\n"
        "vicky_lucia=%u\n\n"
        "# --- VI-Patch v1.9.5 Features (default 0 / safe) ---\n"
        "fps_60=%u\n"
        "fps_40=%u\n"
        "res_1080p=%u\n"
        "res_720p=%u\n"
        "ps5_pro_pssr=%u\n"
        "ps5_pro_taa=%u\n"
        "ultrawide_21_9=%u\n"
        "ultrawide_32_9=%u\n"
        "no_camera_shake=%u\n"
        "gore_dead=%u\n"
        "dismemberment=%u\n"
        "dismemberment_chance=%u\n"
        "no_criminal=%u\n"
        "unlock_hidden=%u\n"
        "custom_radio=%u\n"
        "custom_radio_vol=%u\n"
        "custom_radio_car_only=%u\n"
        "gyro_aim=%u\n"
        "fov_pct=%u\n"
        "color_filter=%u\n"
        "color_filter_strength=%u\n\n"
        "# --- Wanted Level Controls (v1.2.1, default 0 / safe) ---\n"
        "never_wanted=%u\n"
        "wanted_increase=%u\n"
        "wanted_decrease=%u\n\n"
        "# --- Extras (GTA-6-Patches002) ---\n"
        "autosave=%u\n"
        "water_sun_fix=%u\n\n"
        "# --- ViceTuner / GTAVI Unlock FPS v1.21 (built in) ---\n"
        "vicetuner=%u\n"
        "vt_fps=%u\n"
        "vt_res_pct=%u\n"
        "vt_refresh_hz=%u\n"
        "vt_pro_rt_half=%u\n"
        "vt_pro_highres=%u\n"
        "vt_pro_taa2u=%u\n"
        "vt_low_bvh=%u\n"
        "vt_low_shadows=%u\n"
        "vt_low_reflections=%u\n\n"
        "# --- Web UI (port 47972) ---\n"
        "web_auto_open=%u\n",
        CP_APP_VERSION,
        cfg->uncensored, cfg->unlimited_cash_20k, cfg->max_relationship, cfg->max_criminal,
        cfg->no_motion_blur, cfg->no_depth_of_field, cfg->skip_intro, cfg->no_vignette,
        cfg->weather_fix, cfg->sky_fix, cfg->close_fix,
        cfg->no_money_decrease, cfg->no_dark_edges, cfg->no_bloom, cfg->no_lens_flare,
        cfg->weather_fix_classic, cfg->weather_fix_xml, cfg->max_strength, cfg->max_cardio,
        cfg->max_focus, cfg->first_person, cfg->freecam, cfg->no_clothing,
        cfg->mandy_lucia, cfg->vicky_lucia,
        cfg->fps_60, cfg->fps_40, cfg->res_1080p, cfg->res_720p,
        cfg->ps5_pro_pssr, cfg->ps5_pro_taa, cfg->ultrawide_21_9, cfg->ultrawide_32_9,
        cfg->no_camera_shake, cfg->gore_dead, cfg->dismemberment, cfg->dismemberment_chance,
        cfg->no_criminal, cfg->unlock_hidden,
        cfg->custom_radio, cfg->custom_radio_vol, cfg->custom_radio_car_only,
        cfg->gyro_aim, cfg->fov_pct, cfg->color_filter, cfg->color_filter_strength,
        cfg->never_wanted, cfg->wanted_increase, cfg->wanted_decrease,
        cfg->autosave, cfg->water_sun_fix,
        cfg->vicetuner, cfg->vt_fps, cfg->vt_res_pct, cfg->vt_refresh_hz, cfg->vt_pro_rt_half,
        cfg->vt_pro_highres, cfg->vt_pro_taa2u, cfg->vt_low_bvh, cfg->vt_low_shadows,
        cfg->vt_low_reflections,
        cfg->web_auto_open);
}

int cp_config_save_atomic_preserve(const struct cp_config *cfg_in, const char *path) {
    struct cp_config cfg;
    char tmp_path[512];
    FILE *src, *dst;
    uint8_t seen[CFG_FIELD_COUNT];
    size_t i;

    if (!cfg_in || !path)
        return -1;
    cfg = *cfg_in;
    cp_config_clamp(&cfg);
    cp_vt_write_conf(&cfg);
    memset(seen, 0, sizeof(seen));

    if (snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path) >= (int)sizeof(tmp_path))
        return -1;

    pthread_mutex_lock(&g_cfg_mtx);
    mkdir(CP_DATA_DIR, 0777);

    dst = fopen(tmp_path, "w");
    if (!dst) {
        pthread_mutex_unlock(&g_cfg_mtx);
        return -1;
    }

    src = fopen(path, "r");
    if (!src) {
        write_full_template(dst, &cfg);
    } else {
        char line[512];
        int last_nl = 1;
        while (fgets(line, sizeof(line), src)) {
            char work[512];
            char *hash, *eq, *k;
            size_t len = strlen(line);
            int idx = -1;

            last_nl = (len > 0 && line[len - 1] == '\n');
            snprintf(work, sizeof(work), "%s", line);
            hash = strchr(work, '#');
            eq   = strchr(work, '=');
            if (eq && (!hash || eq < hash)) {
                *eq = '\0';
                k = trim_ws(work);
                if (*k)
                    idx = find_field_idx(k);
            }
            if (idx >= 0) {
                char *orig_hash = strchr(line, '#');
                seen[idx] = 1u;
                if (orig_hash) {
                    size_t hlen = strlen(orig_hash);
                    if (hlen > 0 && orig_hash[hlen - 1] == '\n')
                        orig_hash[hlen - 1] = '\0';
                    fprintf(dst, "%s=%u %s\n", CFG_FIELDS[idx].name,
                            field_get(&cfg, (size_t)idx), orig_hash);
                } else {
                    fprintf(dst, "%s=%u\n", CFG_FIELDS[idx].name,
                            field_get(&cfg, (size_t)idx));
                }
                last_nl = 1;
            } else {
                fputs(line, dst);
            }
        }
        fclose(src);

        if (!last_nl)
            fputc('\n', dst);
        for (i = 0; i < CFG_FIELD_COUNT; i++) {
            if (!seen[i]) {
                fprintf(dst, "%s=%u\n", CFG_FIELDS[i].name,
                        field_get(&cfg, i));
            }
        }
    }

    fflush(dst);
    fsync(fileno(dst));
    if (fclose(dst) != 0 || rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        pthread_mutex_unlock(&g_cfg_mtx);
        return -1;
    }

    pthread_mutex_unlock(&g_cfg_mtx);
    return 0;
}

int cp_config_save(const struct cp_config *cfg, const char *path) {
    return cp_config_save_atomic_preserve(cfg, path);
}

int cp_config_to_json(const struct cp_config *cfg, char *out, size_t cap) {
    size_t pos = 0, i;
    int n;
    if (!cfg || !out || cap < 8)
        return -1;
    n = snprintf(out + pos, cap - pos, "{");
    if (n < 0 || (size_t)n >= cap - pos) return -1;
    pos += (size_t)n;
    for (i = 0; i < CFG_FIELD_COUNT; i++) {
        n = snprintf(out + pos, cap - pos, "%s\"%s\":%u",
                     (i == 0) ? "" : ",",
                     CFG_FIELDS[i].name,
                     field_get(cfg, i));
        if (n < 0 || (size_t)n >= cap - pos) return -1;
        pos += (size_t)n;
    }
    n = snprintf(out + pos, cap - pos, "}");
    if (n < 0 || (size_t)n >= cap - pos) return -1;
    pos += (size_t)n;
    return (int)pos;
}
