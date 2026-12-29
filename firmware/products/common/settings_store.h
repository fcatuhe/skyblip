#ifndef SKYBLIP_PRODUCTS_COMMON_SETTINGS_STORE_H
#define SKYBLIP_PRODUCTS_COMMON_SETTINGS_STORE_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/util/cbor.h"
#include "core/util/result.h"

namespace skyblip::common {

constexpr int kSettingsRecord = 0;
constexpr int kListRecord = 1;
constexpr int kMostRecords = 2;

class SettingsStore {
   public:
    virtual ~SettingsStore() = default;
    virtual void write_fields(cbor::Writer& writer, std::optional<uint16_t> paired_tag) const = 0;
    virtual void write_default_fields(cbor::Writer& writer) const = 0;
    virtual void write_later_fields(cbor::Writer&) const {}
    virtual Status apply(const cbor::Reader& frame) = 0;
    virtual Status describe_changes(const cbor::Reader& frame, char* out, int capacity) const = 0;
    virtual bool asks_pilot(const cbor::Reader&) const { return true; }
    virtual bool keeps_aircraft() const { return false; }
    virtual std::optional<uint32_t> aircraft_revision() const { return std::nullopt; }
    virtual void write_aircraft_fields(cbor::Writer&, uint32_t) const {}
    virtual bool config_fits(const cbor::Reader&, int) const { return true; }
    virtual void restore_defaults() {}
    virtual int record_count() const { return 1; }
    virtual bool needs(int) const { return false; }
    virtual uint8_t blob_version(int) const { return 0; }
    virtual Status adopt(int, const uint8_t*, size_t) { return Status::Unsupported; }
    virtual size_t to_blob(int, uint8_t*, size_t) const { return 0; }
};

}

#endif
