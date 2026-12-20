#include "Volume.h"
#include <algorithm>

namespace remote {
void VolumeStepper::sync(int polled, bool known, uint32_t nowMs) {
    if (pending != 0 || (flushed && nowMs - lastFlush < SETTLE))
        return;
    isKnown = known;
    value = known ? std::max(0, std::min(100, polled)) : 0;
}
bool VolumeStepper::step(int delta, uint32_t) {
    if (!isKnown)
        return false;
    const int target = std::max(0, std::min(100, value + delta));
    if (target == value)
        return false;
    pending += target - value;
    value = target;
    return true;
}
int VolumeStepper::takePending(uint32_t nowMs) {
    if (pending == 0 || (flushed && nowMs - lastFlush < FLUSH_INTERVAL))
        return 0;
    const int delta = pending;
    pending = 0;
    flushed = true;
    lastFlush = nowMs;
    return delta;
}
} // namespace remote
