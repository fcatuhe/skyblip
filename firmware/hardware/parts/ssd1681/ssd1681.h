#ifndef SKYBLIP_HARDWARE_PARTS_SSD1681_H
#define SKYBLIP_HARDWARE_PARTS_SSD1681_H

#include <optional>

#include "hardware/io/io.h"
#include "hardware/parts/ssd1681/panel.h"
#include "ports/clock.h"
#include "ports/display.h"
#include "ui/canvas.h"

namespace skyblip::parts {

enum class GlassRotation : uint8_t { Degrees0, Degrees270 };

enum class PanelRegister : uint8_t {
    Temperature = 0x1B,
    DisplayOption = 0x2D,
    UserId = 0x2E,
    Status = 0x2F,
    Crc = 0x35,
};

constexpr size_t register_bytes(PanelRegister which) {
    switch (which) {
        case PanelRegister::Temperature: return 2;
        case PanelRegister::DisplayOption: return kPanelIdBytes2d;
        case PanelRegister::UserId: return kPanelIdBytes2e;
        case PanelRegister::Status: return 1;
        case PanelRegister::Crc: return 2;
    }
    return 0;
}

constexpr size_t kLongestPanelRegisterBytes = kPanelIdBytes2d;

enum class LutMode : uint8_t { Mode1 = 1, Mode2 = 2 };

enum class BenchDrive : uint8_t {
    Stock,
    Held,
    Split,
    Vcom,
    Lilygo,
    Reink,
    Reink5,
    LilygoFast,
    Rested
};

struct BottomLeftCorner {
    int right_x{0};
    int top_y{0};
};

struct WaveformLoad {
    int16_t temperature_dc{0};
    uint32_t busy_us{0};
    uint16_t crc{0};
    uint8_t vcom{0};
    bool sensed{false};
    bool settled{false};
    bool answered{false};
};

struct CrcCheck {
    uint16_t before{0};
    uint16_t after{0};
    bool answered{false};
};

class Ssd1681 : public ports::Display {
   public:
    Ssd1681(io::Spi& spi, io::HalfDuplexSpi& read_back, io::Gpio& gpio, io::Delay& delay,
            int dc_pin, int reset_pin, int busy_pin, io::Pwm* backlight = nullptr,
            GlassRotation rotation = GlassRotation::Degrees0)
        : spi_(spi),
          read_back_(read_back),
          gpio_(gpio),
          delay_(delay),
          dc_pin_(dc_pin),
          reset_pin_(reset_pin),
          busy_pin_(busy_pin),
          backlight_(backlight),
          rotation_(rotation) {}

    void begin();

    void adopt(const PanelId& id) {
        panel_id_ = id;
        panel_ = identify_panel(id);
    }
    const PanelId& panel_id() const { return panel_id_; }
    Panel panel() const { return panel_; }
    const char* panel_name() const { return parts::panel_name(panel_); }

    static constexpr int kGlassWidth = 200;
    static constexpr int kGlassHeight = 200;
    static constexpr int kGlassStride = (kGlassWidth + 7) / 8;
    static constexpr size_t kGlassBytes = static_cast<size_t>(kGlassStride) * kGlassHeight;

    static bool drives(const ui::Canvas& canvas) {
        return canvas.width() == kGlassWidth && canvas.height() == kGlassHeight;
    }

    void present(const ui::Canvas& canvas, ports::Refresh mode, uint32_t now_ms) override;
    void paint_black(uint32_t now_ms) override;
    bool ready(uint32_t now_ms) override;
    uint32_t ready_in_ms(uint32_t now_ms) const override;
    bool rest(uint32_t now_ms) override;
    void power_off() override;
    void power_on() override { begin(); }
    void set_backlight(ports::Backlight level) override;
    static constexpr uint16_t backlight_duty_permille(ports::Backlight level) {
        switch (level) {
            case ports::Backlight::Off: return 0;
            case ports::Backlight::Low: return kBacklightLowPermille;
            case ports::Backlight::Medium: return kBacklightMediumPermille;
            case ports::Backlight::High: return kBacklightHighPermille;
        }
        return 0;
    }
    void set_drive(ports::PanelDrive drive) override { drive_ = drive; }

    bool read_register(PanelRegister which, uint8_t* out);
    WaveformLoad load_waveform(std::optional<int8_t> celsius, LutMode mode,
                               const ports::Clock& clock);
    void run_loaded_table(LutMode mode, uint32_t now_ms);
    CrcCheck check_crc_covers_lut();
    void restore_stock_table();
    void reset_bench();
    void prepare_drive(BenchDrive drive, BottomLeftCorner undriven, uint32_t now_ms);
    void present_drive(const ui::Canvas& canvas, BenchDrive drive, bool reink, uint32_t now_ms);
    void rest_drive(uint32_t now_ms);
    void finish_drive(BenchDrive drive, uint32_t now_ms);

    bool refreshing() const { return refreshing_; }
    ports::Refresh refresh_mode() const {
        return partial_refresh_ ? ports::Refresh::Partial : ports::Refresh::Full;
    }

    static constexpr uint32_t kReadyAfterPartialMs = 300;
    static constexpr uint32_t kReadyAfterFullMs = 1500;
    static constexpr uint32_t kBusyTimeoutMs = 10000;
    static constexpr uint16_t kBacklightLowPermille = 2;
    static constexpr uint16_t kBacklightMediumPermille = 6;
    static constexpr uint16_t kBacklightHighPermille = 20;
    // TODO: fc 13nov26 a guess until the bench run of #311 measures how fast static ink greys
    static constexpr int kReinkPeriodPartials = 60;

   private:
    void initialise_panel();
    void ensure_awake();
    void activate(uint8_t sequence, bool full, uint32_t now_ms, uint32_t ready_floor_ms);
    bool run_sequence(uint8_t sequence);
    bool calculate_crc(uint16_t& out);
    uint8_t partial_sequence() const;
    void abort_refresh();
    void finish_refresh();
    void enter_sleep();
    void command(uint8_t opcode);
    void data(uint8_t byte);
    void command_with(uint8_t opcode, const uint8_t* bytes, size_t count);
    void write_bank(uint8_t opcode);
    void send(const uint8_t* bytes, size_t count);
    void stage(const uint8_t* canvas_bytes);
    void invert_shadow();
    void write_reink_previous(const uint8_t* canvas_bytes);
    void set_window(int x0, int y0, int x1, int y1);
    void scan_gates(int gates);
    int first_gate_under(BottomLeftCorner corner) const;
    void set_cursor(int x, int y);
    bool wait_busy(uint32_t max_spins = 200000);

    io::Spi& spi_;
    io::HalfDuplexSpi& read_back_;
    io::Gpio& gpio_;
    io::Delay& delay_;
    int dc_pin_, reset_pin_, busy_pin_;
    io::Pwm* backlight_;
    GlassRotation rotation_;
    uint8_t shadow_[kGlassBytes]{};
    bool glass_known_{false};
    bool asleep_{false};
    bool transfer_failed_{false};
    bool refreshing_{false};
    bool partial_refresh_{false};
    bool rails_up_{false};
    int partials_since_reink_{0};
    ports::PanelDrive drive_{ports::PanelDrive::Standard};
    PanelId panel_id_{};
    Panel panel_{Panel::Unknown};
    uint32_t ready_at_ms_{0};
    uint32_t timeout_at_ms_{0};
};

using Ssd1681Glass = ui::Bitmap<Ssd1681::kGlassWidth, Ssd1681::kGlassHeight>;

namespace epd {
constexpr uint32_t kResetHoldUs = 10000;
}

}

#endif
