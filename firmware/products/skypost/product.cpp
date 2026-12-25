#include "products/skypost/product.h"

#include <algorithm>

#include "core/settings/address.h"

namespace skyblip::skypost {

Station::Station(const StationPorts& station_ports, StationBus& station_bus,
                 const BoardFigures& figures, ui::Canvas& canvas)
    : ports_(station_ports),
      bus_(station_bus),
      activation_(ports_.identity, ports_.random, ports_.dfu, figures.variant),
      power_(ports_.power_manager, figures.pack),
      feed_({ports_.wifi, ports_.ogn, ports_.adsbfi, ports_.server},
            ports_.identity.trusted_server_key(), table_),
      uplink_(ports_.rf, ports_.random, table_, figures.radio_ceiling_dbm),
      update_(ports_.server, ports_.dfu, ports_.staging, ports_.key_value),
      screen_(ports_.display, canvas) {}

bool Station::apply(const Settings& settings) {
    if (!valid(settings) || !is_ok(feed_.configure(settings))) return false;
    settings_ = settings;
    uplink_.configure(settings);
    describe_station();
    return true;
}

void Station::begin(uint32_t now_ms, power::ResetReason reset_reason,
                    std::optional<ports::ImageVersion> rolled_back) {
    begun_ms_ = now_ms;
    reset_reason_ = reset_reason;
    activation_.begin();
    uplink_.set_activation(activation_.address());
    (void)power_.begin(now_ms);
    update_.begin(now_ms, reset_reason_, rolled_back);
    screen_.begin(now_ms);
    if (!power_.state().battery_flat) uplink_.begin(now_ms);
    describe_station();
}

Status Station::unlock(uint32_t now_ms, uint16_t serial,
                       const crypto::Ed25519::Signature& server_signature) {
    if (!power_.may_write_settings()) return Status::Down;
    const Status status = activation_.unlock(now_ms, serial, server_signature);
    if (is_ok(status)) {
        uplink_.set_activation(activation_.address());
        describe_station();
    }
    return status;
}

int Station::handle_identity_frame(ConstByteSpan request, uint32_t now_ms, ByteSpan reply) {
    const std::optional<uint16_t> before = activation_.serial();
    const int bytes = activation_.handle_frame(request, now_ms, power_.may_write_settings(), reply);
    if (activation_.serial() != before) {
        uplink_.set_activation(activation_.address());
        describe_station();
    }
    return bytes;
}

void Station::run_pass(uint32_t now_ms, const PpsReading& pps) {
    if (rebooting_) return;
    const uint64_t now_us = ports_.clock.microseconds();
    gnss_.take_pps(pps, now_us);
    take_events(now_ms, now_us);
    gnss_.tick(now_ms);
    activation_.tick(now_ms);
    power_.tick(now_ms);
    if (power_.state().battery_flat) {
        switch_off(now_ms);
        return;
    }
    halted_ = false;

    const std::optional<UtcInstant> utc = gnss_.utc_at(now_us);
    feed_.tick(now_ms, gnss_.state(), utc);
    uplink_.tick(now_ms, now_us, gnss_, feed_.list(utc).fresh);
    const StationHealth health{feed_.state().wifi_connected(), feed_.state().connected(),
                               gnss_.state().pps_locked, uplink_.state().radio_healthy};
    update_.tick(now_ms, health,
                 {uplink_.state().idle_ms, power_.may_update(), settings_.production_key});
    publish(now_ms, utc);
    if (update_.reboot_requested()) {
        reboot(now_ms);
    } else {
        screen_.tick(now_ms, snapshot_);
    }
}

void Station::take_events(uint32_t now_ms, uint64_t now_us) {
    gnss::GnssSolution solution{};
    while (bus_.gnss.pop(solution)) gnss_.apply(solution, now_ms);
    events::BarometerSample barometer{};
    while (bus_.barometer.pop(barometer)) power_.apply(barometer);
    events::RfEvent radio{};
    while (bus_.rf.pop(radio)) uplink_.apply(radio, now_ms, now_us);
    events::ContactEvent contact{};
    while (bus_.input.pop(contact)) screen_.apply(contact, now_ms);
}

void Station::switch_off(uint32_t now_ms) {
    if (!halted_) {
        halted_ = true;
        uplink_.halt();
        publish(now_ms, gnss_.utc_at(ports_.clock.microseconds()));
        screen_.show_off(now_ms, snapshot_);
    }
    (void)power_.switch_off();
}

void Station::reboot(uint32_t now_ms) {
    rebooting_ = true;
    uplink_.halt();
    screen_.show_off(now_ms, snapshot_);
    update_.reboot();
}

void Station::describe_station() {
    StationState& station = snapshot_.station;
    (void)station_slug(activation_.serial(), station.slug, sizeof(station.slug));
    std::copy(std::begin(settings_.station_name), std::end(settings_.station_name), station.name);
    station.address = activation_.address().value_or(0);
    station.activated = activation_.activated();
    station.variant = activation_.variant();
    station.production_key = settings_.production_key;
    station.version = update_.running();
    station.reset_reason = reset_reason_;
}

void Station::publish(uint32_t now_ms, const std::optional<UtcInstant>& utc) {
    snapshot_.power = power_.state();
    snapshot_.gnss = gnss_.state();
    snapshot_.feed = feed_.state();
    snapshot_.list = feed_.list(utc);
    snapshot_.relay = uplink_.state();
    snapshot_.update = update_.state();
    snapshot_.station.uptime_s = (now_ms - begun_ms_) / 1000;
}

}
