#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/identity/key_slots.h"
#include "driver.h"

using namespace skyblip::identity;
using namespace skyblip::spock_driver;

namespace {

constexpr DeviceId kDevice{0x8F, 0x3A, 0x1C, 0x2E, 0x9B, 0x7D, 0x4F, 0x60};

struct FlashMem : KeySlots::Memory {
    KeySlots::Words words{};
    int next_key{1};
    int writes_before_cut{-1};
    std::map<skyblip::crypto::Ed25519::Seed, int> key_ids;

    FlashMem() { words.fill(KeySlots::kErasedWord); }

    bool read(KeySlots::Words& out) const override {
        out = words;
        return true;
    }

    void write(int word, uint32_t value) override {
        if (writes_before_cut == 0) return;
        if (writes_before_cut > 0) writes_before_cut--;
        words[word] &= value;
    }

    bool draw(KeySlots::Material& out) override {
        const int id = next_key++;
        for (size_t i = 0; i < out.size(); i++)
            out[i] = static_cast<uint8_t>((id * 37 + i * 13 + 5) & 0xFF);
        key_ids[KeySlots::seed_of(out)] = id;
        return true;
    }

    int seed_id(const skyblip::crypto::Ed25519::Seed& seed) const {
        const auto it = key_ids.find(seed);
        return it == key_ids.end() ? -1 : it->second;
    }
};

void print_state(const FlashMem& mem, std::optional<int> prov_slot) {
    std::printf("{\"slots\":[");
    for (int i = 0; i < KeySlots::kSlots; i++) {
        if (i > 0) std::printf(",");
        std::printf("[%d,", i);
        const KeySlots::Fill fill = KeySlots::fill(mem.words, i, kDevice);
        if (fill == KeySlots::Fill::Blank) {
            std::printf("\"Blank\"");
        } else if (fill == KeySlots::Fill::Torn) {
            std::printf("\"Torn\"");
        } else {
            FlashMem one;
            for (int w = 0; w < KeySlots::kWordsPerSlot; w++)
                one.words[w] = mem.words[i * KeySlots::kWordsPerSlot + w];
            const std::optional<skyblip::crypto::Ed25519::Seed> seed = KeySlots::seed(one, kDevice);
            const int kid = seed ? mem.seed_id(*seed) : -1;
            std::printf("{\"Complete\":%d}", kid);
        }
        std::printf("]");
    }
    std::printf("],\"next_key\":%d", mem.next_key);
    const std::optional<skyblip::crypto::Ed25519::Seed> current = KeySlots::seed(mem, kDevice);
    if (current)
        std::printf(",\"last_seed_key\":{\"Some\":%d}", mem.seed_id(*current));
    else
        std::printf(",\"last_seed_key\":\"None\"");
    if (prov_slot)
        std::printf(",\"last_provision_slot\":{\"Some\":%d}", *prov_slot);
    else
        std::printf(",\"last_provision_slot\":\"None\"");
    std::printf("}");
}

}

int main() {
    FlashMem mem;
    std::optional<int> prov{};
    return run(
        [&] {
            mem = FlashMem{};
            prov.reset();
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            prov.reset();
            if (action == "provision_ok") {
                mem.writes_before_cut = -1;
                prov = KeySlots::provision(mem, kDevice);
            } else if (action == "provision_power_cut") {
                mem.writes_before_cut = 3;
                prov = KeySlots::provision(mem, kDevice);
            } else if (action == "provision_write_ignored") {
                mem.writes_before_cut = 0;
                prov = KeySlots::provision(mem, kDevice);
            } else if (action == "foreign_slot") {
                const int idx = arg_int(args, 0);
                if (idx >= 0 && idx < KeySlots::kSlots) {
                    for (int w = 0; w < KeySlots::kWordsPerSlot; w++)
                        mem.words[idx * KeySlots::kWordsPerSlot + w] = 0x12345678u;
                }
            }
        },
        [&] { print_state(mem, prov); });
}
