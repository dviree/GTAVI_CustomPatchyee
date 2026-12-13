All-in-one payload for GTA VI (PPSA38500) on a jailbroken PS5. One ELF, configured in the Web UI at `http://127.0.0.1:47972/` (English).

**Contains**
- Pouyatalebian's GTAVI CustomPatch v1.2.1 (patches with stock-byte checks).
- Autosave every 5 minutes (`autosave`).
- Water sun fix (`water_sun_fix`): dims the sun path on water under clouds. Independent implementation of Diner0l's shader patch.
- HSgod's ViceTuner / GTAVI Unlock FPS v1.21 (tag `fd6394e`, unmodified) running inside the ELF (`vicetuner`, `vt_*` keys). Its settings are written to `/data/gtavi-unlockfps/fps.txt` and apply at the next game start.

**Defaults / Recommended settings**
ON: weather_fix, uncensored, max_strength, max_cardio, max_focus, max_relationship, max_criminal, close_fix, skip_intro, no_dark_edges, no_motion_blur, no_depth_of_field, no_lens_flare, autosave, water_sun_fix, vicetuner (60 FPS, 55 % resolution, refresh auto).
Everything else OFF.

**Files**
- `GTAVI_AllInOne_<version>.elf`: the payload.
- `config.txt`: optional. Same values as the defaults. Put it at `/data/gtavi_custom/config.txt` on the PS5 (FTP). Do not write `/data/gtavi-unlockfps/fps.txt` yourself; the ELF writes it from the Web UI settings.

**Use**
1. Delete an old `/data/gtavi_custom/config.txt` from another CustomPatch build, or replace it with `config.txt` from this release.
2. Load the ELF with your ELF loader (port 9021). Do not run the separate Unlock FPS v1.21 at the same time.
3. Start GTA VI. Logs: `/data/gtavi_custom/` and `/data/gtavi-unlockfps/gtavi-unlockfps.log`.

Not tested on hardware by the maintainer of this build.
