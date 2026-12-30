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
}
