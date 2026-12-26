#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "core/store/sector.h"
#include "hardware/platform/host/clock.h"
#include "hardware/platform/host/random.h"
#include "ports/flash_region.h"
#include "ports/null.h"
#include "products/common/services/record_store.h"

namespace {

using namespace skyblip;

constexpr uint32_t kSectors = 3;
constexpr uint32_t kSlotsPerSector = store::kFlightsFloorHours * 3600u;
constexpr uint32_t kSectorBytes =
    store::kSectorHeaderBytes + kSlotsPerSector * common::kStoreRecordBytes;

bool always_open(runtime::Context&, uint32_t, uint32_t) { return true; }

class ConformFlash : public ports::FlashRegion {
   public:
    ConformFlash() : bytes_(static_cast<size_t>(kSectors) * kSectorBytes, 0xFF) {}

    bool ready() const override { return true; }
    uint32_t sector_bytes() const override { return kSectorBytes; }
    uint32_t sector_count() const override { return kSectors; }

    Status read(uint32_t offset, uint8_t* out, uint32_t bytes) override {
        if (offset + bytes > bytes_.size()) return Status::OutOfRange;
        std::memcpy(out, bytes_.data() + offset, bytes);
        return Status::Ok;
    }

    Status write(uint32_t offset, const uint8_t* data, uint32_t bytes) override {
        if (offset + bytes > bytes_.size()) return Status::OutOfRange;
        if (refuse_header && offset % kSectorBytes == 0 && bytes == store::kSectorHeaderBytes) {
            refuse_header = false;
            return Status::Down;
        }
        for (uint32_t i = 0; i < bytes; i++) bytes_[offset + i] &= data[i];
        return Status::Ok;
    }

    Status erase_sector(uint32_t index) override {
        if (index >= kSectors) return Status::OutOfRange;
        if (refuse_erase) {
            refuse_erase = false;
            return Status::Down;
        }
        std::memset(bytes_.data() + static_cast<size_t>(index) * kSectorBytes, 0xFF, kSectorBytes);
        return Status::Ok;
    }

    store::SectorHeader header_on_flash(uint32_t sector) const {
        store::SectorHeader header{};
        if (store::decode_sector_header(bytes_.data() + static_cast<size_t>(sector) * kSectorBytes,
                                        header) != Status::Ok)
            return store::SectorHeader{};
        return header;
    }

    bool refuse_erase{false};
    bool refuse_header{false};

   private:
    std::vector<uint8_t> bytes_;
};

const char* owner_name(store::SectorOwner owner) {
    switch (owner) {
        case store::SectorOwner::Flights: return "Flights";
        case store::SectorOwner::Diagnostics: return "Diagnostics";
        case store::SectorOwner::None: break;
    }
    return "None";
}

struct Rig {
    platform::host::Clock clock{};
    ports::KeylessIdentity identity{{}, 0};
    platform::host::Random random{};
    ports::NullRoles null{};
    ports::Roles roles;
    bus::Bus bus{};
    bus::State state{};
    diagnostics::Recorder recorder{};
    runtime::Context context{roles, bus, state, recorder};
    store::SectorSlots<kSectors> slots{};
    common::RecordPool pool{context, always_open, slots.table()};
    common::RecordStore flights{pool, store::SectorOwner::Flights};
    common::RecordStore diagnostics{pool, store::SectorOwner::Diagnostics};

    explicit Rig(ConformFlash& flash)
        : roles{clock,     null.rf,          null.link, null.display,         null.key_value,
                flash,     null.annunciator, null.dfu,  null.die_temperature, null.indicator,
                null.gnss, identity,         random} {
        roles.capabilities = ports::Capability::Storage | ports::Capability::Link;
        (void)flights.open();
        (void)diagnostics.open();
    }

    common::RecordStore& store(store::SectorOwner owner) {
        return owner == store::SectorOwner::Flights ? flights : diagnostics;
    }
};

struct Harness {
    ConformFlash flash{};
    std::unique_ptr<Rig> rig{std::make_unique<Rig>(flash)};
    bool open_flights{false};
    bool open_diagnostics{false};
    uint32_t next_sid{100};
    uint32_t boots{0};
    uint8_t sample_record[common::kStoreRecordBytes]{};

    Harness() { sample_record[0] = 1; }

    bool& is_open(store::SectorOwner owner) {
        return owner == store::SectorOwner::Flights ? open_flights : open_diagnostics;
    }

    void emit(const char* action, const char* ring_param) const {
        std::cout << '{';
        if (action != nullptr) {
            std::cout << "\"action\":\"" << action << "\",";
            if (ring_param != nullptr) {
                std::cout << "\"params\":[\"" << ring_param << "\"],";
            }
        }
        std::cout << "\"state\":{\"flashOwner\":[";
        for (uint32_t s = 0; s < kSectors; s++) {
            if (s > 0) std::cout << ',';
            std::cout << '"' << owner_name(flash.header_on_flash(s).owner) << '"';
        }
        std::cout << "],\"flashSeq\":[";
        for (uint32_t s = 0; s < kSectors; s++) {
            if (s > 0) std::cout << ',';
            std::cout << flash.header_on_flash(s).sequence;
        }
        std::cout << "],\"ramOwner\":[";
        for (uint32_t s = 0; s < kSectors; s++) {
            if (s > 0) std::cout << ',';
            std::cout << '"' << owner_name(rig->pool.allocator().owner_of(s)) << '"';
        }
        std::cout << "],\"spareErs\":{\"Flights\":"
                  << (rig->flights.spare_ready() ? "true" : "false")
                  << ",\"Diagnostics\":" << (rig->diagnostics.spare_ready() ? "true" : "false")
                  << "},\"open\":{\"Flights\":" << (open_flights ? "true" : "false")
                  << ",\"Diagnostics\":" << (open_diagnostics ? "true" : "false")
                  << "},\"seq\":" << rig->pool.allocator().sequence() << ",\"boots\":" << boots
                  << "}}\n";
    }

    void open_session(store::SectorOwner owner) {
        if (is_open(owner)) return;
        rig->store(owner).begin_session(next_sid++);
        is_open(owner) = true;
        emit("OpenSession", owner_name(owner));
    }

    void close_session(store::SectorOwner owner) {
        if (!is_open(owner)) return;
        rig->store(owner).end_session();
        is_open(owner) = false;
        emit("CloseSession", owner_name(owner));
    }

    void room_check() {
        if (!open_diagnostics) return;
        (void)rig->diagnostics.room_beyond_this_sector();
        emit("RoomCheck", nullptr);
    }

    void prepare_spare(store::SectorOwner owner, bool fail_erase) {
        if (!is_open(owner)) return;
        if (rig->store(owner).spare_ready()) return;
        uint32_t unused = 0;
        if (!rig->pool.allocator().next_spare(owner, unused)) return;
        flash.refuse_erase = fail_erase;
        rig->store(owner).prepare_spare(0);
        flash.refuse_erase = false;
        emit("PrepareSpare", owner_name(owner));
    }

    void claim_sector(store::SectorOwner owner, bool fail_erase, bool fail_header) {
        if (!is_open(owner)) return;
        common::RecordStore& target = rig->store(owner);
        if (target.slots_left() > 0) {
            uint8_t batch[common::kMaxRunSlots * common::kStoreRecordBytes]{};
            for (uint32_t i = 0; i < common::kMaxRunSlots; i++)
                std::memcpy(batch + i * common::kStoreRecordBytes, sample_record,
                            common::kStoreRecordBytes);
            while (target.slots_left() > 0) {
                const uint32_t run = target.run_slots();
                if (target.append(batch, run, 0) != common::Append::Ok) break;
            }
        }
        flash.refuse_erase = fail_erase;
        flash.refuse_header = fail_header;
        (void)target.append(sample_record, 0);
        flash.refuse_erase = false;
        flash.refuse_header = false;
        emit("ClaimSector", owner_name(owner));
    }

    void power_loss() {
        boots++;
        open_flights = false;
        open_diagnostics = false;
        rig = std::make_unique<Rig>(flash);
        emit("PowerLoss", nullptr);
    }
};

void run_scripted() {
    Harness h;
    h.emit(nullptr, nullptr);
    h.open_session(store::SectorOwner::Flights);
    h.claim_sector(store::SectorOwner::Flights, false, false);
    h.prepare_spare(store::SectorOwner::Flights, false);
    h.close_session(store::SectorOwner::Flights);
    h.open_session(store::SectorOwner::Diagnostics);
    h.claim_sector(store::SectorOwner::Diagnostics, false, false);
    h.claim_sector(store::SectorOwner::Diagnostics, false, false);
    h.room_check();
    h.prepare_spare(store::SectorOwner::Diagnostics, true);
    h.claim_sector(store::SectorOwner::Diagnostics, true, false);
    h.claim_sector(store::SectorOwner::Diagnostics, false, true);
    h.power_loss();
    h.open_session(store::SectorOwner::Diagnostics);
    h.claim_sector(store::SectorOwner::Diagnostics, false, false);
    h.room_check();
    h.close_session(store::SectorOwner::Diagnostics);
}

void run_random(uint32_t seed, int steps) {
    Harness h;
    uint32_t state = seed;
    h.emit(nullptr, nullptr);
    auto next_u32 = [&] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };

    for (int i = 0; i < steps; i++) {
        const store::SectorOwner owner =
            (next_u32() % 2u) == 0u ? store::SectorOwner::Flights : store::SectorOwner::Diagnostics;
        const uint32_t op = next_u32() % 10u;
        if (op == 0u) {
            h.power_loss();
        } else if (op <= 2u) {
            if (h.is_open(owner))
                h.close_session(owner);
            else
                h.open_session(owner);
        } else if (op == 3u) {
            h.room_check();
        } else if (op <= 5u) {
            h.prepare_spare(owner, (next_u32() % 3u) == 0u);
        } else {
            const uint32_t fault = next_u32() % 6u;
            h.claim_sector(owner, fault == 0u, fault == 1u);
        }
    }
}

}

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "scripted";
    if (mode == "scripted") {
        run_scripted();
    } else if (mode == "random") {
        const uint32_t seed = argc > 2 ? static_cast<uint32_t>(std::stoul(argv[2])) : 1u;
        const int steps = argc > 3 ? std::stoi(argv[3]) : 80;
        run_random(seed, steps);
    } else {
        return 2;
    }
    return 0;
}
