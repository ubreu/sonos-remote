#include "Ui.h"
#include "Layout.h"
#include <algorithm>
using namespace layout;
using remote::GestureType;
namespace {
constexpr uint32_t DIM = 10000, OFF = 30000;
bool inCurrentSession(const Snapshot& s, const std::string& roomId) {
    const int current = remote::sessionOf(s.sessions, s.selected);
    return current >= 0 && remote::sessionOf(s.sessions, roomId) == current;
}
} // namespace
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
// Any tap closes the picker; one on another session selects it first.
void Ui::tapPicker(const remote::Gesture& g) {
    const auto& s = latest;
    const auto rows = pickerSessions(s);
    for (size_t i = 1; i < rows.size(); i++) {
        const int y = PICK_Y0 + int(i) * PICK_PITCH;
        const int half = std::min(chordHalfWidth(y), chordHalfWidth(y + PICK_H));
        if (g.y < y || g.y >= y + PICK_H || g.x < CX - half || g.x > CX + half)
            continue;
        const auto& session = s.sessions[rows[i]];
        const bool visible = std::find(session.roomIds.begin(), session.roomIds.end(),
                                       session.coordinatorId) != session.roomIds.end();
        send(CommandType::Select, visible ? session.coordinatorId : session.roomIds[0]);
    }
    view.pickerOpen = false;
    dirty = true;
}
void Ui::tap(const remote::Gesture& g) {
    const auto& s = latest;
    if (view.screen == Screen::Player) {
        if (view.pickerOpen) {
            tapPicker(g);
            return;
        }
        if (otherSessionPlaying(s) && g.y >= NAME_Y - 30 && g.y <= NAME_Y + 30) {
            view.pickerOpen = true;
            dirty = true;
            return;
        }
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
void Ui::tapSpeaker(const remote::Gesture& g, uint32_t now) {
    const auto& s = latest;
    if (pending.active() || !s.available)
        return;
    if (g.y < ROW_Y0 - 6 || g.y > ROW_Y0 + ROWS_VISIBLE * ROW_PITCH - 4)
        return;
    for (size_t i = 0; i < s.rooms.size(); i++) {
        const int y = ROW_Y0 + int(i) * ROW_PITCH - view.scroll;
        const int half = std::min(chordHalfWidth(y), chordHalfWidth(y + ROW_H));
        if (g.y < y || g.y >= y + ROW_H || g.x < CX - half || g.x > CX + half)
            continue;
        const auto& room = s.rooms[i];
        const bool member = inCurrentSession(s, room.id);
        const int current = remote::sessionOf(s.sessions, s.selected);
        if (member && s.sessions[current].roomIds.size() < 2) {
            show("Last speaker stays", 2000);
            return;
        }
        if (network.submit(member ? CommandType::Leave : CommandType::Join, room.id, 0,
                           s.selected)) {
            pending.begin(room.id, member, s.message, now);
            view.pendingRoom = room.id;
            dirty = true;
        } else
            show("Queue full", 2000);
        return;
    }
}
// Keeps the Speakers screen valid when the room list changes underneath it.
void Ui::settleSpeakers(uint32_t now) {
    const auto& s = latest;
    const int scroll =
        remote::clampScroll(view.scroll, int(s.rooms.size()), ROWS_VISIBLE, ROW_PITCH);
    if (scroll != view.scroll) {
        view.scroll = scroll;
        dirty = true;
    }
    if (!pending.active())
        return;
    // The only animation: ten frames a second, and only while a change is in flight.
    const int spin = int(now / 100 % 10) * 36;
    if (spin != view.spin && view.screen == Screen::Speakers) {
        view.spin = spin;
        dirty = true;
    }
    bool present = false;
    for (auto& r : s.rooms)
        present = present || r.id == pending.room();
    using Outcome = remote::PendingChange::Outcome;
    const auto outcome =
        pending.check(present, inCurrentSession(s, pending.room()), s.message, now);
    if (outcome == Outcome::Waiting)
        return;
    // The Speakers screen has no status line, so a change that did not happen says so here.
    if (outcome == Outcome::Failed)
        show(s.message, 2500);
    else if (outcome == Outcome::TimedOut)
        show("No change", 2000);
    view.pendingRoom.clear();
    dirty = true;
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
        const bool a = M5.BtnA.wasReleased(), b = M5.BtnB.wasReleased();
        if (view.pickerOpen) {
            // While the picker is open either button only closes it.
            if (a || b) {
                view.pickerOpen = false;
                dirty = true;
            }
        } else {
            if (a && s.available)
                send(CommandType::Toggle, s.selected);
            if (b)
                go(1, true);
        }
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
            for (int i = 0; i < g.repeats; i++)
                stepVolume(g, now);
            break;
        case GestureType::DragY:
            if (view.screen == Screen::Speakers && !view.pickerOpen) {
                view.scroll = remote::clampScroll(view.scroll - g.dy, int(s.rooms.size()),
                                                  ROWS_VISIBLE, ROW_PITCH);
                dirty = true;
            }
            break;
        default: // the touch ended
            view.pressed = false;
            dirty = true;
            const bool swipe =
                g.type == GestureType::SwipeLeft || g.type == GestureType::SwipeRight;
            if (swipe && view.pickerOpen)
                view.pickerOpen = false; // a swipe only closes the picker
            else if (g.type == GestureType::SwipeLeft)
                go(1, false);
            else if (g.type == GestureType::SwipeRight)
                go(-1, false);
            else if (g.type == GestureType::Tap) {
                // A hold already stepped the volume; its release must not add one more.
                if (!g.held)
                    stepVolume(g, now);
                if (view.screen == Screen::Speakers)
                    tapSpeaker(g, now);
                else
                    tap(g);
            }
        }
    }

    settleSpeakers(now);
    if (view.pickerOpen && !otherSessionPlaying(s)) {
        view.pickerOpen = false;
        dirty = true;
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
        if (screenOff) {
            M5.Display.fillScreen(TFT_BLACK); // an AMOLED showing black is off
            view.pickerOpen = false;
        } else if (wasOff) {
            view.screen = Screen::Player;
            view.pickerOpen = false;
            view.pressed = false;
        }
        M5.Display.setBrightness(brightness);
        setCpuFrequencyMhz(screenOff ? 80 : 240); // 80 MHz is the least Wi-Fi works with
        network.setIdle(screenOff);
        dirty = true;
    }
    if (noticeUntil && int32_t(now - noticeUntil) >= 0) {
        noticeUntil = 0;
        view.notice.clear();
        dirty = true;
    }
    // Drawing a frame hides touch samples, so it waits while a touch could become a swipe.
    if (!screenOff && (dirty || s.revision != lastRevision) && !gestures.deferRender(now)) {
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
