<p align="right">
  <a href="README.md"><img src="https://img.shields.io/badge/Language-English-555555?style=for-the-badge" alt="English"></a>
  <a href="README.fa.md"><img src="https://img.shields.io/badge/%D8%B2%D8%A8%D8%A7%D9%86-%D9%81%D8%A7%D8%B1%D8%B3%DB%8C-ff2e97?style=for-the-badge" alt="فارسی"></a>
</p>

# GTAVI_CustomPatch

پچ‌کننده پس‌زمینه و پنل وب آفلاین برای **GTA VI (`PPSA38500` نسخه `01.002.002`)** روی **PS5 فریمور `11.60`**، فورک‌شده از پروژه‌ی [ZiZc3/VI-Patch](https://github.com/ZiZc3/VI-Patch) توسط **Põùýæ**.

این نسخه بخش‌های سنگین و تداخل‌زا را کنار می‌گذارد و یک پیلود سبک می‌سازد که با اجرای `PPSA38500` وارد عمل می‌شود، قبل از نوشتن پچ بایت‌های اصلی بازی را چک می‌کند، به محدوده حافظه‌ی فارسی‌سازها دست نمی‌زند و یک پنل وب آفلاین روی پورت `47972` بالا می‌آورد که داخل مرورگر خود PS5 هم راحت با دسته کنترل می‌شود.

## تفاوت‌های این نسخه با پروژه اصلی

- **سازگار با فارسی‌سازهای مقیم حافظه:** انتهای بخش `.text` یعنی بازه‌های `0x08f692dc..0x08f6aad0`، `0x08f6b000..0x08f6b320` و `0x08f6b820..0x08f6b8b0` را رزرو نگه می‌دارد و قبل از نوشتن با چک زنده `cave_busy` مطمئن می‌شود با پیلود زیرنویس (مثل `v9-Clean`) تداخلی پیش نیاید.
- **بدون `SIGSTOP` / `SIGCONT`:** وسط اجرای بازی پروسس را فریز نمی‌کند. هر پچ اول بایت‌های نسخه `01.002.002` را چک می‌کند (`stock_check=MATCH`) و اگر بایت‌ها نخواند، همان بخش را رد می‌کند تا بازی کرش نکند.
- **پورت و مسیر کانفیگ جدا:** برای جلوگیری از تداخل با پورت‌های VI-Patch، روی پورت `47971` (قفل UDP) و `47972` (پنل وب TCP) بالا می‌آید و هر بار با باز شدن بازی فایل `/data/gtavi_custom/config.txt` را دوباره می‌خواند.
- **کنترل سطح پلیس (`v1.2.1`):** گزینه `never_wanted` و تغییر لحظه‌ای ستاره پلیس با دسته (`L3 + D-pad Up` و `L3 + D-pad Down`) داخل بلوک اختصاصی `256 KB` در آدرس `0x0e800000..0x0e840000` اضافه شده است.

## مشخصات سریع

| مورد | مقدار |
| :--- | :--- |
| **بازی هدف** | GTA VI `PPSA38500` (`01.002.002`، بیس `0x400000`) |
| **فریمور تست‌شده** | PS5 `11.60` (کامپایل با `ps5-payload-sdk` / `prospero-clang`) |
| **پورت‌ها** | `47971` (قفل اجرا) / `47972` (پنل وب) |
| **کانفیگ و لاگ** | `/data/gtavi_custom/config.txt` و `/data/gtavi_custom/custompatch.log` |
| **پوشه‌های رادیو اختصاصی** | `/data/vi-patch/radio/`، `/data/gtavi_custom/radio/`، `/mnt/usb*/radio/` |

## نحوه اجرا روی PS5

قبل از اجرا مطمئن شوید `elfldr` (پورت `9021`)، `kstuff` و `ShadowMount+` روی کنسول لود شده باشند.

**۱. اجرا از طریق Autoloader (`Y2JB` یا `WebKit Autoloader`)**

فایل `.elf` را در `/data/ps5_autoloader/` (یا پوشه `ps5_autoloader/` فلش) کپی کنید و در انتهای `autoload.txt` بعد از `sm1.7b12.elf` قرار دهید:

```text
sm1.7b12.elf
!3000
GTAVI_CustomPatch_v1.2.1.elf
```

*(اگر `web_auto_open=1` روشن باشد، گذاشتن `!4000` مطمئن‌تر است تا باز شدن مرورگر با بسته شدن اوتولودر تداخل نکند.)*

**۲. اجرا با Payload Manager یا ارسال مستقیم (`elfldr`)**

می‌توانید فایل را از **Payload Manager** اجرا کنید یا قبل از باز کردن بازی مستقیم از کامپیوتر روی پورت `9021` بفرستید:

```bash
nc <PS5-IP> 9021 < GTAVI_CustomPatch_v1.2.1.elf
```

## کار با پنل وب (`47972`)

وقتی بازی هنوز باز نیست و `web_auto_open=1` (حالت پیش‌فرض) فعال باشد، مرورگر کنسول خودش آدرس `http://127.0.0.1:47972/` را باز می‌کند. از گوشی یا کامپیوتر روی همان شبکه هم می‌توانید آدرس `http://<PS5-IP>:47972/` را باز کنید.

- حرکت با D-pad، تغییر گزینه با `✕`، ذخیره در `/data/gtavi_custom/config.txt` با `□`، پروفایل پیشنهادی با `△` و بستن پنل با `○`.
- پچ‌های استاتیک موقع باز شدن بازی اعمال می‌شوند؛ اگر وسط بازی آن‌ها را تغییر دادید، ذخیره کنید و بازی را ببندید و دوباره باز کنید. گزینه‌های زنده (`fov_pct`، `color_filter`، `custom_radio` و `wanted_*`) در صورت فعال بودن `own_block` همان لحظه اعمال می‌شوند.
- مسیرهای API در صورت نیاز: `GET /`، `GET /api/state` و `POST /api/save`.

> **تفاوت دو فایل در بخش Releases (`v1.2.1`):**
> - `GTAVI_CustomPatch_v1.2.1.elf`: نسخه استاندارد پروژه.
> - `GTAVI_CustomPatch_v1.2.1_PS5Farsisaz.elf`: دقیقاً همان نسخه با یک بج متنی غیرقابل‌کلیک `PS5Farsisaz.ir` در بالای هدر پنل وب.

## گزینه‌های قابل تنظیم (`config.txt`)

مواردی که کنارشان `(پیش‌فرض روشن)` نوشته شده در حالت اولیه فعال هستند:

**فیکس‌های اصلی**
- `weather_fix` `(پیش‌فرض روشن)`: اصلاح چرخه کامل آب‌وهوا (۱۸۱ روزه)
- `sky_fix` `(پیش‌فرض روشن)`: رفع تاریکی آسمان و لبه‌ها در ۵ نقطه با استفاده از `.rodata` ثابت (`0x09c88ea0`)
- `close_fix` `(پیش‌فرض روشن)`: رفع گیر کردن و کرش `CE-108255-1` هنگام بستن بازی (`0x065742c0`)
- `weather_fix_classic` و `weather_fix_xml`: حالت‌های جایگزین فیکس آب‌وهوا

**فریم‌ریت، وضوح و PS5 Pro**
- `fps_60` و `fps_40`: باز کردن فریم‌ریت ۶۰ یا قفل ۴۰ فریم
- `res_1080p` و `res_720p`: تغییر رزولوشن رندر به 1080p یا 720p
- `ps5_pro_pssr` و `ps5_pro_taa`: اجرای پروفایل PS5 معمولی روی PS5 Pro با PSSR یا TAA

**گرافیک و دوربین**
- `no_motion_blur` `(پیش‌فرض روشن)`، `no_depth_of_field` `(پیش‌فرض روشن)`، `no_vignette` `(پیش‌فرض روشن)`، `no_dark_edges`، `no_bloom`، `no_lens_flare`
- `ultrawide_21_9` و `ultrawide_32_9`: پشتیبانی مانیتورهای عریض
- `fov_pct`: تغییر زاویه دید (`0` خاموش، یا `35..400`)
- `color_filter` (`0..11`) و `color_filter_strength` (`0..10`): ۱۱ فیلتر رنگ زنده (Off، Vice Neon، Miami Pink، Mexico Filter، Golden Hour، Synthwave، Noir، Old Film، Night Vision، Bleach، Cold Blue، Matrix)
- `first_person` `(پیش‌فرض روشن)`: حالت اول‌شخص با `R3 + D-pad Right`
- `freecam`: دوربین آزاد منتقل‌شده به `0x0e804000` (سازگار با `max_criminal` و `gyro_aim`)
- `no_camera_shake`، `gyro_aim` (نشانه‌گیری با ژیروسکوپ)
- `dismemberment`، `dismemberment_chance` (`0..100`، پیش‌فرض `100`)، `gore_dead`
- `unlock_hidden` (باز کردن منوهای مخفی بازی)، `skip_intro`، `uncensored` `(پیش‌فرض روشن)`

**رادیو اختصاصی**
- `custom_radio`، `custom_radio_vol` (`0..10`، پیش‌فرض `10`)، `custom_radio_car_only` `(پیش‌فرض روشن)`: فایل `vi-radio.elf` را در `/data/gtavi_custom/vi-radio.elf` قرار می‌دهد و فایل‌های `MP3`، `FLAC`، `WAV` و `OGG` را روی ایستگاه **Custom** پخش می‌کند.

**تقلب، سطح پلیس و شخصیت‌ها**
- `unlimited_cash_20k` `(پیش‌فرض روشن)`، `no_money_decrease`
- `max_relationship` `(پیش‌فرض روشن)`، `max_criminal`، `no_criminal`
- `max_strength`، `max_cardio`، `max_focus`
- `never_wanted`: حذف کامل تعقیب پلیس (همزمان با تغییر ستاره کار نمی‌کند)
- `wanted_increase` (`L3 + D-pad Up`) و `wanted_decrease` (`L3 + D-pad Down`): کم و زیاد کردن ستاره پلیس بین `0` تا `5`
- `no_clothing` `(پیش‌فرض روشن)`: تغییر وضعیت لباس با نگه داشتن `D-pad Down + R3`
- `mandy_lucia` `(پیش‌فرض روشن)` / `vicky_lucia`: جایگزینی مدل لوسیا با مندی یا ویکی

## رفع مشکل‌های رایج

- **پنل وب باز نمی‌شود:** از طریق FTP فایل `/data/gtavi_custom/custompatch.log` را چک کنید. معمولاً یک نمونه قبلی پورت UDP `47971` را گرفته است.
- **خطای `CONFLICT(cave_busy)` یا `CONFLICT(subtitle_blacklist)` در پنل:** این موضوع طبیعی و برای ایمنی است؛ یعنی فضای موردنظر قبلاً توسط پیلود دیگری (مثل فارسی‌ساز) پر شده و برای جلوگیری از کرش دستکاری نشده است.
- **خطای `stock_check=MISMATCH`:** مطمئن شوید نسخه بازی دقیقاً `PPSA38500` ورژن `01.002.002` باشد.

## کامپایل از سورس

نیازمند [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk) (تنظیم متغیر `PS5_PAYLOAD_SDK` و وجود `prospero-clang` در `PATH`):

```bash
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
make -C src clean && make -C src
```

خروجی `GTAVI_CustomPatch_v1.2.1.elf` هم داخل `src/` و هم در ریشه مخزن ساخته می‌شود.

## منابع و تشکرها

این پروژه فورکی از [ZiZc3/VI-Patch](https://github.com/ZiZc3/VI-Patch) است و تمام یافته‌ها و ماژول‌های پایه متعلق به سازندگان اصلی آن‌هاست:

- **ZiZc3**: پروژه اصلی [VI-Patch](https://github.com/ZiZc3/VI-Patch)
- **illusionyy**: سیستم PS Patch
- **Eizovoid**: فیکس کرش بستن بازی (`CE-108255-1`)
- **idarius و TaPiOn-**: تحقیق و فیکس آب‌وهوا
- **Criminal**: پچ ۶۰ فریم، فیکس فریم‌تایم و پروفایل‌های PS5 Pro
- **HSgod**: قفل ۳۰ فریم و رزولوشن رندر
- **OverkillLabs3**: حذف لبه‌های تیره (No Dark Edges)
- **Kemerd / Broadside-RT**: متد پروجکشن برای FOV
- **SoftCastleCode**: دوربین آزاد، فیکس No Clothing، فیلترهای رنگ و هندلینگ سیو Mandy/Vicky
- **Swordpdf**: زمان‌بندی ۱۲۰ هرتز
- **mackron (`dr_libs`) و Sean Barrett (`stb_vorbis`)**: دیکدرهای MP3، FLAC، WAV و OGG
- **gfgerard (`Gyro4All`)**: متد دوربین ژیروسکوپ
- **lowbit**: نام ترک‌ها در چرخ رادیو، رد کردن با R2/L2، استریو و تنظیم بلندی صدا
