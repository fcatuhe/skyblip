#ifndef SKYBLIP_TEST_SUPPORT_MENU_ROUTE_H
#define SKYBLIP_TEST_SUPPORT_MENU_ROUTE_H

#include "products/skyblip_go/pages/menu.h"

namespace skyblip::go {

inline Submenu submenu_holding(MenuRow row) {
    if (menu_row_index(aircraft_editor_menu(true), row) >= 0) return Submenu::AircraftEditor;
    if (menu_row_index(setup_menu(), row) >= 0) return Submenu::Setup;
    if (row == MenuRow::ListedAircraft || row == MenuRow::NewAircraft) return Submenu::AircraftList;
    return Submenu::None;
}

}

#endif
