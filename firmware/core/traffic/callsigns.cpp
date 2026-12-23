#include "core/traffic/callsigns.h"

namespace skyblip::traffic {

void CallsignTable::learn(uint8_t address_mapping_table, uint32_t address, const char* callsign,
                          uint32_t now_s) {
    if (callsign == nullptr || callsign[0] == 0) return;
    int index = find_slot(address_mapping_table, address);
    if (index < 0) index = oldest_slot(now_s);
    if (index < 0) return;

    Entry& entry = slots_[static_cast<size_t>(index)];
    entry.used = true;
    entry.address = address;
    entry.address_mapping_table = address_mapping_table;
    entry.heard_s = now_s;
    int count = 0;
    while (count < kTextBytes - 1 && callsign[count] != 0) {
        entry.text[count] = callsign[count];
        count++;
    }
    entry.text[count] = 0;
}

const char* CallsignTable::find(uint8_t address_mapping_table, uint32_t address) const {
    const int index = find_slot(address_mapping_table, address);
    if (index < 0) return nullptr;
    return slots_[static_cast<size_t>(index)].text;
}

uint32_t CallsignTable::heard_s(uint8_t address_mapping_table, uint32_t address) const {
    const int index = find_slot(address_mapping_table, address);
    return index < 0 ? 0 : slots_[static_cast<size_t>(index)].heard_s;
}

void CallsignTable::age_out(uint32_t now_s, uint32_t forget_s) {
    for (Entry& entry : slots_) {
        if (!entry.used) continue;
        if (age_s(entry.heard_s, now_s) <= forget_s) continue;
        entry = Entry{};
    }
}

int CallsignTable::find_slot(uint8_t address_mapping_table, uint32_t address) const {
    for (int i = 0; i < kMaxCallsigns; i++) {
        const Entry& entry = slots_[static_cast<size_t>(i)];
        if (entry.used && entry.address == address &&
            entry.address_mapping_table == address_mapping_table)
            return i;
    }
    return -1;
}

int CallsignTable::oldest_slot(uint32_t now_s) const {
    int victim = -1;
    uint32_t victim_age = 0;
    for (int i = 0; i < kMaxCallsigns; i++) {
        const Entry& entry = slots_[static_cast<size_t>(i)];
        if (!entry.used) return i;
        const uint32_t entry_age = age_s(entry.heard_s, now_s);
        if (victim < 0 || entry_age > victim_age) {
            victim = i;
            victim_age = entry_age;
        }
    }
    return victim;
}

}
