#pragma once

#include <stdint.h>

struct Color {
    uint8_t r, g, b, w;
};

struct EffectFrame {
    unsigned count;
    uint32_t time;
    uint32_t seed;
};

struct Effect {
    uint8_t id;
    const char* name;
};

const Effect& effectForDmx(uint8_t value);
Color effectColor(unsigned id, unsigned pixel, Color color, const EffectFrame& frame);
Color scaleColor(Color color, unsigned level);
