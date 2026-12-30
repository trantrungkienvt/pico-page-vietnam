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

/**
 * 21-phase (18 active + 3 factory E0470 hold, ~233 ms) Text16 v3 waveform for
 * Balanced text reading on Read Pico E0470A01:
 * - Old text/AA erasure (0..14 -> 15): 100% exact factory E0470 DU pulses
 *   (18W..7W), right-aligned to end at phase 17 (0% black pre-flash halo).
 * - New text/AA draw (15 -> 0..14): direct monotonic 16-level gray curve
 *   (18B jet-black core, 13B..1B smooth AA) right-aligned to phase 17
 *   (zero bold->thin overshoot, zero jaggedness, exact 0 net DC on 0<->15
 *   and transitive 15->g->0->15 cycles).
 * - Gentle 3B black-on-black reinforce (0->0) + single 1W full-page white
 *   maintenance tick (15->15) at phase 17.
 */
inline constexpr std::size_t kText16V3Phases = 21;
bool build_text16_v3_waveform(const std::uint8_t* du_source, std::size_t du_bytes,
                              std::size_t du_phases,
                              std::uint8_t* destination, std::size_t destination_bytes);

/**
 * 19-phase (16 active + 3 factory E0470 hold, ~211 ms) Text4 v3 waveform for
 * Fast text reading ({0, 5, 10, 15}): strong factory-class erasure (16W..7W)
 * + direct monotonic draw (16B/5B/2B, exact 0 net DC on 0<->15) + 1W 15->15 tick.
 */
inline constexpr std::size_t kText4V3Phases = 19;
bool build_text4_v3_waveform(std::uint8_t* destination, std::size_t destination_bytes);

}
