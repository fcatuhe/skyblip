#include "protocols/adsl_edge/callsign_uplink.h"

#include <cstring>

#include "protocols/common/crc.h"
#include "protocols/common/xxtea.h"

namespace skyblip::adsl_edge {

using wire::Status;

namespace {

constexpr uint8_t kReservedBits = 0xC0;
constexpr uint8_t kSubheaderTag =
    static_cast<uint8_t>((kTelemetryTypeInformation << 6) | kInformationTypeCallsignUplink);

bool valid_character(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
}

int clean_callsign(const char* raw, char out[kCallsignUplinkTextBytes + 1]) {
    int count = 0;
    while (count < kCallsignUplinkTextBytes && raw[count] != '\0') {
        if (!valid_character(raw[count])) return 0;
        out[count] = raw[count];
        count++;
    }
    if (count == 0) return 0;
    for (int i = count; i < kCallsignUplinkTextBytes; i++) {
        if (raw[i] != '\0') return 0;
        out[i] = '\0';
    }
    out[kCallsignUplinkTextBytes] = '\0';
    return count;
}

void scramble(uint8_t* data, int bytes, bool forward) {
    uint32_t words[(adsl::kUplinkHeaderBytes +
                    callsign_uplink_payload_bytes(kCallsignUplinkMaxTargets)) /
                   4];
    const uint32_t count = static_cast<uint32_t>(bytes / 4);
    std::memcpy(words, data, static_cast<size_t>(bytes));
    if (forward)
        wire::xxtea_encrypt(words, count, wire::kXxteaZeroKey, 6);
    else
        wire::xxtea_decrypt(words, count, wire::kXxteaZeroKey, 6);
    std::memcpy(data, words, static_cast<size_t>(bytes));
}

void codeword_of(const uint8_t* covered, int covered_bytes, const uint8_t* parity,
                 uint8_t* codeword) {
    const int pad = adsl::ReedSolomon255::kDataBytes - covered_bytes;
    std::memset(codeword, 0, static_cast<size_t>(pad));
    std::memcpy(codeword + pad, covered, static_cast<size_t>(covered_bytes));
    std::memcpy(codeword + adsl::ReedSolomon255::kDataBytes, parity,
                adsl::ReedSolomon255::kParityBytes);
}

}

Status CallsignUplink::encode(uint32_t sender_address, uint8_t sender_table,
                              const CallsignRecord* records, int count, uint8_t* packet) const {
    if (count <= 0 || count > kCallsignUplinkMaxTargets) return Status::Full;
    const int payload_bytes = callsign_uplink_payload_bytes(count);
    const int data_bytes = adsl::kUplinkHeaderBytes + payload_bytes;
    const int covered_bytes = 1 + data_bytes;

    uint8_t covered[adsl::ReedSolomon255::kDataBytes] = {0};
    covered[0] =
        static_cast<uint8_t>(adsl::Packet::kProtocolVersionIssue2 | adsl::Packet::kErrorControlFec);
    adsl::Packet header{};
    header.reset(kPayloadTypeOgnDiagnostics);
    header.set_address(sender_address);
    header.set_address_mapping_table(sender_table);
    std::memcpy(covered + 1, header.payload, adsl::kUplinkHeaderBytes);

    uint8_t* subheader = covered + 1 + adsl::kUplinkHeaderBytes;
    subheader[0] = kSubheaderTag;
    subheader[1] = static_cast<uint8_t>(count);
    subheader[2] = 0;

    for (int i = 0; i < count; i++) {
        char cleaned[kCallsignUplinkTextBytes + 1]{};
        if (records[i].address == 0 || clean_callsign(records[i].callsign, cleaned) == 0)
            return Status::Invalid;
        adsl::Packet identity{};
        identity.reset(adsl::Packet::kPayloadTypePosition);
        identity.set_address(records[i].address);
        identity.set_address_mapping_table(records[i].address_mapping_table);
        uint8_t* slot = subheader + kCallsignUplinkSubheaderBytes +
                        static_cast<size_t>(i) * kCallsignUplinkRecordBytes;
        std::memcpy(slot, identity.payload + 1, 4);
        slot[3] = static_cast<uint8_t>(slot[3] & ~kReservedBits);
        std::memcpy(slot + 4, cleaned, kCallsignUplinkTextBytes);
    }
    scramble(covered + 1, data_bytes, true);

    uint8_t codeword[adsl::ReedSolomon255::kCodewordBytes];
    const uint8_t no_parity[adsl::ReedSolomon255::kParityBytes] = {0};
    codeword_of(covered, covered_bytes, no_parity, codeword);
    reed_solomon_.encode(codeword, codeword + adsl::ReedSolomon255::kDataBytes);

    packet[0] = static_cast<uint8_t>(callsign_uplink_length(count, adsl::ErrorControl::Fec));
    std::memcpy(packet + 1, covered, static_cast<size_t>(covered_bytes));
    std::memcpy(packet + 1 + covered_bytes, codeword + adsl::ReedSolomon255::kDataBytes,
                adsl::ReedSolomon255::kParityBytes);
    return Status::Ok;
}

Status CallsignUplink::decode(const uint8_t* packet, size_t bytes, CallsignRecord* records,
                              int capacity, CallsignUplinkStatistics& statistics) const {
    statistics = CallsignUplinkStatistics{};
    if (bytes < 1) return Status::Invalid;
    const int length = packet[0];
    const adsl::UplinkLayout layout = callsign_uplink_layout(length);
    if (layout.records < 0 || static_cast<size_t>(length) + 1 > bytes) return Status::Invalid;
    const int count = layout.records;
    const int covered_bytes = length - adsl::uplink_parity_bytes(layout.mode);

    uint8_t covered[adsl::ReedSolomon255::kDataBytes];
    const int corrected = correct(packet + 1, covered_bytes, layout.mode, covered);
    if (corrected < 0) return Status::Crc;
    statistics.corrected = corrected;

    const uint8_t header = covered[0];
    const bool fec_named = (header & adsl::Packet::kErrorControlFec) != 0;
    if (fec_named != (layout.mode == adsl::ErrorControl::Fec)) return Status::Invalid;
    if ((header & adsl::Packet::kProtocolVersionMask) > adsl::Packet::kMaxProtocolVersion)
        return Status::Unsupported;
    const uint8_t key_index = static_cast<uint8_t>((header >> adsl::Packet::kKeyIndexShift) &
                                                   adsl::Packet::kKeyIndexMask);
    if (key_index != adsl::Packet::kKeyScrambled && key_index != adsl::Packet::kKeyClear)
        return Status::Unsupported;
    const int data_bytes = covered_bytes - 1;
    if (key_index == adsl::Packet::kKeyScrambled) scramble(covered + 1, data_bytes, false);
    if (covered[1] != kPayloadTypeOgnDiagnostics) return Status::Unsupported;

    const uint8_t* subheader = covered + 1 + adsl::kUplinkHeaderBytes;
    if (subheader[0] != kSubheaderTag || subheader[1] != static_cast<uint8_t>(count) ||
        subheader[2] != 0)
        return Status::Unsupported;

    int kept = 0;
    for (int i = 0; i < count && kept < capacity; i++) {
        const uint8_t* slot = subheader + kCallsignUplinkSubheaderBytes +
                              static_cast<size_t>(i) * kCallsignUplinkRecordBytes;
        adsl::Packet identity{};
        identity.reset(adsl::Packet::kPayloadTypePosition);
        std::memcpy(identity.payload + 1, slot, 4);
        identity.payload[4] = static_cast<uint8_t>(identity.payload[4] & ~kReservedBits);

        char text[kCallsignUplinkTextBytes + 1]{};
        std::memcpy(text, slot + 4, kCallsignUplinkTextBytes);
        CallsignRecord record{};
        record.address = identity.address();
        record.address_mapping_table = identity.address_mapping_table();
        if (record.address == 0 || clean_callsign(text, record.callsign) == 0) {
            statistics.rejected++;
            continue;
        }
        records[kept++] = record;
    }
    statistics.targets = kept;
    return Status::Ok;
}

int CallsignUplink::correct(const uint8_t* sent, int covered_bytes, adsl::ErrorControl mode,
                            uint8_t* covered) const {
    if (mode == adsl::ErrorControl::Crc) {
        const size_t checked = static_cast<size_t>(covered_bytes) + adsl::kUplinkCrcBytes;
        if (wire::crc24_check(sent, checked) != 0) return -1;
        std::memcpy(covered, sent, static_cast<size_t>(covered_bytes));
        return 0;
    }
    const int pad = adsl::ReedSolomon255::kDataBytes - covered_bytes;
    uint8_t codeword[adsl::ReedSolomon255::kCodewordBytes];
    codeword_of(sent, covered_bytes, sent + covered_bytes, codeword);
    const int corrected = reed_solomon_.decode(codeword);
    if (corrected < 0) return -1;
    for (int i = 0; i < pad; i++)
        if (codeword[i] != 0) return -1;
    std::memcpy(covered, codeword + pad, static_cast<size_t>(covered_bytes));
    return corrected;
}

}
