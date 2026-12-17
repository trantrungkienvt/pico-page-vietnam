# Pico Page VietNam — Read Pico (Firmware 1.1.0)

**Read your own books, pick up right where you left off.**

Open-source, English & Vietnamese-optimized e-reader firmware for the **Read Pico** (`ESP32-S3`, 16 MB Flash, 8 MB Octal PSRAM, 684×1216 E-Ink display, 3 capacitive touch keys K1/K2/K3), customized from upstream Pico Page & Meta Page by **kientran**.

- **Web Flasher (Chrome / Edge)**: https://trantrungkienvt.github.io/pico-page-vietnam/
- **OTA Manifest (`gh-pages` branch)**: https://raw.githubusercontent.com/trantrungkienvt/pico-page-vietnam/gh-pages/manifest.json
- **Author**: `kientran`

> [!IMPORTANT]
> **First-Time Install (Migrating from stock Read Pico / CrossPoint / DPReader / Chinese Pico Page)**: Version `1.0.0` uses dual 7 MiB OTA partitions (`ota_0` + `ota_1`), auto-resets legacy `PicoPage/settings.toml` & cache on first boot (preserving your books, progress, Wi-Fi, and KOReader sync), and syncs the device RTC from PC build time (UTC+7). For the cleanest switch from other firmwares, run a **Full Clean Install (Erase Flash)** via the [Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) once (your TF card & hardware PMU VCOM are completely safe). From **1.0.0** onward, all future updates install seamlessly over Wi-Fi OTA.

## Screenshots

| Library & Status | Vietnamese Reading | Reading Toolbar | Dark Mode |
| :---: | :---: | :---: | :---: |
| <img src="docs/images/screenshots/library.png" alt="Library" width="190" /> | <img src="docs/images/screenshots/reading.png" alt="Vietnamese Reading" width="190" /> | <img src="docs/images/screenshots/reading-toolbar.png" alt="Reading Toolbar" width="190" /> | <img src="docs/images/screenshots/dark-mode.png" alt="Dark Mode" width="190" /> |

| Controls & 3×3 Touch | File Explorer | Power & Sleep | Sleep Cover |
| :---: | :---: | :---: | :---: |
| <img src="docs/images/screenshots/controls-touch.png" alt="Controls and Touch" width="190" /> | <img src="docs/images/screenshots/file-explorer.png" alt="File Explorer" width="190" /> | <img src="docs/images/screenshots/power-sleep.png" alt="Power and Sleep" width="190" /> | <img src="docs/images/screenshots/sleep-cover.png" alt="Sleep Cover" width="190" /> |

## What's New in 1.1.0

- **Display, Dark Mode & Balanced Reading Layout**:
  - **Dark Mode `MODE_EQUALIZE_BLACK` + 32-bit Fast Invert**: Eliminates white background flashing & stuttering in Dark Mode while equalizing pure-black pixels for uniform pitch-black contrast and zero ghost outlines. Light Mode keeps **100% original Read Pico `E0470_WAVEFORM`** (`SCAN_FULL` 90 Hz).
  - **Rock-Solid Header & Footer Hold**: Extended epdiy unchanged-pixel hold to the **Header** band (`epdiy-header-hold.patch`) alongside Footer hold so book/chapter titles and clock never flicker on page turns.
  - **Darker E-Ink Text (`Gamma ~1.85` LUT)**: Crisper, darker anti-aliased glyphs on 4-bit E-Ink.
  - **Optically Balanced Margins & 5-Page Full Refresh Step**: Balanced top/bottom visual spacing across Fullscreen, Header, Footer, and `thin`/`normal`/`thick` Progress Bar; Full Refresh interval steps by **5 pages** (`0–30`).
- **Enhanced Original EPUB CSS Engine**:
  - Supports **Drop Caps** (`::first-letter` / `:first-letter` + `float: left`), **Superscript** (`<sup>` / `vertical-align: super`), and **`:first-child` / `:first-of-type` / `+`** selectors with automatic cache upgrade (`content-original-v7` / `pagination-v7`).
- **`Settings → Download Fonts` & KOReader Sync PR `#34`**:
  - Download Vietnamese / CJK fonts directly to `/Fonts/` over Wi-Fi HTTPS, with up to **6 fallback fonts** (`reader.fallback_fonts`).
  - Automatic KOReader upload confirmation by reading back remote progress and verifying `document == partial_md5`.
- **Upstream Pico Page v0.11.0 Performance Packs (`#31`, `#36`, `#37`, `#39`)**:
  - 4-row 16-bit `copy_portrait`, sparse glyph coverage packing, 3×512B rolling font read windows with I/O error recovery, SFNT table caching (`hmtx`/`vmtx`), streaming PNG/JPEG decoding, `fast_prefetch`, 8-page early chapter prefetch + counted-chapter cache reuse, deferred statistics commit after progress save (no post-save page-turn stutter), and 10 ms OTA erase yield.
- **Battery & Reliability Fixes**:
  - **PMU `SOFT_SLEEP` for Auto Power Off**: Cuts ESP32-S3 power for near-0% overnight drain while waking on a **single short power press**.
  - **3s EPD HV Rail Cutoff** (down from 8s) with confirmed rail shutdown before Light Sleep.
  - Raised microSD FatFS `.max_files` from `8` → `32` (fixes `"Progress not saved"`) and fixed Settings save validation.
  - Redesigned **Web Flasher** UI matching Meta Page.

## What's New in 1.0.0

- **Slim English & Vietnamese-First Firmware (~2.81 MiB, 60% Free in 7 MiB OTA Slot)**: Removed Chinese UI locales, Chinese upload pages, Chinese fallback font (1 MB), and GB18030 tables; optimized with `-Os` (keeping `-O2` on graphics & document hot paths) and common TLS root bundle.
- **Embedded Literata Font (OFL 1.1, Default Everywhere)**: `Literata.ttf` (255 KB, full English + Vietnamese diacritics) is embedded directly in firmware and used by default for UI, Library metadata, and reading body text.
- **Reading & Layout Suite**:
  - **Dark Mode**: Quick toggle directly in the reading toolbar.
  - **Inline EPUB Footnote Popup**: Tap footnote links to preview notes in a floating popup without leaving the page.
  - **Vietnamese Justification & Full-Page Layout**: Improved word-spacing expansion for Vietnamese, Publisher line spacing, `0–52 px` margins, and balanced top/bottom spacing.
  - **Customizable Header, Footer & Progress Bar**: Book/Chapter header, UTC+7 clock, instant `~cur / total` page count estimate (`Pages`), battery icon/%, and bottom progress bar.
- **Library & File Explorer**:
  - **EPUB Metadata & Status Header**: Displays EPUB Title & Author from metadata plus battery icon, `%`, and UTC+7 clock beside Library.
  - **Built-in File Explorer**: Accessible under **Wi-Fi & Transfer & File Explorer** to browse microSD folders, open EPUB/TXT directly, and delete files or folders.
  - **Latest Book Sleep Cover**: When sleeping from Library in `Book Cover` mode, displays your latest book's cover (falling back to the English `p-i-c-o` Read Pico sleep cover with `39% / 79% / 68% / 86%`).
- **Controls & Touch (K1 / K2 / K3 + 3×3 Grid)**:
  - Remap **K1 (Left)**, **K2 (Center — supports Library jump from any screen)**, **K3 (Right)**, and all **9 reading touch zones** in **Settings → Controls & Touch**.
- **Single-Flash Full Refresh & Overnight Battery Saving**:
  - Crisp single-flash full refresh (`default_clear_cycle_count = 1`) with original Read Pico `E0470_WAVEFORM` balanced reading.
  - **Auto Sleep (0–60 min)** & **Auto Power Off (0–360 min)** in **Settings → Power & Sleep**: automatically powers off ESP32-S3 via PMU after staged Light Sleep to preserve battery overnight.
- **UTC+7 Default & First-Flash PC Clock Sync**: Automatically seeds the Read Pico PMU RTC from PC build time on first flash so the clock works offline immediately.
- **Wi-Fi OTA Updates**: Dual 7 MiB OTA slots (`ota_0` + `ota_1`) with automatic rollback, pre-configured to check `https://raw.githubusercontent.com/trantrungkienvt/pico-page-vietnam/gh-pages/manifest.json`.

## Core Features

- **Offline Reading**: Opens EPUB and TXT directly from the TF card with Table of Contents, bookmarks, footnote popups, internal links, and image zoom.
- **Live Typography Preview**: Customize font, weight, size, line spacing, margins (`0–52 px`), paragraph spacing, indentation, and fullscreen mode with live preview and per-book or global presets.
- **E-Ink Refresh Modes**: Clean, Balanced (default 25-page full refresh), and Fast modes; single-flash full refresh via K2 on any interactive screen.
- **KOReader Sync (KOSync)**: Exact position sync for matching EPUB files with manual confirmation before changing pages or overwriting remote progress.
- **File Transfer, Explorer & Dictionaries**: Transfer books/fonts/lockscreens via USB File Transfer or Wi-Fi Transfer (local network or device hotspot), manage files via File Explorer, and look up words with offline StarDict dictionaries.
- **Custom Sleep Screens**: Book cover (works from Library too), keep reading screen, minimal screensaver, or custom PNG/JPEG lock screen images.

## Hardware Controls (Read Pico)

| Control | Default Action (Customizable in Settings → Controls & Touch) |
|---|---|
| `K1 (Left)` | Previous page (or previous screen in lists) |
| `K2 (Center)` | Immediate single-flash full refresh (can also be set to jump to Library from any screen) |
| `K3 (Right)` | Next page (or next screen in lists) |
| Power button | Short press: Sleep / wake; Long press: Power menu |
| Reading screen (3×3 touch grid) | Top-center opens reading tools; all other 8 zones turn pages (all 9 zones customizable) |

## TF Card Folder Structure

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts
├── LockScreens/    Optional PNG / JPEG sleep screen images
└── Dictionaries/   Optional StarDict dictionaries
```

> [!IMPORTANT]
> The device does not support TF card hot-swapping — power off or reboot after removing/inserting the card. Book data and settings are stored under `PicoPage/` on the TF card.

## Repository Layout

| Path | Purpose |
|---|---|
| `firmware/` | ESP-IDF v6.1 project, shared reader components, and `platform_read_pico` |
| `tools/` | Build scripts, `pico_ota_manifest.py`, host simulator (`tools/host/`), and utilities |
| `tests/` | Unit & regression tests |
| `.github/workflows/pico-vietnam-ota.yml` | Cloud build & automatic OTA publishing workflow |
| `run_simulator.bat` | One-click Windows 11 desktop simulator launcher |

## Building & Flashing Locally (Windows / ESP-IDF v6.1)

Requires **ESP-IDF v6.1** (exact minor version checked by `firmware/CMakeLists.txt`).

### 1. Build Firmware (Clean Release Version)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
idf.py -C firmware -B firmware\build reconfigure build merge-bin -o pico_page_vietnam_full.bin
```

Outputs:
- `firmware/build/pico_page_ota7.bin` — OTA application image (~2.81 MiB, 60% free)
- `firmware/build/pico_page_vietnam_full.bin` — Full merged flash image from `0x0`

### 2. Flash via USB

Replace `COM4` with your device's serial port:

```powershell
python -m esptool --chip esp32s3 -p COM4 -b 460800 `
  --before default-reset --after hard-reset write-flash `
  --flash-mode dio --flash-size 16MB --flash-freq 80m `
  0x0 firmware\build\bootloader\bootloader.bin `
  0x8000 firmware\build\partition_table\partition-table.bin `
  0x10000 firmware\build\pico_page_ota7.bin `
  0xe10000 firmware\build\ota_data_initial.bin
```

### 3. Run the Windows 11 Desktop Simulator

Requires MSYS2 UCRT64 (`C:\msys64\ucrt64\bin`) with CMake, Ninja, SDL2, OpenSSL, and curl:

```powershell
.\run_simulator.bat
```

Simulator keys: `.` / `↑` / `1` = **K1**, `,` / `←` / `R` / `2` / `Esc` = **K2**, `/` / `↓` / `3` = **K3**, `→` / `Space` = **Power**.

## Publishing Wi-Fi OTA Updates

Devices running **Pico Page VietNam 1.0.0+** can update over Wi-Fi (**Settings → Firmware Update → Check for updates**).

### Option 1: Automatic Cloud Build (GitHub Actions)
1. Bump the version in `firmware/version.txt` (e.g., `1.0.1`), commit, and push to `main`.
2. Run **Actions → Build & Publish Pico Page VietNam OTA → Run workflow** (or push a tag such as `v1.0.1`).
3. GitHub Actions automatically builds on ESP-IDF v6.1 and publishes `manifest.json` + `pico-page-vietnam-<version>-read_pico.bin` to `gh-pages` (updating both Wi-Fi OTA and the Web Flasher) and creates a GitHub Release.

### Option 2: Manual Local Packaging
```powershell
python tools\pico_ota_manifest.py --notes "Describe changes in this release"
```

## Acknowledgements & License

**Pico Page VietNam** is customized by **kientran** from upstream [Pico Page](https://picopage.wulu.zone/) and [Meta Page](https://github.com/trantrungkienvt/meta-page-metalio4plus) (licensed under [GPL-3.0-or-later](LICENSE) with the ESP-IDF linking exception), built on [ESP-IDF](https://github.com/espressif/esp-idf), epdiy, and KOReader/CREngine references.

The embedded default reading font **Literata** is licensed under the [SIL Open Font License 1.1 (OFL-1.1)](https://scripts.sil.org/OFL).
