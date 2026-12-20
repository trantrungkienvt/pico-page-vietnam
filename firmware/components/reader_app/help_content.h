#pragma once

#include <array>

namespace pico_page {
struct HelpSection {
    const char* title;
    const char* body;
};
struct HelpPage {
    const char* title;
    std::array<HelpSection, 3> sections;
};

inline constexpr std::array<HelpPage, 13> kHelpPages{{
    {"Getting Started", {{
        {"Adding books & Explorer", "Copy EPUB or TXT files into Books/ on the microSD card (subfolders supported). Library reads EPUB Title & Author metadata and shows battery & UTC+7 clock. Open Connect > File Explorer to browse, open, copy, move, rename, create folders, or delete files."},
        {"Opening & resuming", "Tap a book in Library to start reading, or tap a folder to browse inside. Tap the page indicator (e.g. 1/5) to Quick Jump to any page. Tap EPUB footnote links to preview footnotes in a popup without leaving your page."},
        {"Toolbar, Dark Mode & Layout", "Tap top-center while reading to open the 1-row toolbar (Contents · Layout · Sync · Mode). Toggle Dark Mode directly, or open Layout for Literata / custom fonts, 0-52 px margins, Publisher spacing, and Vietnamese justification."}
    }}},
    {"Buttons & Touch", {{
        {"Touch keys K1 / K2 / K3", "Capacitive keys: K1 (left) = Prev, K2 (center) = Refresh (or Library jump), K3 (right) = Next. Side Power button: short press Sleep/Wake, long press Power menu. Customize K1, K2, K3 and all 9 touch zones in Settings > Controls & Touch."},
        {"3x3 touch zones", "The reading screen is divided into a 3x3 touch grid. By default, top-center opens the toolbar and the other 8 zones turn to the next page. Swipe left/right to turn pages, or customize all 9 zones in Settings > Controls & Touch."},
        {"Long-press actions", "Long-press a book in Library to view details, statistics, or reset/delete. Long-press an image while reading to zoom in (tap top-right for contrast, top-left to return). Long-press a word to look it up in installed StarDict dictionaries."}
    }}},
    {"Touch Zones", {{{"", ""}, {"", ""}, {"", ""}}}},
    {"Full-Screen Touch Demo", {{{"", ""}, {"", ""}, {"", ""}}}},
    {"Bookmarks & Footer", {{
        {"Add or remove bookmarks", "Open the reading toolbar and tap Add Bookmark in the top-right to mark the current page. Tap again to remove it. Up to 100 bookmarks are stored per book."},
        {"Jump to bookmarks", "Open Contents from the reading toolbar and switch to Bookmarks to jump to any saved mark. Bookmarks and progress are stored locally on the microSD card under PicoPage/books/<Book Name>/."},
        {"Header, Footer & Progress Bar", "Customize Header (book/chapter/clock UTC+7), Footer (pages, percent, battery icon/%), and bottom Progress Bar with dropdown pickers in Settings > Header & Footer. Tap footer sides while reading to cycle info."}
    }}},
    {"Refresh & Progress", {{
        {"Single-flash full refresh", "Press K2 (center key) anytime to run a clean single-flash full refresh and clear ghosting. You can also reassign K1, K2 (including Library jump), or K3 in Settings > Controls & Touch."},
        {"Automatic refresh", "In Settings > Reading, choose Clean (full refresh every page), Balanced (gray update with customizable interval 0–30 pages), or Fast (0–30 pages)."},
        {"Saving progress", "Reading progress saves automatically when you pause, exit a book, sleep, sync, or enter USB transfer. If an unsaved warning appears, check the microSD card and tap retry."}
    }}},
    {"USB Transfer & Fonts", {{
        {"USB file transfer", "Connect to a computer and open Connect > Start USB Transfer. The microSD card mounts as Pico Page USB storage; reading and sync pause during transfer."},
        {"Safe ejection", "Always safely eject the microSD drive on your computer first, then tap Exit & Restart on the device. Never unplug while the computer is still writing files."},
        {"Custom & online fonts", "Open Settings > Download Fonts over Wi-Fi to install Vietnamese fonts directly, or copy TTF/OTF files into Fonts/ on the microSD card (restart or upload via Wi-Fi Transfer), then select them in Layout."}
    }}},
    {"Connect & File Explorer", {{
        {"On-demand Wi-Fi", "Wi-Fi stays off while reading to save battery and connects only during Sync, Wi-Fi Transfer, Font Download, or Firmware Update. Supports 2.4 GHz networks (up to 5 saved networks)."},
        {"Wi-Fi file transfer", "Open the Connect tab to manage Wi-Fi networks and transfer EPUB, TXT, fonts, or lock screens from your phone or PC via Wi-Fi or device hotspot."},
        {"Full File Explorer", "Open Connect > File Explorer to browse all microSD folders, open EPUB/TXT directly, create new folders, copy/paste, move, rename, or delete files and folders."}
    }}},
    {"KOReader Sync", {{
        {"Matching EPUBs", "Use the exact same EPUB file and the same KOSync account on both devices. Configure your account in Settings > KOReader Sync. TXT files stay local only."},
        {"Check remote position", "Open the reading toolbar > Sync > Check Remote. When positions differ, choose Stay Here or Jump There — Pico Page never overwrites or jumps automatically."},
        {"Push local position", "Check remote first, then tap Push Local Position and confirm on screen to upload your current reading progress."}
    }}},
    {"Sleep, Wake & Power", {{
        {"Sleep & wake", "Short-press Power to sleep or wake. Touch keys (K1, K2, K3) do not wake the device from sleep. Set Auto Sleep (0–60 min) and Auto Power Off (Soft Sleep, 0–360 min) in Settings > Power & Sleep to save overnight battery."},
        {"Sleep screen & Collage", "Choose Book Cover, Keep Reading, Simple, Custom PNG/JPEG from LockScreens/, or Bookshelf Collage (tilted book covers in Recent/Random order with custom title & live preview)."},
        {"Restart & shutdown", "Long-press Power to open the power menu, or use Settings > Power & Sleep. Progress is saved automatically before restarting or shutting down."}
    }}},
    {"Firmware Update (OTA)", {{
        {"Checking for updates", "Open Settings > Firmware Update > Check for Updates over Wi-Fi. Pico Page checks the official GitHub OTA manifest and displays release notes when a newer version is available."},
        {"Safe dual-slot OTA", "Keep battery above 20% or connect USB power during download and installation. Pico Page writes to the inactive 7 MiB OTA slot, verifies SHA-256, and automatically rolls back if a new build fails to boot."},
        {"Web Flasher", "For fresh installs or recovery from a PC, open trantrungkienvt.github.io/pico-page-vietnam in Chrome or Edge over USB."}
    }}},
    {"Reading Statistics", {{
        {"Viewing reading time", "Open the Statistics tab to view daily, monthly, and yearly reading activity. Long-press a book in Library and choose Book Statistics for per-book totals."},
        {"Active reading window", "Reading time counts pages viewed between the minimum (default 5s) and maximum (default 120s) dwell thresholds. Time pauses automatically when menus are open."},
        {"Managing data", "Adjust thresholds, pause tracking, or clear history in Statistics settings. Back up PicoPage/ to preserve settings, statistics, bookmarks, and reading progress."}
    }}},
    {"Files & Troubleshooting", {{
        {"Backing up your card", "Keep Books/ and PicoPage/ (which stores settings.toml, statistics data, and human-readable books/<Book Name>/ progress & bookmarks) when backing up your microSD card."},
        {"Storage & cache", "Use Settings > Storage > Clear Cache to free space safely without touching your books, settings, bookmarks, or reading progress."},
        {"Reopening Help", "Open Settings > Help anytime offline. Swipe left/right or press K1 / K3 to browse pages, K2 to full-refresh, and tap top-left to go back."}
    }}},
}};
}
