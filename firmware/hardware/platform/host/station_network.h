#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_STATION_NETWORK_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_STATION_NETWORK_H

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "ports/station_network.h"

namespace skyblip::platform::host {

class WifiLink : public ports::WifiLink {
   public:
    Status configure(const char* ssid, const char* passphrase) override {
        const size_t ssid_bytes = std::strlen(ssid);
        if (ssid_bytes == 0 || ssid_bytes > ports::WifiState::kSsidBytes ||
            std::strlen(passphrase) > kPassphraseBytes)
            return Status::Invalid;
        state_ = {};
        std::memcpy(state_.ssid, ssid, ssid_bytes);
        passphrase_ = passphrase;
        return Status::Ok;
    }

    ports::WifiState state() const override { return state_; }

    void tick(uint32_t now_ms) override {
        ticked_at_ms = now_ms;
        if (state_.ssid[0] == '\0') {
            leave(ports::WifiJoinError::None);
        } else if (fail_with != ports::WifiJoinError::None) {
            leave(fail_with);
        } else if (!in_range) {
            leave(ports::WifiJoinError::NotFound);
        } else if (state_.status == ports::WifiStatus::Disconnected) {
            state_.status = ports::WifiStatus::Connecting;
        } else if (passphrase_ == accepted_passphrase) {
            state_.status = ports::WifiStatus::Connected;
            state_.join_error = ports::WifiJoinError::None;
            state_.rssi_dbm = rssi_dbm;
            state_.ip_v4 = ip_v4;
        } else {
            state_.join_error = ports::WifiJoinError::WrongPassword;
        }
    }

    bool in_range{true};
    ports::WifiJoinError fail_with{ports::WifiJoinError::None};
    std::string accepted_passphrase{};
    int8_t rssi_dbm{-60};
    uint32_t ip_v4{0xC0A80102};
    uint32_t ticked_at_ms{0};

   private:
    void leave(ports::WifiJoinError error) {
        state_.status = ports::WifiStatus::Disconnected;
        state_.join_error = error;
        state_.rssi_dbm = 0;
        state_.ip_v4 = 0;
    }

    ports::WifiState state_{};
    std::string passphrase_{};
};

class FeedTransport : public ports::FeedTransport {
   public:
    Status connect(const char* to_host, uint16_t to_port, const char* with_filter) override {
        lines_.clear();
        connected_ = false;
        connects++;
        host = to_host;
        port = to_port;
        filter = with_filter;
        error_ = refuse_with;
        if (error_ != ports::FeedError::None) return Status::Down;
        connecting_ = true;
        return Status::Ok;
    }

    void disconnect() override {
        lines_.clear();
        connecting_ = false;
        connected_ = false;
    }

    bool connected() const override { return connected_; }

    Status poll_line(char* out, size_t capacity, size_t& out_bytes) override {
        out_bytes = 0;
        if (lines_.empty()) return connecting_ || connected_ ? Status::WouldBlock : Status::Down;
        const std::string line = lines_.front();
        lines_.pop_front();
        if (line.size() > capacity) {
            error_ = ports::FeedError::LineTooLong;
            return Status::Full;
        }
        std::memcpy(out, line.data(), line.size());
        out_bytes = line.size();
        return Status::Ok;
    }

    Status send_keepalive() override {
        if (!connected_) return Status::Down;
        keepalives++;
        return Status::Ok;
    }

    ports::FeedError last_error() const override { return error_; }

    void accept() {
        connected_ = connecting_;
        connecting_ = false;
    }
    bool deliver(const std::string& line) {
        if (!connected_) return false;
        lines_.push_back(line);
        return true;
    }
    void drop(ports::FeedError why) {
        connecting_ = false;
        connected_ = false;
        error_ = why;
    }

    ports::FeedError refuse_with{ports::FeedError::None};
    std::string host{};
    uint16_t port{0};
    std::string filter{};
    int connects{0};
    int keepalives{0};

   private:
    std::deque<std::string> lines_{};
    ports::FeedError error_{ports::FeedError::None};
    bool connecting_{false};
    bool connected_{false};
};

class OtaTransport : public ports::OtaTransport {
   public:
    Status check_update(const ports::ImageVersion& running, ports::UpdateManifest& out) override {
        const Status status = answer();
        if (!is_ok(status)) return status;
        if (!offered || offered->version == running) return Status::NotFound;
        out = *offered;
        return Status::Ok;
    }

    Status fetch_not_tracked(uint32_t offset_bytes, ByteSpan out, size_t& out_bytes) override {
        return serve(not_tracked, offset_bytes, out, out_bytes);
    }

    Status download_chunk(const ports::UpdateManifest& manifest, uint32_t offset_bytes,
                          ByteSpan out, size_t& out_bytes) override {
        out_bytes = 0;
        if (!offered || manifest.version != offered->version) return Status::NotFound;
        return serve(image, offset_bytes, out, out_bytes);
    }

    Status fetch_metar(int32_t latitude_1e7, int32_t longitude_1e7,
                       ports::MetarReport& out) override {
        last_metar_latitude_1e7 = latitude_1e7;
        last_metar_longitude_1e7 = longitude_1e7;
        const Status status = answer();
        if (!is_ok(status)) return status;
        metar_fetches++;
        if (!metar) return Status::NotFound;
        out = *metar;
        return Status::Ok;
    }

    Status fetch_callsigns(const uint32_t* packed_ids, size_t id_count, ports::CallsignEntry* out,
                           size_t capacity, size_t& out_count) override {
        out_count = 0;
        const Status status = answer();
        if (!is_ok(status)) return status;
        callsign_fetches++;
        for (size_t i = 0; i < id_count && out_count < capacity; i++) {
            for (const ports::CallsignEntry& entry : callsigns) {
                if (entry.packed_id == packed_ids[i]) {
                    out[out_count++] = entry;
                    break;
                }
            }
        }
        return Status::Ok;
    }

    void offer(const ports::ImageVersion& version, const std::vector<uint8_t>& bytes) {
        image = bytes;
        ports::UpdateManifest manifest{};
        manifest.version = version;
        manifest.image_bytes = static_cast<uint32_t>(bytes.size());
        offered = manifest;
    }

    bool reachable{true};
    int polls_to_block{0};
    std::optional<ports::UpdateManifest> offered{};
    std::optional<ports::MetarReport> metar{};
    int32_t last_metar_latitude_1e7{0};
    int32_t last_metar_longitude_1e7{0};
    int metar_fetches{0};
    std::vector<ports::CallsignEntry> callsigns{};
    int callsign_fetches{0};
    std::vector<uint8_t> not_tracked{};
    std::vector<uint8_t> image{};

   private:
    Status answer() {
        if (!reachable) return Status::Down;
        if (polls_to_block == 0) return Status::Ok;
        polls_to_block--;
        return Status::WouldBlock;
    }

    Status serve(const std::vector<uint8_t>& body, uint32_t offset_bytes, ByteSpan out,
                 size_t& out_bytes) {
        out_bytes = 0;
        const Status status = answer();
        if (!is_ok(status)) return status;
        if (offset_bytes > body.size()) return Status::OutOfRange;
        out_bytes = std::min(out.size(), body.size() - offset_bytes);
        std::copy_n(body.begin() + offset_bytes, out_bytes, out.begin());
        return Status::Ok;
    }
};

}

#endif
