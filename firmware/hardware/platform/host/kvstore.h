#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_KVSTORE_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_KVSTORE_H

#include <string>

#include "ports/kvstore.h"

namespace skyblip::platform::host {

class KeyValueStore : public ports::KeyValueStore {
   public:
    bool ready() const override { return !refuse_mount; }

    Status read(const char* key, uint8_t* out, size_t capacity, size_t& out_bytes) override {
        if (broken) return Status::Down;
        for (auto& entry : entries_)
            if (entry.used && entry.key == key) {
                if (entry.bytes > capacity) return Status::OutOfRange;
                for (size_t i = 0; i < entry.bytes; i++) out[i] = entry.data[i];
                out_bytes = entry.bytes;
                return Status::Ok;
            }
        return Status::NotFound;
    }

    Status write(const char* key, const uint8_t* data, size_t bytes) override {
        if (broken) return Status::Down;
        if (refuse_writes) return Status::Full;
        Entry* slot = nullptr;
        for (auto& entry : entries_)
            if (entry.used && entry.key == key) slot = &entry;
        if (!slot)
            for (auto& entry : entries_)
                if (!entry.used) {
                    slot = &entry;
                    slot->key = key;
                    slot->used = true;
                    slot->writes = 0;
                    break;
                }
        if (!slot || bytes > sizeof(slot->data)) return Status::Full;
        for (size_t i = 0; i < bytes; i++) slot->data[i] = data[i];
        slot->bytes = bytes;
        slot->writes++;
        writes_++;
        return Status::Ok;
    }

    uint32_t writes() const { return writes_; }

    uint32_t writes_of(const char* key) const {
        for (const auto& entry : entries_)
            if (entry.used && entry.key == key) return entry.writes;
        return 0;
    }
    bool refuse_writes{false};
    bool refuse_mount{false};
    bool broken{false};

    Status erase(const char* key) override {
        if (broken) return Status::Down;
        for (auto& entry : entries_)
            if (entry.used && entry.key == key) entry.used = false;
        return Status::Ok;
    }

   private:
    struct Entry {
        bool used{false};
        std::string key;
        uint8_t data[512]{};
        size_t bytes{0};
        uint32_t writes{0};
    };
    Entry entries_[10];
    uint32_t writes_{0};
};

}

#endif
