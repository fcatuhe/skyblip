#include <cstdio>
#include <string>
#include <vector>

#include "core/flight/log_record.h"
#include "core/flight/log_session.h"
#include "core/flight/state.h"
#include "driver.h"

using namespace skyblip;
using namespace skyblip::flight;
using namespace skyblip::spock_driver;

namespace {

constexpr uint32_t kBaseUtcS = 1790000000u;

const char* action_text(LogAction action) {
    switch (action) {
        case LogAction::Idle: return "Idle";
        case LogAction::OpenSession: return "OpenSession";
        case LogAction::AppendRecord: return "AppendRecord";
        case LogAction::CloseSession: return "CloseSession";
    }
    return "Idle";
}

model::Ownship make_own(uint32_t utc_s, bool usable, bool airborne_now) {
    model::Ownship own{};
    own.fix_valid = usable;
    own.utc_valid = usable;
    own.utc_s = utc_s;
    own.latitude_1e7 = 450000000;
    own.longitude_1e7 = 50000000;
    own.altitude_hae_valid = true;
    own.altitude_hae_mm = 1000000;
    own.speed_valid = true;
    own.speed_mm_s = airborne_now ? 30000 : 0;
    own.flight_state =
        static_cast<uint8_t>(airborne_now ? FlightState::Airborne : FlightState::Ground);
    return own;
}

}

int main() {
    LogSession session;
    int steps = 0;
    uint32_t now_ms = 0;
    uint32_t utc_s = kBaseUtcS;
    LogAction last_action = LogAction::Idle;

    return run(
        [&] {
            session = LogSession{};
            steps = 0;
            now_ms = 0;
            utc_s = kBaseUtcS;
            last_action = LogAction::Idle;
        },
        [&](const std::string& action, const std::vector<std::string>&) {
            steps++;
            last_action = LogAction::Idle;
            if (action == "fill_ground") {
                while (session.queued() < kLogPreTakeoffRecords) {
                    now_ms += kLogRecordPeriodMs;
                    utc_s++;
                    last_action = session.update(make_own(utc_s, true, false), false, now_ms);
                }
            } else if (action == "update_ground") {
                now_ms += kLogRecordPeriodMs;
                utc_s++;
                last_action = session.update(make_own(utc_s, true, false), false, now_ms);
            } else if (action == "update_airborne") {
                now_ms += kLogRecordPeriodMs;
                utc_s++;
                last_action = session.update(make_own(utc_s, true, true), false, now_ms);
            } else if (action == "update_unusable") {
                now_ms += kLogRecordPeriodMs;
                utc_s++;
                last_action = session.update(make_own(utc_s, false, false), false, now_ms);
            } else if (action == "commit_one") {
                uint8_t raw[kLogRecordBytes]{};
                if (session.peek(kBaseUtcS, raw)) session.commit();
            } else if (action == "peek_probe") {
                uint8_t raw[kLogRecordBytes]{};
                (void)session.peek(kBaseUtcS, raw);
            } else if (action == "reset") {
                session.reset();
            }
        },
        [&] {
            LogSession copy = session;
            uint8_t raw[kLogRecordBytes]{};
            const bool peekable = copy.peek(kBaseUtcS, raw);
            std::printf(
                "{\"steps\":%d,\"open\":%s,\"closing\":%s,\"queued\":%d,\"dropped\":%u,"
                "\"last_action\":\"%s\",\"peekable\":%s}",
                steps, session.recording() ? "true" : "false", session.closing() ? "true" : "false",
                session.queued(), session.dropped(), action_text(last_action),
                peekable ? "true" : "false");
        });
}
