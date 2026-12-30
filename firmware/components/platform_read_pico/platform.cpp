/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted from Read Pico board bring-up, display, sleep and touch-key mapping
 * at 28cde682a4468a581c278761922724f57d976418. Pico Page changes enforce factory
 * VCOM before panel power-on and expose a single-task application interface.
 */

#include "pico_page/platform.h"
#include "display_geometry.h"
#include "panel_power.h"
#include "touch_moves.h"
#include "pico_page/power_key.h"
#include "pico_page/changed_pixels_waveform.h"
#include "esp_attr.h"
#include "page_sweep.h"
#include "rtc_clock.h"
#include "sleep_io.h"
#include "sleep_usb_console.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include <memory>
#include <sys/stat.h>

#include "cst836u.h"
#include "driver/gpio.h"
#include "e0470_epaper_waveform.h"
#include "e0470_waveform_trim.h"
#include "epd_highlevel.h"
#include "epdiy.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "ff.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "read_pico_board.h"
#include "read_pico_epd_timing.h"
#include "read_pico_pmu.h"
#include "read_pico_sd.h"
#include "sc7a20h.h"
#include "sc7a20h_lab.h"

namespace pico_page::platform {
namespace {
constexpr char tag[] = "pico_platform";
constexpr int key_area_top = 1300;
constexpr int key_pitch = 160;
TaskHandle_t owner = nullptr;
bool attempted = false;
bool ready = false;
bool display_ready = false;
bool baseline_valid = false;
bool mounted = false;
pico_page::CardIssue card_issue = pico_page::CardIssue::NotInserted;
bool usb_owns_card = false;
bool suppress_power = true;
bool pending_power_long = false;
PowerKey power_key;
bool power_turn_mode = false;
std::atomic<int> motion_mode{0};         // 0=off, 1=double-tap back, 2=wrist flick
std::atomic<int> motion_sensitivity{2};  // 1=soft, 2=normal, 3=firm
std::int64_t power_key_down_us = 0;
enum class TapState { Idle, Peak1, Valley, Armed2 };
TapState tap_state = TapState::Idle;
std::int64_t tap_first_us = 0;
std::int64_t tap_rearm_us = 0;
std::int64_t motion_lockout_until = 0;
std::int64_t last_touch_us = 0;
int valley_quiet_samples = 0;
int acc_hist_count = 0;
int acc_x1 = 0, acc_y1 = 0, acc_z1 = 0;
int acc_x2 = 0, acc_y2 = 0, acc_z2 = 0;
int acc_bx16 = 0, acc_by16 = 0, acc_bz16 = 0;
constexpr int kAccRingSize = 40;  // 200ms history at 200Hz
int acc_ring_bx[kAccRingSize]{};
int acc_ring_by[kAccRingSize]{};
int acc_ring_bz[kAccRingSize]{};
int acc_ring_idx = 0;
int tap1_bx = 0, tap1_by = 0, tap1_bz = 0;
// Wrist Flick (Tilt-and-Return) state
enum class FlickState { Idle, Tilted };
FlickState flick_state = FlickState::Idle;
bool flick_init = false;
int flick_fx = 0, flick_fy = 0;
int flick_gx = 0, flick_gy = 0;
int flick_start_x = 0, flick_start_y = 0;
int flick_dir = 0;  // -1=left, +1=right
std::int64_t flick_start_us = 0;
std::int64_t flick_cooldown_until = 0;
int panel_vcom = 0;
PanelPower panel_power;
std::int64_t last_pmu_poll = 0;
std::int64_t last_card_poll = 0;
std::int64_t power_ignore_until = 0;
constexpr std::int64_t sleep_report_delay_us = 1'000'000;
struct SleepReport {
    std::int64_t report_after_us = 0;
    int wakes = 0;
    int rejected = 0;
    int pmu_retries = 0;
    int touch_edges = 0;
    int touch_low = 0;
    std::string first_pmu_error;
    std::string result;
};
SleepReport sleep_report;
std::atomic<std::uint64_t> sequence{0};
EpdiyHighlevelState display{};
cst836u_handle_t touch = nullptr;
sc7a20h_handle_t accelerometer = nullptr;
Battery battery_state{};
QueueHandle_t touch_events = nullptr;
TouchMoves touch_moves;
SemaphoreHandle_t touch_lock = nullptr;
SleepIo sleep_io;
std::atomic<bool> suppress_touch{true};
constexpr TickType_t sample_period = pdMS_TO_TICKS(5);
constexpr TickType_t idle_sample_period = pdMS_TO_TICKS(50);
constexpr int settle_samples = 40;
TaskHandle_t sampler = nullptr;
std::atomic<std::uint32_t> input_overflows{0};
portMUX_TYPE touch_pending_lock = portMUX_INITIALIZER_UNLOCKED;
bool touch_pending = true;

void set_touch_pending(bool pending) {
    portENTER_CRITICAL(&touch_pending_lock);
    touch_pending = pending;
    portEXIT_CRITICAL(&touch_pending_lock);
}
bool has_pending_touch() {
    portENTER_CRITICAL(&touch_pending_lock);
    const bool pending = touch_pending;
    portEXIT_CRITICAL(&touch_pending_lock);
    return pending;
}

void IRAM_ATTR touch_interrupt(void*) {
    portENTER_CRITICAL_ISR(&touch_pending_lock);
    touch_pending = true;
    portEXIT_CRITICAL_ISR(&touch_pending_lock);
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(sampler, &woken);
    if (woken) portYIELD_FROM_ISR();
}
std::string mount_error;
esp_pm_lock_handle_t performance_lock = nullptr;
bool performance_high = false;
PageWaveform page_waveform = PageWaveform::Gray16;
int auto_power_off_minutes = 30;
bool reverse_page_effect = false;
PageTurnOrigin page_turn_origin = PageTurnOrigin::Middle;
PresentTiming timing{};
PageWaveform selected_effect = PageWaveform::Gray16;
template<std::size_t Phases>
struct ChangedPixelsTable {
    std::uint8_t lut[Phases * waveform_phase_bytes]{};
    EpdWaveformPhases phases{};
    const EpdWaveformPhases* ranges[1]{&phases};
    const EpdWaveformMode mode{MODE_GL16, 1, ranges};
    const EpdWaveformMode* modes[1]{&mode};
    EpdWaveform table{1, 1, modes, nullptr};
    bool ready = false;

    const EpdWaveform* prepare(const EpdWaveform& source) {
        if (!ready) {
            const auto* original = e0470_waveform_phases(&source, MODE_GL16);
            if (source.num_temp_ranges != 1 || !original || !original->luts ||
                original->phases != static_cast<int>(Phases) ||
                !build_changed_pixels_waveform(original->luts, sizeof(lut), Phases,
                                          lut, sizeof(lut))) return nullptr;
            phases = *original;
            phases.luts = lut;
            table.temp_intervals = source.temp_intervals;
            ready = true;
        }
        return &table;
    }
};
DRAM_ATTR ChangedPixelsTable<E0470_GL16_FRAMES> changed_gray16;
DRAM_ATTR ChangedPixelsTable<E0470_GRAY8_GL16_FRAMES> changed_gray8;

template<std::size_t Phases>
struct EqualizeBlackTable {
    std::uint8_t lut[Phases * waveform_phase_bytes]{};
    EpdWaveformPhases phases{};
    const EpdWaveformPhases* ranges[1]{&phases};
    const EpdWaveformMode mode{MODE_GL16, 1, ranges};
    const EpdWaveformMode* modes[1]{&mode};
    EpdWaveform table{1, 1, modes, nullptr};
    bool ready = false;

    const EpdWaveform* prepare(const EpdWaveform& source) {
        if (!ready) {
            const auto* original = e0470_waveform_phases(&source, MODE_GL16);
            if (source.num_temp_ranges != 1 || !original || !original->luts ||
                original->phases != static_cast<int>(Phases) ||
                !build_equalize_black_waveform(original->luts, sizeof(lut), Phases,
                                               lut, sizeof(lut))) return nullptr;
            phases = *original;
            phases.luts = lut;
            table.temp_intervals = source.temp_intervals;
            ready = true;
        }
        return &table;
    }
};
DRAM_ATTR EqualizeBlackTable<E0470_GL16_FRAMES> equalize_black_gray16;
DRAM_ATTR EqualizeBlackTable<E0470_GRAY8_GL16_FRAMES> equalize_black_gray8;

template<std::size_t BasePhases, std::size_t ExtraWhite, int ModeType>
struct TurnWaveformTable {
    static constexpr std::size_t total_phases = BasePhases + ExtraWhite;
    std::uint8_t lut[total_phases * waveform_phase_bytes]{};
    EpdWaveformPhases phases{};
    const EpdWaveformPhases* ranges[1]{&phases};
    const EpdWaveformMode mode{static_cast<std::uint8_t>(ModeType), 1, ranges};
    const EpdWaveformMode* modes[1]{&mode};
    EpdWaveform table{1, 1, modes, nullptr};
    bool ready = false;

    const EpdWaveform* prepare(const EpdWaveform& source) {
        if (!ready) {
            const auto* original = e0470_waveform_phases(&source, ModeType);
            std::size_t out_phases = 0;
            if (source.num_temp_ranges != 1 || !original || !original->luts ||
                original->phases != static_cast<int>(BasePhases) ||
                !build_turn_waveform(original->luts, BasePhases * waveform_phase_bytes,
                                     BasePhases, ExtraWhite, lut, sizeof(lut), out_phases) ||
                out_phases != total_phases) return nullptr;
            phases = *original;
            phases.phases = static_cast<int>(out_phases);
            phases.luts = lut;
            table.temp_intervals = source.temp_intervals;
            ready = true;
        }
        return &table;
    }
};
// UI / Library / Covers: vendor 37-phase E0470 GL16 (11/5/3, full 16-level gray) + 0->0 no-erase.
DRAM_ATTR TurnWaveformTable<E0470_GL16_FRAMES, 0, MODE_GL16> turn_gray16;
// Fast UI fallback: vendor 30-phase Gray8 GL16 + 0->0 no-erase + 4 white-push phases (34 phases).
DRAM_ATTR TurnWaveformTable<E0470_GRAY8_GL16_FRAMES, 4, MODE_GL16> turn_gray8;
// 1-bit (Anti-aliasing Off): vendor 20-phase DU + 0->0 no-erase + 4 white-push phases (24 phases).
DRAM_ATTR TurnWaveformTable<E0470_FULL_DU_FRAMES, 4, MODE_DU> turn_du;

struct Text16V3Table {
    std::uint8_t lut[kText16V3Phases * waveform_phase_bytes]{};
    EpdWaveformPhases phases{};
    const EpdWaveformPhases* ranges[1]{&phases};
    const EpdWaveformMode mode{MODE_GL16, 1, ranges};
    const EpdWaveformMode* modes[1]{&mode};
    EpdWaveform table{1, 1, modes, nullptr};
    bool ready = false;

    const EpdWaveform* prepare(const EpdWaveform& source) {
        if (!ready) {
            const auto* du = e0470_waveform_phases(&source, MODE_DU);
            if (source.num_temp_ranges != 1 || !du || !du->luts || du->phases <= 0 ||
                !build_text16_v3_waveform(du->luts,
                                          static_cast<std::size_t>(du->phases) * waveform_phase_bytes,
                                          static_cast<std::size_t>(du->phases),
                                          lut, sizeof(lut))) return nullptr;
            phases = *du;
            phases.phases = static_cast<int>(kText16V3Phases);
            phases.luts = lut;
            table.temp_intervals = source.temp_intervals;
            ready = true;
        }
        return &table;
    }
};
// Balanced body reading: 23-phase Text16 v4 (~255 ms, 13B E0470 black ceiling left-aligned + 20W..9W right-aligned erasure).
DRAM_ATTR Text16V3Table text16_v3_table;

struct Text4V3Table {
    std::uint8_t lut[kText4V3Phases * waveform_phase_bytes]{};
    EpdWaveformPhases phases{};
    const EpdWaveformPhases* ranges[1]{&phases};
    const EpdWaveformMode mode{MODE_GL16, 1, ranges};
    const EpdWaveformMode* modes[1]{&mode};
    EpdWaveform table{1, 1, modes, nullptr};
    bool ready = false;

    const EpdWaveform* prepare(const EpdWaveform& source) {
        if (!ready) {
            const auto* gl16 = e0470_waveform_phases(&source, MODE_GL16);
            if (source.num_temp_ranges != 1 || !gl16 ||
                !build_text4_v3_waveform(lut, sizeof(lut))) return nullptr;
            phases = *gl16;
            phases.phases = static_cast<int>(kText4V3Phases);
            phases.luts = lut;
            table.temp_intervals = source.temp_intervals;
            ready = true;
        }
        return &table;
    }
};
// Fast body reading: 21-phase Text4 v4 (~233 ms, 13B/5B/2B left-aligned + 18W..9W right-aligned erasure).
DRAM_ATTR Text4V3Table text4_v3_table;

int text_dc_debt_frames = 0;
std::atomic<bool> sleep_resume_book_cfg{false};
bool pending_deep_sleep_resume_book = false;
constexpr char kWakeResumeFlagPath[] = "/sdcard/PicoPage/data/wake_resume.flag";

bool failure(std::string& error, const char* operation, esp_err_t result) {
    error = std::string(operation) + ": " + esp_err_to_name(result);
    ESP_LOGE(tag, "%s", error.c_str());
    return false;
}

bool on_owner(std::string& error) {
    if (owner == nullptr || owner != xTaskGetCurrentTaskHandle()) {
        error = "Read Pico hardware must be used by its application task";
        return false;
    }
    return true;
}

bool restore_sleep_io_locked(std::string& error) {
    const auto result = sleep_io.resume();
    if (result == ESP_OK) return true;
    std::string detail;
    failure(detail, "Sleep I/O resume", result);
    if (!error.empty()) error += "; ";
    error += detail;
    return false;
}

bool restore_sleep_io(std::string& error) {
    if (!sleep_io.pending()) return true;
    xSemaphoreTake(touch_lock, portMAX_DELAY);
    const bool restored = restore_sleep_io_locked(error);
    xSemaphoreGive(touch_lock);
    return restored;
}

bool finish_panel_shutdown(std::string& error) {
    if (panel_power.off() && !read_pico_rails_on()) return true;
    auto result = read_pico_epd_power_off();
    if (result != ESP_OK || read_pico_rails_on()) {
        vTaskDelay(pdMS_TO_TICKS(20));
        result = read_pico_epd_power_off();
    }
    const bool confirmed = result == ESP_OK && !read_pico_rails_on();
    panel_power.shutdown_attempted(confirmed, esp_timer_get_time());
    if (confirmed) return true;
    baseline_valid = false;
    return failure(error, "Panel shutdown", result != ESP_OK ? result : ESP_ERR_INVALID_STATE);
}

void shutdown_panel_if_due(std::int64_t now_us) {
    if (!panel_power.shutdown_due(now_us)) return;
    std::string error;
    finish_panel_shutdown(error);
}

bool suspend_sleep_io_locked(bool host_off, std::string& error) {
    if (!restore_sleep_io_locked(error)) return false;
    suppress_touch = true;
    xQueueReset(touch_events);
    touch_moves.clear();
    const auto result = sleep_io.suspend(touch, host_off);
    if (result == ESP_OK) return true;
    failure(error, "Sleep I/O suspend", result);
    restore_sleep_io_locked(error);
    return false;
}

constexpr std::array<std::uint8_t, 256> make_text4_lut() {
    std::array<std::uint8_t, 256> lut{};
    constexpr auto q4 = [](unsigned n) constexpr -> unsigned {
        return n <= 2u ? 0u : (n <= 7u ? 5u : (n <= 12u ? 10u : 15u));
    };
    for (unsigned b = 0; b < 256u; ++b) {
        lut[b] = static_cast<std::uint8_t>((q4(b >> 4) << 4) | q4(b & 0xFu));
    }
    return lut;
}
constexpr auto kText4Byte = make_text4_lut();

// Xtensa GCC 15 spills registers in the pixel loop when this function is inlined into present().
template<bool QuantizeText4>
[[gnu::noinline]] void copy_portrait_impl(const std::uint8_t* packed) {
    constexpr int source_stride = width / 2;
    constexpr int native_stride = height / 2;
    constexpr int band = 64;
    constexpr int rows = 4;
    constexpr std::uint32_t high_nibbles = 0xf0f0u;
    static_assert(std::endian::native == std::endian::little);
    static_assert(width % 2 == 0 && height % rows == 0 && band % 2 == 0);
    auto* const output = display.front_fb;
    for (int first = 0; first < width; first += band) {
        const int last = std::min(first + band, width);
        for (int y = 0; y < height; y += rows) {
            const auto* row0 = packed + y * source_stride;
            const auto* row1 = row0 + source_stride;
            const auto* row2 = row1 + source_stride;
            const auto* row3 = row2 + source_stride;
            for (int column = first / 2; column < last / 2; ++column) {
                const std::uint32_t b0 = QuantizeText4 ? kText4Byte[row0[column]] : row0[column];
                const std::uint32_t b1 = QuantizeText4 ? kText4Byte[row1[column]] : row1[column];
                const std::uint32_t b2 = QuantizeText4 ? kText4Byte[row2[column]] : row2[column];
                const std::uint32_t b3 = QuantizeText4 ? kText4Byte[row3[column]] : row3[column];
                const auto even = b0 | (b2 << 8);
                const auto odd = b1 | (b3 << 8);
                const auto exchange = (even ^ (odd << 4)) & high_nibbles;
                const std::uint16_t left = even ^ exchange;
                const std::uint16_t right = odd ^ (exchange >> 4);
                auto* target = std::assume_aligned<alignof(std::uint16_t)>(
                    output + (width - 1 - 2 * column) * native_stride + y / 2);
                __builtin_memcpy(target, &left, sizeof(left));
                __builtin_memcpy(target - native_stride, &right, sizeof(right));
            }
        }
    }
}

void copy_portrait(const std::uint8_t* packed, bool quantize_text4) {
    if (quantize_text4) copy_portrait_impl<true>(packed);
    else copy_portrait_impl<false>(packed);
}

void observe_card() {
    read_pico_sd_info_t info{};
    const auto result = read_pico_sd_get_info(&info);
    mounted = result == ESP_OK && info.mounted;
    const bool confirmed_absent = info.detect_error == ESP_OK && !info.present;
    card_issue = mounted ? pico_page::CardIssue::Removed : confirmed_absent ? pico_page::CardIssue::NotInserted :
        info.needs_format ? pico_page::CardIssue::NoFilesystem : pico_page::CardIssue::Unreadable;
    mount_error = mounted ? "" : confirmed_absent ? "TF card not inserted" :
        std::string("TF card unavailable: ") + esp_err_to_name(result);
}

bool await_mount(std::string& error) {
    const auto deadline = esp_timer_get_time() + 5'000'000;
    read_pico_sd_info_t info{};
    while (read_pico_sd_get_info(&info) == ESP_ERR_NOT_FINISHED &&
           esp_timer_get_time() < deadline) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    observe_card();
    error = mount_error;
    return mounted;
}

void write_wake_resume_flag(bool reading) {
    if (!mounted) return;
    if (!reading) {
        std::remove(kWakeResumeFlagPath);
        return;
    }
    mkdir("/sdcard/PicoPage", 0755);
    mkdir("/sdcard/PicoPage/data", 0755);
    if (std::FILE* f = std::fopen(kWakeResumeFlagPath, "wb")) {
        const char mark = '1';
        std::fwrite(&mark, 1, 1, f);
        std::fclose(f);
    }
}

bool consume_wake_resume_flag() {
    if (!mounted) return false;
    struct stat st{};
    if (stat(kWakeResumeFlagPath, &st) != 0) return false;
    std::remove(kWakeResumeFlagPath);
    return true;
}

void append_sleep_diag_log(const char* event, const char* detail) {
    if (!mounted) return;
    mkdir("/sdcard/PicoPage", 0755);
    const char* path = "/sdcard/PicoPage/sleep_diag.log";
    struct stat st{};
    const char* mode = (stat(path, &st) == 0 && st.st_size > 16384) ? "w" : "a";
    std::FILE* f = std::fopen(path, mode);
    if (!f) return;
    std::time_t now_t = std::time(nullptr) + 7 * 3600;
    struct tm tm_buf{};
    gmtime_r(&now_t, &tm_buf);
    char ts[80];
    std::snprintf(ts, sizeof(ts), "%04d-%02d-%02d %02d:%02d:%02d",
                  tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday,
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
    std::fprintf(f, "[%s] %s %s\n", ts, event, detail ? detail : "");
    std::fclose(f);
}

bool pmu_events(bool& short_press, bool& wake_press, std::string& error,
                bool* long_press = nullptr, bool* turn_press = nullptr) {
    short_press = false;
    wake_press = false;
    if (long_press) *long_press = false;
    if (turn_press) *turn_press = false;
    for (int i = 0; i <= PMU_EVENT_FIFO_DEPTH; ++i) {
        const auto result = read_pico_pmu_poll();
        const auto* snapshot = read_pico_pmu_get();
        if (result != ESP_OK || !snapshot->identity_ok || !snapshot->status_ok) {
            battery_state = {};
            return failure(error, "PMU status", result != ESP_OK ? result : ESP_ERR_INVALID_RESPONSE);
        }
        battery_state.valid = (snapshot->flags & PMU_STATUS_BATTERY_VALID) && snapshot->soc_permille <= 1000;
        battery_state.percent = snapshot->soc_permille / 10;
        battery_state.millivolts = snapshot->battery_mv;
        battery_state.charging = snapshot->charge_state == PMU_CHARGE_CHARGING;
        if (!snapshot->pending_events) return true;
        if (!snapshot->event_ok || snapshot->event.event_id == 0) {
            // id and type read as zero when the count or the event register could not be
            // read; a non-zero id with ok=0 is a CRC mismatch.
            char detail[96];
            std::snprintf(detail, sizeof(detail),
                          "PMU event unreadable (pending=%u ok=%d id=%u type=0x%02x flags=0x%04lx)",
                          static_cast<unsigned>(snapshot->pending_events), snapshot->event_ok ? 1 : 0,
                          static_cast<unsigned>(snapshot->event.event_id),
                          static_cast<unsigned>(snapshot->event.type),
                          static_cast<unsigned long>(snapshot->flags));
            return failure(error, detail, ESP_ERR_INVALID_RESPONSE);
        }
        if (i == PMU_EVENT_FIFO_DEPTH) {
            return failure(error, "PMU event queue did not drain", ESP_ERR_TIMEOUT);
        }
        const auto type = snapshot->event.type;
        const auto ev_arg0 = snapshot->event.arg0;
        const auto ack = read_pico_pmu_event_ack(snapshot->event.event_id);
        if (ack != ESP_OK) return failure(error, "PMU event acknowledgement", ack);
        PowerKey::Action action = PowerKey::Action::None;
        if (type == PMU_EVT_KEY_DOWN) {
            power_key_down_us = esp_timer_get_time();
            action = power_key.accept(PowerKey::Event::Down);
        } else if (type == PMU_EVT_KEY_UP) {
            std::uint32_t hold_ms = ev_arg0;
            if (hold_ms == 0 && power_key_down_us > 0) {
                hold_ms = static_cast<std::uint32_t>(std::max<std::int64_t>(0, (esp_timer_get_time() - power_key_down_us) / 1000));
            }
            action = power_key.accept(PowerKey::Event::Up, hold_ms, power_turn_mode && turn_press != nullptr);
        } else if (type == PMU_EVT_KEY_SHORT) {
            action = power_key.accept(PowerKey::Event::Short);
        } else if (type == PMU_EVT_KEY_LONG) {
            action = power_key.accept(PowerKey::Event::Long);
        }
        short_press = short_press || action == PowerKey::Action::Sleep;
        if (long_press && action == PowerKey::Action::Menu) *long_press = true;
        if (turn_press && action == PowerKey::Action::Turn) *turn_press = true;
        wake_press = wake_press || type == PMU_EVT_KEY_DOWN || type == PMU_EVT_KEY_SHORT;
    }
    return true;
}

bool wake_lines_idle(gpio_num_t irq, bool& idle, std::string& error) {
    idle = false;
    // The PMU holds CW_INT low until acknowledgement. A new event can leave it low
    // when the expander latch is cleared, so a released expander IRQ alone is insufficient.
    read_pico_clear_ioe_int();
    if (!gpio_get_level(irq)) return true;
    const auto result = read_pico_pmu_poll();
    const auto* snapshot = read_pico_pmu_get();
    if (result != ESP_OK || !snapshot->identity_ok || !snapshot->status_ok) {
        return failure(error, "PMU status", result != ESP_OK ? result : ESP_ERR_INVALID_RESPONSE);
    }
    // The poll keeps the previous event count when that register read fails; the
    // CRC-checked STATUS flags reflect the queue and CW_INT as of this poll.
    constexpr auto pending = PMU_STATUS_EVENT_PENDING | PMU_STATUS_CW_INT_ASSERTED;
    idle = snapshot->pending_events == 0 && !(snapshot->flags & pending);
    return true;
}

bool settle_wake_interrupt(gpio_num_t irq, bool& wake_press, std::string& error) {
    wake_press = false;
    const auto deadline = esp_timer_get_time() + 2'000'000;
    for (;;) {
        bool short_press = false;
        bool press = false;
        bool idle = false;
        // A key event acknowledged before a later read failed is not reported again.
        bool read = pmu_events(short_press, press, error);
        wake_press = wake_press || press;
        // Releasing CW_INT on acknowledgement also changes the expander input.
        if (!wake_press) read = read && wake_lines_idle(irq, idle, error);
        if (wake_press || (read && idle)) {
            error.clear();
            return true;
        }
        if (!read) {
            if (sleep_report.first_pmu_error.empty()) sleep_report.first_pmu_error = error;
            ++sleep_report.pmu_retries;
        }
        if (esp_timer_get_time() >= deadline) {
            if (read) error = "Wake interrupt or PMU events did not settle without a power-key event";
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

EventKind hit_test(int x, int y) {
    if (y >= key_area_top && x >= 0 && x < 3 * key_pitch) {
        constexpr EventKind keys[] = {EventKind::K1, EventKind::K2, EventKind::K3};
        return keys[x / key_pitch];
    }
    return x >= 0 && x < width && y >= 0 && y < height ? EventKind::Touch : EventKind::None;
}

void sample_touch(void*) {
    Event active{};
    bool move_pending = false;
    bool suppressed = true;
    bool failing = false;
    bool interrupt_seen = false;
    int fast = settle_samples;
    const auto emit = [&](EventPhase phase, std::int64_t now) -> bool {
        Event event = active;
        event.phase = phase;
        event.time_us = now;
        if (phase == EventPhase::Move && !touch_moves.publish(event)) return touch_moves.pending_for(event.sequence);
        if (xQueueSend(touch_events, &event, 0) == pdTRUE) return true;
        xQueueReset(touch_events);
        touch_moves.clear();
        const Event reset{EventKind::InputReset, EventPhase::Cancel, event.sequence, 0, 0, now};
        const auto sent = xQueueSend(touch_events, &reset, 0);
        configASSERT(sent == pdTRUE);
        active = {};
        suppressed = true;
        ESP_LOGW(tag, "Input queue overflow: count=%lu; contacts cancelled",
                 static_cast<unsigned long>(input_overflows.fetch_add(1, std::memory_order_relaxed) + 1));
        return false;
    };
    const auto cancel = [&](std::int64_t now) {
        if (active.kind != EventKind::None) emit(EventPhase::Cancel, now);
        active = {};
        move_pending = false;
        suppressed = true;
    };
    for (;;) {
        const bool accel_active = motion_mode.load(std::memory_order_relaxed) > 0;
        const bool signalled = ulTaskNotifyTake(pdTRUE, (fast > 0 || accel_active) ? sample_period : idle_sample_period) != 0;
        if (signalled && !interrupt_seen) {
            interrupt_seen = true;
            ESP_LOGI(tag, "Touch interrupt line is active");
        }
        if (signalled) {
            fast = settle_samples;
            vTaskDelay(1);
        } else if (fast > 0) {
            --fast;
        }
        cst836u_touch_t sample{};
        xSemaphoreTake(touch_lock, portMAX_DELAY);
        if (sleep_io.pending()) {
            xSemaphoreGive(touch_lock);
            continue;
        }
        set_touch_pending(false);
        const auto result = cst836u_read(touch, &sample);
        const auto now = esp_timer_get_time();
        if (suppress_touch.exchange(false)) cancel(now);
        if (result != ESP_OK) {
            set_touch_pending(true);
            if (!failing) ESP_LOGW(tag, "Touch/key read: %s", esp_err_to_name(result));
            failing = true;
            cancel(now);
            xSemaphoreGive(touch_lock);
            continue;
        }
        failing = false;
        if (sample.touched) {
            fast = settle_samples;
            last_touch_us = now;
            tap_state = TapState::Idle;
            tap_first_us = 0;
            valley_quiet_samples = 0;
            flick_state = FlickState::Idle;
        }
        const int m_mode = motion_mode.load(std::memory_order_relaxed);
        const int dt_lvl = motion_sensitivity.load(std::memory_order_relaxed);
        if (m_mode == 1 && accelerometer && !sample.touched && active.kind == EventKind::None) {
            sc7a20h_sample_t acc{};
            if (sc7a20h_read(accelerometer, &acc) == ESP_OK && (acc.status & 0x08)) {
                if (acc_hist_count == 0) {
                    acc_bx16 = acc.x_mg * 16; acc_by16 = acc.y_mg * 16; acc_bz16 = acc.z_mg * 16;
                    for (int i = 0; i < kAccRingSize; ++i) {
                        acc_ring_bx[i] = acc.x_mg;
                        acc_ring_by[i] = acc.y_mg;
                        acc_ring_bz[i] = acc.z_mg;
                    }
                    acc_ring_idx = 0;
                    ++acc_hist_count;
                } else {
                    // Slew-rate-clamped Q4 gravity baseline: frozen during Peak1 (35ms)
                    // so Tap #1 never pollutes gravity or triggers false pre-motion lockout.
                    if (tap_state != TapState::Peak1) {
                        acc_bx16 += std::clamp((acc.x_mg * 16 - acc_bx16) / 8, -240, 240);
                        acc_by16 += std::clamp((acc.y_mg * 16 - acc_by16) / 8, -240, 240);
                        acc_bz16 += std::clamp((acc.z_mg * 16 - acc_bz16) / 8, -240, 240);
                    }
                    const int acc_bx = acc_bx16 / 16;
                    const int acc_by = acc_by16 / 16;
                    const int acc_bz = acc_bz16 / 16;
                    if (tap_state != TapState::Peak1) {
                        const int old_bx = acc_ring_bx[acc_ring_idx];
                        const int old_by = acc_ring_by[acc_ring_idx];
                        const int old_bz = acc_ring_bz[acc_ring_idx];
                        acc_ring_bx[acc_ring_idx] = acc_bx;
                        acc_ring_by[acc_ring_idx] = acc_by;
                        acc_ring_bz[acc_ring_idx] = acc_bz;
                        acc_ring_idx = (acc_ring_idx + 1) % kAccRingSize;

                        // Continuous 200ms motion/tilt lockout: setting down on a table, picking up,
                        // or flicking wrist shifts gravity >= 180mg and locks out taps for 320ms.
                        const int pre_motion = std::abs(acc_bx - old_bx) +
                                               std::abs(acc_by - old_by) +
                                               std::abs(acc_bz - old_bz);
                        if (pre_motion >= 180) {
                            motion_lockout_until = now + 320'000;
                            tap_state = TapState::Idle;
                            tap_first_us = 0;
                            valley_quiet_samples = 0;
                        }
                    }

                    if (acc_hist_count >= 2) {
                        const int base_ths = dt_lvl == 1 ? 160 : (dt_lvl == 3 ? 400 : 260);
                        const int dx = std::max(std::abs(acc.x_mg - acc_bx), std::abs(acc.x_mg - acc_x2));
                        const int dy = std::max(std::abs(acc.y_mg - acc_by), std::abs(acc.y_mg - acc_y2));
                        const int dz = std::max(std::abs(acc.z_mg - acc_bz), std::abs(acc.z_mg - acc_z2));
                        const int z_rise = std::max(std::abs(acc.z_mg - acc_z1), std::abs(acc.z_mg - acc_z2));
                        const int lateral_dev = std::abs(acc.x_mg - acc_bx) + std::abs(acc.y_mg - acc_by);

                        // Expire stale Tap #1 after 460ms
                        if (tap_state != TapState::Idle && (now - tap_first_us) > 460'000) {
                            tap_state = TapState::Idle;
                            tap_first_us = 0;
                            valley_quiet_samples = 0;
                        }

                        if (tap_state == TapState::Peak1) {
                            if (now - tap_first_us >= 35'000) {
                                tap_state = TapState::Valley;
                                valley_quiet_samples = 0;
                            }
                        } else if (tap_state == TapState::Valley) {
                            // Quiet Valley: wait for 3 consecutive quiet samples (15ms)
                            // so Tap #1 ringing finishes cleanly without blocking fast double-taps.
                            // Reject sustained impacts/table placement that fail to settle within 90ms.
                            if (now - tap_first_us > 90'000) {
                                tap_state = TapState::Idle;
                                tap_first_us = 0;
                                valley_quiet_samples = 0;
                            } else if (std::abs(acc.z_mg - acc_bz) < (base_ths / 3)) {
                                if (++valley_quiet_samples >= 3) {
                                    tap_state = TapState::Armed2;
                                }
                            } else {
                                valley_quiet_samples = 0;
                            }
                        }

                        if (now >= motion_lockout_until && now >= tap_rearm_us &&
                            now - last_touch_us >= 200'000 &&
                            lateral_dev < std::max(180, dz / 2) && dz < 1400) {
                            if (tap_state == TapState::Idle) {
                                if (dz >= base_ths && z_rise >= base_ths / 2 &&
                                    dz * 4 >= (dx + dy) * 3) {
                                    tap_state = TapState::Peak1;
                                    tap_first_us = now;
                                    tap1_bx = acc_bx; tap1_by = acc_by; tap1_bz = acc_bz;
                                    valley_quiet_samples = 0;
                                }
                            } else if (tap_state == TapState::Armed2) {
                                const int tap2_ths = base_ths * 3 / 4;
                                const int orient_shift = std::abs(acc_bx - tap1_bx) +
                                                         std::abs(acc_by - tap1_by) +
                                                         std::abs(acc_bz - tap1_bz);
                                if (orient_shift < 180 && dz >= tap2_ths &&
                                    z_rise >= tap2_ths / 2 && dz * 4 >= (dx + dy) * 3) {
                                    tap_state = TapState::Idle;
                                    tap_first_us = 0;
                                    valley_quiet_samples = 0;
                                    tap_rearm_us = now + 220'000;
                                    Event dt_ev{EventKind::DoubleTap, EventPhase::End, ++sequence, 0, 0, now};
                                    (void)xQueueSend(touch_events, &dt_ev, 0);
                                }
                            }
                        }
                    } else {
                        ++acc_hist_count;
                    }
                }
                acc_x2 = acc_x1; acc_y2 = acc_y1; acc_z2 = acc_z1;
                acc_x1 = acc.x_mg; acc_y1 = acc.y_mg; acc_z1 = acc.z_mg;
            }
        } else if (m_mode == 2 && accelerometer && !sample.touched && active.kind == EventKind::None) {
            sc7a20h_sample_t acc{};
            if (sc7a20h_read(accelerometer, &acc) == ESP_OK && (acc.status & 0x08)) {
                if (!flick_init) {
                    flick_fx = flick_gx = acc.x_mg;
                    flick_fy = flick_gy = acc.y_mg;
                    flick_init = true;
                } else {
                    // Fast EMA (~25ms) rejects sharp taps/vibration; slow EMA (~600ms) tracks reading posture
                    flick_fx = (flick_fx * 3 + acc.x_mg) / 4;
                    flick_fy = (flick_fy * 3 + acc.y_mg) / 4;
                    if (flick_state == FlickState::Idle) {
                        flick_gx = (flick_gx * 119 + flick_fx) / 120;
                        flick_gy = (flick_gy * 119 + flick_fy) / 120;
                        const int tilt_ths = dt_lvl == 1 ? 300 : (dt_lvl == 3 ? 580 : 430);
                        const int dx = flick_fx - flick_gx;
                        const int dy = flick_fy - flick_gy;
                        if (now >= flick_cooldown_until && now - last_touch_us >= 200'000 &&
                            std::abs(dx) >= tilt_ths && std::abs(dy) < 260) {
                            flick_dir = dx < 0 ? -1 : 1;
                            flick_start_x = flick_gx;
                            flick_start_y = flick_gy;
                            flick_start_us = now;
                            flick_state = FlickState::Tilted;
                        }
                    } else {
                        const int return_tol = dt_lvl == 1 ? 140 : (dt_lvl == 3 ? 180 : 160);
                        const std::int64_t elapsed = now - flick_start_us;
                        if (elapsed > 650'000 || std::abs(flick_fy - flick_start_y) >= 320) {
                            flick_state = FlickState::Idle;
                        } else if (elapsed >= 100'000 && std::abs(flick_fx - flick_start_x) <= return_tol) {
                            flick_state = FlickState::Idle;
                            flick_cooldown_until = now + 420'000;
                            Event fl_ev{flick_dir < 0 ? EventKind::WristFlickLeft : EventKind::WristFlickRight,
                                        EventPhase::End, ++sequence, 0, 0, now};
                            (void)xQueueSend(touch_events, &fl_ev, 0);
                        }
                    }
                }
            }
        }
        if (suppressed) {
            if (!sample.touched) suppressed = false;
            xSemaphoreGive(touch_lock);
            continue;
        }
        if (sample.count > 1) {
            cancel(now);
        } else if (sample.touched) {
            if (active.kind == EventKind::None) {
                const auto kind = hit_test(sample.x, sample.y);
                if (kind == EventKind::None) {
                    suppressed = true;
                    xSemaphoreGive(touch_lock);
                    continue;
                }
                active = {kind, EventPhase::Begin, ++sequence, sample.x, sample.y, now};
                move_pending = false;
                emit(EventPhase::Begin, now);
            } else if (hit_test(sample.x, sample.y) != active.kind) {
                cancel(now);
            } else {
                const bool moved = active.x != sample.x || active.y != sample.y;
                active.x = sample.x;
                active.y = sample.y;
                active.min_x = std::min<int>(active.min_x, sample.x);
                active.min_y = std::min<int>(active.min_y, sample.y);
                active.max_x = std::max<int>(active.max_x, sample.x);
                active.max_y = std::max<int>(active.max_y, sample.y);
                move_pending = move_pending || moved;
                if (move_pending && active.kind == EventKind::Touch) move_pending = !emit(EventPhase::Move, now);
            }
        } else if (active.kind != EventKind::None) {
            emit(EventPhase::End, now);
            active = {};
        }
        xSemaphoreGive(touch_lock);
    }
}

void system_event(EventKind kind, Event& event) {
    suppress_touch = true;
    event = {kind, EventPhase::Begin, ++sequence};
}

bool panel_status(sy7636a_status_t& status, std::string& error) {
    if (!read_pico_rails_on()) return failure(error, "Panel power", ESP_ERR_INVALID_STATE);
    const auto result = sy7636a_read(read_pico_sy7636a(), &status);
    if (result != ESP_OK) return failure(error, "Panel power status", result);
    if (!status.pg || status.fault != SY7636A_FAULT_NONE || !status.on || status.vcom_mv != panel_vcom) {
        return failure(error, "Panel power-good/fault", ESP_ERR_INVALID_STATE);
    }
    return true;
}
}

void set_performance(bool high) {
    if (!performance_lock || high == performance_high) return;
    const auto result = high ? esp_pm_lock_acquire(performance_lock) : esp_pm_lock_release(performance_lock);
    if (result == ESP_OK) performance_high = high;
}

bool initialize(std::string& error) {
    error.clear();
    if (attempted) {
        if (!on_owner(error)) return false;
        if (!ready) error = "Read Pico initialization failed; restart after correcting the reported hardware error";
        return ready;
    }
    attempted = true;
    owner = xTaskGetCurrentTaskHandle();

    // On ESP32-S3, an 80 MHz CPU minimum keeps the APB clock at 80 MHz.
    esp_pm_config_t power{240, 80, false};
    if (esp_pm_configure(&power) == ESP_OK) {
        if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "pico_active", &performance_lock) == ESP_OK) {
            set_performance(true);
        } else {
            power.min_freq_mhz = power.max_freq_mhz;
            esp_pm_configure(&power);
        }
    }

    // Board initialization keeps SY_EN and VCOM_EN low. Its default VCOM is
    // only a driver RAM value until the first panel power-on.
    const std::int64_t t_boot_start = esp_timer_get_time();
    epd_init(&epd_board_read_pico, &E0470_DISPLAY, EPD_LUT_1K);
    epd_set_rotation(EPD_ROT_INVERTED_PORTRAIT);
    if (epd_width() != height || epd_height() != width) {
        error = "Unexpected Read Pico panel geometry";
        return false;
    }
    const std::int64_t t_after_epd = esp_timer_get_time();
    read_pico_pmu_config_t pmu = READ_PICO_PMU_CONFIG_DEFAULT();
    auto result = read_pico_pmu_init(read_pico_i2c_bus(), &pmu);
    if (result != ESP_OK) return failure(error, "PMU initialization; panel remains off", result);
    const std::int64_t t_after_pmu = esp_timer_get_time();
    // Kick off asynchronous SD mount early so it overlaps with RTC/VCOM/waveform/sensor/touch init (~150-300ms saved).
    const auto sd_probe_res = read_pico_sd_start_probe();
    rtc_clock::restore();
    int factory_vcom = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        result = read_pico_pmu_vcom_get(&factory_vcom);
        if (result == ESP_OK) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (result != ESP_OK) return failure(error, "Factory VCOM unavailable; panel remains off", result);
    result = sy7636a_set_vcom(read_pico_sy7636a(), factory_vcom);
    if (result != ESP_OK) return failure(error, "Apply factory panel VCOM", result);
    panel_vcom = factory_vcom;

    read_pico_epd_set_pclk(18);
    read_pico_epd_use_scan(READ_PICO_EPD_SCAN_FULL);
    e0470_waveform_init();
    display = epd_hl_init(&E0470_WAVEFORM);
    display_ready = true;
    esp_log_level_set("epdiy", ESP_LOG_WARN);

    sc7a20h_config_t sensor = SC7A20H_DEVICE_CONFIG_DEFAULT();
    result = sc7a20h_init(read_pico_i2c_bus(), &sensor, &accelerometer);
    if (result == ESP_OK) result = sc7a20h_power_down(accelerometer);
    if (result != ESP_OK) ESP_LOGW(tag, "Accelerometer standby: %s", esp_err_to_name(result));

    cst836u_config_t input = CST836U_CONFIG_DEFAULT();
    input.int_gpio = static_cast<gpio_num_t>(READ_PICO_TP_INT_GPIO);
    input.reset_fn = read_pico_touch_reset;
    result = cst836u_init(read_pico_i2c_bus(), &input, &touch);
    if (result != ESP_OK) return failure(error, "Touch/key initialization", result);
    touch_events = xQueueCreate(16, sizeof(Event));
    touch_lock = xSemaphoreCreateMutex();
    if (!touch_events || !touch_lock ||
        xTaskCreate(sample_touch, "pico_touch", 4096, nullptr, 5, &sampler) != pdPASS) {
        return failure(error, "Touch/key sampler", ESP_ERR_NO_MEM);
    }
    // The line is open-drain and active low. Without it the sampler still polls at its idle period.
    const auto service = gpio_install_isr_service(0);
    if ((service != ESP_OK && service != ESP_ERR_INVALID_STATE) ||
        gpio_set_intr_type(input.int_gpio, GPIO_INTR_NEGEDGE) != ESP_OK ||
        gpio_isr_handler_add(input.int_gpio, touch_interrupt, nullptr) != ESP_OK) {
        ESP_LOGW(tag, "Touch interrupt unavailable; sampling every %d ms when idle",
                 static_cast<int>(pdTICKS_TO_MS(idle_sample_period)));
    }
    bool unused_short = false;
    bool unused_wake = false;
    if (!pmu_events(unused_short, unused_wake, error)) return false;

    const std::int64_t t_before_sd_wait = esp_timer_get_time();
    if (sd_probe_res == ESP_OK || sd_probe_res == ESP_ERR_NOT_FINISHED) {
        std::string card_message;
        await_mount(card_message);
    } else {
        observe_card();
    }
    const std::int64_t t_after_sd = esp_timer_get_time();
    pending_deep_sleep_resume_book = consume_wake_resume_flag();
    ready = true;
    {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "reset=%d resume=%d up=%ldms epd=%ldms pmu=%ldms sd_wait=%ldms mv=%d soc=%d%% chg=%d",
                      static_cast<int>(esp_reset_reason()),
                      pending_deep_sleep_resume_book ? 1 : 0,
                      static_cast<long>(t_after_sd / 1000),
                      static_cast<long>((t_after_epd - t_boot_start) / 1000),
                      static_cast<long>((t_after_pmu - t_after_epd) / 1000),
                      static_cast<long>((t_after_sd - t_before_sd_wait) / 1000),
                      battery_state.millivolts,
                      battery_state.percent, battery_state.charging ? 1 : 0);
        append_sleep_diag_log("BOOT", line);
    }
    ESP_LOGI(tag, "Read Pico initialized; factory VCOM loaded; card %s", mounted ? "mounted" : "unavailable");
    return true;
}

bool panel_ready() { return display_ready; }
void set_page_waveform(PageWaveform waveform, bool reverse, PageTurnOrigin origin) {
    page_waveform = waveform;
    reverse_page_effect = reverse;
    page_turn_origin = origin;
}
PageWaveform page_effect_waveform() { return selected_effect; }
bool set_page_effect_waveform(PageWaveform waveform, std::string& error) {
    error.clear();
    if (!on_owner(error)) return false;
    if (waveform == PageWaveform::Ripple || waveform == PageWaveform::Diagonal || waveform == PageWaveform::TouchPosition) {
        if (!display_ready || !prepare_page_sweep(waveform)) {
            error = "Page sweep phase tables unavailable";
            return false;
        }
    } else if (waveform != PageWaveform::Gray16) {
        error = "Invalid page effect";
        return false;
    }
    if (waveform == PageWaveform::Gray16) release_page_sweep();
    selected_effect = waveform;
    ESP_LOGI(tag, "page_effect=%s", waveform == PageWaveform::TouchPosition ? "touch" :
             waveform == PageWaveform::Diagonal ? "diagonal" :
             waveform == PageWaveform::Ripple ? "ripple" : "default");
    return true;
}
PresentTiming present_timing() { return timing; }
bool frontlight_supported() { return false; }
void set_frontlight(const FrontlightState&) {}
const char* card_mount_path() { return "/sdcard"; }
const char* card_root() { return mounted ? card_mount_path() : nullptr; }
pico_page::CardIssue card_start_issue() { return card_issue; }
const std::string& card_error() { return mount_error; }
Battery battery() { return battery_state; }

bool shutdown_panel(std::string& error) {
    error.clear();
    return on_owner(error) && restore_sleep_io(error) && finish_panel_shutdown(error);
}

bool finish_power(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready || usb_owns_card) return false;
    if (!restore_sleep_io(error)) return false;
    const bool panel_off = finish_panel_shutdown(error);
    if (mounted) {
        const auto result = read_pico_sd_release();
        if (result != ESP_OK) {
            std::string release_error;
            failure(release_error, "SD release", result);
            if (!error.empty()) error += "; ";
            error += release_error;
            return false;
        }
        mounted = false;
    }
    return panel_off;
}
void persist_clock() {
    if (ready && owner == xTaskGetCurrentTaskHandle()) rtc_clock::persist();
}
std::int64_t take_clock_sync() { return rtc_clock::take_synchronized_at(); }

bool power_off(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready || usb_owns_card) return false;
    if (motion_mode.load(std::memory_order_relaxed) > 0 && accelerometer) set_motion_gesture_mode(0, 2);
    if (!shutdown_panel(error)) return false;
    const auto* snapshot = read_pico_pmu_get();
    if (!snapshot->identity_ok || !(snapshot->caps & PMU_CAP_HOST_EN_CONTROL))
        return failure(error, "PMU power-off unavailable", ESP_ERR_NOT_SUPPORTED);
    {
        write_wake_resume_flag(false);
        char line[96];
        std::snprintf(line, sizeof(line), "mv=%d soc=%d%% chg=%d",
                      battery_state.millivolts, battery_state.percent, battery_state.charging ? 1 : 0);
        append_sleep_diag_log("POWER_OFF", line);
    }
    xSemaphoreTake(touch_lock, portMAX_DELAY);
    if (!suspend_sleep_io_locked(true, error)) {
        xSemaphoreGive(touch_lock);
        return false;
    }
    const auto result = read_pico_pmu_power_off();
    if (result != ESP_OK) {
        failure(error, "PMU power-off", result);
        restore_sleep_io_locked(error);
    }
    xSemaphoreGive(touch_lock);
    return result == ESP_OK;
}

bool refresh_card(std::string& error) {
    error.clear();
    if (!on_owner(error) || !ready) return false;
    mounted = false;
    const auto result = read_pico_sd_remount();
    if (result != ESP_OK && result != ESP_ERR_NOT_FINISHED) {
        observe_card();
        error = mount_error;
        return false;
    }
    return await_mount(error);
}

bool release_card_for_usb(std::string& error) {
    if (!on_owner(error) || !mounted || usb_owns_card) return false;
    // USB hosts display the FAT volume label independently of the USB product string.
    char label[64]{};
    const auto read_label = f_getlabel("0:", label, nullptr);
    if (read_label != FR_OK) {
        error = "Read TF volume label: " + std::to_string(read_label);
        return false;
    }
    if (label[0] == '\0' || std::strcmp(label, "NONAME") == 0) {
        const auto set_label = f_setlabel("0:PICO PAGE");
        if (set_label != FR_OK) {
            error = "Set TF volume label: " + std::to_string(set_label);
            return false;
        }
    }
    const auto result = read_pico_sd_release();
    if (result != ESP_OK) return failure(error, "SD release", result);
    mounted = false;
    usb_owns_card = true;
    return true;
}

bool present(const std::uint8_t* packed, std::size_t size, bool full_clean,
             std::string& error, std::optional<RefreshRegion> region, bool changed_pixels_only,
             bool hold_unchanged_footer, bool skip_unchanged_check) {
    error.clear();
    if (!on_owner(error)) return false;
    if (!display_ready || packed == nullptr || size != framebuffer_bytes ||
        (region && !region->fits(width, height))) {
        return failure(error, "Panel frame", ESP_ERR_INVALID_ARG);
    }
    if (!restore_sleep_io(error)) {
        baseline_valid = false;
        return false;
    }
    if (panel_power.shutdown_unconfirmed() && !finish_panel_shutdown(error)) return false;
    const bool clear = full_clean || !baseline_valid;
    const bool dark_frame = !clear && !region &&
        packed[0] == 0x00u && packed[width / 2 - 1] == 0x00u &&
        packed[size - width / 2] == 0x00u && packed[size - 1] == 0x00u;
    const bool use_text16 = skip_unchanged_check && !clear && !region && !dark_frame &&
        !changed_pixels_only && page_waveform == PageWaveform::Gray16;
    const bool use_text4 = skip_unchanged_check && !clear && !region && !dark_frame &&
        !changed_pixels_only && page_waveform == PageWaveform::Gray8;
    set_performance(true);
    const auto started = esp_timer_get_time();
    copy_portrait(packed, use_text4);
    const bool unchanged = !clear && !skip_unchanged_check &&
        std::memcmp(display.front_fb, display.back_fb, framebuffer_bytes) == 0;
    const auto copied = esp_timer_get_time();
    timing = {copied - started, 0, 0};
    if (unchanged) return true;
    const EpdWaveform* pixel_table = nullptr;
    if (dark_frame) {
        pixel_table = page_waveform == PageWaveform::Gray8 ? equalize_black_gray8.prepare(E0470_GRAY8_WAVEFORM)
                                                           : equalize_black_gray16.prepare(E0470_WAVEFORM);
        if (!pixel_table) {
            baseline_valid = false;
            return failure(error, "Equalize-black GL16 unavailable", ESP_ERR_INVALID_STATE);
        }
    } else if (changed_pixels_only && !clear && page_waveform != PageWaveform::MonoDu) {
        pixel_table = page_waveform == PageWaveform::Gray8 ? changed_gray8.prepare(E0470_GRAY8_WAVEFORM)
                                                         : changed_gray16.prepare(E0470_WAVEFORM);
        if (!pixel_table) {
            baseline_valid = false;
            return failure(error, "Changed-pixel GL16 unavailable", ESP_ERR_INVALID_STATE);
        }
    }
    read_pico_epd_use_scan(READ_PICO_EPD_SCAN_FULL);
    epd_lcd_set_prefill_lines(32);
    panel_power.power_requested();
    epd_poweron();
    sy7636a_status_t status{};
    const bool powered = panel_status(status, error);
    const auto drawing = esp_timer_get_time();
    timing = {copied - started, drawing - copied, 0};
    if (!powered) {
        baseline_valid = false;
        std::string shutdown_error;
        finish_panel_shutdown(shutdown_error);
        return false;
    }
    baseline_valid = false;
    epd_set_leading_skip(!clear && !use_text16 && !use_text4 &&
                         (page_waveform == PageWaveform::Gray16 ||
                          page_waveform == PageWaveform::Gray8 ||
                          page_waveform == PageWaveform::MonoDu));
    EpdDrawError draw_result;
    constexpr int header_native_columns = 46;
    constexpr int footer_first_native_column = 1128;
    epd_set_unchanged_header_hold(hold_unchanged_footer && !clear ? header_native_columns : 0);
    epd_set_unchanged_pixel_hold(hold_unchanged_footer && !clear ? footer_first_native_column : -1);
    // epd_hl_update_area applies EPD_ROT_INVERTED_PORTRAIT, matching copy_portrait.
    const auto update = [&] {
        if (region) return epd_hl_update_area(&display, MODE_GL16, status.temperature_c,
                                             EpdRect{region->x, region->y, region->width, region->height});
        return epd_hl_update_screen_full(&display, MODE_GL16, status.temperature_c);
    };
    if (clear) {
        if (text_dc_debt_frames >= 6) {
            // Single fused DC-discharge clear cycle: 16..22 dark -> 13 white -> 3 hold
            // (replaces epd_clear_checked so Full Refresh stays one crisp flash with active DC discharge).
            const EpdRect full_rect = epd_full_screen();
            const int dark_phases = 10 + std::min(text_dc_debt_frames, 12);
            for (int i = 0; i < dark_phases; ++i) epd_push_pixels(full_rect, 50, 0);
            for (int i = 0; i < 13; ++i) epd_push_pixels(full_rect, 50, 1);
            for (int i = 0; i < 3; ++i) epd_push_pixels(full_rect, 50, 2);
            text_dc_debt_frames = 0;
            draw_result = EPD_DRAW_SUCCESS;
        } else {
            text_dc_debt_frames = 0;
            draw_result = epd_clear_checked();
        }
        if (draw_result == EPD_DRAW_SUCCESS)
            draw_result = epd_hl_update_screen_from_white(&display, MODE_GC16, status.temperature_c);
    } else if (pixel_table) {
        epd_hl_waveform(&display, pixel_table);
        draw_result = update();
        epd_hl_waveform(&display, &E0470_WAVEFORM);
    } else if (page_waveform == selected_effect && selected_effect != PageWaveform::Gray16) {
        draw_result = present_page_sweep(display, status.temperature_c, reverse_page_effect, page_turn_origin);
    } else if (page_waveform == PageWaveform::MonoDu) {
        if (const auto* du = turn_du.prepare(E0470_WAVEFORM)) epd_hl_waveform(&display, du);
        if (region) draw_result = epd_hl_update_area(&display, MODE_DU, status.temperature_c,
                                                     EpdRect{region->x, region->y, region->width, region->height});
        else draw_result = epd_hl_update_screen_full(&display, MODE_DU, status.temperature_c);
        epd_hl_waveform(&display, &E0470_WAVEFORM);
    } else if (page_waveform == PageWaveform::Gray8) {
        const EpdWaveform* fast = use_text4 ? text4_v3_table.prepare(E0470_WAVEFORM) : nullptr;
        if (!fast) fast = turn_gray8.prepare(E0470_GRAY8_WAVEFORM);
        epd_hl_waveform(&display, fast ? fast : &E0470_GRAY8_WAVEFORM);
        draw_result = update();
        epd_hl_waveform(&display, &E0470_WAVEFORM);
        if (use_text4 && draw_result == EPD_DRAW_SUCCESS) {
            text_dc_debt_frames = std::min(text_dc_debt_frames + 1, 40);
        }
    } else {
        const EpdWaveform* balanced = use_text16 ? text16_v3_table.prepare(E0470_WAVEFORM) : nullptr;
        if (!balanced) balanced = turn_gray16.prepare(E0470_WAVEFORM);
        if (balanced) {
            epd_hl_waveform(&display, balanced);
            draw_result = update();
            epd_hl_waveform(&display, &E0470_WAVEFORM);
            if (draw_result == EPD_DRAW_SUCCESS) {
                text_dc_debt_frames = std::min(text_dc_debt_frames + 1, 40);
            }
        } else {
            draw_result = update();
        }
    }
    epd_set_unchanged_header_hold(0);
    epd_set_unchanged_pixel_hold(-1);
    bool power_good = panel_status(status, error);
    if (draw_result == EPD_DRAW_EMPTY_LINE_QUEUE && power_good) {
        // The driver joins its producers and detaches scan callbacks before returning.
        ESP_LOGW(tag, "display_recovery attempt=1 error=%u", static_cast<unsigned>(draw_result));
        read_pico_epd_set_pclk(12);
        epd_set_leading_skip(false);
        draw_result = epd_clear_checked();
        if (draw_result == EPD_DRAW_SUCCESS)
            draw_result = epd_hl_update_screen_from_white(&display, MODE_GC16, status.temperature_c);
        power_good = panel_status(status, error);
        ESP_LOGW(tag, "display_recovery result=%u power_good=%d", static_cast<unsigned>(draw_result), power_good);
    }
    timing.draw_us = esp_timer_get_time() - drawing;
    if (draw_result != EPD_DRAW_SUCCESS || !power_good) {
        if (draw_result != EPD_DRAW_SUCCESS) {
            error = "Panel waveform failed: " + std::to_string(static_cast<unsigned>(draw_result));
        }
        if (draw_result & EPD_DRAW_EMPTY_LINE_QUEUE) read_pico_epd_set_pclk(12);
        std::string shutdown_error;
        finish_panel_shutdown(shutdown_error);
        return false;
    }
    baseline_valid = true;
    panel_power.frame_presented(esp_timer_get_time());
    return true;
}

void guard_flash_io(bool begin) {
    if (begin) xSemaphoreTake(touch_lock, portMAX_DELAY);
    else xSemaphoreGive(touch_lock);
}

InputDiagnostics input_diagnostics() {
    return {input_overflows.load(std::memory_order_relaxed),
            sampler ? static_cast<std::uint32_t>(uxTaskGetStackHighWaterMark(sampler)) : 0};
}

bool poll(Event& event, std::string& error) {
    event = {};
    error.clear();
    if (!on_owner(error) || !ready) return false;
    const auto now = esp_timer_get_time();
    struct InputGuard {
        InputGuard() { xSemaphoreTake(touch_lock, portMAX_DELAY); }
        ~InputGuard() { xSemaphoreGive(touch_lock); }
    } input_guard;
    if (!restore_sleep_io_locked(error)) return false;
    if (sleep_report.report_after_us && now >= sleep_report.report_after_us) {
        sleep_report.report_after_us = 0;
        ESP_LOGI(tag, "Light sleep: wakes=%d rejected=%d pmu_retries=%d touch_edges=%d touch_low=%d "
                 "first_pmu_error=%s result=%s",
                 sleep_report.wakes, sleep_report.rejected, sleep_report.pmu_retries,
                 sleep_report.touch_edges, sleep_report.touch_low,
                 sleep_report.first_pmu_error.empty() ? "none" : sleep_report.first_pmu_error.c_str(),
                 sleep_report.result.empty() ? "power key" : sleep_report.result.c_str());
    }
    if (!usb_owns_card && now - last_card_poll >= 500'000) {
        last_card_poll = now;
        const bool was_mounted = mounted;
        observe_card();
        if (was_mounted && !mounted) {
            system_event(EventKind::SdRemoved, event);
            return true;
        }
    }
    if (std::exchange(pending_power_long, false)) {
        system_event(EventKind::PowerLong, event);
        return true;
    }
    if (now - last_pmu_poll >= (power_turn_mode ? 35'000 : 200'000)) {
        last_pmu_poll = now;
        bool short_press = false;
        bool wake_press = false;
        bool long_press = false;
        bool turn_press = false;
        const bool read = pmu_events(short_press, wake_press, error, &long_press, &turn_press);
        if (!read) suppress_touch = true;
        if (!suppress_power && (long_press || short_press || turn_press)) {
            if (!read) ESP_LOGW(tag, "PMU poll after acknowledged power event: %s", error.c_str());
            error.clear();
            system_event(long_press ? EventKind::PowerLong : (turn_press ? EventKind::PowerTurn : EventKind::Power), event);
            return true;
        }
        if (!read) {
            shutdown_panel_if_due(esp_timer_get_time());
            return false;
        }
        if (suppress_power && !(read_pico_pmu_get()->key_state & 1) && now >= power_ignore_until) suppress_power = false;
    }
    if (xQueueReceive(touch_events, &event, 0) == pdTRUE) {
        if (event.kind != EventKind::DoubleTap &&
            event.kind != EventKind::WristFlickLeft &&
            event.kind != EventKind::WristFlickRight) touch_moves.receive(event);
    } else shutdown_panel_if_due(now);
    return true;
}

void wait_for_input(std::uint32_t timeout_ms) {
    if (power_turn_mode) {
        timeout_ms = std::min<std::uint32_t>(timeout_ms, 20);
    }
    Event next;
    if (touch_events) xQueuePeek(touch_events, &next, pdMS_TO_TICKS(timeout_ms));
    else vTaskDelay(pdMS_TO_TICKS(timeout_ms));
}

bool input_waiting_before(std::int64_t time_us) {
    Event next;
    return touch_events && xQueuePeek(touch_events, &next, 0) == pdTRUE && next.time_us < time_us;
}

void set_auto_power_off_minutes(int minutes) {
    auto_power_off_minutes = std::clamp(minutes, 0, 360);
}

void set_sleep_resume_book(bool reading) {
    sleep_resume_book_cfg.store(reading, std::memory_order_relaxed);
}

bool take_deep_sleep_resume_book() {
    return std::exchange(pending_deep_sleep_resume_book, false);
}

void log_wake_timing(const char* detail) {
    append_sleep_diag_log("WAKE_TIMING", detail);
}

void set_power_button_turn_mode(bool enabled) {
    power_turn_mode = enabled;
}

void set_motion_gesture_mode(int mode, int sensitivity) {
    const int next_mode = std::clamp(mode, 0, 2);
    const int next_sens = std::clamp(sensitivity, 1, 3);
    const int cur_mode = motion_mode.load(std::memory_order_relaxed);
    motion_sensitivity.store(next_sens, std::memory_order_relaxed);
    if (next_mode == cur_mode || !accelerometer || !touch_lock) return;
    xSemaphoreTake(touch_lock, portMAX_DELAY);
    if (next_mode == 0) {
        motion_mode.store(0, std::memory_order_relaxed);
        tap_state = TapState::Idle;
        tap_first_us = 0;
        tap_rearm_us = 0;
        motion_lockout_until = 0;
        valley_quiet_samples = 0;
        acc_hist_count = 0;
        flick_state = FlickState::Idle;
        flick_init = false;
        (void)sc7a20h_power_down(accelerometer);
    } else {
        sc7a20h_sensor_config_t cfg = SC7A20H_CONFIG_IDLE;
        cfg.odr = SC7A20H_ODR_200;
        cfg.fs = SC7A20H_FS_2G;
        cfg.mode = SC7A20H_MODE_NORMAL;
        cfg.hpf = SC7A20H_HPF_OFF;
        cfg.axis_mask = SC7A20H_AXIS_XYZ;
        tap_state = TapState::Idle;
        tap_first_us = 0;
        tap_rearm_us = esp_timer_get_time() + 150'000;
        motion_lockout_until = 0;
        valley_quiet_samples = 0;
        acc_hist_count = 0;
        flick_state = FlickState::Idle;
        flick_init = false;
        flick_cooldown_until = esp_timer_get_time() + 200'000;
        if (sc7a20h_apply_config(accelerometer, &cfg) == ESP_OK) {
            sc7a20h_sample_t dummy{};
            (void)sc7a20h_read(accelerometer, &dummy);
            motion_mode.store(next_mode, std::memory_order_relaxed);
            if (sampler) xTaskNotifyGive(sampler);
        } else {
            (void)sc7a20h_power_down(accelerometer);
            motion_mode.store(0, std::memory_order_relaxed);
        }
    }
    xSemaphoreGive(touch_lock);
}

bool sleep(std::string& error, bool& entered_sleep) {
    entered_sleep = false;
    error.clear();
    if (!on_owner(error) || !ready) return false;
    if (usb_owns_card) {
        error = "USB storage must stop before sleep";
        return false;
    }
    if (!shutdown_panel(error)) return false;
    sleep_report = {};
    const std::int64_t sleep_started_us = esp_timer_get_time();
    {
        char line[128];
        std::snprintf(line, sizeof(line), "off_min=%d mv=%d soc=%d%% chg=%d",
                      auto_power_off_minutes, battery_state.millivolts,
                      battery_state.percent, battery_state.charging ? 1 : 0);
        append_sleep_diag_log("SLEEP_ENTER", line);
    }
    if (motion_mode.load(std::memory_order_relaxed) > 0 && accelerometer) {
        set_motion_gesture_mode(0, 2);
    }
    xSemaphoreTake(touch_lock, portMAX_DELAY);
    if (!suspend_sleep_io_locked(false, error)) {
        xSemaphoreGive(touch_lock);
        return false;
    }

    const auto irq = static_cast<gpio_num_t>(READ_PICO_IOE_INT_GPIO);
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << READ_PICO_IOE_INT_GPIO;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    auto result = gpio_config(&config);
    SleepUsbConsole usb_console;
    bool slept = false;
    const auto idle_deadline = esp_timer_get_time() + 2'000'000;
    while (result == ESP_OK && esp_timer_get_time() < idle_deadline) {
        bool short_press = false;
        bool wake_press = false;
        bool long_press = false;
        const bool read = pmu_events(short_press, wake_press, error, &long_press);
        if (short_press || wake_press || long_press) {
            pending_power_long = long_press;
            power_key.cancel_sleep_press();
            error = "Sleep cancelled by power key";
            break;
        }
        if (!read) break;
        bool idle = false;
        if (!wake_lines_idle(irq, idle, error)) break;
        if (idle && !(read_pico_pmu_get()->key_state & 1)) {
            result = gpio_wakeup_enable(irq, GPIO_INTR_LOW_LEVEL);
            if (result == ESP_OK) result = esp_sleep_enable_gpio_wakeup();
            if (result != ESP_OK) break;
            const std::int64_t power_off_at = auto_power_off_minutes > 0
                ? esp_timer_get_time() + static_cast<std::int64_t>(auto_power_off_minutes) * 60LL * 1'000'000LL
                : 0;
            while (result == ESP_OK) {
                if (power_off_at > 0) {
                    const std::int64_t remaining_us = power_off_at - esp_timer_get_time();
                    if (remaining_us <= 0) {
                        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
                        gpio_wakeup_disable(irq);
                        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
                        const auto* snapshot = read_pico_pmu_get();
                        if (snapshot->identity_ok && (snapshot->caps & PMU_CAP_HOST_EN_CONTROL)) {
                            std::string off_err;
                            if (mounted) {
                                restore_sleep_io_locked(off_err);
                                write_wake_resume_flag(sleep_resume_book_cfg.load(std::memory_order_relaxed));
                                {
                                    char line[128];
                                    std::snprintf(line, sizeof(line), "after=%dmin resume=%d mv=%d soc=%d%% chg=%d",
                                                  auto_power_off_minutes,
                                                  sleep_resume_book_cfg.load(std::memory_order_relaxed) ? 1 : 0,
                                                  battery_state.millivolts,
                                                  battery_state.percent, battery_state.charging ? 1 : 0);
                                    append_sleep_diag_log("AUTO_POWER_OFF", line);
                                }
                                if (read_pico_sd_release() == ESP_OK) mounted = false;
                            }
                            if (suspend_sleep_io_locked(true, off_err)) {
                                ESP_LOGI(tag, "Auto soft-sleep after %d min light sleep", auto_power_off_minutes);
                                esp_err_t sleep_res = read_pico_pmu_report_sleep();
                                if (sleep_res != ESP_OK) {
                                    ESP_LOGW(tag, "PMU soft-sleep failed (%s); falling back to power-off", esp_err_to_name(sleep_res));
                                    sleep_res = read_pico_pmu_power_off();
                                }
                                if (sleep_res == ESP_OK) {
                                    vTaskDelay(pdMS_TO_TICKS(500));
                                }
                            }
                        }
                        break;
                    }
                    esp_sleep_enable_timer_wakeup(static_cast<std::uint64_t>(remaining_us));
                }
                if (has_pending_touch()) {
                    set_touch_pending(false);
                    ++sleep_report.touch_edges;
                }
                if (cst836u_int_asserted(touch)) ++sleep_report.touch_low;
                result = usb_console.enter_light_sleep();
                entered_sleep = usb_console.entered_sleep();
                // The request is rejected when the wake line is already low. The pending
                // event is then handled as a wake; the delay bounds the rate of repeats.
                if (result == ESP_ERR_SLEEP_REJECT) {
                    result = ESP_OK;
                    ++sleep_report.rejected;
                    vTaskDelay(pdMS_TO_TICKS(20));
                } else if (result == ESP_OK) {
                    ++sleep_report.wakes;
                }
                if (result != ESP_OK) break;
                if (!settle_wake_interrupt(irq, wake_press, error)) break;
                if (wake_press) {
                    slept = entered_sleep;
                    if (!slept) {
                        power_key.cancel_sleep_press();
                        error = "Sleep cancelled by power key";
                    }
                    break;
                }
            }
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    gpio_wakeup_disable(irq);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    if (result != ESP_OK) failure(error, "Light sleep", result);
    const bool restored = restore_sleep_io_locked(error);
    if (restored && mounted) {
        const long long dur_s = (esp_timer_get_time() - sleep_started_us) / 1'000'000LL;
        char line[160];
        std::snprintf(line, sizeof(line), "slept=%d dur=%llds wakes=%d rej=%d mv=%d soc=%d%% chg=%d",
                      slept ? 1 : 0, dur_s, sleep_report.wakes, sleep_report.rejected,
                      battery_state.millivolts, battery_state.percent, battery_state.charging ? 1 : 0);
        append_sleep_diag_log("SLEEP_WAKE", line);
    }
    if (entered_sleep) {
        suppress_touch = true;
        xQueueReset(touch_events);
        touch_moves.clear();
    }
    xSemaphoreGive(touch_lock);
    suppress_power = entered_sleep;
    if (entered_sleep) power_ignore_until = esp_timer_get_time() + 300'000;
    usb_console.resume();
    if (!slept && error.empty()) error = "Power key or wake interrupt did not become idle";
    if (entered_sleep) {
        sleep_report.result = error;
        sleep_report.report_after_us = esp_timer_get_time() + sleep_report_delay_us;
    }
    return slept && restored;
}

}
