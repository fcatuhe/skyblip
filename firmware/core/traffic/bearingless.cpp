#include "core/traffic/bearingless.h"

#include <algorithm>

#include "core/flight/extrapolate.h"
#include "core/settings/address.h"
#include "protocols/adsl/packet.h"

namespace skyblip::traffic {

namespace {

bool newer(uint32_t at_s, uint32_t than_s) { return static_cast<int32_t>(at_s - than_s) > 0; }

bool expired(uint32_t at_s, uint32_t now_s) {
    return age_s(at_s, now_s) > BearinglessTable::kBearinglessForgetS;
}

int32_t apart_m(int32_t up_m) { return up_m < 0 ? -up_m : up_m; }

bool outranks(const BearinglessRow& row, uint32_t at_s, const BearinglessRow& other,
              uint32_t other_at_s) {
    if (apart_m(row.up_m) != apart_m(other.up_m)) return apart_m(row.up_m) < apart_m(other.up_m);
    if (at_s != other_at_s) return newer(at_s, other_at_s);
    return row.address < other.address;
}

bool relative_m(const model::Ownship& own, const Bearingless& heard, int32_t& up_m) {
    model::AircraftObservation observation{};
    observation.pressure_altitude_valid = true;
    observation.pressure_altitude_ft = heard.pressure_altitude_ft;
    return flight::pressure_relative_altitude_m(own, observation, up_m);
}

}

void BearinglessTable::set_aircraft_address(uint32_t address) {
    aircraft_address_ = address & settings::kAddressMask;
    if (Bearingless* own = find(aircraft_address_)) *own = Bearingless{};
}

void BearinglessTable::update(uint32_t address, int32_t pressure_altitude_ft, uint32_t at_s,
                              uint32_t now_s) {
    address &= settings::kAddressMask;
    if (address == 0 || address == aircraft_address_ || expired(at_s, now_s)) return;
    const Bearingless heard{address, pressure_altitude_ft, at_s, true};
    Bearingless* slot = find(address);
    if (slot && newer(slot->at_s, at_s)) return;
    if (!slot) slot = room_for(heard, now_s);
    if (slot) *slot = heard;
}

void BearinglessTable::age_out(uint32_t now_s) {
    for (Bearingless& slot : slots_)
        if (slot.used && expired(slot.at_s, now_s)) slot = Bearingless{};
}

int BearinglessTable::count() const {
    int used = 0;
    for (const Bearingless& slot : slots_)
        if (slot.used) used++;
    return used;
}

Bearingless* BearinglessTable::find(uint32_t address) {
    for (Bearingless& slot : slots_)
        if (slot.used && slot.address == address) return &slot;
    return nullptr;
}

Bearingless* BearinglessTable::room_for(const Bearingless& heard, uint32_t now_s) {
    Bearingless* leaving = slots_.data();
    for (Bearingless& slot : slots_) {
        if (!slot.used || expired(slot.at_s, now_s)) return &slot;
        if (yields(slot, *leaving)) leaving = &slot;
    }
    return yields(heard, *leaving) ? nullptr : leaving;
}

bool BearinglessTable::yields(const Bearingless& heard, const Bearingless& other) const {
    int32_t heard_up_m = 0;
    int32_t other_up_m = 0;
    if (relative_m(own_, heard, heard_up_m) && relative_m(own_, other, other_up_m) &&
        apart_m(heard_up_m) != apart_m(other_up_m))
        return apart_m(heard_up_m) > apart_m(other_up_m);
    return newer(other.at_s, heard.at_s);
}

BearinglessRanking rank_bearingless(const BearinglessTable& table, const TrafficTable& placed,
                                    const CallsignTable& callsigns, const model::Ownship& own,
                                    BearinglessRow* out, int capacity) {
    BearinglessRanking ranking{};
    capacity = std::min(capacity, BearinglessTable::kMaxBearingless);
    uint32_t at_s[BearinglessTable::kMaxBearingless] = {};
    for (int i = 0; i < BearinglessTable::kMaxBearingless; i++) {
        const Bearingless& heard = *table.at(i);
        BearinglessRow row{heard.address, 0, nullptr};
        if (!heard.used || placed.find(adsl::kAddressTableIcao, heard.address) >= 0 ||
            !relative_m(own, heard, row.up_m) || apart_m(row.up_m) > kBearinglessAltitudeM)
            continue;
        row.callsign = callsigns.find(adsl::kAddressTableIcao, heard.address);
        ranking.more++;
        int position = ranking.shown;
        while (position > 0 && outranks(row, heard.at_s, out[position - 1], at_s[position - 1]))
            position--;
        if (position >= capacity) continue;
        const int last = ranking.shown < capacity ? ranking.shown : capacity - 1;
        for (int j = last; j > position; j--) {
            out[j] = out[j - 1];
            at_s[j] = at_s[j - 1];
        }
        out[position] = row;
        at_s[position] = heard.at_s;
        if (ranking.shown < capacity) ranking.shown++;
    }
    ranking.more -= ranking.shown;
    return ranking;
}

}
