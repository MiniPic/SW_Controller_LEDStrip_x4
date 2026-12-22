#pragma once

#include "Controller.h"
#include "SacnReceiver.h"

class Pixels {
public:
    void begin(const Settings& settings);
    void update(const Settings& settings, const SacnReceiver& receiver, uint32_t now, bool changed);

private:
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
    uint32_t lastFrame_ = 0;
    uint32_t transferMs_ = 0;
    bool pending_ = false;
};
