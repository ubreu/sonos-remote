#include "Draw.h"
#include "Layout.h"
#include <Text.h>
#include <algorithm>
using namespace layout;
namespace {
constexpr uint16_t COLOR_BG = 0x0000, COLOR_PANEL = 0x1906, COLOR_WHITE = 0xffff,
                   COLOR_MUTED = 0x9cf3, COLOR_ACCENT = 0x6e9c, COLOR_WARN = 0xfca0,
                   COLOR_DOT = 0x4208, COLOR_MEMBER = 0x11a7;
// A font plus how to feed it: Unicode fonts take UTF-8, the built-in bitmap font takes CP437.
struct Face {
    const lgfx::IFont* font;
    float size;
    bool cp437;
    const char* name;
};
Face titleFace{&fonts::Font0, 4, true, "Font0 x4"};
Face bodyFace{&fonts::Font0, 3, true, "Font0 x3"};
Face smallFace{&fonts::Font0, 2, true, "Font0 x2"};
bool coversLatin1(const lgfx::IFont* font) {
    lgfx::FontMetrics metrics;
    for (uint16_t codePoint : {0xE9, 0xFC, 0xF1, 0xF8, 0xDF})
        if (!font->updateFontMetric(&metrics, codePoint))
            return false;
    return true;
}
void pick(Face& face, std::initializer_list<Face> candidates) {
    for (auto& candidate : candidates)
        if (coversLatin1(candidate.font)) {
            face = candidate;
            return;
        }
}
void use(LovyanGFX& d, const Face& face, uint16_t color) {
    d.setFont(face.font);
    d.setTextSize(face.size);
    d.setAttribute(lgfx::cp437_switch, face.cp437);
    d.setAttribute(lgfx::utf8_switch, !face.cp437);
    d.setTextColor(color);
    d.setTextDatum(middle_center);
}
// Shortens text with "..." until it fits maxWidth. Call after use().
std::string fit(LovyanGFX& d, const Face& face, const std::string& text, int maxWidth) {
    std::string t = face.cp437 ? remote::displayText(text) : text;
    if (d.textWidth(t.c_str()) <= maxWidth)
        return t;
    for (size_t n = face.cp437 ? t.size() : remote::utf8Length(t); n-- > 0;) {
        auto cut = (face.cp437 ? t.substr(0, n) : remote::utf8Prefix(t, n)) + "...";
        if (d.textWidth(cut.c_str()) <= maxWidth)
            return cut;
    }
    return {};
}
// Draws one centred line, shortened to the width the round display offers at that height.
void label(LovyanGFX& d, const Face& face, uint16_t color, const std::string& text, int y,
           int x = CX, int maxWidth = -1) {
    use(d, face, color);
    if (maxWidth < 0)
        maxWidth = 2 * chordHalfWidth(y);
    d.drawString(fit(d, face, text, maxWidth).c_str(), x, y);
}
bool pressedOn(const View& v, int cx, int cy, int r = HIT_R) {
    return v.pressed && inCircle(v.pressedX, v.pressedY, cx, cy, r);
}
void dots(LovyanGFX& d, Screen screen) {
    for (int i = 0; i < 3; i++)
        d.fillSmoothCircle(CX + (i - 1) * 24, DOTS_Y, 6,
                           int(screen) == i ? COLOR_WHITE : COLOR_DOT);
}
void player(LovyanGFX& d, const Snapshot& s, const View& v) {
    use(d, bodyFace, COLOR_MUTED);
    const auto name = fit(d, bodyFace, currentSessionName(s), 2 * chordHalfWidth(NAME_Y) - 56);
    d.drawString(name.c_str(), CX, NAME_Y);
    if (otherSessionPlaying(s)) {
        // Marks the name as tappable: it opens the session picker.
        const int x = CX + d.textWidth(name.c_str()) / 2 + 18;
        d.fillTriangle(x - 8, NAME_Y - 5, x + 8, NAME_Y - 5, x, NAME_Y + 6, COLOR_ACCENT);
    }
    const bool problem = !s.message.empty() || !s.available;
    if (problem)
        label(d, bodyFace, COLOR_WARN, s.message.empty() ? "No room available" : s.message,
              TITLE_Y);
    else {
        label(d, titleFace, COLOR_WHITE, s.playback.title, TITLE_Y);
        label(d, bodyFace, COLOR_MUTED, s.playback.artist, ARTIST_Y);
    }
    const int y = TRANSPORT_Y;
    const uint16_t side = problem ? COLOR_MUTED : COLOR_WHITE;
    const uint16_t prev = !problem && pressedOn(v, PREV_X, y) ? COLOR_ACCENT : side;
    d.fillRect(PREV_X - 26, y - 26, 8, 52, prev);
    d.fillTriangle(PREV_X + 18, y - 26, PREV_X + 18, y + 26, PREV_X - 18, y, prev);
    const uint16_t next = !problem && pressedOn(v, NEXT_X, y) ? COLOR_ACCENT : side;
    d.fillRect(NEXT_X + 18, y - 26, 8, 52, next);
    d.fillTriangle(NEXT_X - 18, y - 26, NEXT_X - 18, y + 26, NEXT_X + 18, y, next);
    d.fillSmoothCircle(PLAY_X, y, PLAY_R,
                       problem                   ? COLOR_PANEL
                       : pressedOn(v, PLAY_X, y) ? COLOR_WHITE
                                                 : COLOR_ACCENT);
    const uint16_t icon = problem ? COLOR_MUTED : COLOR_BG;
    if (s.playback.playing) {
        d.fillRect(PLAY_X - 20, y - 26, 14, 52, icon);
        d.fillRect(PLAY_X + 6, y - 26, 14, 52, icon);
    } else
        d.fillTriangle(PLAY_X - 16, y - 28, PLAY_X - 16, y + 28, PLAY_X + 28, y, icon);
}
void picker(LovyanGFX& d, const Snapshot& s) {
    label(d, bodyFace, COLOR_WHITE, "Sessions", 92);
    const auto rows = pickerSessions(s);
    for (size_t i = 0; i < rows.size(); i++) {
        const auto& session = s.sessions[rows[i]];
        const int y = PICK_Y0 + int(i) * PICK_PITCH, yc = y + PICK_H / 2;
        const int half = std::min(chordHalfWidth(y), chordHalfWidth(y + PICK_H));
        d.fillSmoothRoundRect(CX - half, y, 2 * half, PICK_H, PICK_H / 2,
                              i == 0 ? COLOR_MEMBER : COLOR_PANEL);
        const int textX = CX - half + 40, textW = 2 * half - 72;
        use(d, bodyFace, COLOR_WHITE);
        d.setTextDatum(middle_left);
        d.drawString(fit(d, bodyFace, session.name, textW).c_str(), textX, yc - 14);
        use(d, smallFace, i == 0 ? COLOR_ACCENT : COLOR_MUTED);
        d.setTextDatum(middle_left);
        d.drawString(fit(d, smallFace, session.title, textW).c_str(), textX, yc + 18);
    }
}
void volume(LovyanGFX& d, const Snapshot& s, const View& v) {
    const int inner = RING_R - RING_W / 2, outer = RING_R + RING_W / 2;
    d.fillArc(CX, CY, inner, outer, 135.0f, 405.0f, COLOR_PANEL);
    if (v.volumeKnown && v.volumeShown > 0)
        d.fillArc(CX, CY, inner, outer, 135.0f, 135.0f + 270.0f * v.volumeShown / 100,
                  COLOR_ACCENT);
    label(d, bodyFace, COLOR_MUTED, currentSessionName(s), 150, CX, 320);
    if (v.volumeKnown) {
        d.setFont(&fonts::Font8);
        d.setTextSize(1);
        d.setTextColor(COLOR_WHITE);
        d.setTextDatum(middle_center);
        d.drawNumber(v.volumeShown, CX, CY + 5);
    } else
        label(d, titleFace, COLOR_MUTED, "--", CY + 5);
    const uint16_t glyph = v.volumeKnown ? COLOR_WHITE : COLOR_MUTED;
    d.fillSmoothCircle(MINUS_X, STEP_Y, STEP_R,
                       pressedOn(v, MINUS_X, STEP_Y) ? COLOR_ACCENT : COLOR_PANEL);
    d.fillRect(MINUS_X - 18, STEP_Y - 4, 36, 8, glyph);
    d.fillSmoothCircle(PLUS_X, STEP_Y, STEP_R,
                       pressedOn(v, PLUS_X, STEP_Y) ? COLOR_ACCENT : COLOR_PANEL);
    d.fillRect(PLUS_X - 18, STEP_Y - 4, 36, 8, glyph);
    d.fillRect(PLUS_X - 4, STEP_Y - 18, 8, 36, glyph);
}
void speakers(LovyanGFX& d, const Snapshot& s, const View& v) {
    label(d, bodyFace, COLOR_WHITE, "Speakers", 82);
    const int current = remote::sessionOf(s.sessions, s.selected);
    // Rows scroll underneath the title and the page dots.
    d.setClipRect(0, ROW_Y0 - 6, 2 * R, ROWS_VISIBLE * ROW_PITCH + 2);
    for (size_t i = 0; i < s.rooms.size(); i++) {
        const auto& room = s.rooms[i];
        const int y = ROW_Y0 + int(i) * ROW_PITCH - v.scroll;
        if (y + ROW_H < ROW_Y0 - 6 || y > ROW_Y0 + ROWS_VISIBLE * ROW_PITCH)
            continue;
        const int half = std::min(chordHalfWidth(y), chordHalfWidth(y + ROW_H));
        if (half < 80)
            continue;
        const int session = remote::sessionOf(s.sessions, room.id);
        const bool member = current >= 0 && session == current;
        const bool pending = v.pendingRoom == room.id;
        d.fillSmoothRoundRect(CX - half, y, 2 * half, ROW_H, ROW_H / 2,
                              member ? COLOR_MEMBER : COLOR_PANEL);
        const int markX = CX - half + 34, yc = y + ROW_H / 2;
        if (pending) {
            // A join or leave can take several seconds, so the mark turns until it settles.
            d.fillArc(markX, yc, 11, 13, 0.0f, 360.0f, COLOR_DOT);
            d.fillArc(markX, yc, 10, 14, float(v.spin), float(v.spin + 100), COLOR_ACCENT);
        } else if (member)
            d.fillSmoothCircle(markX, yc, 13, COLOR_ACCENT);
        else {
            d.drawCircle(markX, yc, 13, COLOR_MUTED);
            d.drawCircle(markX, yc, 12, COLOR_MUTED);
        }
        const int textX = markX + 28, textW = CX + half - 24 - textX;
        const bool other = !member && session >= 0 && s.sessions[session].playing;
        use(d, bodyFace, pending ? COLOR_MUTED : COLOR_WHITE);
        d.setTextDatum(middle_left);
        d.drawString(fit(d, bodyFace, room.name, textW).c_str(), textX, other ? yc - 10 : yc);
        if (other) {
            const auto& title = s.sessions[session].title;
            use(d, smallFace, COLOR_WARN);
            d.setTextDatum(middle_left);
            d.drawString(
                fit(d, smallFace, title.empty() ? "playing" : "playing " + title, textW).c_str(),
                textX, yc + 17);
        }
    }
    d.clearClipRect();
    if (s.rooms.empty())
        label(d, bodyFace, COLOR_WARN, "No rooms found", CY);
}
} // namespace
void drawInit() {
    pick(titleFace, {{&fonts::lgfxJapanGothicP_40, 1, false, "lgfxJapanGothicP_40"},
                     {&fonts::efontCN_24, 2, false, "efontCN_24 x2"}});
    pick(bodyFace, {{&fonts::lgfxJapanGothicP_28, 1, false, "lgfxJapanGothicP_28"},
                    {&fonts::efontCN_24, 1, false, "efontCN_24"}});
    pick(smallFace, {{&fonts::lgfxJapanGothicP_20, 1, false, "lgfxJapanGothicP_20"},
                     {&fonts::efontCN_16, 1, false, "efontCN_16"}});
    Serial.printf("Fonts: title %s, body %s, small %s\n", titleFace.name, bodyFace.name,
                  smallFace.name);
}
std::string currentSessionName(const Snapshot& s) {
    const int i = remote::sessionOf(s.sessions, s.selected);
    if (i >= 0)
        return s.sessions[i].name;
    for (auto& r : s.rooms)
        if (r.id == s.selected)
            return r.name;
    return "No room";
}
void drawScreen(LovyanGFX& d, const Snapshot& s, const View& v) {
    d.fillScreen(COLOR_BG);
    switch (v.screen) {
    case Screen::Player:
        if (v.pickerOpen)
            picker(d, s);
        else
            player(d, s, v);
        break;
    case Screen::Volume:
        volume(d, s, v);
        break;
    case Screen::Speakers:
        speakers(d, s, v);
        break;
    }
    if (!v.notice.empty())
        label(d, smallFace, COLOR_WARN, v.notice, NOTICE_Y);
    if (!v.pickerOpen)
        dots(d, v.screen);
}
std::vector<int> pickerSessions(const Snapshot& s) {
    std::vector<int> rows;
    const int current = remote::sessionOf(s.sessions, s.selected);
    if (current >= 0)
        rows.push_back(current);
    for (size_t i = 0; i < s.sessions.size() && rows.size() < size_t(PICK_ROWS); i++)
        if (int(i) != current && s.sessions[i].playing)
            rows.push_back(int(i));
    return rows;
}
bool otherSessionPlaying(const Snapshot& s) {
    const int current = remote::sessionOf(s.sessions, s.selected);
    for (size_t i = 0; i < s.sessions.size(); i++)
        if (int(i) != current && s.sessions[i].playing)
            return true;
    return false;
}
