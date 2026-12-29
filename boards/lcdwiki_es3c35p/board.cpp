// Board definition for the LCDwiki ES3C35P (3.5" ESP32-S3 display module;
// see docs/hardware/lcdwiki_es3c35p.md and this directory's README.md).
//
// Same structure as boards/waveshare_esp32_s3_touch_amoled_1_75c/board.cpp
// (and the 2.16's, whose comments explain the shared choices: bring-up
// order, storage.int before bmgr, Wi-Fi last). Buses, display, touch, the
// ES8311 codec paths and the SD slot come from esp_board_manager (this
// directory's board_*.yaml + setup_device.c); this file wraps them:
//   - display_lcd -> display.main (EspDisplay, ST77922, 320x480 rect),
//     wrapped so brightness drives the GPIO41 PWM backlight (an LCD, not an
//     AMOLED: the panel has no DCS brightness register worth relying on)
//   - ST77922 touch (I2C 0x55, brought up here, not by bmgr) -> touch.main
//     (EspTouch); an I2C bus scan is logged around its reset
//   - the same touch while the screen is off -> button.touch (wake source)
//   - GPIO0 (BOOT) -> button.boot (EspGpioButton), the talk key
//   - bmgr's audio_dac/audio_adc -> audio_out.main/audio_in.main
//     (EspAudioOut/EspAudioIn, both halves of the one ES8311)
//   - fs_sdcard -> storage.sd (EspSdStorage, 4-bit SDMMC)
//   - esp_vfs_littlefs_register() -> storage.int (EspInternalStorage)
//   - the chip's radio -> net.wifi (EspWifi)
// The board has no PMU, RTC or IMU: power.main, clock.main and imu.main are
// recorded as missing (time comes from SNTP). The battery voltage divider
// on GPIO8 and the WS2812 LED on GPIO40 are not wired into Wisp yet.
//
// Every failure is recorded in the boot report and bring-up continues
// (AGENTS.md's device model rule).

#include "wisp/app/board.hpp"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

#include "dev_audio_codec.h"
#include "dev_display_lcd.h"
#include "dev_fs_fat.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_board_manager.h"
#include "esp_board_manager_err.h"
#include "esp_board_periph.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "wisp/core/log.hpp"
#include "wisp/port/esp/esp_audio.hpp"
#include "wisp/port/esp/esp_button.hpp"
#include "wisp/port/esp/esp_display.hpp"
#include "wisp/port/esp/esp_storage.hpp"
#include "wisp/port/esp/esp_touch.hpp"
#include "wisp/port/esp/esp_wifi.hpp"

namespace {

constexpr const char* kTag = "board";

// Device names as declared in board_devices.yaml.
constexpr const char* kBmgrDisplay = "display_lcd";
constexpr const char* kBmgrAudioDac = "audio_dac";
constexpr const char* kBmgrAudioAdc = "audio_adc";
constexpr const char* kBmgrSdcard = "fs_sdcard";

// Must match board_devices.yaml's fs_sdcard config.mount_point.
constexpr const char* kSdMountPoint = "/sd";
constexpr const char* kSdModel = "sdcard-sdmmc";

// The ST77922 needs partial-update windows whose x start/end are 4-pixel
// aligned (xiaozhi's st77922_rounder_cb rounds x1 down and x2 up to a
// multiple of 4); otherwise the image tears.
constexpr int kAreaAlign = 4;
constexpr uint32_t kDisplaySleepOutSettleMs = 120;

// Backlight: GPIO41, active high (LCDwiki: "高电平点亮背光").
constexpr gpio_num_t kPinBacklight = GPIO_NUM_41;
constexpr ledc_mode_t kBlMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kBlTimer = LEDC_TIMER_0;
constexpr ledc_channel_t kBlChannel = LEDC_CHANNEL_0;
constexpr ledc_timer_bit_t kBlResolution = LEDC_TIMER_10_BIT;
constexpr uint32_t kBlFreqHz = 20000;
constexpr uint32_t kBlMaxDuty = (1u << 10) - 1;

// BOOT key: active low, no external pull-up assumed.
constexpr gpio_num_t kPinBtnBoot = GPIO_NUM_0;

// Outputs held through automatic light sleep (see the 2.16's
// hold_outputs_during_light_sleep()). They duplicate board_devices.yaml's
// io_spi_config.cs_gpio_num, init_touch()'s reset pin,
// board_peripherals.yaml's gpio_pa_control pin and the backlight pin;
// keep them in sync. The panel's reset is the chip's EN, not a GPIO.
constexpr gpio_num_t kPinTouchReset = GPIO_NUM_48;
constexpr gpio_num_t kPinAudioPaEnable = GPIO_NUM_1;
constexpr gpio_num_t kPinDisplayCs = GPIO_NUM_10;

std::string err_name(esp_err_t err) {
    if (err >= ESP_BOARD_ERR_BASE) {
        return esp_board_manager_err_to_name(err);
    }
    return esp_err_to_name(err);
}

bool uses_qspi(const dev_display_lcd_config_t* cfg) {
#ifdef CONFIG_ESP_BOARD_DEV_DISPLAY_LCD_SUB_SPI_SUPPORT
    if (cfg->sub_type != nullptr && std::strcmp(cfg->sub_type, "spi") == 0) {
        return cfg->sub_cfg.spi.io_spi_config.flags.quad_mode;
    }
#else
    (void)cfg;
#endif
    return false;
}

void record_failed(wisp::core::BootReport& report, const char* id, wisp::hal::DeviceClass cls,
                   std::string reason) {
    WLOG_E(kTag, "%s failed: %s", id, reason.c_str());
    report.record({id, cls, wisp::core::DeviceState::Failed, std::move(reason)});
}

void record_missing(wisp::core::BootReport& report, const char* id, wisp::hal::DeviceClass cls,
                    const char* reason) {
    report.record({id, cls, wisp::core::DeviceState::Missing, reason});
}

void add_device(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report,
                std::shared_ptr<wisp::hal::Device> device) {
    const wisp::hal::DeviceInfo& info = device->info();
    auto added = registry.add(device);
    if (!added) {
        record_failed(report, info.id.c_str(), info.cls, "registry.add: " + added.error().message);
    }
}

// PWM backlight on LEDC. Starts dark: App sets the saved brightness right
// after the display registers, before the first frame is drawn.
class PwmBacklight {
public:
    esp_err_t init() {
        ledc_timer_config_t timer = {};
        timer.speed_mode = kBlMode;
        timer.duty_resolution = kBlResolution;
        timer.timer_num = kBlTimer;
        timer.freq_hz = kBlFreqHz;
        timer.clk_cfg = LEDC_AUTO_CLK;
        esp_err_t err = ledc_timer_config(&timer);
        if (err != ESP_OK) {
            return err;
        }
        ledc_channel_config_t ch = {};
        ch.gpio_num = kPinBacklight;
        ch.speed_mode = kBlMode;
        ch.channel = kBlChannel;
        ch.timer_sel = kBlTimer;
        ch.duty = 0;
        ch.hpoint = 0;
        err = ledc_channel_config(&ch);
        ready_ = (err == ESP_OK);
        return err;
    }
    esp_err_t set(uint8_t level) {
        if (!ready_) {
            return ESP_ERR_INVALID_STATE;
        }
        uint32_t duty = (static_cast<uint32_t>(level) * kBlMaxDuty + 127) / 255;
        esp_err_t err = ledc_set_duty(kBlMode, kBlChannel, duty);
        if (err == ESP_OK) {
            err = ledc_update_duty(kBlMode, kBlChannel);
        }
        return err;
    }

private:
    bool ready_ = false;
};

// display.main: EspDisplay for the pixels, the PWM backlight for
// brightness and for standby. Standby only turns the backlight off; the
// ST77922 itself is NOT put to sleep (no DISPOFF/SLPIN): it is a TDDI chip
// whose touch half has to keep scanning so a tap can wake the screen (see
// TouchWakeButton below), and whether touch survives SLPIN is unverified.
// The panel logic draws little next to the ~120 mA backlight. Rendering is
// paused by the UI while the screen is off, so nothing is sent to the panel.
class BacklitDisplay : public wisp::hal::Display {
public:
    BacklitDisplay(std::shared_ptr<wisp::port::esp::EspDisplay> inner,
                   std::shared_ptr<PwmBacklight> backlight)
        : inner_(std::move(inner)), backlight_(std::move(backlight)) {}

    const wisp::hal::DeviceInfo& info() const override { return inner_->info(); }

    wisp::Result<void> flush(const wisp::hal::Area& area, const uint16_t* rgb565) override {
        return inner_->flush(area, rgb565);
    }
    wisp::Result<void> flush_async(const wisp::hal::Area& area, const uint16_t* rgb565) override {
        return inner_->flush_async(area, rgb565);
    }
    wisp::Result<void> wait_flush() override { return inner_->wait_flush(); }

    wisp::Result<void> set_brightness(uint8_t level) override {
        level_ = level;
        if (!lit_) {
            return wisp::Result<void>::ok();  // applied on wake
        }
        return apply(level);
    }

    wisp::Result<void> set_power(wisp::hal::PowerLevel level) override {
        const bool on = wisp::hal::powered_at(wisp::hal::StandbyPolicy::Off, level);
        if (on == lit_) {
            return wisp::Result<void>::ok();
        }
        if (!on) {
            // Let a frame still in flight finish before going dark.
            (void)inner_->wait_flush();
        }
        lit_ = on;
        return apply(on ? level_ : 0);
    }

    bool powered() const override { return lit_; }

private:
    wisp::Result<void> apply(uint8_t level) {
        esp_err_t err = backlight_->set(level);
        if (err != ESP_OK) {
            return wisp::Result<void>::err(wisp::ErrorCode::DeviceFailure,
                                           std::string("backlight: ") + esp_err_to_name(err));
        }
        return wisp::Result<void>::ok();
    }

    std::shared_ptr<wisp::port::esp::EspDisplay> inner_;
    std::shared_ptr<PwmBacklight> backlight_;
    uint8_t level_ = 200;
    bool lit_ = true;  // esp_board_manager leaves the panel on after init
};

void init_display(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
    constexpr const char* id = "display.main";
    constexpr auto cls = wisp::hal::DeviceClass::Display;

    auto backlight = std::make_shared<PwmBacklight>();
    esp_err_t bl_err = backlight->init();
    if (bl_err != ESP_OK) {
        WLOG_W(kTag, "display.main: backlight PWM init failed (%s); forcing GPIO41 high",
               err_name(bl_err).c_str());
        gpio_reset_pin(kPinBacklight);
        gpio_set_direction(kPinBacklight, GPIO_MODE_OUTPUT);
        gpio_set_level(kPinBacklight, 1);
    }

    void* handle = nullptr;
    esp_err_t err = esp_board_manager_get_device_handle(kBmgrDisplay, &handle);
    if (err != ESP_OK || handle == nullptr) {
        record_failed(report, id, cls, "bmgr display_lcd handle: " + err_name(err));
        return;
    }
    void* config = nullptr;
    err = esp_board_manager_get_device_config(kBmgrDisplay, &config);
    if (err != ESP_OK || config == nullptr) {
        record_failed(report, id, cls, "bmgr display_lcd config: " + err_name(err));
        return;
    }
    auto* handles = static_cast<dev_display_lcd_handles_t*>(handle);
    auto* cfg = static_cast<const dev_display_lcd_config_t*>(config);

    wisp::port::esp::EspDisplayConfig dc;
    dc.model = "ST77922";
    dc.width = cfg->lcd_width;
    dc.height = cfg->lcd_height;
    dc.shape = "rect";
    dc.panel = "lcd";
    dc.area_align = kAreaAlign;
    dc.qspi_cmd_framing = uses_qspi(cfg);
    dc.rgb565_be = cfg->frame_format == DEV_DISPLAY_LCD_FRAME_FORMAT_RGB565_BE;
    // Not used in practice: BacklitDisplay never forwards set_power() to
    // EspDisplay (the panel stays awake in standby so touch keeps
    // scanning). Kept as DCS sleep should that ever change.
    dc.panel_sleep = wisp::port::esp::EspDisplayConfig::PanelSleep::DcsSleep;
    dc.sleep_out_settle_ms = kDisplaySleepOutSettleMs;

    auto display =
        wisp::port::esp::EspDisplay::create(handles->panel_handle, handles->io_handle, dc);
    if (!display) {
        record_failed(report, id, cls, display.error().message);
        return;
    }
    add_device(registry, report, std::make_shared<BacklitDisplay>(display.value(), backlight));
}

// ---- ST77922 built-in touch --------------------------------------------
//
// Not a bmgr device (see board_devices.yaml): bmgr's lcd_touch/i2c path
// probes 0x55 before any driver code runs, and on the device nothing
// answered there. xiaozhi (main/boards/lcdwiki-es3c35p, MIT) brings the
// touch up only after the panel init, by pulsing its reset (GPIO48 low
// 10 ms, then 100 ms to boot) and reading register 0x0009 -- so this does
// the same, after esp_board_manager_init() has run the panel init.
//
// Register protocol (from xiaozhi's touchpad_read()/InitializeTouch()): 7-bit
// address 0x55, 16-bit big-endian register addresses; 0x0009 = max touch
// points, 0x0010 = status (bit 3 = point data ready), 0x0014 = point records
// of 7 bytes each (byte0 bit7 = touched, x = (b0 & 0x3F) << 8 | b1,
// y = (b2 & 0x3F) << 8 | b3). All records are read in one transfer, which
// clears the controller's buffer. The esp_lcd_touch driver around it is new
// for Wisp.

constexpr uint16_t kTouchAddr = 0x55;
constexpr gpio_num_t kPinTouchInt = GPIO_NUM_47;
constexpr int kTouchWidth = 320;
constexpr int kTouchHeight = 480;
constexpr uint32_t kTouchSclHz = 400000;
constexpr int kTouchI2cTimeoutMs = 50;
constexpr uint16_t kTouchRegMaxTouches = 0x0009;
constexpr uint16_t kTouchRegInfo = 0x0010;
constexpr uint16_t kTouchRegPoint0 = 0x0014;
constexpr uint8_t kTouchInfoReady = 0x08;
constexpr size_t kTouchPointBytes = 7;
constexpr uint8_t kTouchMaxPoints = 5;

struct St77922TouchPriv {
    uint8_t max_points = 1;
};

esp_err_t st77922_touch_read_reg(esp_lcd_touch_handle_t tp, uint16_t reg, uint8_t* data,
                                 size_t len) {
    // lcd_cmd_bits = 16: the register goes out as two big-endian bytes,
    // then `len` bytes are read in the same transaction (repeated start),
    // exactly like xiaozhi's touch_i2c_read().
    return esp_lcd_panel_io_rx_param(tp->io, reg, data, len);
}

esp_err_t st77922_touch_read_data(esp_lcd_touch_handle_t tp) {
    auto* priv = static_cast<St77922TouchPriv*>(tp->config.driver_data);
    uint8_t info = 0;
    esp_err_t err = st77922_touch_read_reg(tp, kTouchRegInfo, &info, 1);
    if (err != ESP_OK) {
        return err;
    }
    uint8_t buf[kTouchPointBytes * kTouchMaxPoints] = {};
    uint16_t xs[kTouchMaxPoints];
    uint16_t ys[kTouchMaxPoints];
    uint8_t count = 0;
    if (info & kTouchInfoReady) {
        err = st77922_touch_read_reg(tp, kTouchRegPoint0, buf, kTouchPointBytes * priv->max_points);
        if (err != ESP_OK) {
            return err;
        }
        for (int i = 0; i < priv->max_points; i++) {
            const uint8_t* p = &buf[i * kTouchPointBytes];
            if ((p[0] & 0x80) == 0) {
                continue;
            }
            auto x = static_cast<uint16_t>(((p[0] & 0x3F) << 8) | p[1]);
            auto y = static_cast<uint16_t>(((p[2] & 0x3F) << 8) | p[3]);
            if (x >= tp->config.x_max || y >= tp->config.y_max) {
                continue;
            }
            xs[count] = x;
            ys[count] = y;
            count++;
        }
    }
    if (count > CONFIG_ESP_LCD_TOUCH_MAX_POINTS) {
        count = CONFIG_ESP_LCD_TOUCH_MAX_POINTS;
    }
    portENTER_CRITICAL(&tp->data.lock);
    tp->data.points = count;
    for (int i = 0; i < count; i++) {
        tp->data.coords[i].x = xs[i];
        tp->data.coords[i].y = ys[i];
        tp->data.coords[i].strength = 0;
        tp->data.coords[i].track_id = static_cast<uint8_t>(i);
    }
    portEXIT_CRITICAL(&tp->data.lock);
    return ESP_OK;
}

bool st77922_touch_get_xy(esp_lcd_touch_handle_t tp, uint16_t* x, uint16_t* y, uint16_t* strength,
                          uint8_t* point_num, uint8_t max_point_num) {
    portENTER_CRITICAL(&tp->data.lock);
    *point_num = (tp->data.points > max_point_num) ? max_point_num : tp->data.points;
    for (size_t i = 0; i < *point_num; i++) {
        x[i] = tp->data.coords[i].x;
        y[i] = tp->data.coords[i].y;
        if (strength != nullptr) {
            strength[i] = tp->data.coords[i].strength;
        }
    }
    tp->data.points = 0;
    portEXIT_CRITICAL(&tp->data.lock);
    return *point_num > 0;
}

esp_err_t st77922_touch_del(esp_lcd_touch_handle_t tp) {
    delete static_cast<St77922TouchPriv*>(tp->config.driver_data);
    free(tp);
    return ESP_OK;
}

// Logs every 7-bit address that ACKs on the shared bus (expected: 0x18
// ES8311, 0x55 touch), for diagnosing touch bring-up from the serial log.
void log_i2c_scan(i2c_master_bus_handle_t bus, const char* when) {
    std::string found;
    for (uint16_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(bus, addr, 20) == ESP_OK) {
            char hex[8];
            std::snprintf(hex, sizeof(hex), " 0x%02X", static_cast<unsigned>(addr));
            found += hex;
        }
    }
    WLOG_I(kTag, "i2c scan (%s):%s", when, found.empty() ? " none" : found.c_str());
}

void pulse_touch_reset() {
    gpio_config_t rst = {};
    rst.pin_bit_mask = 1ULL << kPinTouchReset;
    rst.mode = GPIO_MODE_OUTPUT;
    gpio_config(&rst);
    gpio_set_level(kPinTouchReset, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(kPinTouchReset, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
}

// button.touch: lets a tap wake the screen.
//
// Wisp wakes from standby on any "button.*" event, and while the screen is
// off ButtonService only listens to edge-event buttons (poll-only buttons
// other than button.power are not sampled in standby). The touch INT line
// (GPIO47) is not an RTC GPIO, so EspGpioButton cannot use it as an edge/
// wake source. Instead this button owns a small task that, only while the
// screen is off (set_power() at Standby/DeepStandby; the UI is paused then,
// so nothing else reads the touch controller), polls the ST77922 touch
// status over I2C every kTouchWakePollMs and pushes press/release edges
// into ButtonService's edge sink. The sink's push is ISR-safe and also safe
// from a task on ESP-IDF (xSemaphoreGiveFromISR; the yield request only
// takes effect at the next interrupt exit). While the screen is on the task
// sleeps and LVGL reads touch as usual.
constexpr uint32_t kTouchWakePollMs = 50;

class TouchWakeButton : public wisp::hal::Button {
public:
    explicit TouchWakeButton(esp_lcd_touch_handle_t tp) : tp_(tp) {
        info_.id = "button.touch";
        info_.cls = kClass;
        info_.model = "st77922-touch-wake";
        info_.caps = wisp::Properties{{"standby", wisp::Value("wake_source")}};
        sink_mutex_ = xSemaphoreCreateMutex();
    }

    bool start() {
        if (sink_mutex_ == nullptr) {
            return false;
        }
        return xTaskCreate(&TouchWakeButton::task_entry, "touch_wake", 3072, this, 2, &task_) ==
               pdPASS;
    }

    const wisp::hal::DeviceInfo& info() const override { return info_; }
    bool pressed() override { return pressed_.load(); }
    wisp::hal::ButtonInputMode input_mode() const override {
        return wisp::hal::ButtonInputMode::EdgeEvent;
    }

    wisp::Result<void> set_edge_sink(wisp::hal::ButtonEdgeSink sink) override {
        // Taking the mutex waits for any push in flight, so a cleared sink
        // is quiescent when this returns (hal::Button's contract).
        xSemaphoreTake(sink_mutex_, portMAX_DELAY);
        sink_ = sink;
        xSemaphoreGive(sink_mutex_);
        return wisp::Result<void>::ok();
    }

    wisp::Result<void> set_power(wisp::hal::PowerLevel level) override {
        const bool dark = !wisp::hal::powered_at(wisp::hal::StandbyPolicy::Off, level);
        const bool was = polling_.exchange(dark);
        if (dark && !was) {
            WLOG_I(kTag, "button.touch: screen off, polling touch for wake every %u ms",
                   static_cast<unsigned>(kTouchWakePollMs));
            if (task_ != nullptr) {
                xTaskNotifyGive(task_);
            }
        }
        return wisp::Result<void>::ok();
    }

private:
    static void task_entry(void* arg) { static_cast<TouchWakeButton*>(arg)->run(); }

    void push(bool down) {
        pressed_.store(down);
        xSemaphoreTake(sink_mutex_, portMAX_DELAY);
        if (sink_.push != nullptr) {
            sink_.push(sink_.context, down, static_cast<uint64_t>(esp_timer_get_time()));
        }
        xSemaphoreGive(sink_mutex_);
    }

    bool touched_now() {
        if (st77922_touch_read_data(tp_) != ESP_OK) {
            return false;
        }
        portENTER_CRITICAL(&tp_->data.lock);
        const bool touched = tp_->data.points > 0;
        tp_->data.points = 0;
        portEXIT_CRITICAL(&tp_->data.lock);
        return touched;
    }

    void run() {
        for (;;) {
            if (!polling_.load()) {
                // Screen on: release a press that was still held at wake,
                // then sleep until the next screen-off.
                if (pressed_.load()) {
                    push(false);
                }
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
                continue;
            }
            const bool touched = touched_now();
            if (touched != pressed_.load()) {
                if (touched) {
                    WLOG_I(kTag, "button.touch: tap while screen off -> wake");
                }
                push(touched);
            }
            vTaskDelay(pdMS_TO_TICKS(kTouchWakePollMs));
        }
    }

    wisp::hal::DeviceInfo info_;
    esp_lcd_touch_handle_t tp_;
    SemaphoreHandle_t sink_mutex_ = nullptr;
    wisp::hal::ButtonEdgeSink sink_{};
    TaskHandle_t task_ = nullptr;
    std::atomic<bool> polling_{false};
    std::atomic<bool> pressed_{false};
};

void init_touch(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report,
                i2c_master_bus_handle_t i2c_bus) {
    constexpr const char* id = "touch.main";
    constexpr auto cls = wisp::hal::DeviceClass::Touch;
    if (i2c_bus == nullptr) {
        record_failed(report, id, cls, "no i2c_master bus handle");
        return;
    }

    // Interrupt line: plain input with pull-up (active low; the driver polls).
    gpio_config_t int_cfg = {};
    int_cfg.pin_bit_mask = 1ULL << kPinTouchInt;
    int_cfg.mode = GPIO_MODE_INPUT;
    int_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&int_cfg);

    log_i2c_scan(i2c_bus, "before touch reset");
    pulse_touch_reset();
    log_i2c_scan(i2c_bus, "after touch reset");

    esp_lcd_panel_io_i2c_config_t io_cfg = {};
    io_cfg.dev_addr = kTouchAddr;
    io_cfg.scl_speed_hz = kTouchSclHz;
    io_cfg.control_phase_bytes = 1;
    io_cfg.lcd_cmd_bits = 16;
    io_cfg.lcd_param_bits = 8;
    io_cfg.flags.disable_control_phase = 1;
    io_cfg.transaction_timeout_ms = kTouchI2cTimeoutMs;
    esp_lcd_panel_io_handle_t io = nullptr;
    esp_err_t err = esp_lcd_new_panel_io_i2c(i2c_bus, &io_cfg, &io);
    if (err != ESP_OK || io == nullptr) {
        record_failed(report, id, cls, "panel io i2c: " + err_name(err));
        return;
    }

    auto* tp = static_cast<esp_lcd_touch_handle_t>(
        heap_caps_calloc(1, sizeof(esp_lcd_touch_t), MALLOC_CAP_DEFAULT));
    if (tp == nullptr) {
        esp_lcd_panel_io_del(io);
        record_failed(report, id, cls, "no memory");
        return;
    }
    auto* priv = new St77922TouchPriv();
    tp->io = io;
    tp->read_data = st77922_touch_read_data;
    tp->get_xy = st77922_touch_get_xy;
    tp->del = st77922_touch_del;
    tp->data.lock.owner = portMUX_FREE_VAL;
    tp->config.x_max = kTouchWidth;
    tp->config.y_max = kTouchHeight;
    tp->config.rst_gpio_num = kPinTouchReset;
    tp->config.int_gpio_num = kPinTouchInt;
    tp->config.driver_data = priv;

    // A few tries: if the controller is still booting after the reset
    // pulse, give it more time (and one more reset) before giving up.
    uint8_t max_pts = 0;
    err = ESP_FAIL;
    for (int attempt = 0; attempt < 4; attempt++) {
        err = st77922_touch_read_reg(tp, kTouchRegMaxTouches, &max_pts, 1);
        if (err == ESP_OK) {
            break;
        }
        WLOG_W(kTag, "touch.main: read 0x%04X at 0x%02X failed (%s), attempt %d",
               static_cast<unsigned>(kTouchRegMaxTouches), static_cast<unsigned>(kTouchAddr),
               err_name(err).c_str(), attempt + 1);
        if (attempt == 1) {
            pulse_touch_reset();
        } else {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    if (err != ESP_OK) {
        log_i2c_scan(i2c_bus, "touch failed");
        esp_lcd_touch_del(tp);
        esp_lcd_panel_io_del(io);
        record_failed(report, id, cls, "no answer at 0x55: " + err_name(err));
        return;
    }
    if (max_pts > 0 && max_pts <= kTouchMaxPoints) {
        priv->max_points = max_pts;
    }
    WLOG_I(kTag, "touch.main: ST77922 touch at 0x55, max points %u (raw 0x%02X)",
           static_cast<unsigned>(priv->max_points), static_cast<unsigned>(max_pts));

    wisp::port::esp::EspTouchConfig tc;
    tc.model = "ST77922";
    tc.width = kTouchWidth;
    tc.height = kTouchHeight;
    add_device(registry, report, std::make_shared<wisp::port::esp::EspTouch>(tp, tc));

    auto wake = std::make_shared<TouchWakeButton>(tp);
    if (wake->start()) {
        add_device(registry, report, wake);
    } else {
        record_failed(report, "button.touch", wisp::hal::DeviceClass::Button,
                      "touch wake task not started");
    }
}

i2c_master_bus_handle_t get_i2c_bus() {
    void* handle = nullptr;
    esp_err_t err = esp_board_periph_get_handle("i2c_master", &handle);
    if (err != ESP_OK || handle == nullptr) {
        WLOG_W(kTag, "i2c_master bus handle unavailable: %s", err_name(err).c_str());
        return nullptr;
    }
    return static_cast<i2c_master_bus_handle_t>(handle);
}

void init_buttons(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
    constexpr auto cls = wisp::hal::DeviceClass::Button;
    // BOOT is the only user key (RESET is EN). No volume label, so it is
    // button.boot, like the 1.75C; the shell finds the talk key by role.
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << kPinBtnBoot;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    esp_err_t err = gpio_config(&cfg);
    if (err != ESP_OK) {
        record_failed(report, "button.boot", cls, "gpio_config: " + err_name(err));
        return;
    }
    add_device(registry, report,
               std::make_shared<wisp::port::esp::EspGpioButton>(
                   kPinBtnBoot, true, "button.boot", "gpio-button", "talk",
                   wisp::hal::ButtonInputMode::EdgeEvent));
}

void hold_outputs_during_light_sleep() {
    constexpr gpio_num_t kPins[] = {kPinTouchReset, kPinAudioPaEnable, kPinDisplayCs,
                                    kPinBacklight};
    for (gpio_num_t pin : kPins) {
        esp_err_t err = gpio_sleep_sel_dis(pin);
        if (err != ESP_OK) {
            WLOG_W(kTag, "gpio_sleep_sel_dis(%d) failed: %s", static_cast<int>(pin),
                   err_name(err).c_str());
        }
    }
}

template <class Device>
void init_audio_device(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report,
                       const char* dev_name, const char* id, wisp::hal::DeviceClass cls,
                       const char* model,
                       wisp::Result<std::shared_ptr<Device>> (*make)(esp_codec_dev_handle_t,
                                                                     i2s_chan_handle_t,
                                                                     std::string)) {
    void* handle = nullptr;
    esp_err_t err = esp_board_manager_get_device_handle(dev_name, &handle);
    if (err != ESP_OK || handle == nullptr) {
        record_failed(report, id, cls,
                      std::string("bmgr ") + dev_name + " handle: " + err_name(err));
        return;
    }
    auto* handles = static_cast<dev_audio_codec_handles_t*>(handle);
    if (handles->codec_dev == nullptr) {
        record_failed(report, id, cls, std::string("bmgr ") + dev_name + ": null codec_dev handle");
        return;
    }
    void* config = nullptr;
    err = esp_board_manager_get_device_config(dev_name, &config);
    if (err != ESP_OK || config == nullptr) {
        record_failed(report, id, cls,
                      std::string("bmgr ") + dev_name + " config: " + err_name(err));
        return;
    }
    const char* i2s_name = static_cast<dev_audio_codec_config_t*>(config)->i2s_cfg.name;
    void* i2s_channel = nullptr;
    err = i2s_name != nullptr ? esp_board_manager_get_periph_handle(i2s_name, &i2s_channel)
                              : ESP_ERR_NOT_FOUND;
    if (err != ESP_OK || i2s_channel == nullptr) {
        record_failed(report, id, cls, std::string("bmgr ") + dev_name + " i2s: " + err_name(err));
        return;
    }
    auto device = make(handles->codec_dev, static_cast<i2s_chan_handle_t>(i2s_channel), model);
    if (!device) {
        record_failed(report, id, cls, device.error().message);
        return;
    }
    add_device(registry, report, device.value());
}

void init_audio(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
    init_audio_device<wisp::port::esp::EspAudioOut>(
        registry, report, kBmgrAudioDac, "audio_out.main", wisp::hal::DeviceClass::AudioOut,
        "ES8311", &wisp::port::esp::EspAudioOut::create);
    init_audio_device<wisp::port::esp::EspAudioIn>(registry, report, kBmgrAudioAdc, "audio_in.main",
                                                   wisp::hal::DeviceClass::AudioIn, "ES8311",
                                                   &wisp::port::esp::EspAudioIn::create);
}

void init_internal_storage(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
    auto internal = wisp::port::esp::EspInternalStorage::create();
    if (!internal) {
        record_failed(report, "storage.int", wisp::hal::DeviceClass::Storage,
                      internal.error().message);
        return;
    }
    add_device(registry, report, internal.value());
}

// See the 2.16's init_sd_storage(): storage.sd is always registered so a
// card inserted later is picked up; no card at boot is Missing, not Failed.
void init_sd_storage(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
    constexpr auto cls = wisp::hal::DeviceClass::Storage;

    void* handle = nullptr;
    esp_err_t err = esp_board_manager_get_device_handle(kBmgrSdcard, &handle);
    sdmmc_card_t* card = nullptr;
    bool mounted = (err == ESP_OK && handle != nullptr);
    if (mounted) {
        card = static_cast<dev_fs_fat_handle_t*>(handle)->card;
    }
    auto sd = std::make_shared<wisp::port::esp::EspSdStorage>(kSdMountPoint, kBmgrSdcard, kSdModel,
                                                              mounted, card);
    auto added = registry.add(sd);
    if (!added) {
        record_failed(report, "storage.sd", cls, "registry.add: " + added.error().message);
    } else if (!mounted) {
        record_missing(report, "storage.sd", cls, "no card");
    }
}

void init_wifi(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) {
#ifdef DOTDOCK_PHYSICAL_USB_BENCH
    // Deliberately no radio driver (even if old settings contain a network).
    (void)registry;
    record_missing(report, "net.wifi", wisp::hal::DeviceClass::Network, "offline physical USB bench");
#else
    wisp::port::esp::EspWifiConfig config;
    config.id = "net.wifi";
    config.model = "ESP32-S3";
    config.bands = {"2.4GHz"};
    auto wifi = wisp::port::esp::EspWifi::create(std::move(config));
    if (!wifi) {
        record_failed(report, "net.wifi", wisp::hal::DeviceClass::Network, wifi.error().message);
        return;
    }
    add_device(registry, report, wifi.value());
#endif
}

void record_absent_chips(wisp::core::BootReport& report) {
    record_missing(report, "power.main", wisp::hal::DeviceClass::Power, "no PMU");
    record_missing(report, "clock.main", wisp::hal::DeviceClass::Clock, "no RTC");
    record_missing(report, "imu.main", wisp::hal::DeviceClass::Imu, "no IMU");
}

class LcdwikiEs3c35pBoard : public wisp::app::Board {
public:
    std::string name() const override { return "lcdwiki_es3c35p"; }

    void init(wisp::core::DeviceRegistry& registry, wisp::core::BootReport& report) override {
        init_internal_storage(registry, report);

        esp_err_t err = esp_board_manager_init();
        if (err != ESP_OK) {
            std::string reason = "esp_board_manager_init: " + err_name(err);
            record_failed(report, "display.main", wisp::hal::DeviceClass::Display, reason);
            record_failed(report, "touch.main", wisp::hal::DeviceClass::Touch, reason);
            record_failed(report, "button.boot", wisp::hal::DeviceClass::Button, reason);
            record_failed(report, "button.touch", wisp::hal::DeviceClass::Button, reason);
            record_failed(report, "audio_out.main", wisp::hal::DeviceClass::AudioOut, reason);
            record_failed(report, "audio_in.main", wisp::hal::DeviceClass::AudioIn, reason);
            record_failed(report, "storage.sd", wisp::hal::DeviceClass::Storage, reason);
            record_absent_chips(report);
            init_wifi(registry, report);
            return;
        }

        init_display(registry, report);
        init_touch(registry, report, get_i2c_bus());
        record_absent_chips(report);
        init_buttons(registry, report);
        init_audio(registry, report);
        init_sd_storage(registry, report);

        hold_outputs_during_light_sleep();

        init_wifi(registry, report);
    }
};

}  // namespace

namespace wisp::board {

std::unique_ptr<wisp::app::Board> create_board() { return std::make_unique<LcdwikiEs3c35pBoard>(); }

}  // namespace wisp::board
