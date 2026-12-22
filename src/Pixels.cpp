#include "Pixels.h"
#include "Effects.h"

#include <Adafruit_NeoPixel.h>
#include <OctoWS2811.h>
#include <algorithm>
#include <cstring>

namespace {
constexpr uint32_t targetFrameRate = 44;
constexpr unsigned maxDirectBytes = 240;
constexpr uint32_t targetFlashMs = 100;
constexpr unsigned maxStride = (maxPixels * 4 + 2) / 3 * 3;
DMAMEM __attribute__((aligned(32))) uint8_t displayBytes[outputCount * maxStride];
alignas(32) uint8_t drawBytes[outputCount * maxStride];
OctoWS2811 strips(0, displayBytes, drawBytes, WS2811_RGB | WS2811_800kHz, outputCount, outputPins);
Adafruit_NeoPixel directOutputs[outputCount];

void prioritizeLedDma() {
    // OctoWS2811 uses the T0H trigger (XBAR1_1) on its refill channel.
    // The channel is allocated dynamically. Its ISR must preempt the Ethernet poll timer.
    constexpr uint32_t refillTrigger = DMAMUX_CHCFG_ENBL | DMAMUX_SOURCE_XBAR1_1;
    for (unsigned irq = IRQ_DMA_CH0; irq <= IRQ_DMA_CH15; ++irq) {
        if ((&DMAMUX_CHCFG0)[irq - IRQ_DMA_CH0] == refillTrigger && NVIC_IS_ENABLED(irq)) {
            NVIC_SET_PRIORITY(irq, 64);
            return;
        }
    }
    Serial.println("OctoWS2811 : interruption DMA introuvable.");
}
}

void Pixels::begin(const Settings& settings) {
    uint8_t activePins[outputCount];
    unsigned activeCount = 0;
    unsigned laneBytes = 0;
    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const uint8_t pin = outputPins[lane];
        pinMode(pin, OUTPUT);
        digitalWrite(pin, LOW);
        const Output& output = settings.outputs[lane];
        if (!output.count) continue;
        packedLane_[lane] = activeCount;
        activePins[activeCount++] = pin;
        wireLengths_[lane] = output.count * (pixelSlots(output) - 1);
        laneBytes = std::max(laneBytes, wireLengths_[lane]);
        states_[lane].seed = 0x86c5a321u + lane * 0x4751b93u + micros();
    }
    if (!activeCount) return;

    // OctoWS2811 uses RGB-sized triplets as the lane stride. Packing raw wire
    // bytes lets the active GPIOs carry any mix of RGB and RGBW in parallel.
    const unsigned triplets = (laneBytes + 2) / 3;
    stride_ = triplets * 3;
    frameBytes_ = stride_ * activeCount;
    const uint32_t transferUs = stride_ * 10 + 300;
    transferMs_ = (transferUs + 999) / 1000;
    const uint32_t targetCycles = (F_CPU_ACTUAL + targetFrameRate - 1) / targetFrameRate;
    frameIntervalCycles_ = std::max<uint32_t>(targetCycles, transferUs * (F_CPU_ACTUAL / 1000000));
    direct_ = laneBytes <= maxDirectBytes;
    if (direct_) {
        for (unsigned lane = 0; lane < outputCount; ++lane) {
            const Output& output = settings.outputs[lane];
            if (!output.count) continue;
            Adafruit_NeoPixel& strip = directOutputs[lane];
            strip.updateType((output.rgbw ? NEO_RGBW : NEO_RGB) | NEO_KHZ800);
            strip.updateLength(output.count);
            if (!strip.getPixels()) {
                Serial.printf("Pas de tampon NeoPixel pour le départ %u.\n", lane + 1);
                continue;
            }
            strip.setPin(outputPins[lane]);
            strip.begin();
            strip.show();
            directActive_ |= 1u << lane;
        }
        Serial.println("Sorties LED : NeoPixel indépendant.");
    } else {
        strips.begin(triplets, displayBytes, drawBytes, WS2811_RGB | WS2811_800kHz,
                     activeCount, activePins);
        prioritizeLedDma();
        strips.show();
        Serial.println("Sorties LED : OctoWS2811 DMA.");
    }
    // The DWT keeps counting while NeoPixel masks the SysTick interrupt.
    nextRefreshCycles_ = ARM_DWT_CYCCNT + frameIntervalCycles_;
    lastRenderMs_ = millis();
}

void Pixels::sendDirectOutput() {
    // Return to the application between strips so Ethernet can be serviced.
    for (unsigned i = 0; i < outputCount; ++i) {
        const unsigned lane = (nextDirectLane_ + i) % outputCount;
        const unsigned bit = 1u << lane;
        if (!(directPending_ & bit)) continue;
        Adafruit_NeoPixel& strip = directOutputs[lane];
        if (!strip.canShow()) continue;
        std::memcpy(strip.getPixels(), drawBytes + packedLane_[lane] * stride_, wireLengths_[lane]);
        strip.show();
        directPending_ &= ~bit;
        nextDirectLane_ = (lane + 1) % outputCount;
        return;
    }
}

void Pixels::update(const Settings& settings, const SacnReceiver& receiver,
                    uint32_t now, bool changed) {
    pending_ |= changed;
    if (directPending_) {
        sendDirectOutput();
        return;
    }
    if (!stride_ || (!direct_ && strips.busy())) return;

    const uint32_t nowCycles = ARM_DWT_CYCCNT;
    const bool refreshDue = int32_t(nowCycles - nextRefreshCycles_) >= 0;
    const uint32_t minStrobePeriodMs = 2 * std::max<uint32_t>(20, transferMs_);
    bool strobeTransition = false;
    bool animated = false;
    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const Output& output = settings.outputs[lane];
        if (!output.count) continue;
        State& state = states_[lane];
        const unsigned control = controlsOffset(output);
        const uint8_t strobe = receiver.slot(lane, control);
        const bool strobeChanged = state.strobe != strobe;
        if (strobeChanged) {
            state.strobe = strobe;
            state.strobeTime = now;
        }

        bool on = true;
        if (strobe > 10 && strobe < 255) {
            const unsigned adjusted = strobe <= 128 ? strobe - 11 : strobe - 129;
            const unsigned range = strobe <= 128 ? 117 : 125;
            const uint32_t period = std::max<uint32_t>(minStrobePeriodMs, 2000 - adjusted * 1950 / range);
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
        strobeTransition |= strobeChanged || on != state.strobeOn;
        state.strobeOn = on;

        if (refreshDue) {
            const uint8_t effect = effectForDmx(receiver.slot(lane, control + 1)).id;
            animated |= strobe == 255 || (effect && receiver.slot(lane, control + 2));
        }
    }
    if (!refreshDue && !strobeTransition) return;

    if (pending_ || animated || strobeTransition) {
        render(settings, receiver, std::min<uint32_t>(now - lastRenderMs_, 100));
        lastRenderMs_ = now;
        pending_ = false;
    }
    if (refreshDue) {
        // Keep the cadence on schedule and skip deadlines already missed.
        nextRefreshCycles_ += ((nowCycles - nextRefreshCycles_) / frameIntervalCycles_ + 1) * frameIntervalCycles_;
    }

    if (direct_) {
        if (refreshDue) {
            directPending_ = directActive_;
        } else {
            for (unsigned lane = 0; lane < outputCount; ++lane) {
                const uint8_t* sent = directOutputs[lane].getPixels();
                if (sent && std::memcmp(drawBytes + packedLane_[lane] * stride_, sent, wireLengths_[lane]) != 0) {
                    directPending_ |= 1u << lane;
                }
            }
        }
        if (directPending_) sendDirectOutput();
    } else if (refreshDue || std::memcmp(drawBytes, displayBytes, frameBytes_) != 0) {
        strips.show();
    }
}

void Pixels::render(const Settings& settings, const SacnReceiver& receiver, uint32_t elapsed) {
    for (unsigned lane = 0; lane < outputCount; ++lane) {
        const Output& output = settings.outputs[lane];
        if (!output.count) continue;
        State& state = states_[lane];
        const unsigned control = controlsOffset(output);
        const uint8_t effect = effectForDmx(receiver.slot(lane, control + 1)).id;
        const unsigned speed = receiver.slot(lane, control + 2);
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
        uint8_t* wire = drawBytes + packedLane_[lane] * stride_;
        unsigned address = output.address - 1;
        for (unsigned i = 0; i < output.count; ++i) {
            Color rendered{};
            const unsigned dimmer = receiver.slot(lane, address);
            if (dimmer && state.strobeOn && (state.strobe <= 128 || state.randomPixel == i)) {
                const Color color{
                    receiver.slot(lane, address + 1),
                    receiver.slot(lane, address + 2),
                    receiver.slot(lane, address + 3),
                    output.rgbw ? receiver.slot(lane, address + 4) : uint8_t(0)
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
}
