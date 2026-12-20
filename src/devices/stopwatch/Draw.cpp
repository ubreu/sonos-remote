#include "Draw.h"
#include "Layout.h"
#include <Text.h>
using namespace layout;
namespace {
constexpr uint16_t COLOR_BG = 0x0000, COLOR_PANEL = 0x1906, COLOR_WHITE = 0xffff,
                   COLOR_MUTED = 0x9cf3, COLOR_ACCENT = 0x6e9c, COLOR_WARN = 0xfca0,
                   COLOR_DOT = 0x4208;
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
    label(d, bodyFace, COLOR_MUTED, currentSessionName(s), NAME_Y);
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
        player(d, s, v);
        break;
    case Screen::Volume:
        label(d, bodyFace, COLOR_WHITE, "Volume", CY);
        break;
    case Screen::Speakers:
        label(d, bodyFace, COLOR_WHITE, "Speakers", CY);
        break;
    }
    if (!v.notice.empty())
        label(d, smallFace, COLOR_WARN, v.notice, NOTICE_Y);
    dots(d, v.screen);
}
