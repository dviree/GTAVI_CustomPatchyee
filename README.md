# GTA VI CustomPatch (`GTAVI_CustomPatch`)

[![Release](https://img.shields.io/github/v/release/Pouyatalebian/GTAVI_CustomPatch?color=ff2e97&label=Release)](https://github.com/Pouyatalebian/GTAVI_CustomPatch/releases/latest)
[![Platform](https://img.shields.io/badge/Platform-PS5%20FW%2011.60-0070d1)](https://github.com/Pouyatalebian/GTAVI_CustomPatch)
[![Game](https://img.shields.io/badge/Target-PPSA38500%20v01.002.002-00e5ff)](https://github.com/Pouyatalebian/GTAVI_CustomPatch)
[![WebUI](https://img.shields.io/badge/Offline%20WebUI-Port%2047972-1f6247)](https://github.com/Pouyatalebian/GTAVI_CustomPatch)
[![Upstream](https://img.shields.io/badge/Forked%20from-ZiZc3%2FVI--Patch-6e5494)](https://github.com/ZiZc3/VI-Patch)

**GTA VI CustomPatch** (`By Põùýæ`) is a lightweight, standalone PS5 daemon and offline WebUI patcher for **Grand Theft Auto VI (`PPSA38500` v01.002.002)** on **PS5 Firmware 11.60**, forked from [`ZiZc3/VI-Patch`](https://github.com/ZiZc3/VI-Patch).

It runs silently in the background, watches for `PPSA38500` launches, verifies stock game bytes before writing, avoids subtitle/co-resident payload memory collisions, and exposes a DualSense-friendly offline WebUI on port **`47972`**.

> 🌐 [خلاصه فارسی و راهنمای سریع (Persian Summary)](#persian-summary)

---

## Specifications

| Item | Value |
| :--- | :--- |
| **Author** | `Põùýæ` (forked from [`ZiZc3/VI-Patch`](https://github.com/ZiZc3/VI-Patch)) |
| **Current Version** | `v1.2.1` |
| **Target Title / Version** | `PPSA38500` — `01.002.002` (Base `0x400000`) |
| **Tested PS5 Firmware** | `11.60` (built with `ps5-payload-sdk` / `prospero-clang`) |
| **Lock Port / WebUI Port** | `47971` (UDP instance lock) · `47972` (TCP HTTP WebUI) |
| **Config & Log Paths** | `/data/gtavi_custom/config.txt` · `/data/gtavi_custom/custompatch.log` |
| **Custom Radio Folders** | `/data/vi-patch/radio/` · `/data/gtavi_custom/radio/` · `/mnt/usb*/radio/` |
| **Own RWX Block** | `0x0e800000..0x0e840000` (`256 KB` inside `PPSA38500`) |

---

## Key Architecture & Safety Guarantees

- **Zero `SIGSTOP` / `SIGCONT`:** Never suspends the game process while applying patches.
- **Stock Byte Verification (`stock_check=MATCH`):** Every patch site verifies original `PPSA38500` (`01.002.002`) bytes before patching and skips mismatched sites safely.
- **Subtitle & Co-Resident Blacklist:** Strictly reserves `.text` tail regions (`0x08f692dc..0x08f6aad0`, `0x08f6b000..0x08f6b320`, and `0x08f6b820..0x08f6b8b0`) and runs live `cave_busy` checks so co-resident Persian subtitle payloads remain untouched.
- **Dedicated Ports (`47971` / `47972`):** Isolated from `VI-Patch` ports (`47961` / `47261` / `47991` / `8099`).
- **Auto-Reload on Every Game Launch:** Re-reads `/data/gtavi_custom/config.txt` whenever `PPSA38500` starts and resets runtime state cleanly when the game exits.
- **DualSense-Optimized Offline WebUI:** Built specifically for PS5 `WebKit2` (`http://127.0.0.1:47972/` or `http://<PS5-IP>:47972/`), with full D-pad navigation (`✕` toggle/step, `□` Save, `△` Recommended Preset, `○` Close) and automatic browser launch (`web_auto_open=1`).

---

## Included Patches & Features (`src/`)

All options are persisted as `key=value` entries in `/data/gtavi_custom/config.txt` and controllable live or pre-launch from the WebUI:

### 1. Essential Fixes
- `weather_fix` — Full 181-day weather cycle fix (default ON)
- `sky_fix` — Sky & side darkening fix across 5 sites using immutable `.rodata` (`0x09c88ea0`) (default ON)
- `close_fix` — Prevents game close hang / `CE-108255-1` (`0x065742c0`) (default ON)
- `weather_fix_classic` — Classic weather cycle fix
- `weather_fix_xml` — XML-style story weather fix

### 2. Frame Rate, Resolution & PS5 Pro
- `fps_60` / `fps_40` — 60 FPS cap removal / 40 FPS lock
- `res_1080p` / `res_720p` — Render target presets (`1080p` / `720p`)
- `ps5_pro_pssr` / `ps5_pro_taa` — Base PS5 preset on PS5 Pro with PSSR or TAA

### 3. Graphics, Visuals, Ultrawide & Color Filters
- `no_motion_blur`, `no_depth_of_field`, `no_vignette` (default ON), `no_dark_edges`, `no_bloom`, `no_lens_flare`
- `ultrawide_21_9` / `ultrawide_32_9` — Ultrawide aspect ratio support
- `fov_pct` — Custom third/first-person FOV percentage (`0` = off, `35..400`)
- `color_filter` & `color_filter_strength` (`0..10`) — Live color grading with 11 presets (`0` Off, `1` Vice Neon, `2` Miami Pink, `3` Mexico Filter, `4` Golden Hour, `5` Synthwave, `6` Noir, `7` Old Film, `8` Night Vision, `9` Bleach, `10` Cold Blue, `11` Matrix)

### 4. Camera, Gameplay & Action
- `first_person` — First-person toggle (`R3 + D-pad Right`) (default ON)
- `freecam` — Relocated Freecam (`0x0e804000`), compatible with `max_criminal` and `gyro_aim`
- `no_camera_shake` — Disables camera shake
- `gyro_aim` — Motion-sensor aiming
- `dismemberment`, `dismemberment_chance` (`0..100%`), `gore_dead` — Gore and explosion dismemberment controls
- `unlock_hidden` — Unlocks hidden in-game settings menus
- `skip_intro` — Skips Rockstar startup intro movie
- `uncensored` — Restores uncensored content (default ON)

### 5. Custom Radio
- `custom_radio`, `custom_radio_vol` (`0..10`), `custom_radio_car_only` — Plays local `MP3`, `FLAC`, `WAV`, and `OGG` files from `/data/vi-patch/radio/`, `/data/gtavi_custom/radio/`, or `/mnt/usb*/radio/` on the **Custom** station in the radio wheel (deploys embedded `vi-radio.elf` to `/data/gtavi_custom/vi-radio.elf`).

### 6. Cheats, Stats & Wanted Level (`v1.2.1`)
- `unlimited_cash_20k` (default ON), `no_money_decrease`
- `max_relationship` (default ON), `max_criminal`, `no_criminal`
- `max_strength`, `max_cardio`, `max_focus`
- `never_wanted` — Disables police pursuit (mutually exclusive with star steppers)
- `wanted_increase` (`L3 + D-pad Up`) — Adds `+1` wanted star (up to `5`)
- `wanted_decrease` (`L3 + D-pad Down`) — Removes `-1` wanted star (down to `0`)

### 7. Character Models & Clothing
- `no_clothing` — Toggle character clothing (`Hold D-pad Down + R3`) (default ON)
- `mandy_lucia` (default ON) / `vicky_lucia` — Replace Lucia with Mandy or Vicky

---

## Installation & Usage on PS5 (FW 11.60)

> Make sure `elfldr` (port `9021`), `kstuff`, and `ShadowMount+` are already loaded on your PS5.

### Method A: Y2JB / WebKit Autoloader (`autoload.txt`)
1. Copy `GTAVI_CustomPatch_v1.2.1.elf` to `/data/ps5_autoloader/` on your PS5 (via FTP) or into `ps5_autoloader/` on a USB drive.
2. Add it at the end of `autoload.txt` after `sm1.7b12.elf` (with a short delay so ShadowMount finishes initial scanning):
   ```text
   sm1.7b12.elf
   !3000
   GTAVI_CustomPatch_v1.2.1.elf
   ```
3. Run your Y2JB or WebKit Autoloader entrypoint.

### Method B: PS5 Payload Manager (`pldmgr`)
1. Copy `GTAVI_CustomPatch_v1.2.1.elf` into `/data/ps5_autoloader/` (or your `pldmgr` payloads folder).
2. Open **Payload Manager** on the PS5 or via its web panel and launch `GTAVI_CustomPatch_v1.2.1.elf` before starting GTA VI.

### Method C: Direct Send via `elfldr` (Port `9021`)
Send the ELF straight from a PC on the same network:
```bash
nc <PS5-IP> 9021 < GTAVI_CustomPatch_v1.2.1.elf
```

### Opening the Offline WebUI
- **On PS5:** When `web_auto_open=1` (default), the PS5 browser opens `http://127.0.0.1:47972/` automatically if the game is not running.
- **From PC or Phone:** Open `http://<PS5-IP>:47972/` in any browser on the same LAN/hotspot.
- **API Endpoints:** `GET /` (WebUI), `GET /api/state` (JSON status + config + parsed patch results), `POST /api/save` (atomic save to `/data/gtavi_custom/config.txt`).

---

## Building from Source

Requires [`ps5-payload-sdk`](https://github.com/ps5-payload-dev/sdk) (`PS5_PAYLOAD_SDK` environment variable set and `prospero-clang` available in `PATH`):

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
make -C src clean
make -C src
```

The Makefile compiles with `-Wall -Wextra -Werror -Os`, links `-lSceSystemService -lSceUserService`, strips unneeded symbols, and outputs `GTAVI_CustomPatch_v1.2.1.elf` in both `src/` and the repository root.

---

## Troubleshooting

- **WebUI does not open (`http://<PS5-IP>:47972` unreachable):**
  Check `/data/gtavi_custom/custompatch.log` via FTP. Another instance may already hold UDP lock port `47971`.
- **Changes saved in WebUI did not take effect mid-game:**
  Static binary patches apply at game launch (`PPSA38500` attach). Save your settings, close GTA VI, and relaunch it (runtime parameters like `fov_pct`, `color_filter`, `custom_radio`, and `wanted_*` sync live when `own_block` is active).
- **`CONFLICT(cave_busy)` or `CONFLICT(subtitle_blacklist)` in WebUI status:**
  This is intentional protection—CustomPatch detected occupied cave bytes (such as a co-resident subtitle payload) and skipped overwriting that region to prevent a crash.
- **Game version mismatch (`stock_check=MISMATCH`):**
  Verify your dump/FPKG is `PPSA38500` version `01.002.002`.

---

## Credits & Upstream Attribution

`GTAVI_CustomPatch` is forked from **[`ZiZc3/VI-Patch`](https://github.com/ZiZc3/VI-Patch)**. All core GTA VI patch discoveries and upstream modules are credited to their respective authors:

- **ZiZc3** — Upstream [`VI-Patch`](https://github.com/ZiZc3/VI-Patch) project
- **illusionyy** — PS Patch System
- **Eizovoid** — Close game fix (`CE-108255-1`)
- **idarius & TaPiOn-** — Weather fix research
- **Criminal** — 60 FPS patch, frame-time fix, PS5 Pro presets
- **HSgod** — 30 FPS cap & render resolution research
- **OverkillLabs3** — No Dark Edges research & patch
- **Kemerd / Broadside-RT** — Projection method for FOV
- **SoftCastleCode** — Freecam, No Clothing fix, Color Filters, Mandy/Vicky save handling
- **Swordpdf** — 120 Hz timing
- **mackron (`dr_libs`) & Sean Barrett (`stb_vorbis`)** — MP3, FLAC, WAV, and OGG decoders
- **gfgerard (`Gyro4All`)** — Gyro aim camera method
- **lowbit** — Custom Radio wheel song names, R2/L2 skip, stereo & loudness levelling

---

<a id="persian-summary"></a>

## خلاصه فارسی (`GTAVI_CustomPatch`)

**`GTAVI_CustomPatch`** (ساخته‌شده توسط **Põùýæ** و فورک‌شده از پروژه‌ی [`ZiZc3/VI-Patch`](https://github.com/ZiZc3/VI-Patch)) یک پیلود سبک و مستقل برای کنسول **PS5 (فریمور `11.60`)** و بازی **GTA VI (`PPSA38500` نسخه `01.002.002`)** است که تنظیمات و پچ‌های بازی را از طریق یک **پنل وب آفلاین روی پورت `47972`** و فایل `/data/gtavi_custom/config.txt` مدیریت می‌کند.

### ویژگی‌های کلیدی نسخه `v1.2.1`
- **ایمنی و عدم تداخل با فارسی‌ساز:** پیش از اعمال هر پچ بایت‌های اصلی بازی چک می‌شوند (`stock_check=MATCH`)، هیچ `SIGSTOP/SIGCONT` استفاده نمی‌شود و ناحیه حافظه‌ی پچ‌های فارسی‌ساز (`0x08f692dc..0x08f6aad0` و `0x08f6b000..0x08f6b320`) کاملاً محافظت شده است.
- **کنترل سطح تعقیب پلیس (جدید در `v1.2.1`):** قابلیت `Never Wanted` (حذف کامل پلیس) و افزایش/کاهش لحظه‌ای ستاره پلیس با دسته داخل بازی (`L3 + D-pad Up` و `L3 + D-pad Down`).
- **پچ‌های گرافیکی، فریم‌ریت و گیم‌پلی:** `60/40 FPS`، وضوح `1080p/720p`، پروفایل‌های `PS5 Pro (PSSR/TAA)`، نسبت عریض `21:9` و `32:9`، حذف تاری حرکت/عمق میدان/لرزش/لبه تیره، ۱۱ فیلتر رنگ زنده، دوربین آزاد (`Freecam`)، نشانه ژیروسکوپ، رادیو اختصاصی، تنظیمات `FOV %`، فیکس آب‌وهوا، فیکس آسمان و فیکس کرش بستن بازی (`CE-108255-1`).
- **دو فایل باینری در Release:**
  1. `GTAVI_CustomPatch_v1.2.1.elf` — نسخه استاندارد رسمی `v1.2.1`.
  2. `GTAVI_CustomPatch_v1.2.1_PS5Farsisaz.elf` — همان نسخه `v1.2.1` با بج غیرقابل‌کلیک `PS5Farsisaz.ir` در هدر WebUI.

### روش اجرای سریع روی PS5
1. فایل `.elf` را به `/data/ps5_autoloader/` منتقل کنید و در انتهای `autoload.txt` بعد از `sm1.7b12.elf` قرار دهید (با تاخیر `!3000`) **یا** از **Payload Manager** اجرا کنید **یا** مستقیم به پورت `9021` (`elfldr`) بفرستید.
2. پنل تنظیمات به‌صورت خودکار روی کنسول باز می‌شود؛ از گوشی یا کامپیوتر هم می‌توانید به آدرس `http://<PS5-IP>:47972` بروید، تنظیمات دلخواه را با دکمه مربع (`□`) ذخیره کنید و سپس بازی را اجرا نمایید.
