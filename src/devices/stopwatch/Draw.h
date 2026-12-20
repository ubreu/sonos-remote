#pragma once
#include "Network.h"
#include <M5Unified.h>
#include <string>

enum class Screen { Player, Volume, Speakers };
// Everything the drawing code needs besides the network snapshot.
struct View {
    Screen screen = Screen::Player;
    bool pickerOpen = false;
    std::string notice;
    int volumeShown = 0;
    bool volumeKnown = false;
    int scroll = 0;
    std::string pendingRoom;
    int pressedX = 0, pressedY = 0;
    bool pressed = false;
};
// Picks fonts that can show Western European accented letters. Call once after M5.begin().
void drawInit();
void drawScreen(LovyanGFX& d, const Snapshot& s, const View& v);
// Name of the session the selected room belongs to, or "No room".
std::string currentSessionName(const Snapshot& s);
