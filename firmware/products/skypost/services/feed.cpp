#include "products/skypost/services/feed.h"

#include <cstring>

#include "core/units/units.h"
#include "core/uplink/adsbfi_observation.h"
#include "core/uplink/ogn_observation.h"
#include "core/util/format.h"
#include "protocols/common/geometry.h"
#include "protocols/ogn_aprs/frame.h"

namespace skyblip::skypost {

namespace {

constexpr uint8_t kDegreeFractionDigits = 4;
constexpr int32_t kE7PerFourthDecimal = 1000;

int format_degrees(char* out, int32_t degrees_1e7) {
    return format_signed(out, wire::divide_rounded(degrees_1e7, kE7PerFourthDecimal), 1,
                         kDegreeFractionDigits, false);
}

int32_t radius_km(uplink::RelayMode mode) {
    return uplink::reach_of(mode).radius_m / kMillimetresPerMetre;
}

int32_t radius_nm(uplink::RelayMode mode) {
    return (uplink::reach_of(mode).radius_m + kMetresPerNm - 1) / kMetresPerNm;
}

void format_ogn_filter(char* out, const uplink::StationPosition& centre, uplink::RelayMode mode) {
    int at = format_string(out, "r/");
    at += format_degrees(out + at, centre.latitude_1e7);
    out[at++] = '/';
    at += format_degrees(out + at, centre.longitude_1e7);
    out[at++] = '/';
    at += format_unsigned(out + at, static_cast<uint32_t>(radius_km(mode)));
    out[at] = '\0';
}

void format_adsbfi_path(char* out, const uplink::StationPosition& centre, uplink::RelayMode mode) {
    int at = format_string(out, "/api/v2/lat/");
    at += format_degrees(out + at, centre.latitude_1e7);
    at += format_string(out + at, "/lon/");
    at += format_degrees(out + at, centre.longitude_1e7);
    at += format_string(out + at, "/dist/");
    at += format_unsigned(out + at, static_cast<uint32_t>(radius_nm(mode)));
    out[at] = '\0';
}

bool elapsed(const std::optional<uint32_t>& since_ms, uint32_t now_ms, uint32_t period_ms) {
    return !since_ms || now_ms - *since_ms >= period_ms;
}

bool moved(const uplink::StationPosition& from, const uplink::StationPosition& to) {
    const wire::NorthEast offset = wire::north_east_m(from.latitude_1e7, from.longitude_1e7,
                                                      to.latitude_1e7, to.longitude_1e7);
    return wire::hypotenuse(offset.north_m, offset.east_m) > FeedService::kFilterMoveCeilingM;
}

}

Status FeedService::configure(const Settings& settings) {
    const bool new_wifi = std::strcmp(settings.wifi_ssid, settings_.wifi_ssid) != 0 ||
                          std::strcmp(settings.wifi_passphrase, settings_.wifi_passphrase) != 0;
    if (new_wifi) {
        const Status status = links_.wifi.configure(settings.wifi_ssid, settings.wifi_passphrase);
        if (!is_ok(status)) return status;
    }
    settings_ = settings;
    state_.source = settings.feed_source;
    leave_feeds();
    return Status::Ok;
}

void FeedService::leave_feeds() {
    links_.ogn.disconnect();
    if (links_.adsbfi != nullptr) links_.adsbfi->disconnect();
    ogn_open_ = false;
    ogn_tried_ms_.reset();
    adsbfi_waiting_ = false;
    adsbfi_asked_ms_.reset();
    adsbfi_answered_ms_.reset();
    state_.ogn_connected = false;
    state_.adsbfi_connected = false;
}

void FeedService::tick(uint32_t now_ms, const GnssState& gnss,
                       const std::optional<UtcInstant>& utc) {
    links_.wifi.tick(now_ms);
    const bool was_connected = state_.wifi_connected();
    state_.wifi = links_.wifi.state();
    state_.aircraft_per_min = aircraft_.per_min(now_ms);
    if (!state_.wifi_connected()) {
        if (was_connected) leave_feeds();
        return;
    }
    if (gnss.position) {
        const Moment moment{now_ms, *gnss.position, gnss.geoid_separation_m, utc};
        if (reads_ogn(settings_.feed_source)) tick_ogn(moment);
        if (reads_adsbfi(settings_.feed_source) && links_.adsbfi != nullptr) tick_adsbfi(moment);
    }
    tick_list(now_ms);
    tick_callsigns(now_ms);
}

void FeedService::tick_ogn(const Moment& moment) {
    if (!ogn_open_ || moved(filter_centre_, moment.position)) {
        connect_ogn(moment);
        return;
    }
    read_ogn(moment);
    state_.ogn_connected = links_.ogn.connected();
    const bool silent = moment.now_ms - ogn_heard_ms_ > kSilenceCeilingMs;
    const bool unanswered =
        !state_.ogn_connected && elapsed(ogn_tried_ms_, moment.now_ms, kReconnectPeriodMs);
    if (silent || unanswered) {
        const ports::FeedError reported = links_.ogn.last_error();
        const bool unexplained = state_.ogn_connected || reported == ports::FeedError::None;
        state_.last_error = unexplained ? ports::FeedError::TimedOut : reported;
        links_.ogn.disconnect();
        state_.ogn_connected = false;
        ogn_open_ = false;
        return;
    }
    if (state_.ogn_connected && moment.now_ms - ogn_kept_ms_ >= kKeepalivePeriodMs) {
        ogn_kept_ms_ = moment.now_ms;
        if (!is_ok(links_.ogn.send_keepalive())) state_.last_error = links_.ogn.last_error();
    }
}

void FeedService::connect_ogn(const Moment& moment) {
    if (!elapsed(ogn_tried_ms_, moment.now_ms, kReconnectPeriodMs)) return;
    if (ogn_open_) links_.ogn.disconnect();
    ogn_tried_ms_ = moment.now_ms;
    ogn_heard_ms_ = moment.now_ms;
    ogn_kept_ms_ = moment.now_ms;
    filter_centre_ = moment.position;
    char filter[kFilterBytes];
    format_ogn_filter(filter, filter_centre_, settings_.relay_mode);
    ogn_open_ = is_ok(links_.ogn.connect(settings_.ogn_host, settings_.ogn_port, filter));
    state_.ogn_connected = ogn_open_ && links_.ogn.connected();
    if (!ogn_open_) state_.last_error = links_.ogn.last_error();
}

void FeedService::read_ogn(const Moment& moment) {
    for (int i = 0; i < kMaxLinesPerPass; i++) {
        size_t bytes = 0;
        const Status status = links_.ogn.poll_line(line_.data(), line_.size(), bytes);
        if (status == Status::Full) {
            state_.last_error = ports::FeedError::LineTooLong;
            continue;
        }
        if (!is_ok(status)) return;
        ogn_heard_ms_ = moment.now_ms;
        relay_ogn_line(bytes, moment);
    }
}

void FeedService::relay_ogn_line(size_t bytes, const Moment& moment) {
    if (!moment.utc) return;
    const UtcInstant utc = *moment.utc;
    ogn_aprs::Frame frame{};
    if (ogn_aprs::parse(line_.data(), bytes, frame) != wire::Status::Ok) return;
    relay(uplink::observation_of(frame, moment.geoid_separation_m, utc.utc_s, utc.into_ms), moment,
          utc);
}

void FeedService::tick_adsbfi(const Moment& moment) {
    if (adsbfi_waiting_) {
        read_adsbfi(moment);
    } else if (elapsed(adsbfi_asked_ms_, moment.now_ms, kAdsbFiPeriodMs)) {
        request_adsbfi(moment);
    }
    state_.adsbfi_connected =
        adsbfi_answered_ms_ && moment.now_ms - *adsbfi_answered_ms_ <= kAdsbFiLiveCeilingMs;
}

void FeedService::request_adsbfi(const Moment& moment) {
    adsbfi_asked_ms_ = moment.now_ms;
    char path[kFilterBytes];
    format_adsbfi_path(path, moment.position, settings_.relay_mode);
    adsbfi_waiting_ =
        is_ok(links_.adsbfi->connect(settings_.adsbfi_host, settings_.adsbfi_port, path));
    if (!adsbfi_waiting_) state_.last_error = links_.adsbfi->last_error();
}

void FeedService::read_adsbfi(const Moment& moment) {
    size_t bytes = 0;
    const Status status = links_.adsbfi->poll_line(answer_.data(), answer_.size(), bytes);
    const bool late = elapsed(adsbfi_asked_ms_, moment.now_ms, kAdsbFiAnswerCeilingMs);
    if (status == Status::WouldBlock && !late) return;
    if (is_ok(status)) {
        relay_adsbfi_answer(bytes, moment);
    } else {
        state_.last_error = late ? ports::FeedError::TimedOut : links_.adsbfi->last_error();
    }
    links_.adsbfi->disconnect();
    adsbfi_waiting_ = false;
}

void FeedService::relay_adsbfi_answer(size_t bytes, const Moment& moment) {
    uint32_t answered_utc_s = 0;
    int32_t answered_into_ms = 0;
    int count = 0;
    const wire::Status status =
        adsbfi::parse_response(answer_.data(), bytes, answered_utc_s, answered_into_ms,
                               records_.data(), static_cast<int>(records_.size()), count);
    if (status != wire::Status::Ok && status != wire::Status::Full) {
        state_.last_error = ports::FeedError::RequestRejected;
        return;
    }
    adsbfi_answered_ms_ = moment.now_ms;
    if (!moment.utc) return;
    const UtcInstant utc = *moment.utc;
    for (int i = 0; i < count; i++) {
        const adsbfi::Record& record = records_[static_cast<size_t>(i)];
        relay(uplink::observation_of(record, answered_utc_s, answered_into_ms,
                                     moment.geoid_separation_m, utc.utc_s, utc.into_ms),
              moment, utc, record.callsign);
    }
}

void FeedService::relay(const model::AircraftObservation& observation, const Moment& moment,
                        const UtcInstant& utc, const char* callsign) {
    if (table_.ingest(observation, utc.utc_s, utc.into_ms, moment.position, not_tracked_,
                      settings_.relay_mode, callsign))
        aircraft_.add(moment.now_ms);
}

void FeedService::tick_list(uint32_t now_ms) {
    if (!elapsed(list_done_ms_, now_ms, list_rest_ms_)) return;
    size_t bytes = 0;
    const ByteSpan room = ByteSpan(list_).subspan(list_bytes_);
    const Status status =
        links_.server.fetch_not_tracked(static_cast<uint32_t>(list_bytes_), room, bytes);
    if (status == Status::WouldBlock) return;
    if (!is_ok(status) || bytes > room.size()) {
        retry_list(now_ms);
        return;
    }
    list_bytes_ += bytes;
    if (bytes == 0) {
        finish_list(now_ms);
    } else if (list_bytes_ == list_.size()) {
        retry_list(now_ms);
    }
}

void FeedService::finish_list(uint32_t now_ms) {
    if (!is_ok(not_tracked_.load(ConstByteSpan(list_).first(list_bytes_), server_key_))) {
        retry_list(now_ms);
        return;
    }
    table_.drop_listed(not_tracked_);
    list_done_ms_ = now_ms;
    list_rest_ms_ = kListRefreshPeriodMs;
    list_bytes_ = 0;
}

void FeedService::retry_list(uint32_t now_ms) {
    list_done_ms_ = now_ms;
    list_rest_ms_ = kListRetryPeriodMs;
    list_bytes_ = 0;
}

void FeedService::tick_callsigns(uint32_t now_ms) {
    if (!not_tracked_.loaded()) return;
    if (query_count_ == 0) {
        if (!elapsed(callsigns_done_ms_, now_ms, callsigns_rest_ms_)) return;
        query_count_ = table_.pending_callsign_queries(query_ids_.data(), query_ids_.size());
        if (query_count_ == 0) return;
    }
    std::array<ports::CallsignEntry, uplink::kCallsignQueryMaxIds> found{};
    size_t found_count = 0;
    const Status status = links_.server.fetch_callsigns(query_ids_.data(), query_count_,
                                                        found.data(), found.size(), found_count);
    if (status == Status::WouldBlock) return;
    if (is_ok(status)) {
        table_.mark_callsigns_queried(query_ids_.data(), query_count_);
        table_.apply_callsigns(found.data(), found_count);
        callsigns_rest_ms_ = kCallsignQueryFloorMs;
    } else {
        callsigns_rest_ms_ = kCallsignQueryRetryPeriodMs;
    }
    callsigns_done_ms_ = now_ms;
    query_count_ = 0;
}

ListState FeedService::list(const std::optional<UtcInstant>& utc) const {
    std::optional<uint32_t> age_s{};
    if (not_tracked_.loaded() && utc) {
        const uint32_t generated = not_tracked_.generated_utc_s();
        age_s = utc->utc_s >= generated ? utc->utc_s - generated : uint32_t{0};
    }
    return {not_tracked_.loaded(), utc && not_tracked_.fresh(utc->utc_s),
            not_tracked_.generated_utc_s(), not_tracked_.count(), age_s};
}

}
