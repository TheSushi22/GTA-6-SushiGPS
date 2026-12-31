// Sushi GPS's menu: a small panel drawn over the game's window, opened with a key (Home unless
// sushigps.ini says otherwise) and driven by the keyboard. Its options are the lines of kRows, in tabs.
//
// shortcut: the panel is a borderless always-on-top window laid over the game's, not something drawn
// into the game's own frames, so a capture of the game alone does not show it. Draw it in the swap
// chain's Present if it has to be in recordings.
#include "voice.hpp"
#include "sushigps.hpp"
#include "x3console.h" // x3Console's commands and buttons; does nothing when it is not installed

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <string>
#include <utility>

#include <objidl.h> // gdiplus.h needs it
#include <gdiplus.h>
#include <dwmapi.h>

namespace {

// Black and orange.
constexpr COLORREF kBack = RGB(10, 9, 8), kPanel = RGB(22, 19, 16), kAccent = RGB(255, 122, 0), kGlow = RGB(255, 170, 64);
constexpr COLORREF kText = RGB(248, 243, 236), kDim = RGB(163, 151, 138), kDark = RGB(20, 11, 2); // kDark: words on orange
constexpr COLORREF kChosen = RGB(52, 29, 9), kTrack = RGB(54, 48, 42), kIdle = RGB(104, 96, 88); // the row chosen, a control's empty part, a row that does nothing now
constexpr COLORREF kLift = RGB(255, 200, 0), kStop = RGB(255, 30, 30); // line.inc's kRaceYellow and kRaceRed
// At a 1080-line game window. The panel is as tall as its fullest tab, so it does not jump between tabs.
constexpr int kWidth = 560, kHeader = 66, kTabBar = 46, kRowHeight = 42, kHelp = 92, kFooter = 36, kLeft = 26, kRight = 26;

const wchar_t* const kToggles[] = {L"ignore_one_way", L"best_side", L"shortest_distance"};
const int kToggleDefaults[] = {1, 1, 0};

// A preset is several settings at once: the three switches in kToggles' order, or the arrows' style in kStyled's.
struct Preset {
    const wchar_t* name;
    int values[4];
};
constexpr Preset kPresets[] = {
    {L"Default", {0, 0, 0}}, // the game's own routes
    {L"Smart", {1, 1, 0}},
    {L"Shortest", {1, 1, 1}},
    {L"Legal", {0, 1, 0}},
};
constexpr int kPresetCount = static_cast<int>(std::size(kPresets));
const wchar_t* const kPresetNames[] = {kPresets[0].name, kPresets[1].name, kPresets[2].name, kPresets[3].name};
const wchar_t* const kStyled[] = {L"arrows_opacity", L"arrows_size", L"arrows_far_fade", L"arrows_show"};
const int kStyledDefaults[] = {100, 100, 0, 0};
constexpr Preset kStyles[] = {
    {L"Subtle", {50, 80, 1, 1}},
    {L"Normal", {100, 100, 0, 0}},
    {L"Bold", {100, 140, 0, 0}},
};
constexpr int kStyleCount = static_cast<int>(std::size(kStyles));
const wchar_t* const kStyleNames[] = {kStyles[0].name, kStyles[1].name, kStyles[2].name};
struct PresetSet {
    const wchar_t* word; // for the console
    const Preset* list;
    int count;
    const wchar_t* const* names;
    const wchar_t* const* settings;
    const int* defaults;
    int parts;
    bool switches; // any value but 0 is on
};
const PresetSet kRoutePresets{L"preset", kPresets, kPresetCount, kPresetNames, kToggles, kToggleDefaults, 3, true};
const PresetSet kStylePresets{L"style", kStyles, kStyleCount, kStyleNames, kStyled, kStyledDefaults, 4, false};
const wchar_t* const kShows[] = {L"All", L"Fewer", L"Near turns"};
const wchar_t* const kHighways[] = {L"Off", L"Bicycles, scooters", L"Always"};
// The arrows' colours, in the order of arrows.inc's kArrowColours; kColourLooks is how each looks.
const wchar_t* const kArrowColours[] = {L"Route", L"White", L"Yellow", L"Orange", L"Red", L"Pink", L"Purple", L"Blue", L"Green", L"Race pink"};
const wchar_t* const kLooks[] = {L"Arrows", L"Line", L"Racing"};
const wchar_t* const kPaces[] = {L"Careful", L"Normal", L"Fast"};
const wchar_t* const kSignSizes[] = {L"Off", L"Small", L"Medium", L"Big"};
const wchar_t* const kClicks[] = {L"Off", L"Every click", L"With T held"};
const wchar_t* const kPlaceNames[] = {L"Gun store", L"Gas station", L"Garage", L"Car workshop", L"Pay 'n' Spray", L"Car wash", L"Food",
                                      L"Convenience store", L"Liquor store", L"Bar", L"Clothes and shoes", L"Hairdresser", L"Tattoo parlor",
                                      L"Pawn shop", L"Jewelry store", L"Electronics", L"Shooting range", L"Home", L"Hotel or motel"};
static_assert(std::size(kPlaceNames) == kPlaceKindCount);
const wchar_t* const kVoiceNames[] = {L"Off", L"Calm", L"Dry", L"Vice"};
static_assert(std::size(kVoiceNames) == kVoices + 1);
constexpr int kArrowColourCount = static_cast<int>(std::size(kArrowColours));
static_assert(std::size(kColourLooks) == std::size(kArrowColours));

const wchar_t* const kTabs[] = {L"Routes", L"Stops", L"Arrows", L"Style", L"Turns", L"Minimap"};
constexpr int kTabCount = static_cast<int>(std::size(kTabs));

// The menu's options: a new one is a line here, and x3Console's "gps" command has it too. With
// `choices` the value is one of those names, without and `most` 1 it is a switch, else a number.
struct Row {
    int tab;
    const wchar_t* label;
    const wchar_t* help;    // at most two lines under the rows
    const wchar_t* setting; // its name in sushigps.ini; null is the preset, or an action
    int otherwise, least, most, step;
    const wchar_t* const* choices;
    const wchar_t* unit;
    const wchar_t* needs; // the switch, on when not set, without which this one does nothing
    Do act = Do::Nothing;      // not a setting: what Enter has done, and `unit` its name for the console
    int looks = 7;             // the looks it does something for: 1 arrows, 2 the line, 4 racing
};
constexpr Row kRows[] = {
    {0, L"Preset", L"Sets the three switches below together. Default leaves routes to the game.", nullptr, 1, 0, kPresetCount - 1, 1, kPresetNames, nullptr, nullptr},
    {0, L"Wrong-way roads", L"Routes may go against one-way streets.", L"ignore_one_way", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {0, L"Better side of the pin", L"Goes to a spot a few metres from your pin when the way there is much shorter.", L"best_side", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {0, L"Shortest distance", L"Plans by metres. Off plans by time, as the game does.", L"shortest_distance", 0, 0, 1, 1, nullptr, nullptr, nullptr},
    {0, L"Avoid highways", L"Keeps routes off highways, unless there is no other way.", L"avoid_highways", 1, 0, 2, 1, kHighways, nullptr, nullptr},
    {0, L"Avoid the police", L"Routes go round red wanted areas and the circle the police search in.", L"avoid_police", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {0, L"Auto drive", nullptr, nullptr, 0, 0, 0, 1, nullptr, L"drive", nullptr, Do::Drive},
    {0, L"Reset all settings", L"Puts every setting in this menu back to its default. It asks once more first.", nullptr, 0, 0, 0, 1, nullptr, L"reset", nullptr, Do::Reset},
    {1, L"Clicks add stops", L"A click on the map adds a stop, a click on a stop removes it. Hold the mouse button to put a stop where it fits best.", L"stops", 0, 0, 2, 1, kClicks, nullptr, nullptr},
    {1, L"Shortest order", L"Puts your stops in the order that makes the shortest drive.", nullptr, 0, 0, 0, 1, nullptr, L"order", nullptr, Do::Order},
    {1, L"Clear the route", L"Takes away your waypoint and all stops.", nullptr, 0, 0, 0, 1, nullptr, L"clear", nullptr, Do::Clear},
    {1, L"Place to find", nullptr, L"find_kind", 0, 0, kPlaceKindCount - 1, 1, kPlaceNames, nullptr, nullptr},
    {1, L"Go to the nearest", L"The nearest one becomes your next stop.", nullptr, 0, 0, 0, 1, nullptr, L"nearest", nullptr, Do::Nearest},
    {1, L"Add one on the way", L"The one that costs the least detour becomes a stop on your route.", nullptr, 0, 0, 0, 1, nullptr, L"along", nullptr, Do::Along},
    {2, L"Route on the road", L"Shows your route on the road ahead, while you drive.", L"arrows", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {2, L"Look", L"Arrows, one solid line, or racing arrows that warn you when you are too fast.", L"arrows_look", 2, 0, 2, 1, kLooks, nullptr, L"arrows"},
    {2, L"Colour", L"Their colour while your speed is right. Yellow, orange or red would hide the warnings.", L"arrows_colour", 0, 0, kArrowColourCount - 1, 1, kArrowColours, nullptr, nullptr},
    {2, L"Spacing", L"From one arrow to the next. Wider spacing lets them reach further.", L"arrows_spacing", 5, 3, 10, 1, nullptr, L" m", L"arrows", Do::Nothing, 5},
    {2, L"Distance", L"How far ahead the arrows reach. At 5 m spacing the game has enough for 320 m.", L"arrows_distance", 200, 50, 600, 50, nullptr, L" m", L"arrows", Do::Nothing, 5},
    {2, L"Pulse", L"A wave runs along the arrows, away from you. Off keeps them still.", L"arrows_pulse", 0, 0, 1, 1, nullptr, nullptr, L"arrows", Do::Nothing, 5},
    {2, L"On mission routes", L"Shows a mission's route too, when you have no waypoint of your own.", L"arrows_mission", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {2, L"Mission colour", L"The colour on a mission's route.", L"arrows_mission_colour", 9, 0, kArrowColourCount - 1, 1, kArrowColours, nullptr, nullptr},
    {3, L"Arrow style", L"Sets the four options below together.", nullptr, 1, 0, kStyleCount - 1, 1, kStyleNames, nullptr, nullptr},
    {3, L"Opacity", L"Lower lets the road show through. For the floating arrows and the line too.", L"arrows_opacity", 100, 10, 100, 10, nullptr, L"%", nullptr},
    {3, L"Size", L"How big the arrows on the road are.", L"arrows_size", 100, 50, 200, 10, nullptr, L"%", L"arrows", Do::Nothing, 5},
    {3, L"Far arrows fade", L"The further ahead an arrow is, the fainter.", L"arrows_far_fade", 0, 0, 1, 1, nullptr, nullptr, L"arrows", Do::Nothing, 5},
    {3, L"Arrows show", L"All of the route, fewer on its straights, or only near turns.", L"arrows_show", 0, 0, 2, 1, kShows, nullptr, L"arrows", Do::Nothing, 1},
    {4, L"Corner speed", L"How fast the arrows let you take a bend, for the vehicle you drive. Careful warns you sooner.", L"race_pace", 1, 0, 2, 1, kPaces, nullptr, nullptr},
    {4, L"Floating arrows", L"Over each turn ahead: more arrows, a sharper turn. Their colour is for your speed.", L"turn_signs", 1, 0, 1, 1, nullptr, nullptr, nullptr},
    {4, L"U-turn sign", L"A sign at the top of the screen when your route is behind you.", L"uturn_sign", 1, 0, 3, 1, kSignSizes, nullptr, nullptr},
    {4, L"U-turn sign opacity", L"Lower lets the game show through the U-turn sign.", L"uturn_opacity", 100, 10, 100, 10, nullptr, L"%", L"uturn_sign"},
    {4, L"Automatic turn signals", L"Your vehicle signals by itself before a turn on the route.", L"turn_signals", 0, 0, 1, 1, nullptr, nullptr, nullptr},
    {4, L"Spoken directions", L"A voice calls the turns while you drive. Each says a line as you choose it.", L"voice", 1, 0, kVoices, 1, kVoiceNames, nullptr, nullptr},
    {4, L"Voice volume", L"How loud the voice and its chime are.", L"voice_volume", 50, 0, 100, 10, nullptr, L"%", L"voice"},
    {4, L"Corner chime", L"Two notes as you reach a turn that was called.", L"voice_chime", 1, 0, 1, 1, nullptr, nullptr, L"voice"},
    {5, L"Zoom on foot", L"100% is the game's own. Higher is closer, lower shows more of the map.", L"minimap_zoom", 100, 30, 300, 10, nullptr, L"%", nullptr},
    {5, L"Zoom while driving", L"100% is the game's own. Higher is closer, lower shows more of the map.", L"minimap_zoom_driving", 100, 30, 300, 10, nullptr, L"%", nullptr},
    {5, L"Move right", L"0% is the game's own place, 100% is the right edge of the screen.", L"minimap_across", 0, 0, 100, 5, nullptr, L"%", nullptr},
    {5, L"Move up", L"0% is the game's own place, 100% is the top of the screen.", L"minimap_up", 0, 0, 100, 5, nullptr, L"%", nullptr},
    {5, L"Size", L"100% is the game's own.", L"minimap_size", 100, 50, 200, 5, nullptr, L"%", nullptr},
    {5, L"Keep north up", L"The map stays still and your arrow turns.", L"minimap_north", 0, 0, 1, 1, nullptr, nullptr, nullptr},
};

constexpr int rows_in(int tab)
{
    int count = 0;
    for (const Row& row : kRows)
        count += row.tab == tab;
    return count;
}
constexpr int most_rows()
{
    int most = 0;
    for (int t = 0; t < kTabCount; ++t)
        most = max(most, rows_in(t));
    return most;
}
constexpr int kHeight = kHeader + kTabBar + most_rows() * kRowHeight + kHelp + kFooter;

HWND g_panel = nullptr, g_sign = nullptr; // the menu; the U-turn sign
bool g_open = false;
std::uint64_t g_sign_shown_until = 0; // the U-turn sign is shown for a moment when its options change
int g_tab = 0, g_row = 0; // the row counts within the tab
UINT g_open_key = VK_HOME;
enum class Reset { Idle, Asked, Done } g_reset = Reset::Idle; // how far "Reset all settings" is
bool g_enter_down = false; // Enter held down repeats, and must not answer the question it asked

int get(const wchar_t* name, int otherwise) { return static_cast<int>(GetPrivateProfileIntW(L"sushigps", name, otherwise, sushigps_ini())); }
void set(const wchar_t* name, int value)
{
    wchar_t text[16];
    std::swprintf(text, std::size(text), L"%d", value);
    WritePrivateProfileStringW(L"sushigps", name, text, sushigps_ini());
}

// Every setting back to its default, by taking it out of the file. The key that opens the menu stays.
void reset_settings()
{
    auto forget = [](const wchar_t* name) { WritePrivateProfileStringW(L"sushigps", name, nullptr, sushigps_ini()); };
    for (const Row& row : kRows)
        if (row.setting)
            forget(row.setting);
    forget(L"vehicle_grip"); // the one with no row
}
// Enter on its row: the first time it asks, the second it does it.
void press_reset()
{
    if (g_reset == Reset::Asked)
        reset_settings();
    g_reset = g_reset == Reset::Asked ? Reset::Done : Reset::Asked;
}

// Which preset the settings are, or -1.
int preset(const PresetSet& of = kRoutePresets)
{
    for (int p = 0; p < of.count; ++p) {
        bool same = true;
        for (int i = 0; i < of.parts; ++i) {
            const int is = get(of.settings[i], of.defaults[i]), wanted = of.list[p].values[i];
            same = same && (of.switches ? (is != 0) == (wanted != 0) : is == wanted);
        }
        if (same)
            return p;
    }
    return -1;
}

// The nth row of a tab.
const Row& row_at(int tab, int n)
{
    for (const Row& row : kRows)
        if (row.tab == tab && n-- == 0)
            return row;
    return kRows[0];
}

// What an option does, in the words under the rows.
void describe(const Row& row, wchar_t* out, std::size_t size)
{
    const bool stops = row.tab == 1, clicks = row.choices == kClicks;
    if (stops && (sushigps_stops() == kStopsOff || (clicks && sushigps_stops() == kStopsNoClicks))) {
        std::swprintf(out, size, L"Does not work here: something else has changed this part of the game. sushigps.log says what.");
    } else if (row.act == Do::Drive) {
        const wchar_t* const kSaid[] = {L"The game drives your route, with the normal camera. Steer or hold the brake to take over.",
                                        L"On. Steer or hold the brake to take over.", L"Get in the driver's seat first.", L"Set a waypoint first.",
                                        L"The game does not drive this vehicle, or not from here."};
        std::swprintf(out, size, L"%ls", kSaid[sushigps_auto()]);
    } else if (row.act == Do::Reset && g_reset != Reset::Idle) {
        std::swprintf(out, size, L"%ls", g_reset == Reset::Done ? L"Done. Every setting is back to its default."
                                                              : L"Are you sure? Enter again puts everything back to default. Any other key keeps your settings.");
    } else if (row.choices == kPlaceNames) {
        const int metres = sushigps_find_metres();
        if (metres == kFindNone)
            std::swprintf(out, size, L"You have not discovered one yet. Only places on your map are found.");
        else if (metres < 0)
            std::swprintf(out, size, L"What the two options below look for, among the places on your map.");
        else if (metres < 1000)
            std::swprintf(out, size, L"The nearest one is %d m away in a straight line.", metres);
        else
            std::swprintf(out, size, L"The nearest one is %.1f km away in a straight line.", metres / 1000.0);
    } else {
        std::swprintf(out, size, L"%ls", row.help);
    }
}

// Whether the row is about the arrows' warning colours: these are shown under its words.
bool about_speed(const Row& row)
{
    return row.setting && (!std::wcscmp(row.setting, L"arrows_look") || !std::wcscmp(row.setting, L"race_pace") || !std::wcscmp(row.setting, L"turn_signs"));
}

bool is_preset(const Row& row) { return !row.setting && row.act == Do::Nothing; }
bool for_look(const Row& row)
{
    const int look = get(L"arrows_look", 2);
    return row.looks >> (look < 0 || look > 2 ? 2 : look) & 1;
}
const PresetSet& presets_of(const Row& row) { return row.choices == kStyleNames ? kStylePresets : kRoutePresets; }
bool is_switch(const Row& row) { return !row.choices && row.most == 1; }

// The row's value; the preset's is -1 when the switches match none.
int value_of(const Row& row)
{
    if (row.act != Do::Nothing)
        return 0;
    if (!row.setting)
        return preset(presets_of(row));
    const int value = get(row.setting, row.otherwise);
    if (is_switch(row))
        return value != 0;
    return row.choices && (value < row.least || value > row.most) ? row.otherwise : value;
}

void choose_preset(int p, const PresetSet& of = kRoutePresets)
{
    for (int i = 0; i < of.parts; ++i)
        set(of.settings[i], of.list[p].values[i]);
}

// What a change to the voice, its volume or its chime sounds like, at once. Never a direction, which could
// be taken for a real one; and the volume and the chime cut nothing off that is being said.
void hear(const Row& row)
{
    const int voice = get(L"voice", 1), volume = get(L"voice_volume", 50);
    if (!row.setting || std::wcsncmp(row.setting, L"voice", 5))
        return;
    if (!std::wcscmp(row.setting, L"voice"))
        voice_say(voice, volume, kClipStart); // voice 0 says nothing, and cuts off the one before
    else if (voice && value_of(row) && !voice_busy())
        voice_say(voice, volume, kClipChime);
}

// Left (-1), right or Enter (1). Names and switches go round at the ends, numbers stop there.
void change(const Row& row, int by)
{
    const int now = value_of(row), count = row.most + 1;
    if (row.act != Do::Nothing)
        return; // Enter alone
    if (row.setting && !std::wcsncmp(row.setting, L"uturn", 5))
        g_sign_shown_until = GetTickCount64() + 2000;
    if (!row.setting) {
        choose_preset(now < 0 ? 0 : (now + by + count) % count, presets_of(row));
    } else if (row.choices || is_switch(row)) {
        set(row.setting, (now + by + count) % count);
    } else { // to the next multiple of the step, from wherever sushigps.ini or the console put it
        const int to = (by < 0 ? (now + row.step - 1) / row.step - 1 : now / row.step + 1) * row.step;
        set(row.setting, min(max(to, row.least), row.most));
    }
}

// The game's window: the largest visible top-level one of this process.
HWND game_window()
{
    struct Found {
        HWND window;
        long long area;
    } found{};
    EnumWindows(
        [](HWND window, LPARAM out) -> BOOL {
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            RECT r;
            if (process != GetCurrentProcessId() || window == g_panel || window == g_sign || !IsWindowVisible(window) || !GetClientRect(window, &r))
                return TRUE;
            auto& best = *reinterpret_cast<Found*>(out);
            if (const long long area = static_cast<long long>(r.right) * r.bottom; area > best.area)
                best = {window, area};
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found.window;
}

bool game_in_front()
{
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

// Sizes follow the game window's height. Returns the scale in 1/1000.
int place()
{
    RECT client{};
    POINT corner{};
    const HWND game = game_window();
    if (!game || !GetClientRect(game, &client) || !ClientToScreen(game, &corner))
        return 1000;
    const int scale = max(600, MulDiv(client.bottom, 1000, 1080));
    SetWindowPos(g_panel, HWND_TOPMOST, corner.x + MulDiv(48, scale, 1000), corner.y + MulDiv(180, scale, 1000), MulDiv(kWidth, scale, 1000),
                 MulDiv(kHeight, scale, 1000), SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return scale;
}

void show(bool open)
{
    g_open = open;
    g_reset = Reset::Idle;
    if (open) {
        place();
        SetTimer(g_panel, 1, 250, nullptr);
        InvalidateRect(g_panel, nullptr, FALSE);
    } else {
        KillTimer(g_panel, 1);
        ShowWindow(g_panel, SW_HIDE);
    }
}

void key_name(UINT key, wchar_t* out, int size)
{
    LONG scan = static_cast<LONG>(MapVirtualKeyW(key, MAPVK_VK_TO_VSC)) << 16;
    if (key >= VK_PRIOR && key <= VK_DELETE)
        scan |= 1 << 24; // the navigation keys are "extended": without this Home reads as "Num 7"
    if (!GetKeyNameTextW(scan, out, size))
        std::swprintf(out, size, L"key %u", key);
}

Gdiplus::Color solid(COLORREF c) { return {GetRValue(c), GetGValue(c), GetBValue(c)}; }

// Draws the whole panel, `all` being its size.
void draw(HDC dc, const RECT& all)
{
    const int scale = MulDiv(all.right, 1000, kWidth);
    auto px = [scale](int v) { return MulDiv(v, scale, 1000); };
    auto font = [&](int size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    const HFONT title = font(27, FW_BLACK), body = font(17, FW_SEMIBOLD), small_font = font(14, FW_SEMIBOLD);
    const HGDIOBJ old_font = SelectObject(dc, body);
    SetBkMode(dc, TRANSPARENT);

    // Every shape has smooth edges, which plain GDI cannot give.
    auto on = [&](auto&& paint_it) {
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        paint_it(graphics);
    };
    auto fill = [&](int left, int top, int right, int bottom, COLORREF colour) {
        const RECT r{left, top, right, bottom};
        SetDCBrushColor(dc, colour);
        FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    auto fade = [&](int left, int top, int right, int bottom, COLORREF from, COLORREF to, bool down) { // one colour into another
        on([&](Gdiplus::Graphics& g) {
            const Gdiplus::Rect r(left, top, right - left, bottom - top);
            Gdiplus::LinearGradientBrush brush(r, solid(from), solid(to), down ? Gdiplus::LinearGradientModeVertical : Gdiplus::LinearGradientModeHorizontal);
            brush.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
            g.FillRectangle(&brush, r);
        });
    };
    auto round = [&](int left, int top, int right, int bottom, int radius, COLORREF colour) {
        const int d = min(2 * radius, min(right - left, bottom - top));
        if (d < 1)
            return;
        Gdiplus::GraphicsPath path;
        path.AddArc(left, top, d, d, 180.0f, 90.0f);
        path.AddArc(right - d, top, d, d, 270.0f, 90.0f);
        path.AddArc(right - d, bottom - d, d, d, 0.0f, 90.0f);
        path.AddArc(left, bottom - d, d, d, 90.0f, 90.0f);
        path.CloseFigure();
        const Gdiplus::SolidBrush brush(solid(colour));
        on([&](Gdiplus::Graphics& g) { g.FillPath(&brush, &path); });
    };
    auto disc = [&](int x, int y, int radius, COLORREF colour) { round(x - radius, y - radius, x + radius, y + radius, radius, colour); };
    auto chevron = [&](int x, int y, int size, bool right_way, COLORREF colour) { // its tip at x
        const int back = right_way ? -size : size;
        const Gdiplus::Point corners[] = {{x + back, y - size}, {x, y}, {x + back, y + size}};
        Gdiplus::Pen pen(solid(colour), static_cast<Gdiplus::REAL>(max(1, px(2))));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        on([&](Gdiplus::Graphics& g) { g.DrawLines(&pen, corners, 3); });
    };
    auto width = [&](const wchar_t* words) {
        SIZE size{};
        GetTextExtentPoint32W(dc, words, static_cast<int>(std::wcslen(words)), &size);
        return static_cast<int>(size.cx);
    };
    auto text = [&](const wchar_t* words, int left, int top, int right, int bottom, COLORREF colour, UINT how) {
        RECT r{left, top, right, bottom};
        SetTextColor(dc, colour);
        DrawTextW(dc, words, -1, &r, how | DT_NOPREFIX | (how & DT_WORDBREAK ? 0 : DT_SINGLELINE | DT_VCENTER));
    };

    const int left = px(kLeft), right = all.right - px(kRight), tabs = px(kHeader), rows = px(kHeader + kTabBar);
    const int foot = all.bottom - px(kFooter), help = foot - px(kHelp);
    fill(0, 0, all.right, all.bottom, kBack);

    // The header: a maki roll, the name, the version.
    fade(0, 0, all.right, tabs, RGB(66, 32, 4), kBack, false);
    fade(0, tabs - px(2), all.right, tabs, kAccent, kBack, false);
    const int roll = left + px(20), roll_y = (tabs - px(2)) / 2;
    on([&](Gdiplus::Graphics& g) { // round one middle exactly, whatever the scale
        const struct {
            float radius;
            COLORREF colour;
        } rings[] = {{20.0f, kAccent}, {18.0f, RGB(16, 18, 16)}, {13.5f, RGB(255, 246, 232)}, {7.0f, kAccent}}; // rim, seaweed, rice, salmon
        for (const auto& ring : rings) {
            const float r = ring.radius * static_cast<float>(scale) / 1000.0f;
            const Gdiplus::SolidBrush brush(solid(ring.colour));
            g.FillEllipse(&brush, static_cast<float>(roll) - r, static_cast<float>(roll_y) - r, 2.0f * r, 2.0f * r);
        }
    });
    SelectObject(dc, title);
    TEXTMETRICW line{};
    GLYPHMETRICS capital{};
    const MAT2 as_is{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
    GetTextMetricsW(dc, &line);
    const bool measured = GetGlyphOutlineW(dc, L'H', GGO_METRICS, &capital, 0, nullptr, &as_is) != GDI_ERROR;
    const int tall = measured ? capital.gmptGlyphOrigin.y : line.tmAscent * 2 / 3;
    const int name = roll + px(32), name_top = roll_y + (tall + 1) / 2 - line.tmAscent; // the capitals level with the roll's middle
    text(L"SUSHI", name, name_top, right, name_top + line.tmHeight, kText, DT_LEFT);
    text(L"GPS", name + width(L"SUSHI "), name_top, right, name_top + line.tmHeight, kAccent, DT_LEFT);
    SelectObject(dc, small_font);
    const wchar_t* const version = L"v" TEXT(SUSHIGPS_VERSION);
    const int badge = width(version) + px(20);
    round(right - badge, roll_y - px(12), right, roll_y + px(12), px(12), kTrack);
    text(version, right - badge, roll_y - px(12), right, roll_y + px(12), kGlow, DT_CENTER);

    // The tabs, between the keys that change them.
    const int key = px(24), key_top = tabs + px(10), first = left + key + px(8), last = right - key - px(8);
    round(left, key_top, left + key, key_top + key, px(6), kTrack);
    text(L"Q", left, key_top, left + key, key_top + key, kText, DT_CENTER);
    round(right - key, key_top, right, key_top + key, px(6), kTrack);
    text(L"E", right - key, key_top, right, key_top + key, kText, DT_CENTER);
    int wide_tabs = 0; // each as wide as its word, the room left shared out
    for (const wchar_t* tab : kTabs)
        wide_tabs += width(tab);
    for (int t = 0, x = first; t < kTabCount; ++t) {
        const int to = x + width(kTabs[t]) + (last - first - wide_tabs) / kTabCount;
        if (t == g_tab)
            round(x + px(1), key_top - px(1), to - px(1), key_top + key + px(1), px(13), kAccent);
        text(kTabs[t], x, key_top, to, key_top + key, t == g_tab ? kDark : kDim, DT_CENTER);
        x = to;
    }
    SelectObject(dc, body);

    for (int n = 0; n < rows_in(g_tab); ++n) {
        const Row& row = row_at(g_tab, n);
        const int top = rows + px(n * kRowHeight), bottom = rows + px((n + 1) * kRowHeight), middle = (top + bottom) / 2;
        const bool chosen = n == g_row, idle = (row.needs && !get(row.needs, 1)) || !for_look(row);
        const COLORREF lit = idle ? kIdle : kAccent;
        const int value = value_of(row);
        if (chosen) {
            round(px(10), top + px(2), all.right - px(10), bottom - px(2), px(10), kChosen);
            round(px(14), top + px(11), px(18), bottom - px(11), px(2), kAccent);
        }
        text(row.label, left, top, right, bottom, idle ? kIdle : kText, DT_LEFT);

        if (row.act != Do::Nothing) {
            const bool is_on = row.act == Do::Drive && sushigps_auto() == kAutoOn;
            const wchar_t* state = is_on ? L"On" : row.act != Do::Reset || g_reset == Reset::Idle ? L"Enter" : g_reset == Reset::Asked ? L"Sure?" : L"Done";
            SelectObject(dc, small_font);
            const int wide = width(state) + px(28);
            round(right - wide, middle - px(13), right, middle + px(13), px(13), chosen || is_on ? kAccent : kTrack);
            text(state, right - wide, top, right, bottom, chosen || is_on ? kDark : kDim, DT_CENTER);
            SelectObject(dc, body);
        } else if (is_switch(row)) {
            const int start = right - px(46), half = px(12);
            round(start, middle - half, right, middle + half, half, value ? lit : kTrack);
            disc(value ? right - half : start + half, middle, px(9), value ? RGB(255, 255, 255) : kDim);
        } else if (row.choices && row.most < 4) { // few enough to show them all
            SelectObject(dc, small_font);
            int x = right;
            for (int c = row.most; c >= 0; --c)
                x -= width(row.choices[c]) + px(22);
            round(x, middle - px(14), right, middle + px(14), px(14), chosen ? RGB(28, 16, 6) : kPanel);
            for (int c = 0; c <= row.most; ++c) {
                const int to = x + width(row.choices[c]) + px(22);
                if (c == value)
                    round(x, middle - px(14), to, middle + px(14), px(14), lit);
                text(row.choices[c], x, top, to, bottom, c == value ? kDark : kDim, DT_CENTER);
                x = to;
            }
            SelectObject(dc, body);
        } else if (row.choices) {
            chevron(right - px(2), middle + px(1), px(5), true, chosen ? kAccent : kIdle);
            const int name_right = right - px(18), name_left = name_right - width(row.choices[value]);
            text(row.choices[value], left, top, name_right, bottom, idle ? kIdle : kText, DT_RIGHT);
            const bool colours = row.choices == kArrowColours;
            if (colours) {
                disc(name_left - px(16), middle + px(1), px(9), kText);
                disc(name_left - px(16), middle + px(1), px(7), sushigps_colour(value));
            }
            chevron(name_left - px(colours ? 40 : 16), middle + px(1), px(5), false, chosen ? kAccent : kIdle);
        } else {
            wchar_t number[24];
            std::swprintf(number, std::size(number), L"%d%ls", value, row.unit);
            text(number, left, top, right, bottom, idle ? kIdle : kText, DT_RIGHT);
            const int start = right - px(222), end = right - px(66);
            const int at = start + MulDiv(end - start, min(max(value, row.least), row.most) - row.least, row.most - row.least);
            round(start, middle - px(3), end, middle + px(3), px(3), kTrack);
            round(start, middle - px(3), at, middle + px(3), px(3), lit);
            disc(at, middle, px(9), idle ? kIdle : kText);
            disc(at, middle, px(5), idle ? kTrack : kAccent);
        }
    }

    // What the chosen row does, or why nothing works, then the keys.
    const Row& chosen = row_at(g_tab, g_row);
    const wchar_t* const status = sushigps_status();
    round(px(10), help, all.right - px(10), foot - px(4), px(10), status ? RGB(74, 24, 6) : kPanel);
    SelectObject(dc, small_font);
    wchar_t about[200];
    describe(chosen, about, std::size(about));
    if (is_preset(chosen) && value_of(chosen) < 0)
        std::swprintf(about, std::size(about), L"Now a mix of your own. %ls", chosen.help);
    if (!for_look(chosen))
        std::swprintf(about, std::size(about), L"Does nothing for the look chosen in the Arrows tab.");
    for (const Row& row : kRows)
        if (chosen.needs && row.setting && !std::wcscmp(row.setting, chosen.needs) && !value_of(row))
            std::swprintf(about, std::size(about), L"Does nothing while %ls is off.", row.label);
    text(status ? status : about, left, help + px(10), right, foot - px(8), status ? kGlow : kText, DT_LEFT | DT_WORDBREAK);
    if (!status && about_speed(chosen)) { // the warning's colours
        const COLORREF colours[] = {sushigps_colour(value_of(*std::find_if(std::begin(kRows), std::end(kRows), [](const Row& r) {
                                        return r.setting && !std::wcscmp(r.setting, L"arrows_colour");
                                    }))),
                                    kLift, kStop};
        const wchar_t* const words[] = {L"Good speed", L"Lift off", L"Brake"};
        const int y = foot - px(22);
        for (int i = 0, x = left; i < 3; ++i) {
            chevron(x + px(7), y, px(6), true, colours[i]);
            chevron(x + px(14), y, px(6), true, colours[i]);
            text(words[i], x + px(23), y - px(11), right, y + px(9), kDim, DT_LEFT);
            x += px(23) + width(words[i]) + px(28);
        }
    }
    wchar_t open[32], hint[96];
    key_name(g_open_key, open, static_cast<int>(std::size(open)));
    std::swprintf(hint, std::size(hint), L"↑↓ move      ←→ change      Q E tabs      %ls close", open);
    text(hint, left, foot, right, all.bottom - px(4), kDim, DT_LEFT);

    SelectObject(dc, old_font);
    DeleteObject(title);
    DeleteObject(body);
    DeleteObject(small_font);
}

void paint(HDC screen)
{
    RECT all;
    GetClientRect(g_panel, &all);
    const HDC dc = CreateCompatibleDC(screen); // drawn off screen, then copied: no flicker
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, all.right, all.bottom);
    const HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    draw(dc, all);
    BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

// --- the U-turn sign ---

constexpr int kSignWide = 240, kSignTall = 236; // Big, at a 1080-line game window
constexpr int kSignPlain = 210;                 // its height without the small words, which Small has no room for
constexpr float kSignScales[] = {0.0f, 0.45f, 0.7f, 1.0f}; // by kSignSizes
static_assert(std::size(kSignScales) == std::size(kSignSizes));
int sign_tall(int size) { return size == 1 ? kSignPlain : kSignTall; }

// Draws the sign in one of kSignSizes, `scale` times as big as that is; `side` 1 turns left, -1 right. `glow`, 0 to 1,
// is the pulse of its arrow.
void draw_sign(Gdiplus::Graphics& g, float scale, int size, int side, float glow)
{
    scale *= kSignScales[size];
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    g.ScaleTransform(scale, scale);
    auto plate = [&](float in, float radius, const Gdiplus::Color& colour) {
        const float right = kSignWide - in, bottom = static_cast<float>(sign_tall(size)) - in, d = 2.0f * radius;
        Gdiplus::GraphicsPath path;
        path.AddArc(in, in, d, d, 180.0f, 90.0f);
        path.AddArc(right - d, in, d, d, 270.0f, 90.0f);
        path.AddArc(right - d, bottom - d, d, d, 0.0f, 90.0f);
        path.AddArc(in, bottom - d, d, d, 90.0f, 90.0f);
        path.CloseFigure();
        const Gdiplus::SolidBrush brush(colour);
        g.FillPath(&brush, &path);
    };
    plate(2.0f, 26.0f, solid(kAccent));
    plate(6.0f, 22.0f, solid(kBack));

    // The arrow: up on one side, over, and down on the other. Drawn for the left, mirrored for the right.
    const auto part = [glow](int from, int to) { return static_cast<BYTE>(from + static_cast<int>(static_cast<float>(to - from) * glow)); };
    const Gdiplus::Color colour(255, part(GetRValue(kAccent), 255), part(GetGValue(kAccent), 205), part(GetBValue(kAccent), 130));
    const Gdiplus::GraphicsState before = g.Save();
    if (side < 0) {
        g.TranslateTransform(static_cast<float>(kSignWide), 0.0f);
        g.ScaleTransform(-1.0f, 1.0f);
    }
    Gdiplus::GraphicsPath way;
    way.AddLine(165.0f, 150.0f, 165.0f, 72.0f);
    way.AddArc(93.0f, 36.0f, 72.0f, 72.0f, 0.0f, -180.0f);
    way.AddLine(93.0f, 72.0f, 93.0f, 114.0f);
    Gdiplus::Pen pen(colour, 20.0f);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    pen.SetStartCap(Gdiplus::LineCapRound);
    g.DrawPath(&pen, &way);
    const Gdiplus::PointF head[] = {{93.0f, 154.0f}, {61.0f, 112.0f}, {125.0f, 112.0f}};
    const Gdiplus::SolidBrush brush(colour);
    g.FillPolygon(&brush, head, 3);
    g.Restore(before);

    const Gdiplus::FontFamily family(L"Segoe UI");
    const Gdiplus::Font big(&family, 32.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel), small_one(&family, 14.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat middle;
    middle.SetAlignment(Gdiplus::StringAlignmentCenter);
    middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const Gdiplus::SolidBrush light(solid(kText)), dim(solid(kDim));
    g.DrawString(L"U-TURN", -1, &big, Gdiplus::RectF(0.0f, 162.0f, kSignWide, 38.0f), &middle, &light);
    if (size != 1)
        g.DrawString(L"Your route is behind you", -1, &small_one, Gdiplus::RectF(0.0f, 198.0f, kSignWide, 22.0f), &middle, &dim);
}

// Puts the sign over the top middle of the game's window, `alpha` strong.
void put_sign(int size_is, int side, float glow, BYTE alpha)
{
    RECT client{};
    POINT corner{};
    const HWND game = game_window();
    if (!game || !GetClientRect(game, &client) || !ClientToScreen(game, &corner) || client.bottom < 200)
        return;
    const float scale = (std::max)(0.5f, static_cast<float>(client.bottom) / 1080.0f);
    const int wide = static_cast<int>(kSignWide * scale * kSignScales[size_is]), tall = static_cast<int>(static_cast<float>(sign_tall(size_is)) * scale * kSignScales[size_is]);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, wide, -tall, 1, 32, BI_RGB};
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    if (const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        const HGDIOBJ old = SelectObject(dc, bitmap);
        {
            Gdiplus::Bitmap on(wide, tall, wide * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&on);
            g.Clear(Gdiplus::Color(0, 0, 0, 0));
            draw_sign(g, scale, size_is, side, glow);
        }
        POINT at{corner.x + (client.right - wide) / 2, corner.y + client.bottom * 9 / 100}, from{};
        SIZE size{wide, tall};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
        UpdateLayeredWindow(g_sign, screen, &at, &size, dc, &from, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

// Looks for the sign ten times a second; while it shows, it is drawn 30 times a second.
LRESULT CALLBACK sign_proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message != WM_TIMER)
        return DefWindowProcW(window, message, w, l);
    static int side = 0;
    static float seen = 0.0f; // fades in and out
    static int size = 1, opacity = 100;
    static std::uint64_t read = 0;
    const std::uint64_t now = GetTickCount64();
    if (now - read >= 250) { // the settings are a file
        read = now;
        const int is = get(L"uturn_sign", 1);
        size = is < 0 || is >= static_cast<int>(std::size(kSignSizes)) ? 1 : is;
        opacity = std::clamp(get(L"uturn_opacity", 100), 10, 100);
    }
    int wanted = game_in_front() ? sushigps_uturn() : 0;
    if (!wanted && g_open && now < g_sign_shown_until)
        wanted = 1;
    if (!size)
        wanted = 0;
    if (wanted)
        side = wanted;
    const bool was = seen > 0.0f;
    seen = size ? std::clamp(seen + (wanted ? 0.15f : -0.15f), 0.0f, 1.0f) : 0.0f;
    if (seen > 0.0f) {
        const float phase = static_cast<float>(now % 1000) / 1000.0f;
        put_sign(size, side, 0.5f - 0.5f * std::cos(6.2831853f * phase), static_cast<BYTE>(seen * static_cast<float>(opacity) * 2.55f));
        if (!was) {
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SetTimer(window, 1, 33, nullptr);
        }
    } else if (was) {
        ShowWindow(window, SW_HIDE);
        SetTimer(window, 1, 100, nullptr);
    }
    return 0;
}

LRESULT CALLBACK panel_proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_PAINT) {
        PAINTSTRUCT ps;
        paint(BeginPaint(window, &ps));
        EndPaint(window, &ps);
        return 0;
    }
    if (message == WM_APP) { // x3Console's button, from its thread
        show(!g_open);
        return 0;
    }
    if (message == WM_TIMER) { // follow the game's window, and go when it is no longer in front
        if (!game_in_front())
            show(false);
        else
            place();
        if (g_open && g_tab < 2) // these show what the game's side finds out
            InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

// A letter meant for the game's menu, not for x3Console's line or a Windows key's shortcut.
bool letter_is_ours()
{
    return !IsWindowVisible(FindWindowW(L"x3Console", nullptr)) && GetAsyncKeyState(VK_LWIN) >= 0 && GetAsyncKeyState(VK_RWIN) >= 0;
}

// Every key press of the system passes here while the game runs; only the game's own are looked at.
// Keys the menu uses are kept from the game, so the arrows do not also steer.
LRESULT CALLBACK keys(int code, WPARAM w, LPARAM l)
{
    const auto& key = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(l);
    if (code == HC_ACTION && (w == WM_KEYUP || w == WM_SYSKEYUP) && key.vkCode == VK_RETURN)
        g_enter_down = false;
    if (code != HC_ACTION || (w != WM_KEYDOWN && w != WM_SYSKEYDOWN) || !game_in_front())
        return CallNextHookEx(nullptr, code, w, l);
    if (key.vkCode == g_open_key) {
        g_open_key = static_cast<UINT>(get(L"open_key", VK_HOME)); // a new key takes effect at the next press of the old one
        show(!g_open);
        return 1;
    }
    if (!g_open)
        return CallNextHookEx(nullptr, code, w, l);
    const bool held = key.vkCode == VK_RETURN && std::exchange(g_enter_down, true);
    if (key.vkCode == VK_RETURN && row_at(g_tab, g_row).act == Do::Reset) {
        if (!held)
            press_reset();
        InvalidateRect(g_panel, nullptr, FALSE);
        return 1;
    }
    g_reset = Reset::Idle;
    switch (key.vkCode) {
    case VK_UP: g_row = (g_row + rows_in(g_tab) - 1) % rows_in(g_tab); break;
    case VK_DOWN: g_row = (g_row + 1) % rows_in(g_tab); break;
    case VK_LEFT:
        change(row_at(g_tab, g_row), -1);
        hear(row_at(g_tab, g_row));
        break;
    case VK_RIGHT:
    case VK_RETURN:
        if (key.vkCode == VK_RETURN && row_at(g_tab, g_row).act != Do::Nothing)
            sushigps_do(row_at(g_tab, g_row).act);
        change(row_at(g_tab, g_row), 1);
        hear(row_at(g_tab, g_row));
        break;
    case 'Q':
    case 'E':
        if (!letter_is_ours())
            return CallNextHookEx(nullptr, code, w, l);
        g_tab = (g_tab + (key.vkCode == 'E' ? 1 : kTabCount - 1)) % kTabCount;
        g_row = 0;
        break;
    case VK_BACK:
    case VK_ESCAPE: show(false); return 1;
    default: return CallNextHookEx(nullptr, code, w, l);
    }
    InvalidateRect(g_panel, nullptr, FALSE);
    return 1;
}

void say(const char* format, ...)
{
    char text[160];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    x3console_print("sushigps", text);
}

// "gps menu" opens or closes the menu, "gps" lists the settings, "gps <setting>" shows one, "gps <setting> <value>" sets it, "gps preset <name>" the three switches, "gps style <name>" the arrows' look.
// "gps clear", "order", "nearest [kind]", "along [kind]", "drive" and "reset" do what the menu's rows of those names do.
// Runs on x3Console's thread: it only writes sushigps.ini, which the game's side reads as the menu's changes.
void gps_command(const char* args, void*)
{
    char word[32] = "", what[32] = "";
    const int got = std::sscanf(args, "%31s %31s", word, what);
    wchar_t name[32], value[32];
    std::swprintf(name, std::size(name), L"%hs", word);
    std::swprintf(value, std::size(value), L"%hs", what);
    if (!_wcsicmp(name, L"menu")) { // the menu belongs to its own thread
        PostMessageW(g_panel, WM_APP, 0, 0);
        return;
    }
    for (const Row& row : kRows)
        if (got >= 1 && row.act != Do::Nothing && !_wcsicmp(name, row.unit)) {
            if (row.act == Do::Reset) {
                reset_settings();
                say("every setting is back to its default");
                InvalidateRect(g_panel, nullptr, FALSE);
                return;
            }
            for (int kind = 0; got == 2 && (row.act == Do::Nearest || row.act == Do::Along); ++kind) {
                if (kind == kPlaceKindCount) {
                    say("\x1b[31mno kind of place begins with %s\x1b[0m", what);
                    return;
                }
                if (!_wcsnicmp(kPlaceNames[kind], value, std::wcslen(value))) {
                    set(L"find_kind", kind);
                    say("looking for: %ls", kPlaceNames[kind]);
                    break;
                }
            }
            sushigps_do(row.act);
            say("%ls: asked for, sushigps.log says what came of it", row.label);
            return;
        }
    bool known = got < 1;
    for (const PresetSet* of : {&kRoutePresets, &kStylePresets}) {
        if (got >= 1 && _wcsicmp(name, of->word))
            continue;
        known = true;
        bool found = false;
        std::wstring names;
        for (int p = 0; p < of->count; ++p) {
            names += (p ? L", " : L"") + std::wstring(of->names[p]);
            if (got == 2 && !_wcsicmp(value, of->names[p])) {
                found = true;
                choose_preset(p, *of);
            }
        }
        if (got == 2 && !found)
            say("\x1b[31mno %ls named %s\x1b[0m", of->word, what);
        const int now = preset(*of);
        say("%ls = %ls  \x1b[2m(%ls)\x1b[0m", of->word, now < 0 ? L"custom" : of->names[now], names.c_str());
    }
    for (const Row& s : kRows) {
        if (!s.setting || (got >= 1 && _wcsicmp(name, s.setting)))
            continue;
        known = true;
        if (got == 2) {
            char* end = nullptr;
            const long to = std::strtol(what, &end, 10);
            if (end == what || *end) // "gps arrows on" would otherwise read as 0 and turn them off
                say("\x1b[31m%s is not a number\x1b[0m", what);
            else
                set(s.setting, to < s.least ? s.least : to > s.most ? s.most : static_cast<int>(to));
        }
        say("%ls = %d  \x1b[2m(%d to %d)\x1b[0m", s.setting, get(s.setting, s.otherwise), s.least, s.most);
    }
    if (!known)
        say("\x1b[31mno setting named %s\x1b[0m: type gps for the list", word);
    InvalidateRect(g_panel, nullptr, FALSE);
}

void menu_button(const char*, void*) { PostMessageW(g_panel, WM_APP, 0, 0); }

DWORD WINAPI menu_thread(void* self)
{
    ULONG_PTR shapes = 0;
    const Gdiplus::GdiplusStartupInput shapes_input;
    Gdiplus::GdiplusStartup(&shapes, &shapes_input, nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc = &panel_proc;
    type.hInstance = static_cast<HINSTANCE>(self);
    type.lpszClassName = L"Sushi GPS";
    RegisterClassW(&type);
    // Never takes the focus or the mouse: the game stays the window in front.
    g_panel = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName,
                              L"Sushi GPS", WS_POPUP, 0, 0, kWidth, kHeight, nullptr, nullptr, type.hInstance, nullptr);
    if (!g_panel)
        return 0;
    SetLayeredWindowAttributes(g_panel, 0, 244, LWA_ALPHA);
    const DWORD rounded = 2; // DWMWCP_ROUND: Windows 11 rounds the corners, older ones leave them square
    DwmSetWindowAttribute(g_panel, 33, &rounded, sizeof rounded); // DWMWA_WINDOW_CORNER_PREFERENCE
    x3console_register("gps", "[setting] [value]", "Sushi GPS: lists its settings, shows or sets one (gps preset smart, gps style subtle), does something (gps clear, order, nearest food, along gas, drive, reset), or opens its menu (gps menu)", &gps_command, nullptr);
    x3console_add_button("sushigps", "Open the menu", &menu_button, nullptr);
    type.lpfnWndProc = &sign_proc;
    type.lpszClassName = L"Sushi GPS sign";
    RegisterClassW(&type);
    g_sign = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, type.lpszClassName,
                             L"Sushi GPS sign", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, type.hInstance, nullptr);
    if (g_sign)
        SetTimer(g_sign, 1, 100, nullptr);
    g_open_key = static_cast<UINT>(get(L"open_key", VK_HOME));
    const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, &keys, static_cast<HINSTANCE>(self), 0);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
        DispatchMessageW(&message);
    if (hook)
        UnhookWindowsHookEx(hook);
    return 0;
}

} // namespace

void sushigps_menu(HINSTANCE self)
{
    if (HANDLE thread = CreateThread(nullptr, 0, &menu_thread, self, 0, nullptr))
        CloseHandle(thread);
}
