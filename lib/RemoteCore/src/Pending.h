#pragma once
#include <cstdint>
#include <string>

namespace remote {
// Follows one join or leave from the tap until the result shows up in the published state.
class PendingChange {
    std::string id, messageAtStart;
    bool wasMember = false, messageCleared = false;
    uint32_t since = 0;

  public:
    // Longer than the slowest regrouping: a coordinator playing Spotify takes about 6 s to
    // leave, and the new grouping is looked up again 1.5 s after that.
    static constexpr uint32_t TIMEOUT = 15000;
    enum class Outcome { Waiting, Done, Failed, TimedOut, Gone };
    // `message` is the status text showing at the time of the tap. It may be an old error, so
    // the same text only counts as this change failing once it has been seen cleared.
    void begin(const std::string& room, bool member, const std::string& message, uint32_t nowMs);
    bool active() const {
        return !id.empty();
    }
    const std::string& room() const {
        return id;
    }
    // Any outcome other than Waiting ends the change. Returns Waiting when nothing is pending.
    Outcome check(bool present, bool member, const std::string& message, uint32_t nowMs);
};
} // namespace remote
