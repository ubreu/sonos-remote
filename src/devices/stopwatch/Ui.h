#pragma once
#include "Draw.h"
#include "Network.h"
#include <Gesture.h>
#include <M5Unified.h>
#include <Pending.h>
#include <Volume.h>
class Ui {
    Network& network;
    Snapshot latest;
    M5Canvas canvas;
    remote::GestureRecognizer gestures;
    remote::VolumeStepper stepper;
    View view;
    bool sprite = false, dirty = true, screenOff = false;
    // A touch or button press that began while the screen was off only wakes it.
    bool swallowTouch = false, swallowButtons = false;
    uint32_t lastInput = 0, lastRevision = UINT32_MAX, noticeUntil = 0;
    remote::PendingChange pending; // the join or leave in flight, mirrored in view.pendingRoom
    int brightness = -1;
    void show(const std::string& text, uint32_t ms);
    void send(CommandType type, const std::string& room, int delta = 0,
              const std::string& session = {});
    void go(int direction, bool wrap);
    void tap(const remote::Gesture& g);
    void stepVolume(const remote::Gesture& g, uint32_t now);
    void tapPicker(const remote::Gesture& g);
    void tapSpeaker(const remote::Gesture& g, uint32_t now);
    void settleSpeakers(uint32_t now);
    void render();

  public:
    explicit Ui(Network& n) : network(n), canvas(&M5.Display) {}
    void begin();
    bool asleep() const {
        return screenOff;
    }
    void update();
};
