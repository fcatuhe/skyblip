#include "products/skyblip_bravo/transponders.h"

#include "products/skyblip_bravo/settings.h"
#include "protocols/adsl/packet.h"

namespace skyblip::bravo {

namespace {

constexpr uint8_t kFirstIdentification = 1;
constexpr uint8_t kLastIdentification = 4;
constexpr uint8_t kEmitterTypeShift = 3;

}

bool Transponders::hear(const adsb::Message& message, uint32_t now_ms) {
    Transponder* transponder = find(message.address);
    if (transponder == nullptr) {
        if (!message.address_verified) {
            unmatched_++;
            return false;
        }
        transponder = admit(message.address, now_ms);
    }
    transponder->heard_ms = now_ms;
    if (message.kind != adsb::Kind::AllCall && message.kind != adsb::Kind::Reply)
        transponder->extended_squitter = true;
    if (message.kind == adsb::Kind::Identification && message.type_code >= kFirstIdentification &&
        message.type_code <= kLastIdentification)
        transponder->emitter = static_cast<uint8_t>((message.type_code << kEmitterTypeShift) |
                                                    message.identification.category);
    if (message.kind == adsb::Kind::Reply && message.reply.pressure_altitude_valid)
        read_altitude(*transponder, message.reply.pressure_altitude_ft, now_ms);
    if (message.kind == adsb::Kind::AirbornePosition &&
        message.airborne_position.pressure_altitude_valid)
        read_altitude(*transponder, message.airborne_position.pressure_altitude_ft, now_ms);
    return true;
}

void Transponders::read_altitude(Transponder& transponder, int32_t pressure_altitude_ft,
                                 uint32_t now_ms) {
    transponder.altitude_ms = now_ms;
    transponder.pressure_altitude_ft = pressure_altitude_ft;
    transponder.altitude_heard = true;
}

void Transponders::age_out(uint32_t now_ms) {
    for (Transponder& transponder : transponders_)
        if (transponder.used && now_ms - transponder.heard_ms > kTransponderForgetMs)
            transponder = Transponder{};
}

bool Transponders::bearingless(const Transponder& transponder, uint32_t aircraft_address,
                               const traffic::TrafficTable& placed, uint32_t now_ms) {
    return aircraft_address != kAircraftAddressUnset && transponder.address != aircraft_address &&
           altitude_fresh(transponder, now_ms) &&
           now_ms - transponder.admitted_ms >= kBearinglessSettleMs &&
           placed.find(adsl::kAddressTableIcao, transponder.address) < 0;
}

int Transponders::count() const {
    int heard = 0;
    for (const Transponder& transponder : transponders_)
        if (transponder.used) heard++;
    return heard;
}

int Transponders::mode_s_only() const {
    int heard = 0;
    for (const Transponder& transponder : transponders_)
        if (transponder.used && !transponder.extended_squitter) heard++;
    return heard;
}

int Transponders::mode_s_only_with_altitude(uint32_t now_ms) const {
    int heard = 0;
    for (const Transponder& transponder : transponders_)
        if (!transponder.extended_squitter && altitude_fresh(transponder, now_ms)) heard++;
    return heard;
}

uint8_t Transponders::emitter(uint32_t address) const {
    const Transponder* transponder = find(address);
    return transponder != nullptr ? transponder->emitter : 0;
}

Transponders::Transponder* Transponders::find(uint32_t address) {
    for (Transponder& transponder : transponders_)
        if (transponder.used && transponder.address == address) return &transponder;
    return nullptr;
}

const Transponders::Transponder* Transponders::find(uint32_t address) const {
    for (const Transponder& transponder : transponders_)
        if (transponder.used && transponder.address == address) return &transponder;
    return nullptr;
}

Transponders::Transponder* Transponders::admit(uint32_t address, uint32_t now_ms) {
    Transponder* chosen = transponders_.data();
    for (Transponder& transponder : transponders_) {
        if (!transponder.used) {
            chosen = &transponder;
            break;
        }
        if (now_ms - transponder.heard_ms > now_ms - chosen->heard_ms) chosen = &transponder;
    }
    *chosen = Transponder{};
    chosen->used = true;
    chosen->address = address;
    chosen->admitted_ms = now_ms;
    return chosen;
}

}
