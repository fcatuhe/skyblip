#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_USB_LINK_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_USB_LINK_H
#if defined(__ZEPHYR__) && defined(CONFIG_USB_DEVICE_STACK_NEXT)

#include "core/comms/wire_frame.h"
#include "core/util/result.h"
#include "core/util/span.h"

namespace skyblip::platform::zephyr::usb_link {

Status begin();
void shutdown();
bool connected();
Status send(comms::WireChannel channel, ConstByteSpan bytes);
bool take_vbus_rose();

}

#endif
#endif
