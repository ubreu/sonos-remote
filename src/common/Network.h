#pragma once
#include <Arduino.h>
#include <Sonos.h>
#include <atomic>
#include <mutex>

enum class CommandType { Select, Refresh, Toggle, Next, Previous, Up, Down };
struct Command {
    CommandType type;
    uint32_t created;
    char room[128];
};
struct Snapshot {
    bool wifi = false, busy = false, available = false;
    std::vector<remote::Room> rooms;
    std::string selected, message = "Starting";
    remote::Playback playback;
    uint32_t revision = 0;
};
class Network {
    QueueHandle_t queue = nullptr;
    std::mutex mutex;
    Snapshot shared;
    std::atomic<bool> idle{false};
    void run();
    void publish(Snapshot& s);
    static void entry(void* arg);

  public:
    bool start();
    bool submit(CommandType type, const std::string& room = {});
    void readIfNew(Snapshot& target);
    void setIdle(bool value) {
        idle.store(value);
    }
};
