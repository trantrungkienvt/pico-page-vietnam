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
    if ((src <= dst ? dst - src : src - dst) < (src_bytes > dst_bytes ? src_bytes : dst_bytes)) return false;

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
        for (std::size_t i = 0; i < extra_white_phases; ++i) {
            // to == 15 occupies bytes [15*4 .. 15*4+3]; 0xAA = 0b10101010 (white push for all from 0..15).
            std::memset(destination + (drive + i) * waveform_phase_bytes + 15 * 4, 0xAA, 4);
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

bool build_dc_balanced_text_waveform(const std::uint8_t* full_source, std::size_t source_bytes,
                                     std::size_t source_phases,
                                     std::uint8_t* destination, std::size_t destination_bytes) {
    constexpr std::size_t kActiveMax = 24;
    constexpr std::size_t kHold = 3;
    static_assert(kActiveMax + kHold == kTextDcBalancedPhases);
    constexpr std::size_t kSymBW = 20;  // Symmetric 20B (15->0) / 20W (0->15) => exact DC = 0.
    constexpr std::size_t kMaxSrc = 64;

    if (!full_source || !destination || !source_phases || source_phases > kMaxSrc ||
        source_phases > source_bytes / waveform_phase_bytes ||
        kTextDcBalancedPhases > destination_bytes / waveform_phase_bytes) return false;
    const auto src_bytes = source_phases * waveform_phase_bytes;
    const auto dst_bytes = kTextDcBalancedPhases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(full_source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if ((src <= dst ? dst - src : src - dst) < (src_bytes > dst_bytes ? src_bytes : dst_bytes)) return false;

    std::memset(destination, 0, dst_bytes);
    const auto get_src = [&](std::size_t phase, unsigned to, unsigned from) -> unsigned {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        return (full_source[phase * waveform_phase_bytes + cell] >> shift) & 3u;
    };
    const auto set_dst = [&](std::size_t phase, unsigned to, unsigned from, unsigned action) {
        const auto cell = to * 4 + from / 4;
        const auto shift = 6 - 2 * (from % 4);
        auto& slot = destination[phase * waveform_phase_bytes + cell];
        slot = static_cast<std::uint8_t>((slot & ~(3u << shift)) | ((action & 3u) << shift));
    };

    for (unsigned to = 0; to < 16; ++to) {
        for (unsigned from = 0; from < 16; ++from) {
            if (from == to) continue;  // Hold equal grays & 15->15 white background (DC = 0).

            if (from == 15 && to == 0) {
                for (std::size_t f = 0; f < kSymBW; ++f) set_dst(f, to, from, 1u);
                continue;
            }
            if (from == 0 && to == 15) {
                for (std::size_t f = 0; f < kSymBW; ++f) set_dst(f, to, from, 2u);
                continue;
            }

            std::uint8_t seq[kMaxSrc]{};
            for (std::size_t f = 0; f < source_phases; ++f)
                seq[f] = static_cast<std::uint8_t>(get_src(f, to, from));
            std::size_t a = 0;
            while (a < source_phases && seq[a] == 0) ++a;
            std::size_t z = source_phases;
            while (z > a && seq[z - 1] == 0) --z;
            if (a >= z) continue;

            if (to < 15) {
                // Non-white targets: strip redundant leading white-erase (2) so strokes start at phase 0.
                while (a < z && seq[a] == 2u) ++a;
            }
            std::size_t len = z - a;
            if (len > kActiveMax) {
                // Only affects rare from=9..14 transitions right after an image/FullClean page;
                // trim earliest leading erase/sat pulses so the entire gray tail & final push stay intact.
                a += (len - kActiveMax);
                len = kActiveMax;
            }
            for (std::size_t f = 0; f < len; ++f) {
                set_dst(f, to, from, seq[a + f]);
            }
        }
    }
    return true;
}
}
