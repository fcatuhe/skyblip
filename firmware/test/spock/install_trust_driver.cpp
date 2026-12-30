#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "core/comms/install_trust.h"
#include "core/comms/trusted_browsers.h"
#include "core/util/crc32.h"
#include "driver.h"
#include "ports/dfu.h"

using namespace skyblip;
using namespace skyblip::comms;
using namespace skyblip::spock_driver;

namespace {

crypto::Ed25519::PublicKey key_numbered(uint8_t number) {
    crypto::Ed25519::PublicKey key{};
    key.fill(number);
    return key;
}

BrowserId id_numbered(uint8_t number) {
    BrowserId id{};
    id.fill(number);
    return id;
}

const char* key_name_of(const crypto::Ed25519::PublicKey& key) {
    if (key == key_numbered(1)) return "K1";
    if (key == key_numbered(2)) return "K2";
    if (key == key_numbered(3)) return "K3";
    if (key == key_numbered(9)) return "InstallKey";
    return "Filler";
}

void put_uint16(std::vector<uint8_t>& out, size_t at, uint16_t value) {
    out[at] = static_cast<uint8_t>(value);
    out[at + 1] = static_cast<uint8_t>(value >> 8);
}

void put_uint32(std::vector<uint8_t>& out, size_t at, uint32_t value) {
    for (int i = 0; i < 4; i++)
        out[at + static_cast<size_t>(i)] = static_cast<uint8_t>(value >> (8 * i));
}

std::vector<uint8_t> install_record(uint8_t key_byte) {
    std::vector<uint8_t> record(kInstallTrustRecordBytes, 0);
    std::memcpy(record.data(), kInstallTrustMagic, kInstallTrustMagicBytes);
    const crypto::Ed25519::PublicKey key = key_numbered(key_byte);
    std::memcpy(record.data() + kInstallTrustMagicBytes, key.data(), key.size());
    const char label[] = "Briefing";
    const size_t label_len = std::strlen(label);
    record[kInstallTrustMagicBytes + key.size()] = static_cast<uint8_t>(label_len);
    std::memcpy(record.data() + kInstallTrustMagicBytes + key.size() + 1, label, label_len);
    const uint32_t crc = crc32(record.data(), kInstallTrustRecordBytes - kInstallTrustCrcBytes);
    put_uint32(record, kInstallTrustRecordBytes - kInstallTrustCrcBytes, crc);
    return record;
}

std::vector<uint8_t> slot_with_install_record(uint8_t key_byte) {
    constexpr uint32_t kHeaderBytes = 32;
    constexpr uint32_t kImageBytes = 400;
    constexpr uint32_t kProtectedTlvBytes = 4;
    constexpr uint32_t kUnprotectedTlvBytes = 4;
    constexpr uint32_t kSlotBytes = 0x10000;
    constexpr uint32_t kPageOffset = 4096;

    std::vector<uint8_t> slot(kSlotBytes, 0xFF);
    put_uint32(slot, 0, 0x96f3b83d);
    put_uint16(slot, 8, kHeaderBytes);
    put_uint16(slot, 10, kProtectedTlvBytes);
    put_uint32(slot, 12, kImageBytes);
    const size_t protected_at = kHeaderBytes + kImageBytes;
    put_uint16(slot, protected_at, 0x6908);
    put_uint16(slot, protected_at + 2, kProtectedTlvBytes);
    const size_t unprotected_at = protected_at + kProtectedTlvBytes;
    put_uint16(slot, unprotected_at, 0x6907);
    put_uint16(slot, unprotected_at + 2, kUnprotectedTlvBytes);
    const std::vector<uint8_t> record = install_record(key_byte);
    std::memcpy(slot.data() + kPageOffset, record.data(), record.size());
    return slot;
}

uint8_t key_byte_of(const std::string& name) {
    if (name == "K1") return 1;
    if (name == "K2") return 2;
    if (name == "K3") return 3;
    return 9;
}

struct MemoryDfu : ports::Dfu {
    std::vector<uint8_t> running_slot;
    bool page_erase_fails{false};
    int page_erases{0};

    void trigger() override {}

    uint32_t running_slot_bytes() override { return static_cast<uint32_t>(running_slot.size()); }

    bool read_running_slot(uint32_t offset, uint8_t* out, size_t bytes) override {
        if (offset > running_slot.size() || bytes > running_slot.size() - offset) return false;
        std::memcpy(out, running_slot.data() + offset, bytes);
        return true;
    }

    bool erase_running_slot_page(uint32_t offset) override {
        if (page_erase_fails || offset % kInstallTrustPageBytes != 0 ||
            offset + kInstallTrustPageBytes > running_slot.size())
            return false;
        std::fill_n(running_slot.begin() + static_cast<ptrdiff_t>(offset), kInstallTrustPageBytes,
                    uint8_t{0xFF});
        page_erases++;
        return true;
    }
};

struct Rig {
    MemoryDfu dfu;
    TrustedBrowsers browsers;
    InstallTrust trust;
    int steps{0};
    uint8_t next_filler{20};
    bool blob_ok{true};

    Rig() { dfu.running_slot = slot_with_install_record(9); }

    bool page_present() const {
        return dfu.running_slot.size() > 4096 && dfu.running_slot[4096] != 0xFF;
    }
};

void print_state(const Rig& rig) {
    std::printf("{\"steps\":%d,\"entries\":[", rig.steps);
    for (int i = 0; i < rig.browsers.count(); i++) {
        if (i > 0) std::printf(",");
        std::printf("\"%s\"", key_name_of(rig.browsers.at(i).key));
    }
    std::printf("],\"page_present\":%s,\"erase_due\":%s,\"page_erases\":%d,\"blob_ok\":%s}",
                rig.page_present() ? "true" : "false", rig.trust.erase_due() ? "true" : "false",
                rig.dfu.page_erases, rig.blob_ok ? "true" : "false");
}

}

int main() {
    std::optional<Rig> rig_opt{};
    rig_opt.emplace();

    return run([&] { rig_opt.emplace(); },
               [&](const std::string& action, const std::vector<std::string>& args) {
                   Rig& rig = *rig_opt;
                   rig.steps++;
                   if (action == "store") {
                       const uint8_t key = key_byte_of(args.empty() ? "" : args[0]);
                       rig.browsers.store(key_numbered(key), "Browser");
                   } else if (action == "fill_to_capacity") {
                       while (rig.browsers.count() < TrustedBrowsers::kCapacity)
                           rig.browsers.store(key_numbered(rig.next_filler++), "Filler");
                   } else if (action == "store_filler") {
                       rig.browsers.store(key_numbered(rig.next_filler++), "Filler");
                   } else if (action == "forget") {
                       const uint8_t key = key_byte_of(args.empty() ? "" : args[0]);
                       (void)rig.browsers.forget(id_numbered(key));
                   } else if (action == "adopt_install") {
                       (void)rig.trust.adopt(rig.dfu, rig.browsers);
                   } else if (action == "mark_landed") {
                       rig.trust.landed();
                   } else if (action == "erase_ok") {
                       rig.dfu.page_erase_fails = false;
                       (void)rig.trust.erase(rig.dfu);
                   } else if (action == "erase_fail") {
                       rig.dfu.page_erase_fails = true;
                       (void)rig.trust.erase(rig.dfu);
                       rig.dfu.page_erase_fails = false;
                   } else if (action == "reboot") {
                       rig.trust = InstallTrust{};
                   } else if (action == "roundtrip_blob") {
                       uint8_t blob[TrustedBrowsers::kBlobBytes]{};
                       const size_t written = rig.browsers.to_blob(blob, sizeof(blob));
                       TrustedBrowsers restored;
                       const bool adopted = restored.adopt(blob, written);
                       bool matches = adopted && restored.count() == rig.browsers.count();
                       for (int i = 0; i < rig.browsers.count() && matches; i++)
                           matches = restored.at(i).key == rig.browsers.at(i).key;
                       blob[10] ^= 1;
                       TrustedBrowsers corrupted = restored;
                       const bool rejected =
                           !corrupted.adopt(blob, written) && corrupted.count() == restored.count();
                       rig.blob_ok = matches && rejected;
                   }
               },
               [&] { print_state(*rig_opt); });
}
