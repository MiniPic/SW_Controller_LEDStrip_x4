#pragma once

#include "Controller.h"
#include "SacnReceiver.h"

class Pixels {
public:
    void begin(const Settings& settings);
    void update(const Settings& settings, const SacnReceiver& receiver, uint32_t now, bool changed);

private:
    void sendDirectOutput();
    void render(const Settings& settings, const SacnReceiver& receiver, uint32_t elapsed);

    struct State {
        uint32_t effectTime;
        uint8_t effectRemainder;
        uint32_t strobeTime;
        uint32_t seed;
        unsigned randomPixel;
        uint8_t effect;
        uint8_t strobe;
        bool strobeOn;
    };
    State states_[outputCount]{};
    unsigned stride_ = 0;
    unsigned frameBytes_ = 0;
    unsigned packedLane_[outputCount]{};
    unsigned wireLengths_[outputCount]{};
    unsigned directActive_ = 0;
    unsigned directPending_ = 0;
    unsigned nextDirectLane_ = 0;
    uint32_t lastRenderMs_ = 0;
    uint32_t nextRefreshCycles_ = 0;
    uint32_t transferMs_ = 0;
    uint32_t frameIntervalCycles_ = 0;
    bool direct_ = false;
    bool pending_ = false;
};
