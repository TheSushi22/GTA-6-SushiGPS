// What sushigps.cpp and menu.cpp share.
#pragma once

#include <windows.h>

// The settings file, sushigps.ini beside the DLL. Both sides read it; the menu writes it.
const wchar_t* sushigps_ini();

// How the colours of the arrows look, roughly, in the order of arrows.inc's kArrowColours: 0xBBGGRR. For
// until the game has been asked: its own colours are its to change (colour-blind settings).
constexpr COLORREF kColourLooks[] = {RGB(34, 232, 205), RGB(255, 255, 255), RGB(255, 229, 0), RGB(255, 138, 0), RGB(228, 42, 32),
                                     RGB(255, 85, 164), RGB(170, 93, 212), RGB(42, 126, 252), RGB(52, 199, 89), RGB(255, 116, 166)};

// What the menu and x3Console can have done with the route: the game's side does it within a moment.
enum class Do { Nothing, Clear, Order, Nearest, Along, Drive, Reset }; // Reset is the menu's own
void sushigps_do(Do what);

// The kinds of place it can find: menu.cpp has their names, stops.inc their pictures, in the same order.
constexpr int kPlaceKindCount = 19;

// Asked while the menu is open: the metres to the nearest place of the kind chosen, or one of these.
constexpr int kFindUnknown = -1, kFindNone = -2;
int sushigps_find_metres();
// How one of them looks in the game now, for the menu.
COLORREF sushigps_colour(int which);
// Whether the Stops tab can do what it says in this game.
enum { kStopsOn, kStopsNoClicks, kStopsOff };
int sushigps_stops();
// Whether auto drive is on, or how it last ended.
enum { kAutoOff, kAutoOn, kAutoNoCar, kAutoNoRoute, kAutoNotHere };
int sushigps_auto();

// Why Sushi GPS is not working in this game, for the menu; null when it is.
const wchar_t* sushigps_status();

// Whether to show the U-turn sign: 1 turn left, -1 right, 0 no sign.
int sushigps_uturn();

// A line in sushigps.log.
void sushigps_log(const char* line);

// Starts the in-game menu on a thread of its own.
void sushigps_menu(HINSTANCE self);
