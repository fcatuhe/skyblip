#ifndef SKYBLIP_PORTS_STATION_NETWORK_H
#define SKYBLIP_PORTS_STATION_NETWORK_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "core/util/span.h"
#include "ports/dfu.h"

namespace skyblip::ports {

enum class WifiStatus : uint8_t { Disconnected = 0, Connecting = 1, Connected = 2 };

enum class WifiJoinError : uint8_t {
    None = 0,
    Failed = 1,
    WrongPassword = 2,
    TimedOut = 3,
    NotFound = 4,
    NoAddress = 5,
};

struct WifiState {
    static constexpr size_t kSsidBytes = 32;

    WifiStatus status{WifiStatus::Disconnected};
    WifiJoinError join_error{WifiJoinError::None};
    int8_t rssi_dbm{0};
    uint32_t ip_v4{0};
    char ssid[kSsidBytes + 1]{};
};

class WifiLink {
   public:
    static constexpr size_t kPassphraseBytes = 64;

    virtual ~WifiLink() = default;

    virtual Status configure(const char* ssid, const char* passphrase) = 0;
    virtual WifiState state() const = 0;
    virtual void tick(uint32_t now_ms) = 0;
};

enum class FeedError : uint8_t {
    None = 0,
    NoNetwork = 1,
    NameNotResolved = 2,
    ConnectionRefused = 3,
    TimedOut = 4,
    ClosedByServer = 5,
    RequestRejected = 6,
    LineTooLong = 7,
};

class FeedTransport {
   public:
    virtual ~FeedTransport() = default;

    virtual Status connect(const char* host, uint16_t port, const char* filter) = 0;
    virtual void disconnect() = 0;
    virtual bool connected() const = 0;
    virtual Status poll_line(char* out, size_t capacity, size_t& out_bytes) = 0;
    virtual Status send_keepalive() = 0;
    virtual FeedError last_error() const = 0;
};

struct UpdateManifest {
    static constexpr size_t kDigestBytes = 32;

    ImageVersion version{};
    uint32_t image_bytes{0};
    std::array<uint8_t, kDigestBytes> image_sha256{};
};

struct MetarReport {
    static constexpr size_t kIcaoBytes = 4;

    char icao[kIcaoBytes + 1]{};
    uint16_t distance_km{0};
    uint32_t observed_utc_s{0};
    uint16_t qnh_hpa{0};
};

struct CallsignEntry {
    static constexpr size_t kTextBytes = 8;

    uint32_t packed_id{0};
    char callsign[kTextBytes + 1]{};
};

class OtaTransport {
   public:
    virtual ~OtaTransport() = default;

    virtual Status check_update(const ImageVersion& running, UpdateManifest& out) = 0;
    virtual Status fetch_not_tracked(uint32_t offset_bytes, ByteSpan out, size_t& out_bytes) = 0;
    virtual Status download_chunk(const UpdateManifest& manifest, uint32_t offset_bytes,
                                  ByteSpan out, size_t& out_bytes) = 0;
    virtual Status fetch_metar(int32_t latitude_1e7, int32_t longitude_1e7, MetarReport& out) = 0;
    virtual Status fetch_callsigns(const uint32_t* packed_ids, size_t id_count, CallsignEntry* out,
                                   size_t capacity, size_t& out_count) = 0;
};

}

#endif
