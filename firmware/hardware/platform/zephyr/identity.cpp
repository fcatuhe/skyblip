#if defined(__ZEPHYR__)

#include "hardware/platform/zephyr/identity.h"

#include <zephyr/drivers/hwinfo.h>
#include <zephyr/irq.h>

#if !defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
#include <hal/nrf_nvmc.h>
#endif

#include "hardware/platform/zephyr/bluetooth_tag.h"
#include "hardware/platform/zephyr/device_id.h"

namespace skyblip::platform::zephyr {

namespace {

const crypto::Ed25519::PublicKey kTrustedServerKey = {
#include "skyblip_server_key.inc"
};

}

Status Identity::begin() {
    uint8_t hardware_id[kHardwareIdBytes] = {0};
    if (hwinfo_get_device_id(hardware_id, sizeof(hardware_id)) !=
        static_cast<ssize_t>(sizeof(hardware_id)))
        return Status::Down;
    constexpr size_t kPaddingBytes = identity::kDeviceIdBytes - kHardwareIdBytes;
    for (size_t i = 0; i < sizeof(hardware_id); i++) device_id_[kPaddingBytes + i] = hardware_id[i];
    device_id_read_ = true;
    bluetooth_tag_ = zephyr::bluetooth_tag();
    if (flash_area_open(PARTITION_ID(identity_partition), &unlock_page_) != 0)
        unlock_page_ = nullptr;
    return identity::KeySlots::provision(key_memory_, device_id_) ? Status::Ok : Status::Down;
}

#if defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
bool Identity::KeyMemory::read(identity::KeySlots::Words& out) const {
    const struct flash_area* area = nullptr;
    if (flash_area_open(PARTITION_ID(unit_key_partition), &area) != 0) return false;
    const bool read = flash_area_read(area, 0, out.data(), sizeof(out)) == 0;
    flash_area_close(area);
    return read;
}

void Identity::KeyMemory::write(int word, uint32_t value) {
    const struct flash_area* area = nullptr;
    if (flash_area_open(PARTITION_ID(unit_key_partition), &area) != 0) return;
    (void)flash_area_write(area, static_cast<off_t>(word) * static_cast<off_t>(sizeof(value)),
                           &value, sizeof(value));
    flash_area_close(area);
}
#else
bool Identity::KeyMemory::read(identity::KeySlots::Words& out) const {
    for (int i = 0; i < identity::KeySlots::kWords; i++) out[i] = NRF_UICR->CUSTOMER[i];
    return true;
}

void Identity::KeyMemory::write(int word, uint32_t value) {
    const unsigned int key = irq_lock();
    while (!nrf_nvmc_ready_check(NRF_NVMC)) {
    }
    nrf_nvmc_mode_set(NRF_NVMC, NRF_NVMC_MODE_WRITE);
    NRF_UICR->CUSTOMER[word] = value;
    __DSB();
    while (!nrf_nvmc_ready_check(NRF_NVMC)) {
    }
    nrf_nvmc_mode_set(NRF_NVMC, NRF_NVMC_MODE_READONLY);
    irq_unlock(key);
}
#endif

bool Identity::KeyMemory::draw(identity::KeySlots::Material& out) {
    return random_.draw(ByteSpan(out.data(), out.size()));
}

bool Identity::seed(crypto::Ed25519::Seed& out) const {
    if (!device_id_read_) return false;
    const std::optional<crypto::Ed25519::Seed> seed =
        identity::KeySlots::seed(key_memory_, device_id_);
    if (!seed) return false;
    out = *seed;
    return true;
}

const crypto::Ed25519::PublicKey& Identity::trusted_server_key() const { return kTrustedServerKey; }

Status Identity::read_unlock_code(identity::UnlockCode& out) {
    if (unlock_page_ == nullptr) return Status::Down;
    identity::UnlockPage page{};
    if (flash_area_read(unlock_page_, 0, page.data(), page.size()) != 0) return Status::Down;
    const std::optional<identity::UnlockCode> code = identity::code_on(page);
    if (!code) return Status::NotFound;
    out = *code;
    return Status::Ok;
}

Status Identity::write_unlock_code(const identity::UnlockCode& code) {
    if (unlock_page_ == nullptr) return Status::Down;
    const identity::UnlockPage page = identity::page_of(code);
    if (flash_area_erase(unlock_page_, 0, unlock_page_->fa_size) != 0) return Status::Down;
    if (flash_area_write(unlock_page_, 0, page.data(), page.size()) != 0) return Status::Down;
    identity::UnlockPage read_back{};
    if (flash_area_read(unlock_page_, 0, read_back.data(), read_back.size()) != 0 ||
        read_back != page)
        return Status::Down;
    return Status::Ok;
}

}
#endif
