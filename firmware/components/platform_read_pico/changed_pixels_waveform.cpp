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

bool build_clean_gl16_waveform(const std::uint8_t* source, std::size_t source_bytes,
                               std::size_t phases,
                               std::uint8_t* destination, std::size_t destination_bytes) {
    if (!source || !destination || !phases || phases > source_bytes / waveform_phase_bytes ||
        phases > destination_bytes / waveform_phase_bytes) return false;
    const auto bytes = phases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if ((src <= dst ? dst - src : src - dst) < bytes) return false;
    std::memcpy(destination, source, bytes);
    constexpr unsigned to = 15;
    constexpr std::size_t extra_white_phases = 6;
    for (unsigned from = 0; from <= 9; ++from) {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        const auto mask = static_cast<std::uint8_t>(3u << shift);
        std::size_t first_w = phases;
        for (std::size_t phase = 0; phase < phases; ++phase) {
            if (((destination[phase * waveform_phase_bytes + cell] >> shift) & 3u) == 2u) {
                first_w = phase;
                break;
            }
        }
        if (first_w == phases || first_w <= 2) continue;
        const std::size_t start = first_w > extra_white_phases + 2 ? first_w - extra_white_phases : 2;
        for (std::size_t phase = start; phase < first_w; ++phase) {
            auto& slot = destination[phase * waveform_phase_bytes + cell];
            slot = static_cast<std::uint8_t>((slot & ~mask) | (2u << shift));
        }
    }
    return true;
}
}
