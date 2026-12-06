#ifndef SKYBLIP_PRODUCTS_COMMON_SETTINGS_STORE_H
#define SKYBLIP_PRODUCTS_COMMON_SETTINGS_STORE_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/util/cbor.h"
#include "core/util/result.h"

namespace skyblip::common {

class SettingsStore {
   public:
    virtual ~SettingsStore() = default;
    virtual void write_fields(cbor::Writer& writer, std::optional<uint16_t> paired_tag) const = 0;
    virtual void write_default_fields(cbor::Writer& writer) const = 0;
    virtual Status apply(const cbor::Reader& frame) = 0;
    virtual Status describe_changes(const cbor::Reader& frame, char* out, int capacity) const = 0;
    virtual bool asks_pilot(const cbor::Reader&) const { return true; }
    virtual bool keeps_aircraft() const { return false; }
    virtual std::optional<uint32_t> aircraft_revision() const { return std::nullopt; }
    virtual void write_aircraft_fields(cbor::Writer&, uint32_t) const {}
    virtual void restore_defaults() = 0;
    virtual uint8_t blob_version() const = 0;
    virtual Status adopt(const uint8_t* blob, size_t blob_bytes) = 0;
    virtual size_t to_blob(uint8_t* out, size_t capacity) const = 0;
};

}

#endif
