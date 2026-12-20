#include "Ui.h"
#include "Layout.h"
using namespace layout;
using remote::GestureType;
namespace {
constexpr uint32_t DIM = 10000, OFF = 30000;
}
void Ui::begin() {
    network.setSessions(true);
    drawInit();
    canvas.setColorDepth(16);
    canvas.setPsram(true);
    sprite = canvas.createSprite(M5.Display.width(), M5.Display.height()) != nullptr;
    if (!sprite)
        Serial.println("No memory for the screen buffer; drawing directly");
    M5.Display.setBrightness(150);
    brightness = 150;
    lastInput = millis();
}
void Ui::show(const std::string& text, uint32_t ms) {
    view.notice = text;
    noticeUntil = millis() + ms;
    if (!noticeUntil)
        noticeUntil = 1;
    dirty = true;
}
void Ui::send(CommandType type, const std::string& room, int delta, const std::string& session) {
    if (!network.submit(type, room, delta, session))
        show("Queue full", 2000);
}
void Ui::go(int direction, bool wrap) {
    int next = int(view.screen) + direction;
    if (wrap)
        next = (next + 3) % 3;
    if (next < 0 || next > 2)
        return;
    view.screen = Screen(next);
    dirty = true;
}
void Ui::tap(const remote::Gesture& g) {
    const auto& s = latest;
    if (view.screen == Screen::Player) {
        if (!s.available)
            return;
        if (inCircle(g.x, g.y, PLAY_X, TRANSPORT_Y, HIT_R))
            send(CommandType::Toggle, s.selected);
        else if (inCircle(g.x, g.y, PREV_X, TRANSPORT_Y, HIT_R))
            send(CommandType::Previous, s.selected);
        else if (inCircle(g.x, g.y, NEXT_X, TRANSPORT_Y, HIT_R))
            send(CommandType::Next, s.selected);
    }
}
void Ui::stepVolume(const remote::Gesture& g, uint32_t now) {
    if (view.screen != Screen::Volume)
        return;
    if (inCircle(g.x, g.y, MINUS_X, STEP_Y, HIT_R))
        stepper.step(-1, now);
    else if (inCircle(g.x, g.y, PLUS_X, STEP_Y, HIT_R))
        stepper.step(1, now);
}
void Ui::update() {
    M5.update();
    const auto now = millis();
    network.readIfNew(latest);
    const auto& s = latest;

    const bool touching = M5.Touch.getCount() > 0 && M5.Touch.getDetail(0).isPressed();
    const bool buttonDown = M5.BtnA.isPressed() || M5.BtnB.isPressed();
    if (touching || buttonDown)
        lastInput = now;
    if (screenOff && touching)
        swallowTouch = true;
    if (screenOff && buttonDown)
        swallowButtons = true;

    if (swallowButtons) {
        if (!buttonDown)
            swallowButtons = false;
    } else {
        if (M5.BtnA.wasReleased() && s.available)
            send(CommandType::Toggle, s.selected);
        if (M5.BtnB.wasReleased())
            go(1, true);
    }

    if (swallowTouch) {
        if (!touching)
            swallowTouch = false;
    } else {
        const auto& t = M5.Touch.getDetail(0);
        const auto g = gestures.feed(touching, touching ? t.x : 0, touching ? t.y : 0, now);
        switch (g.type) {
        case GestureType::None:
            break;
        case GestureType::Press:
            view.pressed = true;
            view.pressedX = g.x;
            view.pressedY = g.y;
            dirty = true;
            break;
        case GestureType::HoldRepeat:
            stepVolume(g, now);
            break;
        case GestureType::DragY:
            break;
        default: // the touch ended
            view.pressed = false;
            dirty = true;
            if (g.type == GestureType::SwipeLeft)
                go(1, false);
            else if (g.type == GestureType::SwipeRight)
                go(-1, false);
            else if (g.type == GestureType::Tap) {
                // A hold already stepped the volume; its release must not add one more.
                if (!g.held)
                    stepVolume(g, now);
                tap(g);
            }
        }
    }

    stepper.sync(s.playback.groupVolume, s.playback.groupVolumeKnown && s.available, now);
    if (const int delta = stepper.takePending(now))
        send(CommandType::VolumeBy, s.selected, delta);
    if (stepper.shown() != view.volumeShown || stepper.known() != view.volumeKnown) {
        view.volumeShown = stepper.shown();
        view.volumeKnown = stepper.known();
        dirty = true;
    }

    const auto age = now - lastInput;
    const int newBrightness = age >= OFF ? 0 : age >= DIM ? 30 : 150;
    if (brightness != newBrightness) {
        const bool wasOff = screenOff;
        brightness = newBrightness;
        screenOff = brightness == 0;
        if (screenOff)
            M5.Display.fillScreen(TFT_BLACK); // an AMOLED showing black is off
        else if (wasOff) {
            view.screen = Screen::Player;
            view.pickerOpen = false;
            view.pressed = false;
        }
        M5.Display.setBrightness(brightness);
        network.setIdle(screenOff);
        dirty = true;
    }
    if (noticeUntil && int32_t(now - noticeUntil) >= 0) {
        noticeUntil = 0;
        view.notice.clear();
        dirty = true;
    }
    if (!screenOff && (dirty || s.revision != lastRevision)) {
        render();
        dirty = false;
        lastRevision = s.revision;
    }
}
void Ui::render() {
    if (sprite) {
        drawScreen(canvas, latest, view);
        canvas.pushSprite(0, 0);
    } else {
        M5.Display.startWrite();
        drawScreen(M5.Display, latest, view);
        M5.Display.endWrite();
    }
}
