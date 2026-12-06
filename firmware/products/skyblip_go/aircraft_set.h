#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_AIRCRAFT_SET_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_AIRCRAFT_SET_H

#include <cstdint>
#include <optional>

#include "core/util/cbor.h"
#include "core/util/result.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

enum class SetKind : uint8_t { Settings, Legacy, Aircraft, Mixed };

SetKind set_kind(const cbor::Reader& frame);

enum class AircraftOperation : uint8_t { EditInUse, Edit, Add, AddAndUse, Use, Delete };

struct AircraftSet {
    AircraftOperation operation{AircraftOperation::EditInUse};
    int index{0};
    std::optional<uint32_t> revision{};
};

Status read_aircraft_set(const cbor::Reader& frame, AircraftSet& out);

Status apply_aircraft_set(Settings& settings, const cbor::Reader& frame, const Heard& heard);

struct AircraftChange {
    AircraftOperation operation{AircraftOperation::EditInUse};
    Aircraft aircraft{};
    std::optional<Aircraft> next_in_use{};
};

std::optional<AircraftChange> aircraft_change(const Settings& from, const cbor::Reader& frame);

}

#endif
