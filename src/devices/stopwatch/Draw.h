#pragma once
#include "Network.h"
#include <M5Unified.h>
#include <string>
#include <vector>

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
    int spin = 0; // degrees; turns the mark of the pending room
    int pressedX = 0, pressedY = 0;
    bool pressed = false;
};
// Picks fonts that can show Western European accented letters. Call once after M5.begin().
void drawInit();
void drawScreen(LovyanGFX& d, const Snapshot& s, const View& v);
// Sessions offered by the picker, as indexes into s.sessions: the current one first, then the
// other sessions that are playing, at most layout::PICK_ROWS in total.
std::vector<int> pickerSessions(const Snapshot& s);
// Whether a session other than the current one is playing, which is what offers the picker.
bool otherSessionPlaying(const Snapshot& s);
// Name of the session the selected room belongs to, or "No room".
std::string currentSessionName(const Snapshot& s);
