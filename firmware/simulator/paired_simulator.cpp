#include "simulator/paired_simulator.h"

namespace skyblip::simulator {

Status PairedSimulator::setup() {
    const Status pinned = pin();
    const Status go = go_.setup();
    const Status bravo = bravo_.setup();
    const Status armed = bravo_platform_.watchdog().arm();
    for (const Status status : {pinned, go, bravo})
        if (status != Status::Ok) return status;
    return armed;
}

void PairedSimulator::step(uint32_t now_ms) {
    bravo_platform_.clock().set_milliseconds(now_ms);
    go_.step(now_ms);
    aboard_.step(now_ms);
    bravo_.run_pass(now_ms);
    phone_.read(bravo_platform_.link());
    bravo_lamp_.watch();
}

void PairedSimulator::run(uint32_t until_ms, uint32_t step_ms) {
    for (uint32_t now_ms = 0; now_ms <= until_ms; now_ms += step_ms) step(now_ms);
}

void PairedSimulator::load(const Scenario& scenario) {
    go_.load(scenario);
    aboard_.load(scenario);
}

bool PairedSimulator::load_file(const char* path) {
    Scenario scenario;
    if (!load_scenario(path, scenario)) return false;
    load(scenario);
    return true;
}

Status PairedSimulator::pin() {
    go::Settings go_settings = go::defaults();
    go_settings.bravo = PairedLink::kPeripheralAddress;
    go_settings.flown().aircraft_address = kAircraftAddress;
    std::vector<uint8_t> go_blob(go::blob_size());
    go::to_blob(go_settings, go_blob.data(), go_blob.size());
    std::vector<uint8_t> go_list(go::list_blob_size());
    go::list_to_blob(go_settings, go_list.data(), go_list.size());

    bravo::Settings bravo_settings = bravo::defaults();
    bravo_settings.peer = bravo::pin_of(PairedLink::kCentralAddress);
    std::vector<uint8_t> bravo_blob(bravo::blob_size());
    bravo::to_blob(bravo_settings, bravo_blob.data(), bravo_blob.size());

    const Status list_stored = go_.platform().key_value().write(common::ConfigLinkService::kListKey,
                                                                go_list.data(), go_list.size());
    if (list_stored != Status::Ok) return list_stored;
    const Status go_stored = go_.platform().key_value().write(
        common::ConfigLinkService::kSettingsKey, go_blob.data(), go_blob.size());
    const Status bravo_stored = bravo_platform_.key_value().write(
        common::ConfigLinkService::kSettingsKey, bravo_blob.data(), bravo_blob.size());
    return go_stored != Status::Ok ? go_stored : bravo_stored;
}

}
