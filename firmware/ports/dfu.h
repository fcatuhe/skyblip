#ifndef SKYBLIP_PORTS_DFU_H
#define SKYBLIP_PORTS_DFU_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace skyblip::ports {

enum class RecoveryPath { Rebooted, PowerOffToFinish };

struct ImageVersion {
    uint8_t major{0};
    uint8_t minor{0};
    uint16_t revision{0};
    uint32_t build{0};
};

constexpr bool operator==(const ImageVersion& left, const ImageVersion& right) {
    return left.major == right.major && left.minor == right.minor &&
           left.revision == right.revision && left.build == right.build;
}
constexpr bool operator!=(const ImageVersion& left, const ImageVersion& right) {
    return !(left == right);
}

struct ImageHash {
    static constexpr size_t kBytes = 8;
    uint8_t bytes[kBytes]{};
};

constexpr bool operator==(const ImageHash& left, const ImageHash& right) {
    for (size_t i = 0; i < ImageHash::kBytes; i++)
        if (left.bytes[i] != right.bytes[i]) return false;
    return true;
}
constexpr bool operator!=(const ImageHash& left, const ImageHash& right) {
    return !(left == right);
}

using SigningKeyHash = std::array<uint8_t, 32>;

struct BootloaderKeys {
    static constexpr size_t kCapacity = 4;
    std::array<SigningKeyHash, kCapacity> keys{};
    size_t count{0};

    bool trusts(const SigningKeyHash& key) const {
        for (size_t i = 0; i < count; i++)
            if (keys[i] == key) return true;
        return false;
    }
};

enum class StagedCheck : uint8_t {
    Unchecked = 0,
    Matched = 1,
    Damaged = 2,
    Unreadable = 3,
    Undigested = 4,
};

enum class SwapType : uint8_t {
    Unknown = 0,
    None = 1,
    Test = 2,
    Permanent = 3,
    Revert = 4,
    Fail = 5,
    Panic = 6,
};

struct SwapRequest {
    StagedCheck check{StagedCheck::Unchecked};
    int16_t error{0};
    SwapType swap{SwapType::Unknown};
};

class Dfu {
   public:
    virtual ~Dfu() = default;

    virtual SwapRequest request_swap() { return {}; }
    virtual StagedCheck check_staged() { return StagedCheck::Unchecked; }
    virtual void trigger() = 0;

    virtual bool confirm() { return true; }
    virtual bool confirmed() { return true; }

    virtual bool running_version(ImageVersion&) { return false; }
    virtual bool staged_version(ImageVersion&) { return false; }
    virtual bool running_key(SigningKeyHash&) { return false; }
    virtual bool staged_key(SigningKeyHash&) { return false; }
    virtual bool bootloader_keys(BootloaderKeys&) { return false; }

    virtual bool downgrade_allowed() const { return false; }
    virtual bool release_build() const { return false; }

    virtual bool running_hash(ImageHash&) { return false; }
    virtual bool staged_hash(ImageHash&) { return false; }

    virtual RecoveryPath recovery_path() const { return RecoveryPath::Rebooted; }
    virtual RecoveryPath enter_recovery() { return recovery_path(); }

    virtual uint32_t running_slot_bytes() { return 0; }
    virtual bool read_running_slot(uint32_t, uint8_t*, size_t) { return false; }
    virtual bool erase_running_slot_page(uint32_t) { return false; }

    virtual void publish_upload_allowed(bool) {}
    virtual void publish_approved_version(const ImageVersion&) {}
    virtual bool upload_finished() { return false; }
    virtual void forget_upload() {}
};

}

#endif
