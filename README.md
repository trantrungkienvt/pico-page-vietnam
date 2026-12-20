# Pico Page VietNam

<p align="left">
  <strong>English</strong> · <a href="README.vi.md">Tiếng Việt</a>
</p>

**Read your own books, pick up right where you left off.**

Open-source e-reader firmware for the **Read Pico** (`ESP32-S3`, 4.7" 684×1216 E-Ink, 16 MB Flash, 8 MB PSRAM, K1/K2/K3 capacitive touch keys). Copy EPUB or TXT files onto your TF card for distraction-free offline reading, or sync exact positions with KOReader.

[Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) · [Releases (EN / VI)](https://github.com/trantrungkienvt/pico-page-vietnam/releases) · [OTA Manifest](https://raw.githubusercontent.com/trantrungkienvt/pico-page-vietnam/gh-pages/manifest.json)

<p align="center">
  <a href="docs/screenshots/readme-gallery-1.png">
    <img src="docs/screenshots/readme-gallery-1.png" width="880" alt="Pico Page VietNam 2.0.0: Library, Reading View, Reading Tools, and Live Layout Preview">
  </a>
</p>
<p align="center">Library · Reading View · Reading Tools (Dark Mode) · Live Layout Preview</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-2.png">
    <img src="docs/screenshots/readme-gallery-2.png" width="880" alt="Pico Page VietNam 2.0.0: Quick Jump, Reading Statistics, Power & Sleep, and Bookshelf Collage Lock Screen">
  </a>
</p>
<p align="center">Quick Jump · Reading Statistics · Power &amp; Sleep · Bookshelf Collage Lock Screen</p>

<p align="center">
  <a href="docs/screenshots/readme-gallery-3.png">
    <img src="docs/screenshots/readme-gallery-3.png" width="880" alt="Pico Page VietNam 2.0.0: KOReader Sync, Controls & Touch, Header & Footer, and File Explorer">
  </a>
</p>
<p align="center">KOReader Sync · Controls &amp; Touch · Header &amp; Footer · File Explorer</p>

> [!NOTE]
> **Pico Page VietNam** is built specifically for **Read Pico** (by **kientran**). The [Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) supports flashing the latest `2.0.0` release or any older version (`1.0.0+`). Devices already running Pico Page VietNam can update directly over Wi-Fi via **Settings → Firmware Update**.

## What's New in 2.0.0

- Complete **Literata Duo** editorial E-Ink UI redesign across all tabs, reading menus, modals, and sub-screens.
- Unified 1-row in-book menu (`Contents · Layout · Sync · Mode`) with enlarged Live Preview, single-line action bar, and wrap-around pagination.
- New **Bookshelf Collage** lock screen with 15° tilted real book covers, **Recent / Random** order switch, custom title, and live preview.
- Upgraded **File Explorer** with **Copy / Paste**, **Move**, **Rename**, **New Folder**, and **Delete**.
- Added Header & Footer dropdown menus and human-readable `PicoPage/books/<Book Name>/` progress folders (compatible with legacy folders).
- Updated Help hardware guide for **Read Pico** (`K1/K2/K3` & `3×3` touch), and fixed Quick Jump cursor alignment and truncated labels in Year Calendar, Book Statistics, and About.

## Key Features

- **Literata Duo UI & Offline Reading**: Embedded **Literata Regular & Bold (OFL 1.1)** with full English and Vietnamese support, direct EPUB/TXT reading, inline EPUB **Footnote Popup**, **Dark Mode** (fast equalized-black refresh), **Quick Jump** (by chapter or percentage), and live **Publisher / Uniform** layout preview (font, 5-level weight, size, spacing, margins, paragraph gap, indent, alignment).
- **Bookshelf Collage & Flexible Sleep**: 5 sleep screen styles (**Book Cover**, **Keep Book Page**, **Simple**, **Custom Image / Transparent PNG Overlay**, and **Bookshelf Collage** with Recent/Random shuffle & custom sticker title), plus two-stage **Auto Sleep** (`0–60 min`) and **Auto Power Off** Soft Sleep (`0–360 min`).
- **E-Ink Display Optimization**: **Clear**, **Balanced** (16-gray), and **Fast** refresh modes, configurable full-refresh interval (`0–30 pages`), unchanged Header & Footer hold during page turns, experimental page-turn effects, and automatic HV rail cutoff.
- **Header, Footer & Reading Statistics**: Customizable reading header/footer with modal dropdown pickers (title, UTC+7 clock, progress, battery, progress bar thickness) and built-in **Reading Statistics** (daily chart, year/month heatmap calendars, and per-book stats).
- **Controls & Touch**: Remap all 3 capacitive keys (`K1 Left`, `K2 Center` including Library jump, `K3 Right`) and all 9 cells of the `3×3` reading tap grid.
- **File Explorer, Fonts & Connect**: Built-in **File Explorer** (**Copy / Paste**, **Move**, **Rename**, **New Folder**, **Delete**), Wi-Fi **Download Fonts** (Vietnamese & CJK fallbacks, up to 6 active simultaneously), **USB & Wi-Fi Transfer**, **KOReader Sync**, **StarDict** offline dictionaries, readable `PicoPage/books/` progress storage, and one-tap **Wi-Fi OTA** updates.

## Quick Start

1. Connect **Read Pico** via USB data cable and open the [Web Flasher](https://trantrungkienvt.github.io/pico-page-vietnam/) in Chrome or Edge.
2. For first-time installation from stock firmware, choose **Full Clean Install (Erase Flash)**; devices already on Pico Page VietNam `1.0.0+` can update over Wi-Fi via **Settings → Firmware Update**.
3. Copy EPUB/TXT books into `Books/` on the TF card (via card reader, USB Transfer, or Wi-Fi Transfer).

```text
TF Card/
├── Books/          EPUB and TXT files (subfolders supported)
├── Fonts/          Optional extra TTF / OTF fonts & downloaded fallbacks
├── LockScreens/    Optional PNG / JPEG sleep screen images
├── Dictionaries/   Optional StarDict dictionaries
└── PicoPage/       Settings, reading progress (PicoPage/books/<Book Name>/), cache & logs
```

> [!IMPORTANT]
> The device does not support TF card hot-swapping — power off or reboot after removing/inserting the card.

## Building Locally (Windows / ESP-IDF v6.1)

```powershell
$env:PICO_PAGE_CLEAN_VERSION = "1"
. "C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1"
idf.py -C firmware build
```

Desktop simulator (MSYS2 UCRT64):

```powershell
.\run_simulator.bat
```

## Acknowledgements & License

**Pico Page VietNam** is customized from [Pico Page](https://picopage.wulu.zone/) (licensed under [GPL-3.0-or-later](LICENSE) with the ESP-IDF linking exception), built on [ESP-IDF](https://github.com/espressif/esp-idf), epdiy, and KOReader/CREngine references. The embedded default font **Literata** is licensed under [SIL OFL 1.1](https://scripts.sil.org/OFL).
