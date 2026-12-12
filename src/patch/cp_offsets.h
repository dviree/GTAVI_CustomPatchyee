/* cp_offsets.h -- Verified PPSA38500 (01.002.002, base 0x400000) RVAs & safety regions. */
#ifndef CP_OFFSETS_H
#define CP_OFFSETS_H

#define CP_VERSION      "1.2.0"
#define CP_LOCK_PORT    47971u
#define CP_TARGET_TITLE "PPSA38500"

#define CP_DATA_DIR     "/data/gtavi_custom"
#define CP_CONFIG_PATH  "/data/gtavi_custom/config.txt"
#define CP_LOG_PATH     "/data/gtavi_custom/custompatch.log"

/* PS5Farsisaz-GTA-VI (v9-Clean & Final) reserved .text tail ranges (STRICT BLACKLIST) */
#define VT_SUBTITLE_MAIN_START_RVA 0x08f692dcu
#define VT_SUBTITLE_MAIN_END_RVA   0x08f6aad0u
#define VT_SUBTITLE_RTL_START_RVA  0x08f6b000u
#define VT_SUBTITLE_RTL_END_RVA    0x08f6b320u

/* Active jump-trampoline slots when blob is in library handle */
#define VT_SUBTITLE_JUMPS_LO_START_RVA    0x08f692dcu
#define VT_SUBTITLE_JUMPS_LO_END_RVA      0x08f69400u
#define VT_SUBTITLE_JUMPS_HI_START_RVA    0x08f6aa60u
#define VT_SUBTITLE_JUMPS_HI_END_RVA      0x08f6aad0u
/* PS5Farsisaz-GTA-VI-Final.elf Cand 1 jumps (0x08f6b840..0x08f6b890, guard +-0x20) */
#define VT_SUBTITLE_FINAL_JUMPS_START_RVA 0x08f6b820u
#define VT_SUBTITLE_FINAL_JUMPS_END_RVA   0x08f6b8b0u

/* Relocated caves inside 0x08f69400..0x08f6aa60 (guarded by live cave_busy):
 *   mandy_lucia:     0x08f69400..0x08f69a6f
 *   no_clothing:     0x08f69a70..0x08f6a223
 *   weather_fix_xml: 0x08f6a230..0x08f6a42a */
#define VT_MANDY_CAVE_START_RVA    0x08f69400u
#define VT_MANDY_CAVE_END_RVA      0x08f69a70u
#define VT_NOCLOTH_CAVE_START_RVA  0x08f69a70u
#define VT_NOCLOTH_CAVE_END_RVA    0x08f6a223u
#define VT_WXML_CAVE_START_RVA     0x08f6a230u
#define VT_WXML_CAVE_END_RVA       0x08f6a42au

/* ProFix 11.60 stubbed libSceVideoOut GOT slots */
#define PROFIX_STUB_GOT_1_RVA      0x0a3eaa60u
#define PROFIX_STUB_GOT_2_RVA      0x0a3eaa68u

/* Relocated Max Criminal Profile cave */
#define VT_MAX_CRIM_CAVE_RVA       0x08f6ad00u
#define VT_MAX_CRIM_CAVE_SIZE      425u

/* Sky & Side Darkening Fix (5 sites -> immutable .rodata 32B constants) */
#define VT_SKY_CONST_RVA           0x09c88ea0u
#define VT_SKY_FIX_COUNT           5u

/* Weather Forecast skip (CWeatherForecast::GetForecastForDate, 3B: xor eax,eax; ret) */
#define WEATHER_FIX_RVA            0x053bb0f0u
#define WEATHER_FIX_LEN            3u

/* Close-game CE-108255-1 fix (SAVEDATAA00 / SPACECHECK00.dat probe bypass, 7B) */
#define CLOSE_FIX_RVA              0x065742c0u
#define CLOSE_FIX_LEN              7u

/* CustomPatch v1.2.0 runtime & own_block (256 KB RWX inside GTA VI, 0-byte subtitle overlap) */
#define CP_OWN_BLOCK_RVA           0x0e800000u
#define CP_OWN_BLOCK_SIZE          0x00040000u
#define CP_OL_CAVE_RVA             0x08f6aad0u
#define CP_OL_HOOK_RVA             0x08412402u
#define CP_OL_BSS_RVA              0x0e7c6400u
#define CP_G29_BSS_SCRATCH_RVA     0x0e7c6440u
#define CP_BSS_FLAG_UW_RVA         0x0e7c6482u
#define CP_BSS_FLAG_FOV_RVA        0x0e7c6483u
#define CP_BSS_FLAG_RADIO_RVA      0x0e7c6484u
#define CP_BSS_FLAG_UNLOCK_RVA     0x0e7c6485u
#define CP_FOV_BSS_3RD_RVA         0x0e7c6490u
#define CP_FOV_BSS_1ST_RVA         0x0e7c6498u
#define CP_RADIO_CLONE_STATION_RVA 0x0e810000u
#define CP_RADIO_CLONE_ASSET_RVA   0x0e810800u
#define CP_RADIO_STR_RVA           0x0e811200u
#define CP_RADIO_CAP_BSS_RVA       0x0e7c7180u
#define CP_RADIO_ST_BSS_RVA        0x0e7c6e00u
#define CP_RADIO_CAVE_RVA          0x0e802800u
#define CP_RADIO_CAP_RVA           0x0e802300u
#define CP_RADIO_BLANK_RVA         0x0e802400u
#define CP_RADIO_ICONHOOK_RVA      0x0e803400u
#define CP_DISM_FLOAT_RVA          0x0e803038u
#define CP_GYRO_PARAMS_RVA         0x0e800800u
#define CP_CF_OBJ_RVA              0x0e801000u
#define CP_FREECAM_BSS_RVA         0x0e7c7e00u

#endif /* CP_OFFSETS_H */
