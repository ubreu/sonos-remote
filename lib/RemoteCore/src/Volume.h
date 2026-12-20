#pragma once
#include <cstdint>

namespace remote {
// Keeps the volume number responsive: steps change the shown value at once and are merged into
// one pending delta that is sent at most every FLUSH_INTERVAL. Polled values are ignored while
// a delta is pending and for SETTLE afterwards, so a stale poll cannot pull the number back.
class VolumeStepper {
    bool isKnown = false, flushed = false;
    int value = 0, pending = 0;
    uint32_t lastFlush = 0;

  public:
    static constexpr uint32_t FLUSH_INTERVAL = 250, SETTLE = 1500;
    void sync(int polled, bool known, uint32_t nowMs);
    bool step(int delta, uint32_t nowMs); // false if unknown or already at 0/100
    int takePending(uint32_t nowMs);      // merged delta to send, or 0
    bool known() const {
        return isKnown;
    }
    int shown() const {
        return value;
    }
};
} // namespace remote
