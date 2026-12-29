#pragma once

#include <cstddef>
#include <cstdint>

namespace pico_page::platform {

inline constexpr std::size_t waveform_phase_bytes = 16 * 4;
/**
 * Transforms packed [phase][to][from / 4] actions, with from 0 in bits 7:6.
 * Unchanged nonwhite transitions hold; white-to-white retains the source's
 * maintenance sequence. Changed transitions and the phase count remain intact.
 * No allocation occurs.
 * Source and destination must be disjoint and each cover phases * 64 bytes.
 * Returns false without writing for null, overlapping, zero-phase or undersized
 * buffers. On success only phases * 64 destination bytes are written.
 */
bool build_changed_pixels_waveform(const std::uint8_t* source, std::size_t source_bytes,
                              std::size_t phases,
                              std::uint8_t* destination, std::size_t destination_bytes);

/**
 * Matches Meta Page MODE_EQUALIZE_BLACK for Dark Mode:
 * - Holds all unchanged pixels (to == from -> 0) to eliminate white flash.
 * - Equalizes every pure-black destination (to == 0, all from 0..15) using the
 *   source waveform's white->black (15->0) black-push pulses so the black
 *   background stays uniformly pitch-black with zero ghost outlines.
 */
bool build_equalize_black_waveform(const std::uint8_t* source, std::size_t source_bytes,
                                   std::size_t phases,
                                   std::uint8_t* destination, std::size_t destination_bytes);

/**
 * Builds a Read Pico E0470 page-turn waveform from a vendor LUT:
 * - Preserves all vendor erase/saturation phases for full DC balance.
 * - Drops white-erase pulses on equal black->black (0->0) transitions so
 *   overlapping black strokes do not flicker.
 * - Optionally inserts `extra_white_phases` whole-screen white-push phases
 *   (to == 15, all from 0..15) immediately before the vendor trailing hold
 *   phases so column voltages always discharge cleanly.
 */
bool build_turn_waveform(const std::uint8_t* source, std::size_t source_bytes,
                         std::size_t phases, std::size_t extra_white_phases,
                         std::uint8_t* destination, std::size_t destination_bytes,
                         std::size_t& out_phases);

/**
 * Builds a 27-phase (24 active + 3 trailing hold, ~299 ms) fast anti-ghosting
 * text-reading GL16 LUT from vendor E0470_WAVEFORM (GL16 37p + DU 20p):
 * - Non-white targets (to < 15): left-aligned at phase 0 (~11 ms) using vendor
 *   13B saturation (sat_cut=5, prevents ink-sticking) and full gray tail.
 * - White erasure (0..14 -> 15): 13..24W right-aligned to end at phase 23
 *   (0->15 runs 0..23 = 24W) so white settles LAST with zero kickback.
 * - White background (15 -> 15): 2W brush at phases 22..23 clears any residual
 *   ghosting across turns; paired with automatic dark DC discharge on full clear.
 */
inline constexpr std::size_t kFastCleanTextPhases = 27;
inline constexpr int kFastCleanTextBgWhiteTicks = 2;
bool build_fast_clean_text_waveform(const std::uint8_t* gl16_source, std::size_t gl16_bytes,
                                    std::size_t gl16_phases,
                                    const std::uint8_t* du_source, std::size_t du_bytes,
                                    std::size_t du_phases,
                                    std::uint8_t* destination, std::size_t destination_bytes);

}
