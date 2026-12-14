#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SETTINGS_CHANGES_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SETTINGS_CHANGES_H

#include "products/skyblip_go/aircraft_set.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

constexpr int kSettingsChangesBytes = kConfirmDetailRows * (kConfirmDetailColumns + 1);

int describe_settings_changes(const Settings& from, const Settings& to, char* out, int capacity,
                              bool sounds);

const char* aircraft_change_title(AircraftOperation operation);
int describe_aircraft_change(const AircraftChange& change, char* out, int capacity);

constexpr const char* kInUseText = "IN USE";
constexpr const char* kThenInUseText = "THEN IN USE";

void draw_aircraft_confirm(ui::Canvas& canvas, const AircraftChange& change, bool trusts_browser,
                           uint32_t seconds_left);

}

#endif
