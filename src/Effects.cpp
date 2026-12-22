#include "Effects.h"

#include <algorithm>
#include <cstdlib>

namespace {
constexpr Color black{};
constexpr Color white{255, 255, 255, 0};

uint32_t mixBits(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

unsigned randomByte(uint32_t value) { return mixBits(value) & 255; }
unsigned triangle(unsigned value) {
    value &= 255;
    return value < 128 ? value * 2 : (255 - value) * 2;
}

unsigned smooth(unsigned value) {
    return value * value * (765 - 2 * value) / 65025;
}

Color blend(Color a, Color b, unsigned weight) {
    const auto channel = [weight](unsigned from, unsigned to) {
        return uint8_t((from * (255 - weight) + to * weight + 127) / 255);
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.w, b.w)};
}

Color hue(unsigned value) {
    value %= 1536;
    const auto low = uint8_t(value);
    const auto high = uint8_t(255 - low);
    switch (value >> 8) {
        case 0: return {255, low, 0, 0};
        case 1: return {high, 255, 0, 0};
        case 2: return {0, 255, low, 0};
        case 3: return {0, high, 255, 0};
        case 4: return {low, 0, 255, 0};
        default: return {255, 0, high, 0};
    }
}

unsigned distance(unsigned a, unsigned b) { return a > b ? a - b : b - a; }

unsigned peak(unsigned pixel, unsigned center, unsigned width) {
    const unsigned d = distance(pixel, center);
    return d >= width ? 0 : 255 - d * 255 / width;
}

Color sparks(unsigned pixel, unsigned count, uint32_t seed, unsigned density, Color color) {
    const unsigned limit = std::min(count, density);
    for (unsigned n = 0; n < limit; ++n) {
        if (mixBits(seed + n * 1177) % count == pixel) return color;
    }
    return black;
}
}

namespace {
constexpr Effect effects[] = {
    {0, "Couleurs DMX"},
    {1, "Blink"},
    {2, "Breathe"},
    {3, "Wipe"},
    {4, "Wipe Random"},
    {5, "Random Colors"},
    {6, "Sweep"},
    {7, "Dynamic"},
    {8, "Colorloop"},
    {9, "Rainbow"},
    {10, "Scan"},
    {11, "Scan Dual"},
    {12, "Fade"},
    {13, "Theater"},
    {14, "Theater Rainbow"},
    {15, "Running"},
    {16, "Saw"},
    {17, "Twinkle"},
    {18, "Dissolve"},
    {19, "Dissolve Random"},
    {20, "Sparkle"},
    {21, "Sparkle Dark"},
    {22, "Sparkle+"},
    {23, "Strobe"},
    {24, "Strobe Rainbow"},
    {25, "Strobe Mega"},
    {26, "Blink Rainbow"},
    {27, "Android"},
    {28, "Chase"},
    {29, "Chase Random"},
    {30, "Chase Rainbow"},
    {31, "Chase Flash"},
    {32, "Chase Flash Random"},
    {33, "Rainbow Runner"},
    {34, "Colorful"},
    {35, "Traffic Light"},
    {36, "Sweep Random"},
    {37, "Running 2"},
    {38, "Aurora"},
    {39, "Running Random"},
    {40, "Scanner"},
    {41, "Lighthouse"},
    {42, "Fireworks"},
    {43, "Rain"},
    {44, "Tetrix"},
    {45, "Fire Flicker"},
    {46, "Gradient"},
    {47, "Loading"},
    {48, "Rolling Balls"},
    {49, "Fairy"},
    {50, "Two Dots"},
    {51, "Fairy Twinkle"},
    {52, "Running Dual"},
    {54, "Chase 3"},
    {55, "Tri Wipe"},
    {56, "Tri Fade"},
    {57, "Lightning"},
    {58, "ICU"},
    {59, "Multi Comet"},
    {60, "Scanner Dual"},
    {61, "Chase Random 2"},
    {62, "Oscillate"},
    {63, "Pride 2015"},
    {64, "Juggle"},
    {65, "Palette"},
    {66, "Fire 2012"},
    {67, "Colorwaves"},
    {68, "BPM"},
    {69, "Fill Noise"},
    {70, "Noise 1"},
    {71, "Noise 2"},
    {72, "Noise 3"},
    {73, "Noise 4"},
    {74, "Color Twinkles"},
    {75, "Lake"},
    {76, "Meteor"},
    {78, "Railway"},
    {79, "Ripple"},
    {80, "Twinklefox"},
    {81, "Twinklecat"},
    {82, "Halloween Eyes"},
    {83, "Solid Pattern"},
    {84, "Solid Pattern Tri"},
    {85, "Spots"},
    {86, "Spots Fade"},
    {87, "Glitter"},
    {88, "Candle"},
    {89, "Starburst"},
    {90, "Fireworks 1D"},
    {91, "Bouncing Balls"},
    {92, "Sinelon"},
    {93, "Sinelon Dual"},
    {94, "Sinelon Rainbow"},
    {95, "Popcorn"},
    {96, "Drip"},
    {97, "Plasma"},
    {98, "Percent"},
    {99, "Ripple Rainbow"},
    {100, "Heartbeat"},
    {101, "Pacifica"},
    {102, "Candle Multi"},
    {103, "Solid Glitter"},
    {104, "Sunrise"},
    {105, "Phased"},
    {106, "Twinkleup"},
    {107, "Noise Pal"},
    {108, "Sine"},
    {109, "Phased Noise"},
    {110, "Flow"},
    {111, "Chunchun"},
    {112, "Dancing Shadows"},
    {113, "Washing Machine"},
    {115, "Blends"},
    {116, "TV Simulator"},
    {117, "Dynamic Smooth"},
};
constexpr unsigned effectCount = sizeof(effects) / sizeof(effects[0]);
static_assert(effectCount <= 256, "Each effect requires a distinct DMX value");
}

const Effect& effectForDmx(uint8_t value) {
    return effects[unsigned(value) * effectCount / 256];
}

Color scaleColor(Color color, unsigned level) { return blend(black, color, level); }

Color effectColor(unsigned id, unsigned i, Color c, const EffectFrame& frame) {
    const unsigned n = frame.count;
    const uint32_t t = frame.time;
    const unsigned x = i * 256 / n;
    const unsigned step = t / 45;
    const unsigned cycle = t / 850;
    const unsigned phase = (t % 850) * 256 / 850;
    const unsigned scan = triangle(phase) * (n - 1) / 255;
    const unsigned width = std::max(2u, n / 10);
    const uint32_t seed = frame.seed;
    const uint32_t tick = seed + cycle * 7919u;
    const Color rainbow = hue(t * 2 + x * 6);
    switch (id) {
        case 0: return c;
        case 1: return phase < 128 ? c : black;
        case 2: return scaleColor(c, smooth(triangle(phase)));
        case 3: return x <= phase ? c : black;
        case 4: return hue(mixBits((x <= phase ? tick : tick - 7919u)));
        case 5: return hue(mixBits(tick));
        case 6: return x <= triangle(phase) ? c : black;
        case 7: return hue(mixBits(tick + i * 73));
        case 8: return hue(t * 2);
        case 9: return rainbow;
        case 10: return distance(i, scan) < width ? c : black;
        case 11: return distance(i, scan) < width || distance(n - 1 - i, scan) < width ? c : black;
        case 12: return scaleColor(c, triangle(phase));
        case 13: return (i + step) % 3 == 0 ? c : black;
        case 14: return (i + step) % 3 == 0 ? rainbow : black;
        case 15: return scaleColor(c, smooth(triangle(x * 3 - step * 6)));
        case 16: return scaleColor(c, (x * 3 - step * 6) & 255);
        case 17: return sparks(i, n, seed + t / 110, std::max(1u, n / 18), c);
        case 18: return randomByte(tick + i) <= triangle(phase) ? c : black;
        case 19: return randomByte(tick + i) <= triangle(phase) ? hue(mixBits(tick + i)) : black;
        case 20: return sparks(i, n, seed + t / 55, 1, c);
        case 21: return (t % 180 < 28 && mixBits(seed + t / 180) % n == i) ? black : c;
        case 22: return (t % 220 < 30 && randomByte(tick + i * 71) < 70) ? white : c;
        case 23: return t % 100 < 25 ? c : black;
        case 24: return t % 100 < 25 ? rainbow : black;
        case 25: return t % 640 < 280 && t % 70 < 23 ? c : black;
        case 26: return phase < 128 ? rainbow : black;
        case 27: return (i + n - step % n) % n < 1u + triangle(phase) * width / 64 ? c : black;
        case 28: return (i + step) % 6 < 2 ? c : black;
        case 29: return (i + step) % 6 < 2 ? hue(mixBits(tick)) : black;
        case 30: return (i + step) % 6 < 2 ? rainbow : black;
        case 31: return (i + step) % 6 < 2 ? (t % 160 < 48 ? white : c) : black;
        case 32: return (i + step) % 6 < 2 ? (t % 160 < 48 ? white : hue(mixBits(tick))) : black;
        case 33: return (i + step) % 6 < 2 ? white : rainbow;
        case 34: return hue(((i / 2 + step / 3) % 5) * 307);
        case 35: {
            constexpr Color lights[] = {{255, 0, 0, 0}, {255, 150, 0, 0}, {0, 255, 0, 0}};
            return i % 3 == cycle % 3 ? lights[cycle % 3] : black;
        }
        case 36: return hue(mixBits((x <= triangle(phase) ? tick : tick - 7919u)));
        case 37: return (x - step * 8) & 128 ? c : scaleColor(c, 35);
        case 39: return hue(mixBits(seed + ((i + step) / 4) * 71));
        case 40: return scaleColor(c, peak(i, scan, width));
        case 41: return scaleColor(c, 255 - std::min(255u, ((step + n - i) % n) * 255 / width));
        case 43: return scaleColor(c, std::max(0, 255 - int(randomByte(seed + i + t / 90)) * 3));
        case 45: return scaleColor(c, 135 + randomByte(seed + i * 37 + t / 65) * 120 / 255);
        case 46: return blend(c, rainbow, triangle(x + phase));
        case 47: return (x + 256 - phase) % 256 < phase / 2 ? c : black;
        case 49: return scaleColor(c, 100 + randomByte(seed + i * 11 + t / 180) * 155 / 255);
        case 50: return distance(i, scan) < 2 || distance(i, n - 1 - scan) < 2 ? c : black;
        case 51: return scaleColor(c, smooth(triangle(phase + randomByte(seed + i * 127))));
        case 52: return scaleColor(c, std::max(triangle(x * 2 + phase), triangle(x * 2 - phase)));
        case 54: return blend(c, rainbow, ((i + step) % 3) * 127);
        case 55: return blend(c, rainbow, ((x + phase * 3) / 128 % 3) * 127);
        case 56: return blend(c, rainbow, triangle(phase * 2));
        case 57: return phase < 30 && t % 63 < 24 && x < 128 + randomByte(tick) / 2 ? white : black;
        case 59: return scaleColor(c, std::max(peak(i, (step * 3) % n, width),
                                               peak(i, (step * 5 + n / 2) % n, width)));
        case 61: return ((i + step) & 3) == 0 ? hue(mixBits(tick + i / 3)) : black;
        case 62: return blend(scaleColor(c, peak(i, scan, width)),
                              scaleColor(rainbow, peak(i, n - 1 - scan, width)), 128);
        case 64: {
            unsigned glow = 0;
            for (unsigned dot = 0; dot < 5; ++dot) {
                unsigned center = triangle(phase * (dot + 1) + dot * 31) * (n - 1) / 255;
                glow = std::max(glow, peak(i, center, width));
            }
            return scaleColor(rainbow, glow);
        }
        case 65: return blend(c, rainbow, x);
        case 68: return scaleColor(rainbow, 40 + smooth(triangle(phase + x)) * 215 / 255);
        case 74: return scaleColor(hue(mixBits(seed + i)), smooth(triangle(phase + randomByte(seed + i))));
        case 76: return scaleColor(c, peak(i, step % n, width * 2));
        case 78: return (i & 1) == (cycle & 1) ? Color{255, 0, 0, 0} : black;
        case 79: return scaleColor(c, peak(distance(i, mixBits(tick) % n), phase * n / 256, width));
        case 85: return (x + phase / 3) % 64 < 24 ? c : black;
        case 86: return scaleColor(c, triangle((x + phase / 3) * 4));
        case 87: return blend(rainbow, white, mixBits(seed + t / 70) % n == i ? 255 : 0);
        case 88: {
            const unsigned shimmer = randomByte(seed + t / 37) / 3;
            return scaleColor(blend(c, {255, 110, 22, 0}, 100), 170 + shimmer);
        }
        case 91: {
            const unsigned height = triangle(phase);
            const unsigned ball = height * (510 - height) * (n - 1) / 65025;
            return scaleColor(c, peak(i, ball, width));
        }
        case 92: return scaleColor(c, peak(i, scan, width));
        case 93: return scaleColor(c, std::max(peak(i, scan, width), peak(i, n - 1 - scan, width)));
        case 94: return scaleColor(rainbow, peak(i, scan, width));
        case 97: return hue((triangle(x * 2 + phase) + triangle(x * 3 - phase)) * 3);
        case 100: return scaleColor(c, std::max(peak(phase, 20, 19), peak(phase, 59, 15)));
        case 103: return mixBits(seed + t / 80) % n == i ? white : c;
        case 104: return blend({80, 0, 0, 0}, {255, 205, 132, 0}, smooth(triangle(phase)));
        case 108: return scaleColor(c, smooth(triangle(x * 2 + phase)));
        case 110: return hue(x * 6 + triangle(phase + x) * 4);
        case 113: return hue(x * 6 + triangle(phase) * 5);
        case 116: return scaleColor(hue(mixBits(seed + t / 140 + i / width)), 40 + randomByte(seed + t / 60) / 2);
        case 117: return blend(hue(mixBits(tick + i * 73)), hue(mixBits(tick + 7919u + i * 73)), phase);
        case 38: return scaleColor(hue(510 + triangle(x * 2 + phase) * 2), smooth(triangle(x - phase)));
        case 42: return scaleColor(hue(mixBits(tick)), peak(distance(i, mixBits(tick) % n), phase * n / 512, width) * (255 - phase) / 255);
        case 44: return ((i + n - (step / 2) % n) % n < 1u + mixBits(tick) % width) ? hue(mixBits(tick)) : black;
        case 48: return scaleColor(rainbow, std::max(peak(i, triangle(phase) * (n - 1) / 255, width / 2),
                                               peak(i, triangle(phase + 85) * (n - 1) / 255, width / 2)));
        case 58: return (distance(i, scan / 2) < 2 || distance(i, (n + scan) / 2) < 2) && phase < 235 ? c : black;
        case 60: return scaleColor(c, std::max(peak(i, scan, width), peak(i, n - 1 - scan, width)));
        case 63: return scaleColor(hue(x * 8 + phase * 7 + triangle(x * 3 - phase) * 2), 80 + triangle(x + phase * 3) * 175 / 255);
        case 66: {
            const unsigned heat = (255 - x) * (160 + randomByte(seed + i * 5 + t / 90) * 95 / 255) / 255;
            return heat < 128 ? Color{uint8_t(heat * 2), uint8_t(heat / 4), 0, 0} :
                   Color{255, uint8_t((heat - 128) * 2), uint8_t(std::max(0, int(heat) - 200) * 4), 0};
        }
        case 67: return scaleColor(hue(x * 4 + triangle(phase + x) * 5), 64 + triangle(x * 3 + phase) * 191 / 255);
        case 69: return blend(c, rainbow, smooth(triangle(x + phase + randomByte(seed + i / width))));
        case 70: return hue(smooth(triangle(x * 2 + phase)) * 6 + randomByte(seed + i / width));
        case 71: return scaleColor(rainbow, smooth(triangle(x * 2 - phase + triangle(x + phase))));
        case 72: return hue((triangle(x + phase) + triangle(x * 3 + phase * 2)) * 3);
        case 73: return blend(c, hue(randomByte(seed + i / width) * 6 + phase), smooth(triangle(x * 3 - phase)));
        case 75: return scaleColor(blend({8, 24, 108, 0}, {24, 224, 179, 0}, triangle(x + phase)), 90 + triangle(x * 3 - phase) * 165 / 255);
        case 80: return scaleColor(hue(mixBits(seed + i)), smooth(triangle(phase + randomByte(seed + i * 97))));
        case 81: return scaleColor(hue(mixBits(seed + i)), 255 - smooth(triangle((phase + randomByte(seed + i * 97)) / 2)));
        case 82: return (distance(i, mixBits(tick) % n) < 2 || distance(i, (mixBits(tick) % n + 4) % n) < 2) ?
                   scaleColor({255, 65, 0, 0}, 255 - phase) : black;
        case 83: return ((i / width) & 1) ? c : black;
        case 84: return (i / width) % 3 == 0 ? c : hue((i / width) % 3 * 512);
        case 89: return scaleColor(hue(mixBits(tick)), peak(distance(i, mixBits(tick + 23) % n), triangle(phase) * n / 512, width));
        case 90: return scaleColor(hue(mixBits(tick + i / width)), peak(distance(i, n / 2), phase * n / 512, width) * (255 - phase) / 255);
        case 95: return phase < 92 ? sparks(i, n, tick + phase / 22, std::max(1u, n / 32), rainbow) : black;
        case 96: return scaleColor(c, peak(i, phase * phase * (n - 1) / 65025, width));
        case 98: return x < triangle(phase) ? c : black;
        case 99: return scaleColor(rainbow, peak(distance(i, mixBits(tick) % n), phase * n / 256, width));
        case 101: return scaleColor(blend({0, 15, 70, 0}, {46, 224, 170, 0}, triangle(x * 2 + phase)),
                              55 + triangle(x * 3 - 2 * phase) * 200 / 255);
        case 102: return scaleColor(blend(c, {255, 100, 8, 0}, 125), 172 + randomByte(seed + i * 521 + t / 55) / 4);
        case 105: return scaleColor(c, smooth(triangle(x * 4 + phase + triangle(x - phase))));
        case 106: return scaleColor(hue(mixBits(seed + i)), std::max(0, 255 - 2 * int((phase + randomByte(seed + i)) & 255)));
        case 107: return blend(hue(mixBits(tick)), hue(mixBits(tick + 7919u)), smooth(triangle(x * 2 + phase)));
        case 109: return scaleColor(rainbow, smooth(triangle(x * 4 + phase + randomByte(seed + i / width))));
        case 111: return scaleColor(rainbow, std::max(peak(i, (step * 4) % n, width / 2),
                                               peak(i, (step * 7 + n / 3) % n, width / 2)));
        case 112: return scaleColor(c, 255 - std::max(peak(i, scan, width), peak(i, n - 1 - scan, width)));
        case 115: return blend(hue(x * 6 + t), hue(768 + t * 2), smooth(triangle(x + phase)));
        default: return c;
    }
}
