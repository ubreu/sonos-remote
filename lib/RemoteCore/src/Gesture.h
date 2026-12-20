#pragma once
#include <cstdint>

namespace remote {
enum class GestureType { None, Press, Tap, SwipeLeft, SwipeRight, DragY, HoldRepeat, Cancel };
struct Gesture {
    GestureType type = GestureType::None;
    int x = 0, y = 0;  // touch-down point, for every type
    int dy = 0;        // DragY: movement since the previous sample
    bool held = false; // Tap: at least one HoldRepeat was emitted first
    int repeats = 0;   // HoldRepeat: steps due, more than one if samples arrived late
};
// Turns raw touch samples (one per UI loop) into gestures. Once a touch has moved more than
// TAP_SLOP it is a drag for the rest of its life and can never become a tap or a hold, so a
// swipe that starts on a control does not trigger it.
class GestureRecognizer {
    enum class Mode { Idle, Still, DragX, DragY };
    Mode mode = Mode::Idle;
    int startX = 0, startY = 0, lastX = 0, lastY = 0;
    uint32_t nextRepeat = 0, downAt = 0;
    bool held = false;

  public:
    static constexpr int TAP_SLOP = 24, SWIPE_MIN = 90;
    static constexpr uint32_t HOLD_DELAY = 400, REPEAT_INTERVAL = 100, SETTLE = 120;
    // x and y are ignored when down is false; the last touched point is used for the release.
    Gesture feed(bool down, int x, int y, uint32_t nowMs);
    // Drawing a frame takes long enough to hide touch samples, which would turn a quick swipe
    // into a tap. True while the touch could still become a swipe (it is younger than SETTLE
    // and has not moved, or it is moving sideways): the caller should not draw then.
    bool deferRender(uint32_t nowMs) const;
};
// Keeps a list's scroll offset (pixels) within 0 .. the last position that still fills the view.
int clampScroll(int offsetPx, int rowCount, int rowsVisible, int rowPitch);
} // namespace remote
