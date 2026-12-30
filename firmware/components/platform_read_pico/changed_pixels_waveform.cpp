/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted from FreeInk SDK e0470_epaper_waveform.c at
 * 96de1be6ce08eb732909e6e8149af8f892b9a2c5. Pico Page adds
 * checked buffer bounds and retains only unchanged-pixel suppression.
 */
#include "pico_page/changed_pixels_waveform.h"

#include <cstring>

namespace pico_page::platform {
bool build_changed_pixels_waveform(const std::uint8_t* source, std::size_t source_bytes,
                              std::size_t phases,
                              std::uint8_t* destination, std::size_t destination_bytes) {
    if (!source || !destination || !phases || phases > source_bytes / waveform_phase_bytes ||
        phases > destination_bytes / waveform_phase_bytes) return false;
    const auto bytes = phases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if ((src <= dst ? dst - src : src - dst) < bytes) return false;
    std::memset(destination, 0, bytes);
    for (unsigned to = 0; to < 16; ++to) {
        for (unsigned from = 0; from < 16; ++from) {
            const auto cell = to * 4 + from / 4;
            const auto shift = 6 - 2 * (from % 4);
            const auto action = [&](std::size_t phase) {
                return (source[phase * waveform_phase_bytes + cell] >> shift) & 3u;
            };
            if (to == from && to != 15) continue;
            for (std::size_t phase = 0; phase < phases; ++phase) {
                destination[phase * waveform_phase_bytes + cell] |=
                    static_cast<std::uint8_t>(action(phase) << shift);
            }
        }
    }
    return true;
}

bool build_equalize_black_waveform(const std::uint8_t* source, std::size_t source_bytes,
                                   std::size_t phases,
                                   std::uint8_t* destination, std::size_t destination_bytes) {
    if (!source || !destination || !phases || phases > source_bytes / waveform_phase_bytes ||
        phases > destination_bytes / waveform_phase_bytes) return false;
    const auto bytes = phases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if ((src <= dst ? dst - src : src - dst) < bytes) return false;
    std::memset(destination, 0, bytes);
    for (unsigned to = 1; to < 16; ++to) {
        for (unsigned from = 0; from < 16; ++from) {
            if (to == from) continue;
            const auto cell = to * 4 + from / 4;
            const auto shift = 6 - 2 * (from % 4);
            for (std::size_t phase = 0; phase < phases; ++phase) {
                const auto act = (source[phase * waveform_phase_bytes + cell] >> shift) & 3u;
                destination[phase * waveform_phase_bytes + cell] |=
                    static_cast<std::uint8_t>(act << shift);
            }
        }
    }
    // Equalize pure-black targets (to == 0) using the source's white->black (15->0) black-push phases.
    for (std::size_t phase = 0; phase < phases; ++phase) {
        const unsigned action = source[phase * waveform_phase_bytes + 3] & 3u;
        std::memset(destination + phase * waveform_phase_bytes, action == 1u ? 0x55 : 0x00, 4);
    }
    return true;
}

bool build_turn_waveform(const std::uint8_t* source, std::size_t source_bytes,
                         std::size_t phases, std::size_t extra_white_phases,
                         std::uint8_t* destination, std::size_t destination_bytes,
                         std::size_t& out_phases) {
    out_phases = 0;
    const std::size_t total = phases + extra_white_phases;
    if (!source || !destination || !phases ||
        phases > source_bytes / waveform_phase_bytes ||
        total > destination_bytes / waveform_phase_bytes) return false;
    const auto src_bytes = phases * waveform_phase_bytes;
    const auto dst_bytes = total * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if (src <= dst ? (dst - src) < src_bytes : (src - dst) < dst_bytes) return false;

    // Detect trailing all-zero hold phases so any appended white phases sit before them.
    std::size_t hold = 0;
    while (hold < phases) {
        const auto* row = source + (phases - 1 - hold) * waveform_phase_bytes;
        bool nonzero = false;
        for (std::size_t i = 0; i < waveform_phase_bytes; ++i) {
            if (row[i] != 0) { nonzero = true; break; }
        }
        if (nonzero) break;
        ++hold;
    }
    const std::size_t drive = phases - hold;
    std::memcpy(destination, source, drive * waveform_phase_bytes);
    if (extra_white_phases > 0) {
        std::memset(destination + drive * waveform_phase_bytes, 0, extra_white_phases * waveform_phase_bytes);
        // Move any existing factory 15->15 white ticks onto the single final active phase
        // so extra erasure phases strengthen 0..14 -> 15 without compounding white-bg DC drift.
        bool had_bg_white_tick = false;
        for (std::size_t f = 0; f < drive; ++f) {
            auto& bg_byte = destination[f * waveform_phase_bytes + 15 * 4 + 3];
            if ((bg_byte & 3u) == 2u) {
                had_bg_white_tick = true;
                bg_byte &= static_cast<std::uint8_t>(~3u);
            }
        }
        for (std::size_t i = 0; i < extra_white_phases; ++i) {
            // to == 15 occupies bytes [15*4 .. 15*4+3]:
            // 0xAA = white push for from 0..11; 0xA8 = white push for from 12..14, hold (0) for from=15.
            auto* row = destination + (drive + i) * waveform_phase_bytes + 15 * 4;
            row[0] = 0xAA;
            row[1] = 0xAA;
            row[2] = 0xAA;
            row[3] = 0xA8;
        }
        // Keep exactly 1 factory white-background tick (15 -> 15) on the last active phase.
        if (had_bg_white_tick || extra_white_phases > 0) {
            destination[(drive + extra_white_phases - 1) * waveform_phase_bytes + 15 * 4 + 3] |= 0x02u;
        }
    }
    if (hold > 0) {
        std::memcpy(destination + (drive + extra_white_phases) * waveform_phase_bytes,
                    source + drive * waveform_phase_bytes,
                    hold * waveform_phase_bytes);
    }
    // Equal black->black (to=0, from=0, bits 7:6 of byte 0): strip white-erase (2) pulses to avoid flicker.
    for (std::size_t f = 0; f < drive; ++f) {
        auto& cell = destination[f * waveform_phase_bytes];
        if (((cell >> 6) & 3u) == 2u) cell &= static_cast<std::uint8_t>(~(3u << 6));
    }
    out_phases = total;
    return true;
}

bool build_text16_v3_waveform(const std::uint8_t* du_source, std::size_t du_bytes,
                              std::size_t du_phases,
                              std::uint8_t* destination, std::size_t destination_bytes) {
    constexpr std::size_t kActive = 18;
    constexpr std::size_t kHold = 3;
    static_assert(kActive + kHold == kText16V3Phases);

    if (!du_source || !destination || !du_phases ||
        du_phases > du_bytes / waveform_phase_bytes ||
        kText16V3Phases > destination_bytes / waveform_phase_bytes) return false;
    const auto src_bytes = du_phases * waveform_phase_bytes;
    const auto dst_bytes = kText16V3Phases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(du_source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if (src <= dst ? (dst - src) < src_bytes : (src - dst) < dst_bytes) return false;

    std::memset(destination, 0, dst_bytes);
    const auto get_lut = [](const std::uint8_t* table, std::size_t phase, unsigned to, unsigned from) -> unsigned {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        return (table[phase * waveform_phase_bytes + cell] >> shift) & 3u;
    };
    const auto set_dst = [&](std::size_t phase, unsigned to, unsigned from, unsigned action) {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        auto& slot = destination[phase * waveform_phase_bytes + cell];
        slot = static_cast<std::uint8_t>((slot & ~(3u << shift)) | ((action & 3u) << shift));
    };

    static constexpr int kDarkFromWhite[16]  = {18, 13, 11, 9, 7, 6, 5, 4, 4, 3, 3, 2, 2, 1, 1, 0};
    static constexpr int kLightFromBlack[16] = { 0,  1,  2, 2, 2, 3, 3, 4, 4, 5, 5, 6, 7, 8, 10, 18};

    // 1. Old text/AA erasure (0..14 -> 15): exact factory E0470 DU white push (18W..7W),
    //    right-aligned to phase 17 right before 3 factory holds (zero kickback, zero black pre-flash).
    for (unsigned from = 0; from < 15; ++from) {
        std::size_t w = 0;
        for (std::size_t f = 0; f < du_phases; ++f) {
            if (get_lut(du_source, f, 15, from) == 2u) ++w;
        }
        if (w > kActive) w = kActive;
        for (std::size_t f = kActive - w; f < kActive; ++f) set_dst(f, 15, from, 2u);
    }

    // 2. Direct monotonic 16-level text/AA draw & ink overlaps (right-aligned to phase 17):
    //    15->0 runs 0..17 (18B, instant 0ms start, exact 0 net DC with 0->15 = 18W);
    //    15->1..14 runs direct 13B..1B without bold->thin overshoot or crosstalk.
    for (unsigned from = 0; from < 16; ++from) {
        for (unsigned to = 0; to < 15; ++to) {
            if (to == from) continue;
            if (from == 15) {
                const auto b = static_cast<std::size_t>(kDarkFromWhite[to]);
                for (std::size_t f = kActive - b; f < kActive; ++f) set_dst(f, to, 15, 1u);
            } else if (to == 0) {
                int b = static_cast<int>(kActive) - kDarkFromWhite[from];
                if (b < 5) b = 5;
                if (b > static_cast<int>(kActive)) b = static_cast<int>(kActive);
                for (std::size_t f = kActive - static_cast<std::size_t>(b); f < kActive; ++f) set_dst(f, 0, from, 1u);
            } else if (to < from) {
                int b = kDarkFromWhite[to] - kDarkFromWhite[from];
                if (b < 1) b = 1;
                if (b > 14) b = 14;
                for (std::size_t f = kActive - static_cast<std::size_t>(b); f < kActive; ++f) set_dst(f, to, from, 1u);
            } else {
                int w = kLightFromBlack[to] - kLightFromBlack[from];
                if (w < 1) w = 1;
                if (w > 12) w = 12;
                for (std::size_t f = kActive - static_cast<std::size_t>(w); f < kActive; ++f) set_dst(f, to, from, 2u);
            }
        }
    }

    // 3. Gentle black-on-black reinforce (3B) + single 1W full-page white paper tick at phase 17.
    for (std::size_t f = kActive - 3; f < kActive; ++f) set_dst(f, 0, 0, 1u);
    set_dst(kActive - 1, 15, 15, 2u);
    return true;
}

bool build_text4_v3_waveform(std::uint8_t* destination, std::size_t destination_bytes) {
    constexpr std::size_t kActive = 16;
    constexpr std::size_t kHold = 3;
    static_assert(kActive + kHold == kText4V3Phases);

    if (!destination || kText4V3Phases > destination_bytes / waveform_phase_bytes) return false;
    std::memset(destination, 0, kText4V3Phases * waveform_phase_bytes);
    const auto set_dst = [&](std::size_t phase, unsigned to, unsigned from, unsigned action) {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        auto& slot = destination[phase * waveform_phase_bytes + cell];
        slot = static_cast<std::uint8_t>((slot & ~(3u << shift)) | ((action & 3u) << shift));
    };

    static constexpr unsigned kTargets[4] = {0, 5, 10, 15};
    static constexpr int kText4Dark[16]   = {16, 12, 10, 8, 6, 5, 4, 4, 3, 3, 2, 2, 2, 1, 1, 0};
    static constexpr int kText4EraseW[16] = {16, 15, 15, 15, 14, 14, 14, 13, 13, 12, 12, 11, 10, 9, 7, 0};
    static constexpr int kLightFromBlack[16] = {0, 1, 2, 2, 2, 3, 3, 4, 4, 5, 5, 6, 7, 8, 10, 18};

    for (unsigned from = 0; from < 16; ++from) {
        for (unsigned ti = 0; ti < 4; ++ti) {
            const unsigned to = kTargets[ti];
            if (to == from) continue;
            if (to == 15) {
                const auto w = static_cast<std::size_t>(kText4EraseW[from]);
                for (std::size_t f = kActive - w; f < kActive; ++f) set_dst(f, 15, from, 2u);
            } else if (from == 15) {
                const auto b = static_cast<std::size_t>(kText4Dark[to]);
                for (std::size_t f = kActive - b; f < kActive; ++f) set_dst(f, to, 15, 1u);
            } else if (to == 0) {
                int b = static_cast<int>(kActive) - kText4Dark[from];
                if (b < 4) b = 4;
                if (b > static_cast<int>(kActive)) b = static_cast<int>(kActive);
                for (std::size_t f = kActive - static_cast<std::size_t>(b); f < kActive; ++f) set_dst(f, 0, from, 1u);
            } else if (to < from) {
                int b = kText4Dark[to] - kText4Dark[from];
                if (b < 1) b = 1;
                if (b > 12) b = 12;
                for (std::size_t f = kActive - static_cast<std::size_t>(b); f < kActive; ++f) set_dst(f, to, from, 1u);
            } else {
                int w = kLightFromBlack[to] - kLightFromBlack[from];
                if (w < 1) w = 1;
                if (w > 10) w = 10;
                for (std::size_t f = kActive - static_cast<std::size_t>(w); f < kActive; ++f) set_dst(f, to, from, 2u);
            }
        }
    }
    for (std::size_t f = kActive - 3; f < kActive; ++f) set_dst(f, 0, 0, 1u);
    set_dst(kActive - 1, 15, 15, 2u);
    return true;
}
}
