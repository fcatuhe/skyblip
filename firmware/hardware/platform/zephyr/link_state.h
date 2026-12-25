#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_LINK_STATE_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_LINK_STATE_H
#if defined(__ZEPHYR__)

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>

#include "core/bus/bus.h"
#include "core/comms/link_sessions.h"
#include "core/events/link.h"

#define NUS_UUID(id) BT_UUID_128_ENCODE(0x6e400000 | (id), 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)

namespace skyblip::platform::zephyr::link_state {

inline bus::Bus* g_bus = nullptr;
inline struct k_spinlock g_lock;
inline comms::LinkSessions g_sessions;

inline bool phone(struct bt_conn* connection) {
    struct bt_conn_info info = {};
    return bt_conn_get_info(connection, &info) == 0 && info.role == BT_CONN_ROLE_PERIPHERAL;
}

inline uint16_t session_of(struct bt_conn* connection) {
    return static_cast<uint16_t>(bt_conn_index(connection) + 1);
}

inline void forward_events() {
    events::LinkEvent event{};
    while (g_bus != nullptr && g_sessions.pop(event)) (void)g_bus->link_events.push(event);
}

constexpr int kMaxNotifyAttributes = 2;
int notify_attributes(events::Endpoint endpoint, const struct bt_gatt_attr** out);

void resume_advertising();

}

#endif
#endif
