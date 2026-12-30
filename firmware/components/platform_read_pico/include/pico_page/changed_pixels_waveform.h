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
 * 23-phase (20 active + 3 factory E0470 hold, ~255 ms) Text16 v4 waveform for
 * Balanced text reading on Read Pico E0470A01:
 * - New text/AA draw (15 -> 0..14): direct monotonic 16-level gray curve capped
 *   at factory E0470 black depth (13B core, 10B..1B AA), LEFT-aligned from
 *   phase 0 so core and AA darken together (0% AA flash, 0% ink sticking).
 * - Old text/AA erasure (0..14 -> 15): factory E0470 DU + 2W (20W..9W),
 *   RIGHT-aligned to phase 19 right before 3 factory holds (1.54x..9x erase
 *   margin, zero kickback, zero black pre-flash halo / gray box around text).
 * - Equal black (0->0) holds completely (never over-packs past 13B); single 1W
 *   full-page white paper tick (15->15) at phase 19.
 */
inline constexpr std::size_t kText16V3Phases = 23;
bool build_text16_v3_waveform(const std::uint8_t* du_source, std::size_t du_bytes,
                              std::size_t du_phases,
                              std::uint8_t* destination, std::size_t destination_bytes);

/**
 * 21-phase (18 active + 3 factory E0470 hold, ~233 ms) Text4 v4 waveform for
 * Fast text reading ({0, 5, 10, 15}): 13B/5B/2B left-aligned draw (0% AA flash)
 * + 18W..9W right-aligned erasure + 0->0 hold + 1W 15->15 tick at phase 17.
 */
inline constexpr std::size_t kText4V3Phases = 21;
bool build_text4_v3_waveform(std::uint8_t* destination, std::size_t destination_bytes);

}
