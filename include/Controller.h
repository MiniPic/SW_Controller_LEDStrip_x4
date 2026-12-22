#pragma once

#include <Arduino.h>
#include <IPAddress.h>

#ifdef LED_CONTROLLER_X8
constexpr uint8_t outputPins[] = {2, 3, 4, 5, 6, 9, 32, 33};
#else
constexpr uint8_t outputPins[] = {2, 3, 4, 5};
#endif
constexpr unsigned outputCount = sizeof(outputPins) / sizeof(outputPins[0]);
constexpr unsigned maxPixels = 800;
constexpr unsigned universeSlots = 512;
constexpr unsigned maxUniverse = 63999;
constexpr unsigned maxUniversesPerOutput = (511 + 5 * maxPixels + 3 + 511) / 512;
constexpr unsigned maxActiveUniverses = outputCount * maxUniversesPerOutput;
constexpr unsigned sacnPort = 5568;
constexpr uint32_t signalTimeoutMs = 2500;

struct Output {
    uint16_t universe;
    uint16_t address;
    uint16_t count;
    uint8_t rgbw;
    uint8_t order;
};

template <unsigned Count>
struct ControllerSettings {
    Output outputs[Count];
    char hostname[32];
    uint32_t ip;
    uint32_t mask;
    uint32_t gateway;
    uint32_t dns1;
    uint32_t dns2;
    uint8_t fixedIp;
    uint8_t multicast;
};

using Settings = ControllerSettings<outputCount>;

constexpr unsigned pixelSlots(const Output& output) { return output.rgbw ? 5 : 4; }
constexpr unsigned controlsOffset(const Output& output) {
    return output.address - 1 + output.count * pixelSlots(output);
}
constexpr unsigned lastUniverse(const Output& output) {
    return output.universe + (controlsOffset(output) + 2) / universeSlots;
}

struct ColorOrder { uint8_t channels[4]; };
ColorOrder colorOrder(unsigned index);
bool validSettings(const Settings& settings);
void readMac(uint8_t mac[6]);
void initBoardId();
unsigned boardId();
Settings loadSettings();
bool saveSettings(const Settings& settings);
