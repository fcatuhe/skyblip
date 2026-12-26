#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_MENU_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_MENU_H

#include <cstdint>
#include <optional>

#include "ports/display.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/aircraft.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/page.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

enum class MenuRow : uint8_t {
    AircraftType,
    Callsign,
    AircraftAddress,
    Units,
    Range,
    Plot,
    Alarm,
    Status,
    RfCheck,
    Satellites,
    RadioLog,
    SelfTest,
    Light,
    Bravo,
    Aircraft,
    Detected,
    BravoLog,
    Power,
    Setup,
    FlarmHeard,
    FlarmId,
    ModeS,
    ListedAircraft,
    NewAircraft,
    Delete,
    kCount
};

struct Menu {
    const MenuRow* rows{nullptr};
    int row_count{0};
};

enum class Submenu : uint8_t { None, Setup, AircraftList, AircraftEditor };

Menu menu_for(Page page);
Menu setup_menu();
Menu aircraft_list_menu(int aircraft_count);
Menu aircraft_editor_menu(bool deletable);

constexpr bool hex_field(MenuRow row) {
    return row == MenuRow::AircraftAddress || row == MenuRow::FlarmId;
}

struct MenuValues {
    go::Settings settings{};
    Aircraft aircraft{};
    ports::Backlight light{ports::Backlight::Off};
    Detected detected{};
    std::optional<uint32_t> own_transponder{};
    bool sounds{true};
    FlarmDetected flarm{};
    std::optional<uint32_t> own_flarm{};
};

struct MenuSnapshot {
    Page page{Page::Radar};
    MenuValues values{};
    MenuRow focus{MenuRow::Light};
    int focus_index{0};
    Submenu submenu{Submenu::None};
    bool drafting{false};
};

Menu snapshot_menu(const MenuSnapshot& snapshot);

constexpr int kCallsignCharacters = static_cast<int>(kCallsignBytes) - 1;
constexpr char kCallsignBlank = ' ';
char next_callsign_character(char character);
int callsign_stored(char* out, const char* edited);

constexpr int kAircraftAddressCharacters = 6;
static_assert(kAircraftAddressCharacters <= kCallsignCharacters,
              "the field edits in the callsign's buffer");
char next_hex_character(char character);
uint32_t hex_typed(const char* edited);

struct AircraftType {
    uint8_t code;
    const char* name;
};

constexpr AircraftType kAircraftTypes[] = {
    {0, "UNKNOWN"},     {1, "LIGHT"},       {2, "HEAVY"},        {3, "LIGHT HELI"}, {4, "GLIDER"},
    {5, "BALLOON"},     {6, "MICROLIGHT"},  {7, "PARAGLIDER"},   {8, "SKYDIVER"},   {9, "VTOL"},
    {10, "GYROCOPTER"}, {15, "HEAVY HELI"}, {16, "HANG GLIDER"}, {17, "PARAMOTOR"}};
constexpr int kNamedAircraftTypes =
    static_cast<int>(sizeof(kAircraftTypes) / sizeof(kAircraftTypes[0]));
bool named_aircraft_type(uint8_t code);

enum class MenuAction : uint8_t { None, Moved, Changed, Open, Leave, Light, Use };

const char* menu_row_label(MenuRow row);
const char* aircraft_type_name(uint8_t code);
uint8_t next_aircraft_type(uint8_t code);

constexpr bool opens_a_submenu(MenuRow row) {
    return row == MenuRow::Aircraft || row == MenuRow::Setup;
}

constexpr bool opens_a_page(MenuRow row) {
    return row == MenuRow::RadioLog || row == MenuRow::Satellites || row == MenuRow::Status ||
           row == MenuRow::RfCheck || row == MenuRow::SelfTest || row == MenuRow::Bravo ||
           row == MenuRow::BravoLog;
}

Page page_behind(MenuRow row);

constexpr int kMenuValueBytes = 16;
int menu_row_value(char* out, MenuRow row, const MenuValues& values);

constexpr int kMenuScale = kFrameScale;
constexpr int kMenuLeftX = kFrameLeftX;
constexpr int kMenuCellWidth = kFrameCellWidth;
constexpr int kMenuRightX = kGlassWidth - kFrameLeftX;
constexpr int kMenuRowsTop = kOpenedRuleY + kBodyBelowRule;
constexpr int kMenuRowHeight = 20;
constexpr int kMenuBarHeight = kMenuRowHeight - 2;
constexpr int kMenuBarRadius = 3;
constexpr int kMenuTextInset = (kMenuBarHeight - ui::kCharacterHeight * kMenuScale) / 2;
constexpr int kMenuLines = (kBodyBottom - kMenuRowsTop) / kMenuRowHeight;

constexpr int menu_line_top(int line) { return kMenuRowsTop + line * kMenuRowHeight; }
constexpr int menu_line_text_y(int line) { return menu_line_top(line) + kMenuTextInset; }

int menu_row_index(const Menu& menu, MenuRow row);
int menu_first_row(const Menu& menu, int focus_index);

int editor_row_lines(MenuRow row, MenuRow focus);
int editor_first_row(const Menu& menu, int focus_index);

constexpr const char* kSetupTitle = "SETUP";
constexpr const char* kAircraftListTitle = "AIRCRAFT";
constexpr const char* kNewAircraftTitle = "NEW AIRCRAFT";
constexpr const char* kNewAircraftRow = "NEW AIRCRAFT";
constexpr const char* kInUseMark = "*";
constexpr const char* kTransponderHeardLabel = "BRAVO";
constexpr const char* kFlarmHeardLabel = "FLARM";
constexpr const char* kReplacesWord = "REPLACES ";
constexpr int kReplacedCells = 6;
constexpr int kAircraftRowCells = 6;

Keys menu_keys(const MenuSnapshot& snapshot);
void draw_menu(ui::Canvas& canvas, const MenuSnapshot& snapshot);
void menu_row_text(ui::Canvas& canvas, int line, const char* label, const char* value,
                   bool focused);
int aircraft_row_label(char* out, const Aircraft& aircraft, bool in_use);
Settings offer_view(const Settings& settings, bool drafting);
NoticeOffer heard_offer(MenuRow row, const MenuValues& values, bool drafting);
void draw_aircraft_list(ui::Canvas& canvas, const MenuSnapshot& snapshot, const Menu& menu);
void draw_aircraft_editor(ui::Canvas& canvas, const MenuSnapshot& snapshot, const Menu& menu);

struct CallsignSnapshot {
    const char* title{"CALLSIGN"};
    const char* text{""};
    int cursor{0};
    bool clears{false};
    std::optional<uint32_t> heard{};
    const char* heard_text{""};
    bool refused{false};
    const char* taken_by{""};
};

bool callsign_press_clears(const char* text, int cursor);

constexpr int kCallsignScale = 3;
constexpr int kCallsignCellWidth = ui::kCellWidth * kCallsignScale;
constexpr int field_text_x(int characters) {
    return (kGlassWidth - characters * kCallsignCellWidth) / 2;
}
constexpr int kCallsignTextX = field_text_x(kCallsignCharacters);
constexpr int kCallsignTextY = 80;
constexpr int kCallsignCursorY = kCallsignTextY + 7 * kCallsignScale + 4;
constexpr int kCallsignCursorHeight = 3;
constexpr int kOwnTransponderY = kCallsignCursorY + kCallsignCursorHeight + 8;
constexpr const char* kOwnTransponderText = "BRAVO HEARS";
constexpr const char* kOwnFlarmText = "GO HEARS";
constexpr const char* kOwnTransponderRefusedText = "NOT ACCEPTED";
constexpr const char* kTakenText = "ALREADY ON";

constexpr const char* kFieldChangeVerb = "CHANGE";
constexpr const char* kFieldNextVerb = "NEXT";
constexpr const char* kFieldSaveVerb = "SAVE";
constexpr const char* kFieldEraseVerb = "ERASE";
constexpr const char* kFieldKeepVerb = "KEEP";
constexpr const char* kDeleteVerb = "DELETE";

const char* field_button_verb(const CallsignSnapshot& snapshot);
void draw_callsign(ui::Canvas& canvas, const CallsignSnapshot& snapshot);

constexpr const char* kAircraftAddressClearLines[] = {"YOUR TRANSPONDER", "SHOWS AS", "TRAFFIC"};
constexpr const char* kFlarmClearLines[] = {"YOUR FLARM", "SHOWS AS", "TRAFFIC"};
constexpr const char* kDeleteClearLines[] = {"LEAVES THE", "AIRCRAFT LIST"};

struct ClearSnapshot {
    const char* title{""};
    const char* text{""};
    int text_scale{kCallsignScale};
    const char* const* lines{kAircraftAddressClearLines};
    int line_count{3};
    const char* verb{kFieldEraseVerb};
    uint32_t seconds_left{0};
};

void draw_clear(ui::Canvas& canvas, const ClearSnapshot& snapshot);

class MenuEditor {
   public:
    static constexpr uint32_t kIdleReturnHoldMs = 60000;

    enum class Refusal : uint8_t { None, Heard, Taken };

    void enter(Page page, uint32_t now_ms);
    void leave();

    bool active() const { return active_; }
    Page page() const { return page_; }
    Submenu submenu() const { return submenu_; }
    bool drafting() const { return drafting_; }
    Menu menu(const Settings& settings) const;
    MenuRow focus(const Settings& settings) const;
    int focus_index() const { return focus_; }
    Aircraft edited(const Settings& settings) const;
    Page opening() const { return opening_; }

    void button(uint32_t now_ms);
    void pad(uint32_t now_ms);

    bool editing() const { return editing_; }
    bool clearing() const { return clearing_; }
    uint32_t clear_seconds_left(uint32_t now_ms) const;
    bool refused() const { return refusal_ != Refusal::None; }
    Refusal refusal() const { return refusal_; }
    const char* name() const { return name_; }
    MenuRow field() const { return field_; }
    const char* text() const { return text_; }
    int cursor() const { return cursor_; }

    MenuAction tick(uint32_t now_ms, const MenuValues& current, MenuValues& next);

   private:
    MenuAction handle(uint32_t now_ms, const MenuValues& current, MenuValues& next);
    bool pinned() const {
        return submenu_ == Submenu::AircraftList || submenu_ == Submenu::AircraftEditor;
    }
    MenuAction unpin(const Settings& settings);
    MenuAction act(const MenuValues& current, MenuValues& next);
    MenuAction advance(const Settings& settings);
    MenuAction open_listed(const MenuValues& current, MenuValues& next);
    MenuAction take_heard(MenuRow row, const MenuValues& current, MenuValues& next);
    MenuAction use(const MenuValues& current, MenuValues& next, int index);
    MenuAction commit(const MenuValues& current, MenuValues& next, const Aircraft& aircraft);
    void open(Submenu submenu, int focus);
    void back_to_settings();
    void edit(MenuRow field, const Aircraft& aircraft);
    int characters() const;
    MenuAction roll();
    MenuAction step(const MenuValues& current, MenuValues& next);
    MenuAction store(const MenuValues& current, MenuValues& next);
    MenuAction refuse(Refusal refusal, const Aircraft* holder = nullptr);
    MenuAction clear(const MenuValues& current, MenuValues& next);
    MenuAction confirm_clear(const MenuValues& current, MenuValues& next);
    MenuAction delete_flown(const MenuValues& current, MenuValues& next);
    MenuAction keep();
    void close_field();

    enum class Pending : uint8_t { None, Act, Advance };

    Page page_{Page::Radar};
    Page opening_{Page::Radar};
    int focus_{0};
    uint32_t idle_since_ms_{0};
    Pending pending_{Pending::None};
    bool active_{false};
    Submenu submenu_{Submenu::None};
    bool drafting_{false};
    Aircraft draft_{};
    uint32_t pinned_revision_{0};
    bool editing_{false};
    bool clearing_{false};
    Refusal refusal_{Refusal::None};
    MenuRow field_{MenuRow::Callsign};
    int cursor_{0};
    char text_[kCallsignBytes]{0};
    char name_[kAircraftNameBytes]{0};
};

}

#endif
