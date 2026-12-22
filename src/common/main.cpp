#include <M5Unified.h>
#include "Network.h"
#include "Ui.h"
Network network;
Ui* ui = nullptr;
void setup() {
    auto cfg = M5.config();
    cfg.internal_imu = false;
    cfg.internal_mic = false;
    cfg.internal_spk = false;
    M5.begin(cfg);
    Serial.begin(115200);
    Serial.printf("Display %dx%d, PSRAM %u bytes\n", M5.Display.width(), M5.Display.height(),
                  unsigned(ESP.getPsramSize()));
    static Ui instance(network);
    ui = &instance;
    ui->begin();
    if (!network.start()) {
        M5.Display.fillScreen(TFT_BLACK);
        M5.Display.setCursor(5, 20);
        M5.Display.print("Network task failed");
        Serial.println("Network task failed");
        while (true)
            delay(1000);
    }
}
void loop() {
    ui->update();
    delay(ui->asleep() ? 50 : 20); // input only has to wake the screen while it is off
}
