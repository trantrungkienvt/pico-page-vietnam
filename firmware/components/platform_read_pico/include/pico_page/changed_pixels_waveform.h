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
 * Builds a 27-phase (24 active + 3 trailing hold, ~299 ms) factory-aligned
 * text-reading GL16 LUT from vendor E0470_WAVEFORM (GL16 37p):
 * - White erasure (0..8 -> 15): 100% unmodified vendor E0470 GL16 reverse-shake
 *   (1..4B + 17..18W + WBWW), right-aligned to end at phase 23 (zero kickback).
 * - Non-white targets (15 -> 0..8 and overlap 0..8 -> 0..8): right-aligned to
 *   phase 23, keeping 6..11W leading white erase on overlaps (no ink-sticking),
 *   holding equal non-white pixels (no flicker), plus B/W anti-AA-flicker swap.
 * - White background (15 -> 15): factory 1W maintenance tick at phase 23.
 */
inline constexpr std::size_t kFastCleanTextPhases = 27;
inline constexpr int kFastCleanTextBgWhiteTicks = 1;
bool build_fast_clean_text_waveform(const std::uint8_t* gl16_source, std::size_t gl16_bytes,
                                    std::size_t gl16_phases,
                                    std::uint8_t* destination, std::size_t destination_bytes);

}
