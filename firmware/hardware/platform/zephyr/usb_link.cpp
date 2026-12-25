#if defined(__ZEPHYR__) && defined(CONFIG_USB_DEVICE_STACK_NEXT)

#include "hardware/platform/zephyr/usb_link.h"

#if defined(CONFIG_SOC_FAMILY_NORDIC_NRF)
#include <hal/nrf_power.h>
#endif
#include <mgmt/mcumgr/transport/smp_reassembly.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/mgmt/mcumgr/mgmt/mgmt.h>
#include <zephyr/mgmt/mcumgr/smp/smp.h>
#include <zephyr/mgmt/mcumgr/transport/smp.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/usb/usbd.h>

#include <algorithm>
#include <cstring>

#include "core/comms/link_sessions.h"
#include "core/comms/wire_frame.h"
#include "core/events/link.h"
#include "hardware/platform/zephyr/link_state.h"
#include "hardware/platform/zephyr/loop_wake.h"

USBD_DEVICE_DEFINE(skyblip_usbd, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), 0x1209, 0x5AFE);

USBD_DESC_LANG_DEFINE(skyblip_usb_lang);
USBD_DESC_MANUFACTURER_DEFINE(skyblip_usb_mfr, "skyBlip");
USBD_DESC_PRODUCT_DEFINE(skyblip_usb_product, CONFIG_BT_DEVICE_NAME);
USBD_DESC_SERIAL_NUMBER_DEFINE(skyblip_usb_sn);

USBD_CONFIGURATION_DEFINE(skyblip_usb_fs_config, 0, 125, nullptr);

namespace skyblip::platform::zephyr::usb_link {

namespace {

constexpr size_t kTxRingBytes = 2048;
constexpr size_t kIoChunkBytes = 64;
constexpr int64_t kSmpTxTimeoutMs = 2000;
constexpr int64_t kSmpTxWaitStepMs = 50;
constexpr int64_t kRxRetryMs = 2;

const struct device* const g_cdc = DEVICE_DT_GET(DT_NODELABEL(cdc_acm_uart0));

bool vbus_present() {
#if defined(CONFIG_SOC_FAMILY_NORDIC_NRF)
    return nrf_power_usbregstatus_vbusdet_get(NRF_POWER);
#else
    return true;
#endif
}

K_MUTEX_DEFINE(g_usb_mutex);
K_MUTEX_DEFINE(g_rx_mutex);
K_MUTEX_DEFINE(g_tx_encode_mutex);
K_SEM_DEFINE(g_tx_space_sem, 0, 1);

struct k_spinlock g_tx_lock;
uint8_t g_tx_storage[kTxRingBytes];
struct ring_buf g_tx_ring;
uint32_t g_tx_generation = 0;
uint8_t g_tx_encoded[comms::kWireMaxEncodedBytes];

struct smp_transport g_usb_smp;
comms::WireFrameDecoder g_decoder;
comms::WireFrame g_rx_wire;
events::RxFrame g_pending_rx;
bool g_has_pending_rx = false;
uint8_t g_rx_chunk[kIoChunkBytes];
size_t g_rx_chunk_pos = 0;
size_t g_rx_chunk_len = 0;
struct k_work_delayable g_rx_retry_work;

bool g_initialized = false;
bool g_shutting_down = false;
atomic_t g_enabled = ATOMIC_INIT(0);
atomic_t g_connected = ATOMIC_INIT(0);
atomic_t g_vbus_rose = ATOMIC_INIT(0);

void connect_session() {
    bool opened = false;
    {
        k_spinlock_key_t key = k_spin_lock(&link_state::g_lock);
        if (!link_state::g_sessions.up(comms::LinkSessions::kUsbSessionId)) {
            link_state::g_sessions.connected_wired(comms::kWireMaxPayloadBytes);
            atomic_set(&g_connected, 1);
            link_state::forward_events();
            opened = true;
        }
        k_spin_unlock(&link_state::g_lock, key);
    }
    if (!opened) return;
    {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        if (connected()) {
            const uint8_t delimiter = 0x00;
            (void)ring_buf_put(&g_tx_ring, &delimiter, 1);
        }
        k_spin_unlock(&g_tx_lock, key);
    }
    uart_irq_tx_enable(g_cdc);
    g_loop_wake.wake();
}

void disconnect_session() {
    k_mutex_lock(&g_rx_mutex, K_FOREVER);
    bool was_up = false;
    {
        k_spinlock_key_t key = k_spin_lock(&link_state::g_lock);
        was_up = link_state::g_sessions.up(comms::LinkSessions::kUsbSessionId);
        atomic_set(&g_connected, 0);
        if (was_up) {
            link_state::g_sessions.disconnected(comms::LinkSessions::kUsbSessionId, 0);
            link_state::forward_events();
        }
        k_spin_unlock(&link_state::g_lock, key);
    }
    g_has_pending_rx = false;
    g_rx_chunk_pos = 0;
    g_rx_chunk_len = 0;
    (void)k_work_cancel_delayable(&g_rx_retry_work);
    g_decoder.reset();
    unsigned char discard = 0;
    while (device_is_ready(g_cdc) && uart_poll_in(g_cdc, &discard) == 0) {
    }
    (void)smp_reassembly_drop(&g_usb_smp);
    smp_rx_clear(&g_usb_smp);
    {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        ring_buf_reset(&g_tx_ring);
        g_tx_generation++;
        k_spin_unlock(&g_tx_lock, key);
    }
    k_sem_give(&g_tx_space_sem);
    if (atomic_get(&g_enabled) != 0) uart_irq_rx_enable(g_cdc);
    k_mutex_unlock(&g_rx_mutex);
    if (was_up) g_loop_wake.wake();
}

void deliver_bus_frame(events::Endpoint endpoint, const comms::WireFrame& wire) {
    if (wire.bytes > sizeof(events::RxFrame::data)) {
        g_decoder.note_drop();
        return;
    }
    g_pending_rx.session_id = comms::LinkSessions::kUsbSessionId;
    g_pending_rx.endpoint = endpoint;
    g_pending_rx.bytes = wire.bytes;
    std::memcpy(g_pending_rx.data.data(), wire.data.data(), wire.bytes);
    bool has_connection = false;
    bool queued = false;
    {
        k_spinlock_key_t key = k_spin_lock(&link_state::g_lock);
        g_pending_rx.connection =
            link_state::g_sessions.connection(comms::LinkSessions::kUsbSessionId);
        has_connection = g_pending_rx.connection != 0 && link_state::g_bus != nullptr;
        if (has_connection) queued = link_state::g_bus->deliver(g_pending_rx);
        k_spin_unlock(&link_state::g_lock, key);
    }
    if (queued) {
        g_loop_wake.wake();
    } else if (has_connection) {
        g_has_pending_rx = true;
        uart_irq_rx_disable(g_cdc);
        g_loop_wake.wake();
        (void)k_work_reschedule(&g_rx_retry_work, K_MSEC(kRxRetryMs));
    }
}

void dispatch_frame(const comms::WireFrame& wire) {
    switch (wire.channel) {
        case comms::WireChannel::Config: deliver_bus_frame(events::Endpoint::Config, wire); return;
        case comms::WireChannel::Log: deliver_bus_frame(events::Endpoint::Log, wire); return;
        case comms::WireChannel::Smp: {
            const int remaining = smp_reassembly_collect(&g_usb_smp, wire.data.data(), wire.bytes);
            if (remaining == 0)
                (void)smp_reassembly_complete(&g_usb_smp, false);
            else if (remaining < 0)
                (void)smp_reassembly_drop(&g_usb_smp);
            return;
        }
    }
}

void consume_rx_chunk_locked() {
    while (g_rx_chunk_pos < g_rx_chunk_len && !g_has_pending_rx) {
        const uint8_t byte = g_rx_chunk[g_rx_chunk_pos++];
        if (!g_decoder.feed(byte, g_rx_wire)) continue;
        if (!connected() && atomic_get(&g_enabled) != 0 && vbus_present()) connect_session();
        dispatch_frame(g_rx_wire);
    }
}

void drain_rx(const struct device* dev) {
    k_mutex_lock(&g_rx_mutex, K_FOREVER);
    while (!g_has_pending_rx && atomic_get(&g_enabled) != 0) {
        if (g_rx_chunk_pos >= g_rx_chunk_len) {
            const int read = uart_fifo_read(dev, g_rx_chunk, sizeof(g_rx_chunk));
            if (read <= 0) break;
            g_rx_chunk_pos = 0;
            g_rx_chunk_len = static_cast<size_t>(read);
        }
        consume_rx_chunk_locked();
    }
    k_mutex_unlock(&g_rx_mutex);
}

void on_rx_retry(struct k_work*) {
    k_mutex_lock(&g_rx_mutex, K_FOREVER);
    if (!g_has_pending_rx) {
        k_mutex_unlock(&g_rx_mutex);
        return;
    }
    bool active = false;
    bool delivered = false;
    {
        k_spinlock_key_t key = k_spin_lock(&link_state::g_lock);
        const uint32_t current =
            link_state::g_sessions.connection(comms::LinkSessions::kUsbSessionId);
        active = current != 0 && current == g_pending_rx.connection && link_state::g_bus != nullptr;
        if (active) delivered = link_state::g_bus->deliver(g_pending_rx);
        k_spin_unlock(&link_state::g_lock, key);
    }
    if (!active) {
        g_has_pending_rx = false;
        if (atomic_get(&g_enabled) != 0) uart_irq_rx_enable(g_cdc);
        k_mutex_unlock(&g_rx_mutex);
        return;
    }
    if (!delivered) {
        g_loop_wake.wake();
        (void)k_work_reschedule(&g_rx_retry_work, K_MSEC(kRxRetryMs));
        k_mutex_unlock(&g_rx_mutex);
        return;
    }
    g_has_pending_rx = false;
    g_loop_wake.wake();
    consume_rx_chunk_locked();
    if (!g_has_pending_rx && atomic_get(&g_enabled) != 0) uart_irq_rx_enable(g_cdc);
    k_mutex_unlock(&g_rx_mutex);
}

void drain_tx(const struct device* dev, int space) {
    uint8_t chunk[kIoChunkBytes];
    const uint32_t limit = static_cast<uint32_t>(std::min<int>(space, sizeof(chunk)));
    uint32_t peeked = 0;
    uint32_t generation = 0;
    {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        peeked = ring_buf_peek(&g_tx_ring, chunk, limit);
        generation = g_tx_generation;
        if (peeked == 0) uart_irq_tx_disable(dev);
        k_spin_unlock(&g_tx_lock, key);
    }
    if (peeked == 0) return;

    const int written = uart_fifo_fill(dev, chunk, static_cast<int>(peeked));
    if (written <= 0) {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        uart_irq_tx_disable(dev);
        k_spin_unlock(&g_tx_lock, key);
        return;
    }

    {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        if (g_tx_generation == generation) {
            const uint32_t consumed = std::min<uint32_t>(static_cast<uint32_t>(written), peeked);
            ring_buf_consume(&g_tx_ring, consumed);
        }
        if (ring_buf_is_empty(&g_tx_ring)) uart_irq_tx_disable(dev);
        k_spin_unlock(&g_tx_lock, key);
    }
    k_sem_give(&g_tx_space_sem);
}

void on_uart_irq(const struct device* dev, void*) {
    for (;;) {
        uart_irq_update(dev);
        if (uart_irq_is_pending(dev) <= 0) break;
        if (uart_irq_rx_ready(dev) > 0) drain_rx(dev);
        const int space = uart_irq_tx_ready(dev);
        if (space > 0) drain_tx(dev, space);
    }
}

void enable_usb_locked() {
    if (!g_initialized || g_shutting_down || atomic_get(&g_enabled) != 0) return;
    uart_irq_callback_user_data_set(g_cdc, on_uart_irq, nullptr);
    if (usbd_enable(&skyblip_usbd) == 0) {
        atomic_set(&g_enabled, 1);
        uart_irq_rx_enable(g_cdc);
    }
}

void disable_usb_locked() {
    const bool was_enabled = atomic_set(&g_enabled, 0) != 0;
    uart_irq_rx_disable(g_cdc);
    uart_irq_tx_disable(g_cdc);
    disconnect_session();
    uart_irq_rx_disable(g_cdc);
    if (was_enabled) (void)usbd_disable(&skyblip_usbd);
}

void on_usbd_msg(struct usbd_context* const, const struct usbd_msg* const msg) {
    switch (msg->type) {
        case USBD_MSG_VBUS_READY:
            atomic_set(&g_vbus_rose, 1);
            k_mutex_lock(&g_usb_mutex, K_FOREVER);
            enable_usb_locked();
            k_mutex_unlock(&g_usb_mutex);
            g_loop_wake.wake();
            return;
        case USBD_MSG_VBUS_REMOVED:
            k_mutex_lock(&g_usb_mutex, K_FOREVER);
            disable_usb_locked();
            k_mutex_unlock(&g_usb_mutex);
            return;
        case USBD_MSG_RESET:
        case USBD_MSG_SUSPEND:
            k_mutex_lock(&g_usb_mutex, K_FOREVER);
            disconnect_session();
            k_mutex_unlock(&g_usb_mutex);
            return;
        case USBD_MSG_RESUME: {
            k_mutex_lock(&g_usb_mutex, K_FOREVER);
            uint32_t dtr = 0;
            if (!g_shutting_down && atomic_get(&g_enabled) != 0 &&
                uart_line_ctrl_get(g_cdc, UART_LINE_CTRL_DTR, &dtr) == 0 && dtr != 0)
                connect_session();
            k_mutex_unlock(&g_usb_mutex);
            return;
        }
        case USBD_MSG_CDC_ACM_CONTROL_LINE_STATE: {
            uint32_t dtr = 0;
            if (uart_line_ctrl_get(g_cdc, UART_LINE_CTRL_DTR, &dtr) != 0) return;
            k_mutex_lock(&g_usb_mutex, K_FOREVER);
            if (!g_shutting_down && atomic_get(&g_enabled) != 0) {
                if (dtr != 0)
                    connect_session();
                else
                    disconnect_session();
            }
            k_mutex_unlock(&g_usb_mutex);
            return;
        }
        default: return;
    }
}

int send_smp_slice_with_deadline(ConstByteSpan slice, int64_t deadline) {
    for (;;) {
        if (!connected()) return MGMT_ERR_ENOENT;
        const Status status = send(comms::WireChannel::Smp, slice);
        if (status == Status::Ok) return MGMT_ERR_EOK;
        if (status == Status::Down) return MGMT_ERR_ENOENT;
        if (status != Status::WouldBlock) return MGMT_ERR_EUNKNOWN;
        const int64_t now = k_uptime_get();
        if (now >= deadline) return MGMT_ERR_ETIMEOUT;
        const int64_t wait_ms = std::min<int64_t>(kSmpTxWaitStepMs, deadline - now);
        (void)k_sem_take(&g_tx_space_sem, K_MSEC(wait_ms));
    }
}

int usb_smp_tx_pkt(struct net_buf* nb) {
    if (nb == nullptr) return MGMT_ERR_EINVAL;
    int rc = MGMT_ERR_EOK;
    const int64_t deadline = k_uptime_get() + kSmpTxTimeoutMs;
    for (size_t offset = 0; offset < nb->len && rc == MGMT_ERR_EOK;) {
        const size_t slice_bytes = std::min<size_t>(nb->len - offset, comms::kWireMaxPayloadBytes);
        rc = send_smp_slice_with_deadline(ConstByteSpan(nb->data + offset, slice_bytes), deadline);
        if (rc == MGMT_ERR_EOK) offset += slice_bytes;
    }
    smp_packet_free(nb);
    return rc;
}

Status begin_locked() {
    if (g_initialized) return Status::Ok;
    if (!device_is_ready(g_cdc)) return Status::Down;

    ring_buf_init(&g_tx_ring, sizeof(g_tx_storage), g_tx_storage);
    k_work_init_delayable(&g_rx_retry_work, on_rx_retry);
    g_decoder.reset();
    g_has_pending_rx = false;
    g_rx_chunk_pos = 0;
    g_rx_chunk_len = 0;

    g_usb_smp = {};
    g_usb_smp.functions.output = usb_smp_tx_pkt;
    if (smp_transport_init(&g_usb_smp) != 0) return Status::Down;
    smp_reassembly_init(&g_usb_smp);

    if (usbd_add_descriptor(&skyblip_usbd, &skyblip_usb_lang) != 0 ||
        usbd_add_descriptor(&skyblip_usbd, &skyblip_usb_mfr) != 0 ||
        usbd_add_descriptor(&skyblip_usbd, &skyblip_usb_product) != 0 ||
        usbd_add_descriptor(&skyblip_usbd, &skyblip_usb_sn) != 0 ||
        usbd_add_configuration(&skyblip_usbd, USBD_SPEED_FS, &skyblip_usb_fs_config) != 0 ||
        usbd_register_class(&skyblip_usbd, "cdc_acm_0", USBD_SPEED_FS, 1) != 0 ||
        usbd_device_set_code_triple(&skyblip_usbd, USBD_SPEED_FS, USB_BCC_MISCELLANEOUS, 0x02,
                                    0x01) != 0 ||
        usbd_msg_register_cb(&skyblip_usbd, on_usbd_msg) != 0 || usbd_init(&skyblip_usbd) != 0)
        return Status::Down;

    g_initialized = true;
    g_shutting_down = false;
    if (vbus_present()) enable_usb_locked();
    return Status::Ok;
}

}

Status begin() {
    k_mutex_lock(&g_usb_mutex, K_FOREVER);
    const Status status = begin_locked();
    k_mutex_unlock(&g_usb_mutex);
    return status;
}

void shutdown() {
    k_mutex_lock(&g_usb_mutex, K_FOREVER);
    g_shutting_down = true;
    if (g_initialized) {
        disable_usb_locked();
        (void)usbd_shutdown(&skyblip_usbd);
        g_initialized = false;
    }
    k_mutex_unlock(&g_usb_mutex);
}

bool connected() { return atomic_get(&g_connected) != 0; }

Status send(comms::WireChannel channel, ConstByteSpan bytes) {
    if (!connected()) return Status::Down;
    k_mutex_lock(&g_tx_encode_mutex, K_FOREVER);
    const size_t encoded_bytes =
        comms::encode_wire_frame(channel, bytes, ByteSpan(g_tx_encoded, sizeof(g_tx_encoded)));
    if (encoded_bytes == 0) {
        k_mutex_unlock(&g_tx_encode_mutex);
        return Status::OutOfRange;
    }

    Status status = Status::Ok;
    {
        k_spinlock_key_t key = k_spin_lock(&g_tx_lock);
        if (!connected()) {
            status = Status::Down;
        } else if (ring_buf_space_get(&g_tx_ring) < encoded_bytes) {
            status = Status::WouldBlock;
        } else {
            (void)ring_buf_put(&g_tx_ring, g_tx_encoded, encoded_bytes);
        }
        k_spin_unlock(&g_tx_lock, key);
    }
    k_mutex_unlock(&g_tx_encode_mutex);
    if (status == Status::Ok) uart_irq_tx_enable(g_cdc);
    return status;
}

bool take_vbus_rose() { return atomic_set(&g_vbus_rose, 0) != 0; }

}

#endif
