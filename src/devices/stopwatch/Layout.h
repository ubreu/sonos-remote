#pragma once
#include <cmath>

// Geometry of the StopWatch's round 466x466 display. All values are display pixels.
namespace layout {
constexpr int CX = 233, CY = 233, R = 233;
constexpr int NAME_Y = 92, TITLE_Y = 158, ARTIST_Y = 198, NOTICE_Y = 402, DOTS_Y = 430;
constexpr int PLAY_X = 233, PREV_X = 100, NEXT_X = 366, TRANSPORT_Y = 300;
constexpr int PLAY_R = 60, HIT_R = 62; // HIT_R: tap radius for every round button
constexpr int MINUS_X = 150, PLUS_X = 316, STEP_Y = 340, STEP_R = 38;
constexpr int RING_R = 215, RING_W = 22; // 270 degree arc, open at the bottom
constexpr int PICK_Y0 = 130, PICK_H = 84, PICK_PITCH = 100, PICK_ROWS = 3;
constexpr int ROW_Y0 = 108, ROW_H = 60, ROW_PITCH = 70, ROWS_VISIBLE = 4;
inline bool inCircle(int x, int y, int cx, int cy, int r) {
    const int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}
// Usable half-width of the display at row y, leaving a 12 px margin to the edge.
inline int chordHalfWidth(int y) {
    const int dy = y - CY;
    if (dy <= -R || dy >= R)
        return 0;
    const int half = int(std::sqrt(float(R * R - dy * dy))) - 12;
    return half > 0 ? half : 0;
}
} // namespace layout
