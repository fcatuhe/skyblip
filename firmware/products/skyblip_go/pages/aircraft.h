#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_AIRCRAFT_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_AIRCRAFT_H

#include <cstdint>
#include <optional>

#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

enum class Detection : uint8_t { Unpaired, NotConnected, Airborne, NoFix, Listening, Heard };

struct Detected {
    Detection state{Detection::Unpaired};
    uint32_t address{kAircraftAddressUnset};
    char callsign[kCallsignBytes]{};
    uint8_t aircraft_type{0};
};

bool adopt(const Detected& detected, Aircraft& aircraft);
bool matches(const Detected& detected, const Aircraft& aircraft);
bool same_aircraft(const Detected& a, const Detected& b);
Aircraft heard_aircraft(const Detected& detected);

constexpr int kDetectedLines = 4;
constexpr int kDetectedTypeInset = 6;
constexpr int kDetectedNameInset = 24;
constexpr int kDetectedAddressInset = 50;
constexpr const char* kAircraftNoticeTitle = "BRAVO HEARS";

void draw_detected(ui::Canvas& canvas, const Detected& detected, const Aircraft& aircraft, int line,
                   const char* replaces = "");
int detected_value(char* out, const Detected& detected);

enum class FlarmDetection : uint8_t { Airborne, NoFix, Listening, Heard, Icao, Other };

struct FlarmDetected {
    FlarmDetection state{FlarmDetection::Listening};
    uint32_t id{kFlarmIdUnset};
};

bool adopt_flarm(const FlarmDetected& detected, Aircraft& aircraft);
bool flarm_matches(const FlarmDetected& detected, const Aircraft& aircraft);
bool same_flarm(const FlarmDetected& a, const FlarmDetected& b);

constexpr const char* kFlarmNoticeTitle = "GO HEARS";
constexpr const char* kFlarmIdLabel = "FLARM ID";

void draw_flarm_detected(ui::Canvas& canvas, const FlarmDetected& detected,
                         const Aircraft& aircraft, int line, const char* replaces = "");
int flarm_detected_value(char* out, const FlarmDetected& detected);

enum class NoticeVerb : uint8_t { None, Use, Set, Add, Replace };

struct NoticeOffer {
    NoticeVerb verb{NoticeVerb::None};
    int index{-1};
};

const char* notice_verb_word(NoticeVerb verb);

struct NoticeShown {
    NoticeVerb verb{NoticeVerb::None};
    char replaced[kAircraftNameBytes]{};

    bool operator==(const NoticeShown&) const = default;
};

NoticeShown notice_shown(const Settings& settings, const NoticeOffer& offer);

NoticeOffer transponder_offer(const Settings& settings, const Detected& detected);
NoticeOffer flarm_offer(const Settings& settings, const FlarmDetected& detected,
                        std::optional<uint32_t> transponder_heard);

bool take_transponder_offer(Settings& settings, const NoticeOffer& offer, const Detected& detected);
bool take_flarm_offer(Settings& settings, const NoticeOffer& offer, const FlarmDetected& detected);

constexpr const char* kReplacesText = "REPLACES";

void draw_aircraft_notice(ui::Canvas& canvas, const Detected& detected, const NoticeOffer& offer,
                          const Settings& settings, uint32_t seconds_left);
void draw_flarm_notice(ui::Canvas& canvas, const FlarmDetected& detected, const NoticeOffer& offer,
                       const Settings& settings, uint32_t seconds_left);

}

#endif
