// EPINOX SHUTTER FX - presets de fabrica (Fase 1: modo GATE, 16 passos). Sem JUCE.
// Cada passo: 0 = desligado; > 0 = ligado com esse nivel.
#pragma once

#include <array>

#include "Core.h"

namespace epinox::shutter::core {

struct FactoryPreset {
    const char* name;
    const char* category;
    int rate;          // indice em kRateNames
    Shape shape;
    float amount;      // 0..100 (%)
    float smooth;      // 0..100 (%)
    float mix;         // 0..100 (%)
    std::array<float, kSteps> steps;
};

inline constexpr int kNumFactoryPresets = 10;

inline constexpr std::array<FactoryPreset, kNumFactoryPresets> kFactoryPresets{{
    {"Techno Shutter", "Techno", 4, Shape::Square, 100.0f, 6.0f, 100.0f,
     {1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 0, 1}},
    {"Melodic Gate", "Melodic Techno", 4, Shape::Bell, 85.0f, 25.0f, 100.0f,
     {1, 0.6f, 0, 0.8f, 1, 0, 0.7f, 0.5f, 1, 0.6f, 0, 0.9f, 1, 0, 0.5f, 0}},
    {"Rhythmic Flow", "Progressive", 3, Shape::RampDown, 80.0f, 15.0f, 100.0f,
     {1, 0.8f, 0.6f, 0.9f, 1, 0.7f, 0.5f, 0.8f, 1, 0.8f, 0.6f, 0.9f, 1, 0.7f, 0.5f, 0.8f}},
    {"Space Cut", "Ambient / Break", 2, Shape::ExpDecay, 100.0f, 20.0f, 80.0f,
     {1, 0, 0, 0, 0.8f, 0, 0, 0, 1, 0, 0, 0, 0.6f, 0, 0, 0.4f}},
    {"Minimal Pulse", "Minimal", 4, Shape::Square, 70.0f, 12.0f, 100.0f,
     {1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0}},
    {"Progressive Motion", "Progressive House", 4, Shape::RampUp, 75.0f, 18.0f, 100.0f,
     {0.5f, 0.7f, 1, 0.6f, 0.5f, 0.7f, 1, 0.6f, 0.5f, 0.7f, 1, 0.6f, 0.6f, 0.8f, 1, 0.4f}},
    {"Dark Groove", "Dark Techno", 4, Shape::ExpDecay, 100.0f, 10.0f, 100.0f,
     {1, 0, 0.6f, 0, 0, 1, 0, 0.5f, 1, 0, 0.6f, 0, 0, 1, 0.4f, 0.7f}},
    {"Industrial Sequence", "Industrial", 4, Shape::Square, 100.0f, 3.0f, 100.0f,
     {1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1}},
    {"Broken Rhythm", "Breaks", 4, Shape::RampDown, 100.0f, 8.0f, 100.0f,
     {1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 0, 1}},
    {"Deep Stutter", "Stutter / Gate", 5, Shape::Square, 90.0f, 5.0f, 100.0f,
     {1, 0, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 1, 1}},
}};

inline Pattern presetPattern(const FactoryPreset& fp) noexcept {
    Pattern p{};
    for (int i = 0; i < kSteps; ++i) {
        const float v = fp.steps[static_cast<std::size_t>(i)];
        p[static_cast<std::size_t>(i)] = {v > 0.0f, v > 0.0f ? v : 1.0f};
    }
    return p;
}

inline Params presetParams(const FactoryPreset& fp) noexcept {
    return {fp.amount / 100.0f, fp.smooth / 100.0f, fp.mix / 100.0f, fp.rate, fp.shape};
}

}  // namespace epinox::shutter::core
