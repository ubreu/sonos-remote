#include "Ui.h"
#include <Text.h>
namespace {
constexpr uint16_t COLOR_MUTED = 0x9cf3;
}
void Ui::begin() {
    M5.Display.setBrightness(150);
    render();
}
void Ui::update() {
    M5.update();
    network.readIfNew(latest);
    if (latest.revision != lastRevision) {
        lastRevision = latest.revision;
        render();
    }
}
void Ui::render() {
    auto& d = M5.Display;
    const int cx = d.width() / 2, cy = d.height() / 2;
    d.startWrite();
    d.fillScreen(TFT_BLACK);
    d.setTextDatum(middle_center);
    d.setFont(&fonts::FreeSansBold18pt7b);
    d.setTextColor(TFT_WHITE);
    d.drawString("Sonos Remote", cx, cy - 30);
    d.setFont(&fonts::FreeSans12pt7b);
    d.setTextColor(COLOR_MUTED);
    // The worker clears the message on success, so an empty one means it is up.
    const std::string status = !latest.message.empty() ? remote::displayText(latest.message)
                               : latest.available      ? "Connected"
                                                       : "No room available";
    d.drawString(status.c_str(), cx, cy + 20);
    d.endWrite();
}
