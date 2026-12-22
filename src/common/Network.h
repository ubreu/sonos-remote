#pragma once
#include <Arduino.h>
#include <Sonos.h>
#include <atomic>
#include <mutex>

enum class CommandType {
    Select,
    Refresh,
    Toggle,
    Next,
    Previous,
    Up,
    Down,
    // Sessions mode only. VolumeBy changes the session volume by `delta`; Join and Leave move
    // `room` into or out of the session of the selected room named in `session`.
    VolumeBy,
    Join,
    Leave
};
struct Command {
    CommandType type;
    uint32_t created;
    char room[128];
    char session[128];
    int8_t delta;
};
struct Snapshot {
    bool wifi = false, busy = false, available = false;
    std::vector<remote::Room> rooms;
    std::string selected, message = "Starting";
    remote::Playback playback;
    std::vector<remote::Session> sessions; // sessions mode only
    uint32_t revision = 0;
};
class Network {
    QueueHandle_t queue = nullptr;
    TaskHandle_t task = nullptr;
    std::mutex mutex;
    Snapshot shared;
    std::atomic<bool> idle{false}, sessionsMode{false};
    void run();
    void publish(Snapshot& s);
    static void entry(void* arg);

  public:
    bool start();
    // Turns on session (group) support: session list, session volume, join and leave.
    // Call before start(). Off by default, which keeps requests exactly as they were.
    void setSessions(bool on) {
        sessionsMode.store(on);
    }
    bool submit(CommandType type, const std::string& room = {}, int delta = 0,
                const std::string& session = {});
    void readIfNew(Snapshot& target);
    // Idle means the screen is off: the worker then stops polling and catches up on wake.
    void setIdle(bool value);
};
