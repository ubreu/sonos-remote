#include "Pending.h"

namespace remote {
void PendingChange::begin(const std::string& room, bool member, const std::string& message,
                          uint32_t nowMs) {
    id = room;
    wasMember = member;
    messageAtStart = message;
    messageCleared = message.empty();
    since = nowMs;
}
PendingChange::Outcome PendingChange::check(bool present, bool member, const std::string& message,
                                            uint32_t nowMs) {
    if (id.empty())
        return Outcome::Waiting;
    if (message.empty())
        messageCleared = true;
    Outcome outcome = Outcome::Waiting;
    if (!present)
        outcome = Outcome::Gone;
    else if (!message.empty() && (messageCleared || message != messageAtStart))
        outcome = Outcome::Failed;
    else if (member != wasMember)
        outcome = Outcome::Done;
    else if (nowMs - since >= TIMEOUT)
        outcome = Outcome::TimedOut;
    if (outcome != Outcome::Waiting)
        id.clear();
    return outcome;
}
} // namespace remote
