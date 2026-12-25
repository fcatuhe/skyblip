#ifndef SKYBLIP_PRODUCTS_SKYPOST_PRODUCT_H
#define SKYBLIP_PRODUCTS_SKYPOST_PRODUCT_H

#include <cstdint>
#include <optional>

#include "core/bus/bus.h"
#include "core/crypto/ed25519.h"
#include "core/power/reset_reason.h"
#include "core/uplink/relay_table.h"
#include "ports/clock.h"
#include "ports/dfu.h"
#include "ports/display.h"
#include "ports/flash_region.h"
#include "ports/power_manager.h"
#include "ports/random.h"
#include "ports/rf.h"
#include "ports/station_network.h"
#include "products/skypost/services/feed.h"
#include "products/skypost/services/gnss.h"
#include "products/skypost/services/power.h"
#include "products/skypost/services/screen.h"
#include "products/skypost/services/update.h"
#include "products/skypost/services/uplink.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"
#include "ui/canvas.h"

namespace skyblip::skypost {

struct StationBus {
    bus::Queue<gnss::GnssSolution, 2> gnss;
    bus::Queue<events::BarometerSample, 2> barometer;
    bus::Queue<events::ContactEvent, 8> input;
    bus::RfQueue rf;
};

struct StationPorts {
    ports::Clock& clock;
    ports::Random& random;
    ports::Rf& rf;
    ports::PowerManager& power_manager;
    ports::WifiLink& wifi;
    ports::FeedTransport& ogn;
    ports::FeedTransport* adsbfi;
    ports::OtaTransport& server;
    ports::Dfu& dfu;
    ports::FlashRegion& staging;
    ports::Display* display;
    const crypto::Ed25519::PublicKey& server_key;
};

struct BoardFigures {
    int8_t radio_ceiling_dbm;
    PackFigures pack;
};

template <class BoardProfile>
constexpr BoardFigures figures_of() {
    return {BoardProfile::kRadioCeilingDbm,
            {BoardProfile::kPack, BoardProfile::kPackMah, BoardProfile::kTypicalDrawMa}};
}

class Station {
   public:
    Station(const StationPorts& station_ports, StationBus& station_bus, const BoardFigures& figures,
            ui::Canvas& canvas);

    [[nodiscard]] bool apply(const Settings& settings);
    void begin(uint32_t now_ms, power::ResetReason reset_reason,
               std::optional<ports::ImageVersion> rolled_back = std::nullopt);
    void run_pass(uint32_t now_ms, const PpsReading& pps);

    bool may_feed_watchdog() const { return !update_.rollback_requested(); }

    const StationSnapshot& snapshot() const { return snapshot_; }
    RelayStatusReason status() const { return relay_status(snapshot_); }
    const ScreenService& screen() const { return screen_; }

   private:
    void take_events(uint32_t now_ms, uint64_t now_us);
    void switch_off(uint32_t now_ms);
    void reboot(uint32_t now_ms);
    void publish(uint32_t now_ms, const std::optional<UtcInstant>& utc);
    void describe_station();

    StationPorts ports_;
    StationBus& bus_;
    uplink::RelayTable table_{};
    Settings settings_{};

    GnssService gnss_{};
    PowerService power_;
    FeedService feed_;
    UplinkService uplink_;
    UpdateService update_;
    ScreenService screen_;

    StationSnapshot snapshot_{};
    power::ResetReason reset_reason_{power::ResetReason::Unknown};
    uint32_t begun_ms_{0};
    bool halted_{false};
    bool rebooting_{false};
};

template <class BoardProfile>
class Product {
   public:
    using Glass = ui::Bitmap<BoardProfile::kDisplayWidth, BoardProfile::kDisplayHeight>;

    Product(const StationPorts& station_ports, StationBus& station_bus)
        : station_(station_ports, station_bus, figures_of<BoardProfile>(), canvas_) {}

    [[nodiscard]] bool apply(const Settings& settings) { return station_.apply(settings); }
    void begin(uint32_t now_ms, power::ResetReason reset_reason,
               std::optional<ports::ImageVersion> rolled_back = std::nullopt) {
        station_.begin(now_ms, reset_reason, rolled_back);
    }
    void run_pass(uint32_t now_ms, const PpsReading& pps) { station_.run_pass(now_ms, pps); }

    bool may_feed_watchdog() const { return station_.may_feed_watchdog(); }
    const StationSnapshot& snapshot() const { return station_.snapshot(); }
    RelayStatusReason status() const { return station_.status(); }
    const ScreenService& screen() const { return station_.screen(); }
    const Glass& canvas() const { return canvas_; }

   private:
    Glass canvas_{};
    Station station_;
};

}

#endif
