#include "boards/lilygo/t_echo_plus/board.h"
#include "boards/seeed/meshtracker_x1/board.h"
#include "hardware/platform/host/meshtracker_x1.h"
#include "hardware/platform/host/platform.h"
#include "products/skyblip_bravo/product.h"
#include "products/skyblip_go/product.h"
#include "simulator/bravo_simulator.h"
#include "simulator/simulator.h"

template class skyblip::boards::TEchoPlus<skyblip::platform::host::Platform>;
template class skyblip::go::Product<skyblip::platform::host::Platform>;
template class skyblip::boards::MeshtrackerX1<skyblip::platform::host::MeshtrackerX1>;
template class skyblip::bravo::Product<skyblip::platform::host::MeshtrackerX1>;
template class skyblip::simulator::UnitSimulator<
    skyblip::simulator::Simulator, skyblip::platform::host::Platform,
    skyblip::go::Product<skyblip::platform::host::Platform>>;
template class skyblip::simulator::UnitSimulator<
    skyblip::simulator::BravoSimulator, skyblip::platform::host::MeshtrackerX1,
    skyblip::bravo::Product<skyblip::platform::host::MeshtrackerX1>>;
