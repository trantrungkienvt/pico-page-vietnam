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
 * - Preserves all 16 vendor grayscale levels and erase/saturation phases.
 * - Drops white-erase pulses on equal black->black (0->0) transitions so
 *   overlapping black strokes do not flicker.
 * - Optionally inserts `extra_white_phases` erasure phases ONLY for non-white
 *   pixels turning white (0..14 -> 15) immediately before trailing holds, while
 *   keeping white-background maintenance (15 -> 15) at a single factory 1W tick
 *   on the final active phase so white background DC bias never compounds.
 */
bool build_turn_waveform(const std::uint8_t* source, std::size_t source_bytes,
                         std::size_t phases, std::size_t extra_white_phases,
                         std::uint8_t* destination, std::size_t destination_bytes,
                         std::size_t& out_phases);

}
