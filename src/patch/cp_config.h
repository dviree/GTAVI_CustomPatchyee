/* cp_config.h -- Configuration for GTAVI CustomPatch (/data/gtavi_custom/config.txt). */
#ifndef CP_CONFIG_H
#define CP_CONFIG_H

#include <stddef.h>
#include <stdint.h>

struct cp_config {
    /* Default ON (1) */
    uint32_t uncensored;
    uint32_t unlimited_cash_20k;
    uint32_t max_relationship;
    uint32_t max_criminal;
    uint32_t no_motion_blur;
    uint32_t no_depth_of_field;
    uint32_t skip_intro;
    uint32_t no_vignette;
    uint32_t weather_fix;
    uint32_t sky_fix;
    uint32_t close_fix;

    /* Default OFF (0) */
    uint32_t no_money_decrease;
    uint32_t no_dark_edges;
    uint32_t no_bloom;
    uint32_t no_lens_flare;
    uint32_t weather_fix_classic;
    uint32_t weather_fix_xml;
    uint32_t max_strength;
    uint32_t max_cardio;
    uint32_t max_focus;
    uint32_t first_person;
    uint32_t freecam;
    uint32_t no_clothing;
    uint32_t mandy_lucia;
    uint32_t vicky_lucia;

    /* Extras from GTA-6-Patches002 (XML patches ported to the ELF) */
    uint32_t autosave;
    uint32_t water_sun_fix;

    /* ViceTuner / GTAVI Unlock FPS v1.21, built in (written to /data/gtavi-unlockfps/fps.txt) */
    uint32_t vicetuner;
    uint32_t vt_fps;
    uint32_t vt_res_pct;
    uint32_t vt_refresh_hz;
    uint32_t vt_pro_rt_half;
    uint32_t vt_pro_highres;
    uint32_t vt_pro_taa2u;
    uint32_t vt_low_bvh;
    uint32_t vt_low_shadows;
    uint32_t vt_low_reflections;

    /* Web UI options */
    uint32_t web_auto_open;

    /* VI-Patch v1.9.5 ported practical features (default 0 / safe) */
    uint32_t fps_60;
    uint32_t fps_40;
    uint32_t res_1080p;
    uint32_t res_720p;
    uint32_t ps5_pro_pssr;
    uint32_t ps5_pro_taa;
    uint32_t ultrawide_21_9;
    uint32_t ultrawide_32_9;
    uint32_t no_camera_shake;
    uint32_t gore_dead;
    uint32_t dismemberment;
    uint32_t dismemberment_chance;
    uint32_t no_criminal;
    uint32_t unlock_hidden;
    uint32_t custom_radio;
    uint32_t custom_radio_vol;
    uint32_t custom_radio_car_only;
    uint32_t gyro_aim;
    uint32_t fov_pct;
    uint32_t color_filter;
    uint32_t color_filter_strength;

    /* Wanted level controls (v1.2.1, default 0 / safe) */
    uint32_t never_wanted;
    uint32_t wanted_increase;
    uint32_t wanted_decrease;
};

void cp_config_defaults(struct cp_config *cfg);
void cp_config_clamp(struct cp_config *cfg);
int  cp_config_set_kv(struct cp_config *cfg, const char *key, const char *val);
int  cp_config_load(struct cp_config *cfg, const char *path);
int  cp_config_save(const struct cp_config *cfg, const char *path);
int  cp_config_save_atomic_preserve(const struct cp_config *cfg, const char *path);
int  cp_config_to_json(const struct cp_config *cfg, char *out, size_t cap);

#endif /* CP_CONFIG_H */
