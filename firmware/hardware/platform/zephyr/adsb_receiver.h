#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_ADSB_RECEIVER_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_ADSB_RECEIVER_H
#if defined(__ZEPHYR__)

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>

#include "core/bus/bus.h"
#include "core/events/adsb.h"
#include "hardware/parts/lr2021/lr2021.h"
#include "hardware/platform/adsb_batch.h"
#include "ports/adsb_receiver.h"
#include "ports/clock.h"
#include "runtime/tasks.h"

namespace skyblip::platform::zephyr {

class AdsbReceiver : public ports::AdsbReceiver {
   public:
    static constexpr int kStackBytes = 1536;
    static constexpr uint32_t kSweepPeriodMs = 20;
    static constexpr uint32_t kFallbackSweepPeriodMs = 3;
    static constexpr uint32_t kFloodFramesPerSecond = 2500;
    static constexpr uint32_t kWakeAllowanceUs = 3000;
    static_assert((parts::lr2021::kFifoFrames - parts::lr2021::kFifoHighFrames) * 1000000ULL >=
                      1ULL * kFloodFramesPerSecond * kWakeAllowanceUs,
                  "the FIFO past its IRQ level holds a flood's frames for one wake");
    static_assert(parts::lr2021::kFifoFrames * 1000ULL >=
                      2ULL * kFloodFramesPerSecond * kFallbackSweepPeriodMs,
                  "with no IRQ edge, the FIFO holds twice a flood's frames for one sweep");
    static constexpr uint64_t kProbePeriodUs = 1000000;

    AdsbReceiver(parts::Lr2021& radio, ports::Clock& clock, const struct gpio_dt_spec& irq,
                 bus::AdsbQueue& out)
        : radio_(radio), clock_(clock), irq_(irq), out_(out) {
        k_sem_init(&wake_, 0, 1);
    }

    Status begin() override {
        Status status = radio_.begin();
        if (status == Status::Ok) status = radio_.start_receive();
        if (status != Status::Ok) {
            radio_.park();
            return status;
        }
        self_ = this;
        gpio_init_callback(&irq_callback_, on_irq, BIT(irq_.pin));
        irq_wakes_ = gpio_add_callback(irq_.port, &irq_callback_) == 0 && arm_irq();
        listening_ = true;
        health_checked_us_ = clock_.microseconds();
        probed_us_ = health_checked_us_;
        thread_id_ = k_thread_create(
            &thread_, stack_, K_THREAD_STACK_SIZEOF(stack_), entry, this, nullptr, nullptr,
            K_PRIO_COOP(static_cast<int>(runtime::TaskPriority::Rf)), 0, K_NO_WAIT);
        k_thread_name_set(thread_id_, "adsb_rx");
        return Status::Ok;
    }

    void service(uint32_t) {}

    ports::AdsbReceiverStatistics statistics() const override {
        k_sched_lock();
        ports::AdsbReceiverStatistics statistics = statistics_;
        k_sched_unlock();
        statistics.roll(clock_.microseconds());
        statistics.queue_drops = out_.dropped();
        statistics.dropped += statistics.queue_drops;
        statistics.irq_armed = irq_wakes_;
        return statistics;
    }

    void sleep() override {
        if (thread_id_ == nullptr) {
            if (!parked_) radio_.park();
            parked_ = true;
            return;
        }
        sleep_requested_ = true;
        k_sem_give(&wake_);
    }

    bool parked() const override { return parked_; }

    bool listening() const override { return listening_; }

    void abandon() override {
        if (parked()) return;
        if (thread_id_ != nullptr && !stopped_) k_thread_abort(thread_id_);
        listening_ = false;
        (void)gpio_pin_interrupt_configure_dt(&irq_, GPIO_INT_DISABLE);
        radio_.hold_in_reset();
        parked_ = true;
    }

   private:
    static void entry(void* self, void*, void*) { static_cast<AdsbReceiver*>(self)->run(); }

    static void on_irq(const struct device*, struct gpio_callback*, gpio_port_pins_t) {
        k_sem_give(&self_->wake_);
    }

    bool arm_irq() { return gpio_pin_interrupt_configure_dt(&irq_, GPIO_INT_EDGE_RISING) == 0; }

    void run() {
        for (;;) {
            const k_timeout_t sweep = K_MSEC(irq_wakes_ ? kSweepPeriodMs : kFallbackSweepPeriodMs);
            const bool edge = k_sem_take(&wake_, sweep) == 0;
            if (sleep_requested_) {
                park();
                return;
            }
            const bool raised = radio_.irq_asserted();
            const uint32_t started = k_cycle_get_32();
            const uint32_t drained = drain();
            if (edge) edge_wakes_++;
            if (drained == 0) empty_wakes_++;
            if (!edge && irq_wakes_ && raised) missed_edges_++;
            health();
            probe();
            const uint64_t spent_us = k_cyc_to_us_floor64(k_cycle_get_32() - started);
            drain_busy_us_ += spent_us;
            drains_++;
            k_sched_lock();
            statistics_.drained(drained, out_.size(), static_cast<uint32_t>(spent_us),
                                clock_.microseconds());
            k_sched_unlock();
            publish();
            listening_ = radio_.mode() == parts::Lr2021Mode::Receive;
        }
    }

    uint32_t drain() {
        const uint64_t woke_us = clock_.microseconds();
        const uint32_t polled = k_cycle_get_32();
        const parts::Lr2021Event event = radio_.poll(batch_, sizeof(batch_));
        const uint32_t polled_until = k_cycle_get_32();
        poll_us_ += k_cyc_to_us_floor64(polled_until - polled);
        if (event.type != parts::Lr2021EventType::Frame) return 0;
        k_sched_lock();
        const uint8_t sound = hand_over(batch_, event, woke_us, statistics_, out_);
        k_sched_unlock();
        radio_.screened(event.frames, sound);
        return event.frames;
    }

    void health() {
        const uint64_t now_us = clock_.microseconds();
        const uint32_t elapsed_ms = static_cast<uint32_t>((now_us - health_checked_us_) / 1000);
        if (elapsed_ms == 0) return;
        health_checked_us_ += static_cast<uint64_t>(elapsed_ms) * 1000;
        if (radio_.service(elapsed_ms, runtime::kRadioRxSilenceCeilingMs))
            irq_wakes_ = irq_wakes_ && arm_irq();
    }

    void probe() {
        const uint64_t now_us = clock_.microseconds();
        if (now_us - probed_us_ < kProbePeriodUs) return;
        probed_us_ = now_us;
        if (radio_.sample(probe_) != Status::Ok) probe_.valid = false;
    }

    void publish() {
        k_sched_lock();
        statistics_.missed_edges = missed_edges_;
        statistics_.part_resets = radio_.part_resets();
        statistics_.framing_resyncs = radio_.framing_resyncs();
        statistics_.drains = drains_;
        statistics_.drain_busy_us = drain_busy_us_;
        statistics_.irq_wakes = edge_wakes_;
        statistics_.empty_wakes = empty_wakes_;
        statistics_.poll_us = poll_us_;
        statistics_.busy_wait_us = radio_.busy_wait_us();
        statistics_.transactions = radio_.transactions();
        statistics_.overflow_drops = radio_.overflow_drops();
        statistics_.resync_drops = radio_.resync_drops();
        statistics_.in_flight = radio_.in_flight();
        statistics_.split_counts = radio_.split_counts();
        statistics_.stranded_resyncs = radio_.stranded_resyncs();
        statistics_.short_resyncs = radio_.short_resyncs();
        statistics_.probe = probe_;
        statistics_.rearms = radio_.rearms();
        statistics_.resets = radio_.resets();
        statistics_.command_errors = radio_.command_errors();
        statistics_.device_errors = radio_.device_errors();
        statistics_.dropped = radio_.fifo_drops();
        k_sched_unlock();
    }

    void park() {
        (void)gpio_pin_interrupt_configure_dt(&irq_, GPIO_INT_DISABLE);
        listening_ = false;
        parked_ = radio_.sleep() == Status::Ok;
        stopped_ = true;
    }

    parts::Lr2021& radio_;
    ports::Clock& clock_;
    struct gpio_dt_spec irq_;
    bus::AdsbQueue& out_;
    ports::AdsbReceiverStatistics statistics_{};
    ports::ReceiverProbe probe_{};
    uint64_t health_checked_us_{0};
    uint64_t probed_us_{0};
    uint32_t missed_edges_{0};
    uint32_t drains_{0};
    uint64_t drain_busy_us_{0};
    uint32_t edge_wakes_{0};
    uint32_t empty_wakes_{0};
    uint64_t poll_us_{0};
    uint8_t batch_[kAdsbBatchBytes]{};
    struct k_sem wake_{};
    struct gpio_callback irq_callback_{};
    volatile bool irq_wakes_{false};
    volatile bool sleep_requested_{false};
    volatile bool parked_{false};
    volatile bool stopped_{false};
    volatile bool listening_{false};
    struct k_thread thread_{};
    k_tid_t thread_id_{nullptr};
    K_KERNEL_STACK_MEMBER(stack_, kStackBytes);
    static AdsbReceiver* self_;
};

inline AdsbReceiver* AdsbReceiver::self_ = nullptr;

}
#endif
#endif
