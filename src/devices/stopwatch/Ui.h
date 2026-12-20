#pragma once
#include "Network.h"
#include <M5Unified.h>
class Ui {
    Network& network;
    Snapshot latest;
    uint32_t lastRevision = UINT32_MAX;
    void render();

  public:
    explicit Ui(Network& n) : network(n) {}
    void begin();
    void update();
};
