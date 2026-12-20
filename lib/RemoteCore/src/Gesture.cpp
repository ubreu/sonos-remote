#include "Gesture.h"
#include <cstdlib>

namespace remote {
Gesture GestureRecognizer::feed(bool down, int x, int y, uint32_t nowMs) {
    Gesture g;
    g.x = startX;
    g.y = startY;
    if (down && mode == Mode::Idle) {
        mode = Mode::Still;
        startX = lastX = x;
        startY = lastY = y;
        nextRepeat = nowMs + HOLD_DELAY;
        downAt = nowMs;
        held = false;
        g.type = GestureType::Press;
        g.x = x;
        g.y = y;
        return g;
    }
    if (down) {
        const int dx = x - startX, dy = y - startY;
        const int stepY = y - lastY;
        lastX = x;
        lastY = y;
        if (mode == Mode::Still) {
            if (std::abs(dx) > TAP_SLOP || std::abs(dy) > TAP_SLOP) {
                mode = std::abs(dy) > std::abs(dx) ? Mode::DragY : Mode::DragX;
                if (mode == Mode::DragY) {
                    g.type = GestureType::DragY;
                    g.dy = dy;
                }
            } else if (int32_t(nowMs - nextRepeat) >= 0) {
                g.repeats = 1 + int((nowMs - nextRepeat) / REPEAT_INTERVAL);
                nextRepeat += uint32_t(g.repeats) * REPEAT_INTERVAL;
                held = true;
                g.type = GestureType::HoldRepeat;
            }
        } else if (mode == Mode::DragY && stepY != 0) {
            g.type = GestureType::DragY;
            g.dy = stepY;
        }
        return g;
    }
    if (mode == Mode::Idle)
        return g;
    const int dx = lastX - startX, dy = lastY - startY;
    if (mode == Mode::Still) {
        g.type = GestureType::Tap;
        g.held = held;
    } else if (mode == Mode::DragX && std::abs(dx) >= SWIPE_MIN && std::abs(dx) > 2 * std::abs(dy))
        g.type = dx < 0 ? GestureType::SwipeLeft : GestureType::SwipeRight;
    else
        g.type = GestureType::Cancel;
    mode = Mode::Idle;
    return g;
}
bool GestureRecognizer::deferRender(uint32_t nowMs) const {
    return mode == Mode::DragX || (mode == Mode::Still && nowMs - downAt < SETTLE);
}
int clampScroll(int offsetPx, int rowCount, int rowsVisible, int rowPitch) {
    const int max = rowCount > rowsVisible ? (rowCount - rowsVisible) * rowPitch : 0;
    return offsetPx < 0 ? 0 : offsetPx > max ? max : offsetPx;
}
} // namespace remote
