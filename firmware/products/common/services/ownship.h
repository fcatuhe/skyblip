#ifndef SKYBLIP_PRODUCTS_COMMON_SERVICES_OWNSHIP_H
#define SKYBLIP_PRODUCTS_COMMON_SERVICES_OWNSHIP_H

#include "boards/common/producer.h"
#include "core/events/sensor.h"
#include "core/flight/atmosphere.h"
#include "core/flight/extrapolate.h"
#include "core/flight/force.h"
#include "core/flight/gload.h"
#include "core/flight/ground.h"
#include "core/flight/indicated.h"
#include "core/flight/slip.h"
#include "core/flight/state.h"
#include "core/flight/timer.h"
#include "core/gnss/acquisition.h"
#include "core/gnss/first_fix.h"
#include "core/model/ownship.h"
#include "runtime/service.h"
#include "runtime/tasks.h"

namespace skyblip::common {

class OwnshipSettings {
   public:
    OwnshipSettings(const uint8_t& aircraft_type_of)
        : source_(&aircraft_type_of), read_(&byte_at) {}
    OwnshipSettings(uint8_t&&) = delete;
    OwnshipSettings(const uint8_t&&) = delete;

    template <class Source>
    explicit OwnshipSettings(const Source& source)
        : source_(&source), read_(&aircraft_type_of<Source>) {}
    template <class Source>
    explicit OwnshipSettings(const Source&&) = delete;

    uint8_t aircraft_type() const { return read_(source_); }

   private:
    static uint8_t byte_at(const void* source) { return *static_cast<const uint8_t*>(source); }

    template <class Source>
    static uint8_t aircraft_type_of(const void* source) {
        return flown_aircraft_type(*static_cast<const Source*>(source));
    }

    const void* source_;
    uint8_t (*read_)(const void*);
};

class OwnshipService : public runtime::Service {
   public:
    OwnshipService(runtime::Context& context, OwnshipSettings settings,
                   bus::AccelerometerQueue* accelerometer = nullptr)
        : runtime::Service(context), settings_(settings), accelerometer_(accelerometer) {}

    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    bool barometer_active() const { return barometer_active_; }

    flight::FlightState flight_state_from(const model::Ownship& own, uint32_t now_ms);

    const gnss::FirstFix& first_fix() const { return first_fix_; }

   private:
    const flight::FlightTimer& timer_on_glass(uint32_t now_ms);
    bool simulating_flight() const;
    void apply_solution(const gnss::GnssSolution& solution, uint32_t now_ms);
    void apply_second(uint32_t now_ms);
    void record_gnss(const gnss::GnssSolution& solution, uint32_t now_ms);
    void record_flight(uint32_t now_ms);
    void record_pps(uint32_t now_ms);
    void record_barometer(const events::BarometerSample& sample, int32_t altitude_mm,
                          int32_t climb_mm_s, bool adopted, uint32_t now_ms);
    void record_motion(uint32_t now_ms);
    struct Dated {
        uint32_t at_ms{0};
        bool trusted{false};
    };
    Dated solution_instant(const gnss::GnssSolution& solution, uint32_t now_ms);
    bool opens_second(const gnss::GnssSolution& solution);
    void keep_solution_second(const gnss::GnssSolution& solution);
    void withdraw_stale_utc(uint32_t now_ms);
    void publish_solution_phase(uint32_t now_ms);
    void anchor_utc_s(const gnss::GnssSolution& solution, uint32_t now_ms);
    bool relabels(int32_t off_ms, bool fixed);
    static uint32_t latency_ceiling_ms(const gnss::GnssSolution& solution);
    static bool dates_the_edge(const gnss::GnssSolution& solution, const timing::ClockState& clock);
    void apply_barometer(const events::BarometerSample& sample, uint32_t now_ms);
    void apply_accelerometer(const events::AccelerometerSample& sample);
    void publish_inertial(uint32_t now_ms);
    void update_turn_rate(uint32_t now_ms);
    void publish_turn(int16_t turn_cdps, uint32_t now_ms);
    void update_residual(const model::Ownship& previous);
    static gnss::Convergence convergence_of(const model::Ownship& own);
    static bool height_solved(const model::Ownship& own);
    void adopt_climb(int32_t climb_mm_s, uint32_t at_ms, uint32_t now_ms);
    void withdraw_climb();
    bool barometer_heard_within_max_age(uint32_t now_ms) const;

    flight::SlipBall ball_{};
    flight::GMeter gmeter_{};
    flight::IndicatedRate indicated_climb_{};
    flight::IndicatedRate indicated_turn_{};
    bool flying_{false};
    flight::FlightMonitor flight_{};
    flight::FlightTimer timer_{};
    flight::FlightTimer simulated_{};
    flight::GroundLatch ground_{};
    gnss::FirstFix first_fix_{};
    gnss::Acquisition acquisition_{};
    model::Ownship second_{};
    uint32_t opened_s_{0};
    uint16_t solution_utc_ms_{0};
    int32_t label_step_ms_{0};
    bool relabeled_{false};
    bool off_unmarked_{false};
    bool second_opened_{false};
    flight::ClimbWindow gnss_climb_{kGnssClimbWindowMs};
    flight::ClimbWindow barometer_climb_{kBarometerClimbWindowMs};
    uint32_t barometer_heard_ms_{0};
    uint32_t barometer_recorded_ms_{0};
    bool barometer_active_{false};
    uint32_t turn_reference_ms_{0};
    int32_t turn_reference_track_cdeg_{0};
    uint64_t pps_edge_us_{0};
    uint32_t pps_recorded_ms_{0};
    uint32_t motion_recorded_ms_{0};

    static constexpr uint32_t kBarometerClimbWindowMs = 1000;
    static constexpr uint32_t kGnssClimbWindowMs = 2000;
    static constexpr uint32_t kBarometerMaxAgeMs = 3 * boards::kBarometerPublishPeriodMs;
    static constexpr uint32_t kClimbMaxAgeMs = kBarometerMaxAgeMs;
    static constexpr uint32_t kBarometerRecordFloorMs = 875;
    static constexpr uint32_t kPpsRecordPeriodMs = 1000;
    static constexpr uint32_t kMotionRecordPeriodMs = 1000;
    OwnshipSettings settings_;
    bus::AccelerometerQueue* accelerometer_;
};

}

#endif
