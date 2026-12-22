#include "Pixels.h"
#include "Effects.h"

#include <OctoWS2811.h>
#include <algorithm>
#include <cstring>

namespace {
constexpr uint8_t pins[] = {2, 3, 4, 5};
constexpr uint32_t renderIntervalMs = 20;
constexpr uint32_t targetFlashMs = 100;
constexpr unsigned maxStride = (maxPixels * 4 + 2) / 3 * 3;
DMAMEM __attribute__((aligned(32))) uint8_t displayBytes[outputCount * maxStride];
alignas(32) uint8_t drawBytes[outputCount * maxStride];
OctoWS2811 strips(0, displayBytes, drawBytes, WS2811_RGB | WS2811_800kHz, outputCount, pins);
}

void Pixels::begin(const Settings& settings) {
    unsigned laneBytes = 0;
    for (unsigned i = 0; i < outputCount; ++i) {
        const Output& output = settings.outputs[i];
        laneBytes = std::max(laneBytes, output.count * (pixelSlots(output) - 1));
        states_[i].seed = 0x86c5a321u + i * 0x4751b93u + micros();
    }
    if (!laneBytes) return;
    // OctoWS2811 transfers identical byte counts on all lanes. Writing its
    // drawing buffer in wire order lets RGB and RGBW share one DMA transfer.
    const unsigned triplets = (laneBytes + 2) / 3;
    stride_ = triplets * 3;
    transferMs_ = (stride_ * 10 + 1300) / 1000;
    strips.begin(triplets, displayBytes, drawBytes, WS2811_RGB | WS2811_800kHz,
                 outputCount, pins);
    strips.show();
}

void Pixels::update(const Settings& settings, const SacnReceiver& receiver,
                    uint32_t now, bool changed) {
    pending_ |= changed;
    const uint32_t sinceFrame = now - lastFrame_;
    if (!stride_ || sinceFrame < transferMs_ || strips.busy()) return;

    const uint32_t regularFrameMs = std::max(renderIntervalMs, transferMs_);
    const bool regularFrameDue = sinceFrame >= regularFrameMs;
    bool render = pending_ && regularFrameDue;
    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const Output& output = settings.outputs[lane];
        if (!output.count) continue;
        State& state = states_[lane];
        const unsigned control = controlsOffset(output);
        const uint8_t strobe = receiver.slot(output.universe, control);
        const bool strobeChanged = state.strobe != strobe;
        if (strobeChanged) {
            state.strobe = strobe;
            state.strobeTime = now;
        }

        bool on = true;
        if (strobe > 10 && strobe < 255) {
            const unsigned adjusted = strobe <= 128 ? strobe - 11 : strobe - 129;
            const unsigned range = strobe <= 128 ? 117 : 125;
            const uint32_t period = std::max<uint32_t>(2 * regularFrameMs, 2000 - adjusted * 1950 / range);
            // Shorten the flash at high rates, but give each state time to latch.
            const uint32_t pulse = std::max(transferMs_, std::min(targetFlashMs, period / 3));
            const uint32_t time = now - state.strobeTime;
            const uint32_t phase = time % period;
            state.strobeTime += time - phase;
            on = phase < pulse;
            if (on && strobe > 128 && (strobeChanged || !state.strobeOn)) {
                state.randomPixel = random(output.count);
            }
        }
        render |= strobeChanged || on != state.strobeOn;
        state.strobeOn = on;

        if (regularFrameDue) {
            const uint8_t effect = effectForDmx(receiver.slot(output.universe, control + 1)).id;
            render |= strobe == 255 || (effect && receiver.slot(output.universe, control + 2));
        }
    }
    if (!render) return;

    const uint32_t elapsed = std::min<uint32_t>(sinceFrame, 100);
    lastFrame_ = now;
    pending_ = false;

    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const Output& output = settings.outputs[lane];
        if (!output.count) continue;
        State& state = states_[lane];
        const unsigned control = controlsOffset(output);
        const uint8_t effect = effectForDmx(receiver.slot(output.universe, control + 1)).id;
        const unsigned speed = receiver.slot(output.universe, control + 2);
        if (state.effect != effect) {
            state.effect = effect;
            state.effectTime = 0;
            state.effectRemainder = 0;
        } else if (speed) {
            const unsigned ticks = state.effectRemainder + elapsed * (16 + speed);
            state.effectTime += ticks / 72;
            state.effectRemainder = ticks % 72;
        }

        if (state.strobe == 255) state.randomPixel = random(output.count);
        const unsigned slots = pixelSlots(output);
        const ColorOrder order = colorOrder(output.order);
        const EffectFrame frame{output.count, state.effectTime, state.seed};
        uint8_t* wire = drawBytes + lane * stride_;
        unsigned address = output.address - 1;
        for (unsigned i = 0; i < output.count; ++i) {
            Color rendered{};
            const unsigned dimmer = receiver.slot(output.universe, address);
            if (dimmer && state.strobeOn && (state.strobe <= 128 || state.randomPixel == i)) {
                const Color color{
                    receiver.slot(output.universe, address + 1),
                    receiver.slot(output.universe, address + 2),
                    receiver.slot(output.universe, address + 3),
                    output.rgbw ? receiver.slot(output.universe, address + 4) : uint8_t(0)
                };
                rendered = scaleColor(effectColor(effect, i, color, frame), dimmer);
            }
            const uint8_t channels[] = {rendered.r, rendered.g, rendered.b, rendered.w};
            for (unsigned component = 0; component < slots - 1; ++component) {
                *wire++ = channels[order.channels[component]];
            }
            address += slots;
        }
    }
    strips.show();
}
