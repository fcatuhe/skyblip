#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_ADSB_RECEIVER_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_ADSB_RECEIVER_H

#include "core/bus/bus.h"
#include "core/events/adsb.h"
#include "hardware/parts/lr2021/lr2021.h"
#include "hardware/platform/adsb_batch.h"
#include "ports/adsb_receiver.h"
#include "ports/clock.h"
#include "runtime/tasks.h"

namespace skyblip::platform::host {

class AdsbReceiver : public ports::AdsbReceiver {
   public:
    static constexpr uint32_t kProbePeriodMs = 1000;

    AdsbReceiver(parts::Lr2021& radio, ports::Clock& clock, int, bus::AdsbQueue& out)
        : radio_(radio), clock_(clock), out_(out) {}

    Status begin() override {
        Status status = radio_.begin();
        if (status == Status::Ok) status = radio_.start_receive();
        if (status != Status::Ok) {
            radio_.park();
            return status;
        }
        started_ = true;
        serviced_ms_ = clock_.milliseconds();
        probed_ms_ = serviced_ms_;
        return Status::Ok;
    }

    void service(uint32_t now_ms) {
        if (!started_ || stopped_) return;
        const uint64_t woke_us = clock_.microseconds();
        drains_++;
        const parts::Lr2021Event event = radio_.poll(batch_, sizeof(batch_));
        if (event.type == parts::Lr2021EventType::Frame) {
            radio_.screened(event.frames, hand_over(batch_, event, woke_us, statistics_, out_));
        } else {
            empty_wakes_++;
        }
        statistics_.drained(event.frames, out_.size(), 0, woke_us);
        (void)radio_.service(now_ms - serviced_ms_, runtime::kRadioRxSilenceCeilingMs);
        serviced_ms_ = now_ms;
        if (now_ms - probed_ms_ < kProbePeriodMs) return;
        probed_ms_ = now_ms;
        if (radio_.sample(probe_) != Status::Ok) probe_.valid = false;
    }

    ports::AdsbReceiverStatistics statistics() const override {
        ports::AdsbReceiverStatistics statistics = statistics_;
        statistics.roll(clock_.microseconds());
        copy_radio_statistics(statistics, radio_, probe_, drains_, empty_wakes_);
        statistics.queue_drops = out_.dropped();
        statistics.dropped += statistics.queue_drops;
        return statistics;
    }

    void sleep() override {
        if (stopped_) return;
        stopped_ = true;
        if (!started_) {
            radio_.park();
            parked_ = true;
            return;
        }
        parked_ = radio_.sleep() == Status::Ok;
    }

    bool parked() const override { return parked_; }

    bool listening() const override {
        return started_ && !stopped_ && radio_.mode() == parts::Lr2021Mode::Receive;
    }

    void abandon() override {
        if (parked()) return;
        radio_.hold_in_reset();
        parked_ = true;
    }

   private:
    parts::Lr2021& radio_;
    ports::Clock& clock_;
    bus::AdsbQueue& out_;
    ports::AdsbReceiverStatistics statistics_{};
    ports::ReceiverProbe probe_{};
    uint32_t serviced_ms_{0};
    uint32_t drains_{0};
    uint32_t empty_wakes_{0};
    uint32_t probed_ms_{0};
    uint8_t batch_[kAdsbBatchBytes]{};
    bool started_{false};
    bool stopped_{false};
    bool parked_{false};
};

}

#endif
