#pragma once
#include "Draw.h"
#include "Network.h"
#include <Gesture.h>
#include <M5Unified.h>
class Ui {
    Network& network;
    Snapshot latest;
    M5Canvas canvas;
    remote::GestureRecognizer gestures;
    View view;
    bool sprite = false, dirty = true, screenOff = false;
    // A touch or button press that began while the screen was off only wakes it.
    bool swallowTouch = false, swallowButtons = false;
    uint32_t lastInput = 0, lastRevision = UINT32_MAX, noticeUntil = 0;
    int brightness = -1;
    void show(const std::string& text, uint32_t ms);
    void send(CommandType type, const std::string& room, int delta = 0,
              const std::string& session = {});
    void go(int direction, bool wrap);
    void tap(const remote::Gesture& g);
    void render();

  public:
    explicit Ui(Network& n) : network(n), canvas(&M5.Display) {}
    void begin();
    void update();
};
