<p align="right">
  <a href="README.md"><img src="https://img.shields.io/badge/Language-English-0070d1?style=for-the-badge" alt="English"></a>
  <a href="README.fa.md"><img src="https://img.shields.io/badge/%D8%B2%D8%A8%D8%A7%D9%86-%D9%81%D8%A7%D8%B1%D8%B3%DB%8C-ff2e97?style=for-the-badge" alt="فارسی"></a>
</p>

# GTAVI_CustomPatch

Custom PS5 background patcher and offline WebUI for **GTA VI (`PPSA38500` v01.002.002)** on **PS5 Firmware 11.60**, forked from [ZiZc3/VI-Patch](https://github.com/ZiZc3/VI-Patch) by **Põùýæ**.

> **This fork (dviree):** Pouya's CustomPatch v1.2.1 unchanged, with an English Web UI and Autosave every 5 minutes (`autosave`, on by default).
> **PS5 Payload Manager:** Settings → enable **Multiple Payload Sources** → add
> `https://raw.githubusercontent.com/dviree/GTAVI_CustomPatchyee/main/repo.json`
> Updates arrive automatically with every release.


This fork strips out the heavy/conflict-prone stuff and keeps a clean daemon that watches for `PPSA38500` to launch, verifies original bytes before touching memory, stays out of subtitle payload caves, and gives you an offline control panel on port `47972` that works fine with a DualSense in the PS5 browser.

## What's different in this fork

- **Safe to run alongside subtitle payloads:** Reserves the `.text` tail regions (`0x08f692dc..0x08f6aad0`, `0x08f6b000..0x08f6b320`, `0x08f6b820..0x08f6b8b0`) and runs live `cave_busy` checks before writing, so co-resident Persian subtitle payloads (like `v9-Clean`) don't collide or crash.
- **No `SIGSTOP` / `SIGCONT`:** Doesn't freeze the game process while patching. Every site checks stock `01.002.002` bytes first (`stock_check=MATCH`) and skips cleanly if something doesn't match.
- **Separate ports & config path:** Uses UDP `47971` (instance lock) and TCP `47972` (WebUI) instead of VI-Patch's ports, and reads `/data/gtavi_custom/config.txt` on every game launch.
- **Wanted level controls (`v1.2.1`):** Added `never_wanted` plus live star steppers (`L3 + D-pad Up` / `L3 + D-pad Down`) relocated into our own `256 KB` block (`0x0e800000..0x0e840000`).

## Quick info

| | |
| :--- | :--- |
| **Game** | GTA VI `PPSA38500` (`01.002.002`, base `0x400000`) |
| **Tested FW** | PS5 `11.60` (built with `ps5-payload-sdk` / `prospero-clang`) |
| **Ports** | `47971` (UDP lock) / `47972` (WebUI) |
| **Config / Log** | `/data/gtavi_custom/config.txt` / `/data/gtavi_custom/custompatch.log` |
| **Custom Radio** | `/data/vi-patch/radio/`, `/data/gtavi_custom/radio/`, `/mnt/usb*/radio/` |

## Setup on PS5

Make sure `elfldr` (`9021`), `kstuff`, and `ShadowMount+` are already loaded.

**1. Autoloader (`Y2JB` / `WebKit Autoloader`)**

Drop the `.elf` into `/data/ps5_autoloader/` (or `ps5_autoloader/` on USB) and add it at the bottom of `autoload.txt` after `sm1.7b12.elf`:

```text
sm1.7b12.elf
!3000
GTAVI_CustomPatch_v1.2.1.elf
```

*(If you leave `web_auto_open=1` on, `!4000` is a bit safer so the browser opens after the autoloader finishes closing.)*

**2. Payload Manager or `elfldr`**

You can also launch it manually from `pldmgr` or send it straight over the network before starting the game:

```bash
nc <PS5-IP> 9021 < GTAVI_CustomPatch_v1.2.1.elf
```

## Using the WebUI (`47972`)

If the game isn't running yet and `web_auto_open=1` (default), the PS5 browser pops open `http://127.0.0.1:47972/` on its own. You can also open `http://<PS5-IP>:47972/` from a phone or PC on the same network.

- D-pad moves focus, `✕` toggles/steps options, `□` saves to `/data/gtavi_custom/config.txt`, `△` applies the recommended preset, `○` closes.
- Most static patches apply when `PPSA38500` launches, so if you change them while playing, save and restart the game. Runtime values (`fov_pct`, `color_filter`, `custom_radio`, and `wanted_*`) update live when `own_block` is active.
- Endpoints if you need them: `GET /`, `GET /api/state`, `POST /api/save`.

> **Two binaries in Releases (`v1.2.1`):**
> - `GTAVI_CustomPatch_v1.2.1.elf` is the standard build from this repo.
> - `GTAVI_CustomPatch_v1.2.1_PS5Farsisaz.elf` is the exact same build with a static (non-clickable) `PS5Farsisaz.ir` badge in the WebUI header.

## Available options (`config.txt`)

Options marked `(default)` are enabled on a fresh install:

**Fixes**
- `weather_fix` `(default)`: 181-day weather cycle fix
- `sky_fix` `(default)`: sky and side darkening fix across 5 sites using immutable `.rodata` (`0x09c88ea0`)
- `close_fix` `(default)`: prevents game close hang / `CE-108255-1` (`0x065742c0`)
- `weather_fix_classic`, `weather_fix_xml`: alternative weather fixes

**Frame rate, resolution & PS5 Pro**
- `fps_60`, `fps_40`: 60 FPS unlock / 40 FPS cap
- `res_1080p`, `res_720p`: lower render targets
- `ps5_pro_pssr`, `ps5_pro_taa`: base PS5 mode on PS5 Pro (PSSR or TAA)

**Visuals & camera**
- `no_motion_blur` `(default)`, `no_depth_of_field` `(default)`, `no_vignette` `(default)`, `no_dark_edges`, `no_bloom`, `no_lens_flare`
- `ultrawide_21_9`, `ultrawide_32_9`
- `fov_pct`: `0` (off) or `35..400`
- `color_filter` (`0..11`) & `color_filter_strength` (`0..10`): Off, Vice Neon, Miami Pink, Mexico Filter, Golden Hour, Synthwave, Noir, Old Film, Night Vision, Bleach, Cold Blue, Matrix
- `first_person` `(default)`: toggle with `R3 + D-pad Right`
- `freecam`: relocated to `0x0e804000` (works alongside `max_criminal` and `gyro_aim`)
- `no_camera_shake`, `gyro_aim`
- `dismemberment`, `dismemberment_chance` (`0..100`, default `100`), `gore_dead`
- `unlock_hidden`, `skip_intro`, `uncensored` `(default)`

**Custom radio**
- `custom_radio`, `custom_radio_vol` (`0..10`, default `10`), `custom_radio_car_only` `(default)`: drops embedded `vi-radio.elf` into `/data/gtavi_custom/vi-radio.elf` and plays `MP3`, `FLAC`, `WAV`, or `OGG` tracks on the **Custom** radio station.

**Cheats, wanted level & characters**
- `unlimited_cash_20k` `(default)`, `no_money_decrease`
- `max_relationship` `(default)`, `max_criminal`, `no_criminal`
- `max_strength`, `max_cardio`, `max_focus`
- `never_wanted`: disables police wanted level (incompatible with star steppers)
- `wanted_increase` (`L3 + D-pad Up`) / `wanted_decrease` (`L3 + D-pad Down`): add or remove 1 star (`0..5`)
- `no_clothing` `(default)`: toggle with `Hold D-pad Down + R3`
- `mandy_lucia` `(default)` / `vicky_lucia`: swap Lucia's model

## Common issues

- **WebUI won't open:** Check `/data/gtavi_custom/custompatch.log` over FTP. Usually another instance is already bound to UDP `47971`.
- **`CONFLICT(cave_busy)` or `CONFLICT(subtitle_blacklist)` in WebUI:** Normal safety behavior. Another payload already owns those bytes, so CustomPatch skipped that region instead of crashing the game.
- **`stock_check=MISMATCH`:** Double check your dump/FPKG is `PPSA38500` `01.002.002`.

## Building

Requires [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) (`PS5_PAYLOAD_SDK` set and `prospero-clang` in `PATH`):

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
make -C src clean && make -C src
```

Outputs `GTAVI_CustomPatch_v1.2.1.elf` in both `src/` and the repo root.

## Credits

Forked from [ZiZc3/VI-Patch](https://github.com/ZiZc3/VI-Patch). All underlying game research and modules belong to their original authors:

- **ZiZc3**: [VI-Patch](https://github.com/ZiZc3/VI-Patch)
- **illusionyy**: PS Patch System
- **Eizovoid**: Close game fix (`CE-108255-1`)
- **idarius & TaPiOn-**: Weather fix
- **Criminal**: 60 FPS patch, frame-time fix, PS5 Pro presets
- **HSgod**: 30 FPS cap & render resolution
- **OverkillLabs3**: No Dark Edges
- **Kemerd / Broadside-RT**: FOV projection method
- **SoftCastleCode**: Freecam, No Clothing fix, Color Filters, Mandy/Vicky save handling
- **Swordpdf**: 120 Hz timing
- **mackron (`dr_libs`) & Sean Barrett (`stb_vorbis`)**: MP3, FLAC, WAV, OGG decoders
- **gfgerard (`Gyro4All`)**: Gyro aim camera method
- **lowbit**: Custom Radio wheel names, R2/L2 skip, stereo & loudness levelling
