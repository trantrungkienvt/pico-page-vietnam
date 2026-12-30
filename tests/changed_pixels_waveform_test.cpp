#include "pico_page/changed_pixels_waveform.h"
#include "pico_page/page_sweep_schedule.h"
#include "../firmware/board/patches/epdiy-unchanged-pixels.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <limits>
#include <vector>

using namespace pico_page::platform;
namespace {
void hold_suffix(const std::uint8_t* difference, std::uint8_t* drive, int first, int width) {
    std::array<std::uint8_t, 1216 / 4 + 1> mask;
    mask.fill(0xA5);
    const int bytes = epd_build_unchanged_suffix_mask(difference, mask.data(), first, width);
    assert(bytes >= 0 && bytes <= 1216 / 4 && bytes % 16 == 0);
    assert(std::all_of(mask.begin() + bytes, mask.end(), [](auto value) { return value == 0xA5; }));
    if (!bytes) return;
    const int offset = first / 64 * 16;
    assert(offset % 16 == 0 && offset + bytes == width / 4);
    for (int i = 0; i < bytes; ++i) drive[offset + i] &= mask[i];
}
unsigned get(const std::uint8_t* lut, std::size_t phase, unsigned to, unsigned from) {
    return (lut[phase * 64 + to * 4 + from / 4] >> (6 - 2 * (from % 4))) & 3;
}
void put(std::uint8_t* lut, std::size_t phase, unsigned to, unsigned from, unsigned value) {
    lut[phase * 64 + to * 4 + from / 4] |= value << (6 - 2 * (from % 4));
}
void exercise(std::size_t phases) {
    std::vector<std::uint8_t> source(phases * 64);
    for (unsigned to = 0; to < 16; ++to) {
        for (unsigned from = 0; from < 16; ++from) {
            const unsigned pattern = to == 15 && from == 15 ? 1 : (to * 16 + from) % 5;
            for (std::size_t f = 0; f < phases; ++f) {
                unsigned value = 0;
                if (pattern == 1) value = f % 2 + 1;
                if (pattern == 2 && f >= phases / 3) value = f < phases / 2 ? 2 : (f % 4);
                if (pattern == 3 && f >= phases / 2) value = 2;
                if (pattern == 4 && f == phases - 1) value = 1;
                put(source.data(), f, to, from, value);
            }
        }
    }
    const auto unchanged = source;
    std::vector<std::uint8_t> output(source.size() + 1, 0xA5);
    assert(build_changed_pixels_waveform(source.data(), source.size(), phases,
                                         output.data(), source.size()));
    assert(output.back() == 0xA5 && source == unchanged);
    for (unsigned to = 0; to < 16; ++to)
        for (unsigned from = 0; from < 16; ++from)
            for (std::size_t phase = 0; phase < phases; ++phase)
                assert(get(output.data(), phase, to, from) ==
                       (to == from && to != 15 ? 0 : get(source.data(), phase, to, from)));
}
}
int main() {
    constexpr int native_width = 1216, footer_column = 1128;
    std::array<std::uint8_t, native_width> difference{};
    std::array<std::uint8_t, native_width / 4 + 1> drive{};
    for (int pair = 0; pair < 256; ++pair) {
        difference.fill(static_cast<std::uint8_t>(pair));
        for (int first : {-1, 0, 1, 63, 64, 65, footer_column - 1, footer_column,
                          footer_column + 1, native_width - 1, native_width, native_width + 1}) {
            drive.fill(0xFF);
            hold_suffix(difference.data(), drive.data(), first, native_width);
            for (int x = 0; x < native_width; ++x) {
                const bool hold = first >= 0 && x >= first && pair != 0xFF && (pair & 15) == (pair >> 4);
                assert(((drive[x / 4] >> (2 * (x % 4))) & 3) == (hold ? 0 : 3));
            }
            assert(drive.back() == 0xFF);
        }
    }
    for (int x = 0; x < native_width; ++x) difference[x] = x % 2 ? 0x77 : 0x37;
    drive.fill(0xE4);
    hold_suffix(difference.data(), drive.data(), footer_column, native_width);
    for (int x = 0; x < native_width; ++x) {
        const auto expected = x >= footer_column && x % 2 ? 0 : x % 4;
        assert(((drive[x / 4] >> (2 * (x % 4))) & 3) == expected);
    }
    assert(drive.back() == 0xE4);
    const auto unchanged_drive = drive;
    for (int invalid_width : {0, -64, native_width - 1, native_width - 4}) {
        hold_suffix(difference.data(), drive.data(), footer_column, invalid_width);
        assert(drive == unchanged_drive);
    }
    std::array<std::uint8_t, 32 + 1> mask;
    mask.fill(0xA5);
    assert(epd_build_unchanged_suffix_mask(difference.data(), mask.data(), footer_column, native_width) == 32);
    assert(mask.back() == 0xA5);
    const auto saved_mask = mask;
    for (int phase = 0; phase < 37; ++phase) {
        drive.fill(static_cast<std::uint8_t>(phase * 7));
        const auto original = drive;
        for (int i = 0; i < 32; ++i) drive[272 + i] &= mask[i];
        for (int x = 0; x < native_width; ++x) {
            const unsigned expected = x >= footer_column && x % 2 ? 0 :
                (original[x / 4] >> (2 * (x % 4))) & 3u;
            assert(((drive[x / 4] >> (2 * (x % 4))) & 3u) == expected);
        }
        assert(drive.back() == original.back() && mask == saved_mask);
    }
    for (int row = 0; row < 684; ++row) {
        int expected = 0;
        for (int tick = 0; tick < ripple_ticks; ++tick) {
            const int phase = ripple_phase(tick, row, 684);
            if (phase >= 0) assert(phase == expected++);
        }
        assert(expected == 30);
    }
    for (int rows : {1, 7, 16, 17, 684}) {
        for (int row = 0; row < rows; ++row) {
            int expected = 0;
            for (int tick = 0; tick < ripple_ticks; ++tick) {
                const int phase = ripple_phase(tick, row, rows, true);
                assert(phase == ripple_phase(tick, rows - 1 - row, rows));
                if (phase >= 0) assert(phase == expected++);
            }
            assert(expected == 30);
        }
    }
    assert(ripple_phase(0, 683, 684, true) == 0);
    assert(ripple_phase(0, 0, 684, true) == -1);
    assert(ripple_phase(44, 0, 684, true) == 29);
    assert(ripple_phase(0, -1, 684, true) == -1);
    assert(ripple_ticks == 45);
    assert(ripple_phase(0, 0, 684) == 0 && ripple_phase(0, 683, 684) == -1);
    assert(ripple_phase(44, 683, 684) == 29);
    assert(ripple_phase(-1, 0, 684) == -1 && ripple_phase(45, 0, 684) == -1);
    assert(ripple_phase(0, -1, 684) == -1 && ripple_phase(0, 684, 684) == -1);
    assert(ripple_phase(0, 0, 0) == -1);
    for (auto phases : {1u, 37u, 64u}) exercise(phases);
    std::array<std::uint8_t, 128> source{}, output{};
    output.fill(0xA5);
    const auto unchanged = output;
    for (auto phases : {std::size_t{0}, std::size_t{3}, std::numeric_limits<std::size_t>::max()})
        assert(!build_changed_pixels_waveform(source.data(), source.size(), phases, output.data(), output.size()));
    assert(!build_changed_pixels_waveform(source.data(), 63, 1, output.data(), output.size()));
    assert(!build_changed_pixels_waveform(source.data(), source.size(), 1, output.data(), 63));
    assert(!build_changed_pixels_waveform(nullptr, source.size(), 1, output.data(), output.size()));
    assert(!build_changed_pixels_waveform(source.data(), source.size(), 1, nullptr, output.size()));
    assert(output == unchanged);
    assert(!build_changed_pixels_waveform(source.data(), 64, 1, source.data(), 64));
    assert(!build_changed_pixels_waveform(source.data(), 64, 1, source.data() + 1, 64));
    assert(!build_changed_pixels_waveform(source.data() + 1, 64, 1, source.data(), 64));
    assert(std::all_of(source.begin(), source.end(), [](auto v) { return v == 0; }));

    // Verify 27-phase factory-aligned text waveform (24 active + 3 hold).
    {
        constexpr std::size_t src_phases = 37;
        std::vector<std::uint8_t> gl16(src_phases * 64, 0);
        // 8->15: 4B + 17W + B + 2W (length 24, right-aligned in 34 active phases: 10..33)
        const std::uint8_t erase8[24] = {1,1,1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,1,2,2};
        for (std::size_t i = 0; i < 24; ++i) put(gl16.data(), 10 + i, 15, 8, erase8[i]);
        // 0->15: 18W (16..33)
        for (std::size_t i = 0; i < 18; ++i) put(gl16.data(), 16 + i, 15, 0, 2);
        // 0->0: 11W + 13B (10..33) -> must become all-hold
        for (std::size_t i = 0; i < 11; ++i) put(gl16.data(), 10 + i, 0, 0, 2);
        for (std::size_t i = 0; i < 13; ++i) put(gl16.data(), 21 + i, 0, 0, 1);
        // 0->8: 11W + 13B + 0 + 4W (length 29, 5..33) -> keeps 6W + 13B + 0 + 4W = 24
        for (std::size_t i = 0; i < 11; ++i) put(gl16.data(), 5 + i, 8, 0, 2);
        for (std::size_t i = 0; i < 13; ++i) put(gl16.data(), 16 + i, 8, 0, 1);
        for (std::size_t i = 0; i < 4; ++i) put(gl16.data(), 30 + i, 8, 0, 2);
        // 15->8: 13B + 0 + 4W (length 18, 16..33) -> right-aligned + anti-AA swap preserves B=13, W=4
        for (std::size_t i = 0; i < 13; ++i) put(gl16.data(), 16 + i, 8, 15, 1);
        for (std::size_t i = 0; i < 4; ++i) put(gl16.data(), 30 + i, 8, 15, 2);

        std::vector<std::uint8_t> dst(kFastCleanTextPhases * 64, 0xA5);
        assert(build_fast_clean_text_waveform(gl16.data(), gl16.size(), src_phases, dst.data(), dst.size()));
        // 8->15 preserved verbatim at 0..23
        for (std::size_t i = 0; i < 24; ++i) assert(get(dst.data(), i, 15, 8) == erase8[i]);
        // 0->15 right-aligned 6..23
        for (std::size_t i = 0; i < 6; ++i) assert(get(dst.data(), i, 15, 0) == 0);
        for (std::size_t i = 6; i < 24; ++i) assert(get(dst.data(), i, 15, 0) == 2);
        // 0->0 held completely
        for (std::size_t i = 0; i < kFastCleanTextPhases; ++i) assert(get(dst.data(), i, 0, 0) == 0);
        // 0->8 keeps 6W leading white erase at 0..5 before 13B
        for (std::size_t i = 0; i < 6; ++i) assert(get(dst.data(), i, 8, 0) == 2);
        assert(get(dst.data(), 6, 8, 0) == 1);
        // 15->8 right-aligned (0..5 zero), anti-AA swapped, preserves exact 13B / 4W
        for (std::size_t i = 0; i < 6; ++i) assert(get(dst.data(), i, 8, 15) == 0);
        int b15 = 0, w15 = 0;
        for (std::size_t i = 6; i < 24; ++i) {
            const auto a = get(dst.data(), i, 8, 15);
            if (a == 1) ++b15;
            else if (a == 2) ++w15;
        }
        assert(b15 == 13 && w15 == 4);
        // 15->15 has factory 1W at phase 23 only
        for (std::size_t i = 0; i < 23; ++i) assert(get(dst.data(), i, 15, 15) == 0);
        assert(get(dst.data(), 23, 15, 15) == 2);
        // Trailing 3 hold phases all zero
        for (std::size_t f = 24; f < kFastCleanTextPhases; ++f)
            for (std::size_t b = 0; b < 64; ++b) assert(dst[f * 64 + b] == 0);
    }
}
