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

bool build_fast_clean_text_waveform(const std::uint8_t* gl16_source, std::size_t gl16_bytes,
                                    std::size_t gl16_phases,
                                    std::uint8_t* destination, std::size_t destination_bytes) {
    constexpr std::size_t kActiveMax = 24;
    constexpr std::size_t kHold = 3;
    static_assert(kActiveMax + kHold == kFastCleanTextPhases);
    constexpr std::size_t kMaxSrc = 64;

    if (!gl16_source || !destination ||
        !gl16_phases || gl16_phases > kMaxSrc ||
        gl16_phases > gl16_bytes / waveform_phase_bytes ||
        kFastCleanTextPhases > destination_bytes / waveform_phase_bytes) return false;
    const auto src_bytes = gl16_phases * waveform_phase_bytes;
    const auto dst_bytes = kFastCleanTextPhases * waveform_phase_bytes;
    const auto src = reinterpret_cast<std::uintptr_t>(gl16_source);
    const auto dst = reinterpret_cast<std::uintptr_t>(destination);
    if ((src <= dst ? dst - src : src - dst) < (src_bytes > dst_bytes ? src_bytes : dst_bytes)) return false;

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

    // 1. Right-align every active transition from vendor 37p E0470 GL16 to end at phase 23
    //    (followed by 3 trailing hold phases = 27p, ~299 ms):
    //    - On 10-gray text {0..8, 15}, the ENTIRE vendor to==15 erasure column (0..8 -> 15,
    //      including B..BBBB reverse-shake + 17..18W + WBWW anti-kickback) fits 100% intact.
    //    - Overlapping text strokes (0..8 -> 0..8, from != to) retain 6..11W leading white
    //      erase before redrawing (preventing double-saturated ink sticking on bold fonts).
    //    - Equal non-white pixels (from == to < 15) hold to eliminate stroke flicker.
    for (unsigned to = 0; to < 16; ++to) {
        for (unsigned from = 0; from < 16; ++from) {
            if (to == from && to != 15) continue;
            if (to == 15 && from == 15) continue;
            std::uint8_t seq[kMaxSrc]{};
            for (std::size_t f = 0; f < gl16_phases; ++f)
                seq[f] = static_cast<std::uint8_t>(get_lut(gl16_source, f, to, from));
            std::size_t a = 0;
            while (a < gl16_phases && seq[a] == 0) ++a;
            std::size_t z = gl16_phases;
            while (z > a && seq[z - 1] == 0) --z;
            if (a >= z) continue;
            std::size_t len = z - a;
            if (len > kActiveMax) {
                // Trim only excess leading erase pulses so saturation, gray tail, and WBWW stay intact.
                a += (len - kActiveMax);
                len = kActiveMax;
            }
            const std::size_t start = kActiveMax - len;
            for (std::size_t f = 0; f < len; ++f) set_dst(start + f, to, from, seq[a + f]);
        }
    }

    // 2. Anti-AA-flicker pulse swap for white->gray text edges (15 -> 1..14):
    //    interleave 1-2 tail white pulses earlier into prefix black pulses (exact pulse count preserved)
    //    so anti-aliased strokes settle smoothly without briefly blooming pitch-black.
    for (unsigned to = 1; to < 15; ++to) {
        std::size_t first_white = kActiveMax;
        int last_black = -1;
        for (std::size_t f = 0; f < kActiveMax; ++f) {
            const unsigned act = get_lut(destination, f, to, 15);
            if (act == 2u && first_white == kActiveMax) first_white = f;
            if (act == 1u) last_black = static_cast<int>(f);
        }
        if (last_black < 0 || first_white == kActiveMax) continue;
        int prefix_black = 0, tail_white = 0;
        for (std::size_t f = 0; f < first_white; ++f)
            if (get_lut(destination, f, to, 15) == 1u) ++prefix_black;
        for (std::size_t f = static_cast<std::size_t>(last_black + 1); f < kActiveMax; ++f)
            if (get_lut(destination, f, to, 15) == 2u) ++tail_white;
        const int moves = (tail_white >= 4 && prefix_black >= 6) ? 2 :
                          (tail_white >= 2 && prefix_black >= 4) ? 1 : 0;
        if (!moves) continue;
        std::uint8_t orig[kActiveMax]{};
        for (std::size_t f = 0; f < kActiveMax; ++f)
            orig[f] = static_cast<std::uint8_t>(get_lut(destination, f, to, 15));
        int rank = 0, moved = 0;
        std::size_t white = static_cast<std::size_t>(last_black + 1);
        int target = prefix_black - (moves == 2 ? 5 : 3);
        for (std::size_t f = 0; f < first_white && moved < moves; ++f) {
            if (orig[f] != 1u) continue;
            if (rank++ != target) continue;
            while (white < kActiveMax && orig[white] != 2u) ++white;
            if (white == kActiveMax) break;
            set_dst(f, to, 15, 2u);
            set_dst(white++, to, 15, 1u);
            ++moved;
            target += 2;
        }
    }

    // 3. White background maintenance (15 -> 15): factory 1W tick at phase 23.
    for (int i = 0; i < kFastCleanTextBgWhiteTicks; ++i) {
        set_dst(kActiveMax - 1 - static_cast<std::size_t>(i), 15, 15, 2u);
    }
    return true;
}
}
