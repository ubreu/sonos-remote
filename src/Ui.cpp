#include "Ui.h"
#include <algorithm>
namespace {
constexpr uint16_t COLOR_BG = 0x0842, COLOR_PANEL = 0x1906, COLOR_WHITE = 0xffff,
                   COLOR_MUTED = 0x9cf3, COLOR_ACCENT = 0x6e9c, COLOR_WARN = 0xfca0;
constexpr uint32_t HOLD = 600, DIM = 10000, OFF = 30000;
const char* menu[] = {"Rooms", "Next track", "Previous track", "Refresh rooms", "Back"};
constexpr size_t MENU_LEN = sizeof(menu) / sizeof(menu[0]);
std::string ascii(const std::string& s) {
    std::string result;
    for (unsigned char c : s) {
        if (c >= 32 && c < 127)
            result += char(c);
        else if (c >= 0xc0)
            result += '?';
        else if (c == '\n' || c == '\r' || c == '\t')
            result += ' ';
    }
    return result;
}
std::string clipped(const std::string& s, size_t width) {
    auto r = ascii(s);
    return r.size() <= width ? r : r.substr(0, width - 3) + "...";
}
template <typename D>
void line(D& d, int x, int y, const std::string& s, uint16_t color = COLOR_WHITE, int size = 1) {
    d.setTextColor(color);
    d.setTextSize(size);
    d.setCursor(x, y);
    d.print(s.c_str());
}
template <typename D> void title(D& d, const std::string& s, int x, int y) {
    auto t = ascii(s);
    size_t p = 0;
    for (int i = 0; i < 3 && p < t.size(); i++) {
        size_t end = std::min(p + 10, t.size());
        if (end < t.size()) {
            auto sep = t.rfind(' ', end);
            if (sep != std::string::npos && sep > p)
                end = sep;
        }
        auto part = t.substr(p, end - p);
        if (i == 2 && end < t.size()) {
            if (part.size() > 7)
                part.resize(7);
            part += "...";
        }
        line(d, x, y + i * 18, part, COLOR_WHITE, 2);
        p = end;
        while (p < t.size() && t[p] == ' ')
            p++;
    }
}
} // namespace
void Ui::begin() {
    if (M5.Display.width() > M5.Display.height())
        M5.Display.setRotation((M5.Display.getRotation() + 1) % 4);
    canvas.setColorDepth(16);
    sprite = canvas.createSprite(M5.Display.width(), M5.Display.height()) != nullptr;
    M5.Display.setBrightness(150);
    brightness = 150;
    lastInput = millis();
}
void Ui::send(CommandType t, const std::string& id) {
    if (!network.submit(t, id)) {
        notice = "Queue full";
        noticeUntil = millis() + 2000;
    } else {
        notice = "Queued";
        noticeUntil = millis() + 1000;
    }
    dirty = true;
}
void Ui::action(bool first, bool held, const Snapshot& s) {
    dirty = true;
    if (screen == Screen::Now) {
        if (first && held) {
            screen = Screen::Menu;
            cursor = 0;
            return;
        }
        if (!s.available) {
            notice = "No room available";
            noticeUntil = millis() + 2000;
            return;
        }
        if (first)
            send(CommandType::Toggle, s.selected);
        else
            send(held ? CommandType::Down : CommandType::Up, s.selected);
    } else if (screen == Screen::Menu) {
        if (first && held) {
            screen = Screen::Now;
            return;
        }
        if (first) {
            cursor = (cursor + 1) % MENU_LEN;
            return;
        }
        if (held)
            return;
        switch (cursor) {
        case 0:
            screen = Screen::Rooms;
            cursor = std::max(0, remote::selectRoom(s.rooms, s.selected));
            break;
        case 1:
            if (s.available)
                send(CommandType::Next, s.selected);
            screen = Screen::Now;
            break;
        case 2:
            if (s.available)
                send(CommandType::Previous, s.selected);
            screen = Screen::Now;
            break;
        case 3:
            send(CommandType::Refresh);
            screen = Screen::Now;
            break;
        default:
            screen = Screen::Now;
            break;
        }
    } else {
        if (first && held) {
            screen = Screen::Menu;
            cursor = 0;
            return;
        }
        if (s.rooms.empty())
            return;
        cursor = std::min(cursor, s.rooms.size() - 1);
        if (first)
            cursor = (cursor + 1) % s.rooms.size();
        else if (!held && s.available) {
            send(CommandType::Select, s.rooms[cursor].id);
            screen = Screen::Now;
        }
    }
}
void Ui::input(Key& k, bool down, bool first, const Snapshot& s, uint32_t now) {
    if (down && !k.pressed) {
        k.pressed = true;
        k.at = now;
        k.swallow = screenOff;
        lastInput = now;
        dirty = true;
    } else if (!down && k.pressed) {
        k.pressed = false;
        lastInput = now;
        if (!k.swallow && now - k.at >= 30)
            action(first, now - k.at >= HOLD, s);
        k.swallow = false;
    }
    if (down)
        lastInput = now;
}
void Ui::update() {
    M5.update();
    auto now = millis();
    network.readIfNew(latest);
    const auto& s = latest;
    input(a, M5.BtnA.isPressed(), true, s, now);
    input(b, M5.BtnB.isPressed(), false, s, now);
    auto age = now - lastInput;
    int newBrightness = age >= OFF ? 0 : age >= DIM ? 30 : 150;
    if (brightness != newBrightness) {
        brightness = newBrightness;
        M5.Display.setBrightness(brightness);
        screenOff = brightness == 0;
        network.setIdle(screenOff);
        dirty = true;
    }
    if (noticeUntil && int32_t(now - noticeUntil) >= 0) {
        noticeUntil = 0;
        notice.clear();
        dirty = true;
    }
    if (!screenOff && (dirty || s.revision != lastRevision)) {
        render(s);
        dirty = false;
        lastRevision = s.revision;
    }
}
void Ui::render(const Snapshot& s) {
    auto draw = [&](auto& d) {
        d.fillScreen(COLOR_BG);
        line(d, 7, 7, "SONOS REMOTE", COLOR_ACCENT);
        line(d, 105, 7, s.wifi ? "NET" : "OFF", s.wifi ? COLOR_ACCENT : COLOR_WARN);
        d.drawFastHLine(7, 21, 121, COLOR_PANEL);
        if (screen == Screen::Now) {
            std::string room = "No room";
            for (auto& r : s.rooms)
                if (r.id == s.selected)
                    room = r.name;
            line(d, 7, 30, clipped(room, 20), COLOR_MUTED);
            auto& p = s.playback;
            d.fillRoundRect(7, 45, 121, 23, 5, COLOR_PANEL);
            line(d, 13, 53,
                 !s.available        ? "UNAVAILABLE"
                 : p.transitioning   ? "LOADING"
                 : !p.transportKnown ? "UNKNOWN"
                 : p.playing         ? "PLAYING"
                                     : "NOT PLAYING",
                 s.available ? COLOR_ACCENT : COLOR_WARN);
            title(d, p.title.empty() ? "Now playing" : p.title, 7, 78);
            line(d, 7, 135, clipped(p.artist, 20), COLOR_MUTED);
            line(d, 7, 148, clipped(p.album, 20), COLOR_MUTED);
            line(d, 7, 167, p.volumeKnown ? "VOL " + std::to_string(p.volume) + "%" : "VOL --",
                 COLOR_WHITE);
            d.fillRoundRect(7, 181, 121, 7, 3, COLOR_PANEL);
            if (p.volumeKnown && p.volume > 0) {
                const int w = std::max(1, p.volume * 121 / 100);
                d.fillRoundRect(7, 181, w, 7, std::min(3, w / 2), COLOR_ACCENT);
            }
            auto msg = !s.message.empty() ? s.message : s.busy ? "Working..." : notice;
            line(d, 7, 197, clipped(msg, 20), s.message.empty() ? COLOR_MUTED : COLOR_WARN);
            line(d, 7, 214, "A Play | hold Menu", COLOR_MUTED);
            line(d, 7, 227, "B Vol+ | hold Vol-", COLOR_MUTED);
        } else {
            line(d, 7, 31, screen == Screen::Menu ? "Menu" : "Rooms", COLOR_WHITE, 2);
            size_t count = screen == Screen::Menu ? MENU_LEN : s.rooms.size();
            if (count == 0)
                line(d, 7, 70, "No rooms found", COLOR_WARN);
            else {
                cursor = std::min(cursor, count - 1);
                size_t first = cursor >= 5 ? cursor - 4 : 0;
                for (size_t i = first; i < count && i < first + 5; i++) {
                    int y = 58 + int(i - first) * 28;
                    if (i == cursor)
                        d.fillRoundRect(5, y, 125, 24, 4, COLOR_PANEL);
                    std::string value = screen == Screen::Menu ? menu[i] : s.rooms[i].name;
                    std::string prefix =
                        screen == Screen::Rooms && s.rooms[i].id == s.selected ? "* " : "  ";
                    line(d, 8, y + 8, clipped(prefix + value, 19),
                         i == cursor ? COLOR_ACCENT : COLOR_WHITE);
                }
            }
            line(d, 7, 204, clipped(s.message.empty() ? notice : s.message, 20), COLOR_WARN);
            line(d, 7, 214, "A Next | B Select", COLOR_MUTED);
            line(d, 7, 227, "Hold A to go back", COLOR_MUTED);
        }
    };
    if (sprite) {
        draw(canvas);
        canvas.pushSprite(0, 0);
    } else
        draw(M5.Display);
}
