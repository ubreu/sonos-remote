#pragma once
#include "Network.h"
#include <M5Unified.h>
class Ui {
    enum class Screen { Now, Menu, Rooms };
    Screen screen = Screen::Now;
    size_t cursor = 0;
    struct Key {
        bool pressed = false;
        uint32_t at = 0;
        bool swallow = false;
    };
    Key a, b;
    Network& network;
    Snapshot latest;
    M5Canvas canvas;
    bool sprite = false, dirty = true, screenOff = false;
    uint32_t lastInput = 0, lastRevision = UINT32_MAX, noticeUntil = 0;
    std::string notice;
    int brightness = -1;
    void input(Key& key, bool down, bool first, const Snapshot& s, uint32_t now);
    void action(bool first, bool held, const Snapshot& s);
    void send(CommandType t, const std::string& room = {});
    void render(const Snapshot& s);

  public:
    explicit Ui(Network& n) : network(n), canvas(&M5.Display) {}
    void begin();
    bool asleep() const {
        return screenOff;
    }
    void update();
};
