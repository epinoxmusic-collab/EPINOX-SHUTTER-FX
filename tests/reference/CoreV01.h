// REFERENCIA CONGELADA da v0.1.0 (usada so nos testes de compatibilidade). EPINOX SHUTTER FX - nucleo DSP (C++20 padrao, sem JUCE, sem alocacao, sem trava).
// Usado pelo plugin (thread de audio) e pelos testes. Tudo aqui e determinista: mesma entrada => mesma saida.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace epinox::shutter::v01 {

inline constexpr int kSteps = 16;  // Fase 1: 16 passos (32 fica para a Fase 2)

// ---------------------------------------------------------------- RATE: duracao de um passo, em batidas (1 batida = 1/4)
inline constexpr int kNumRates = 10;
inline constexpr std::array<const char*, kNumRates> kRateNames{"1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                                               "1/4T", "1/8T", "1/16T", "1/32T"};
inline constexpr std::array<double, kNumRates> kRateBeats{4.0, 2.0, 1.0, 0.5, 0.25, 0.125,
                                                          2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.0 / 12.0};
inline constexpr int kDefaultRate = 4;  // 1/16

inline double rateBeats(int rateIndex) noexcept { return kRateBeats[static_cast<std::size_t>(std::clamp(rateIndex, 0, kNumRates - 1))]; }

// ---------------------------------------------------------------- SHAPE: forma do ganho dentro de cada passo ligado
enum class Shape : int { Square = 0, RampDown, RampUp, Bell, ExpDecay };
inline constexpr int kNumShapes = 5;
inline constexpr std::array<const char*, kNumShapes> kShapeNames{"Square", "Ramp Down", "Ramp Up", "Bell", "Exp Decay"};

// phase em [0, 1): posicao dentro do passo. Retorna ganho em [0, 1].
inline float shapeGain(Shape s, double phase) noexcept {
    const double t = std::clamp(phase, 0.0, 1.0);
    switch (s) {
        case Shape::Square: return 1.0f;
        case Shape::RampDown: return static_cast<float>(1.0 - t);
        case Shape::RampUp: return static_cast<float>(t);
        case Shape::Bell: return static_cast<float>(std::sin(3.14159265358979323846 * t));
        case Shape::ExpDecay: return static_cast<float>(std::exp(-5.0 * t));
    }
    return 1.0f;
}

// ---------------------------------------------------------------- padrao de passos
struct Step {
    bool on = true;
    float level = 1.0f;  // 0..1
};
using Pattern = std::array<Step, kSteps>;

inline Pattern defaultPattern() noexcept {  // gate classico em 1/16: passos pares ligados
    Pattern p{};
    for (int i = 0; i < kSteps; ++i) p[static_cast<std::size_t>(i)] = {i % 2 == 0, 1.0f};
    return p;
}

struct StepPos {
    int step = 0;
    double phase = 0.0;  // [0, 1)
};

// Posicao no ciclo de passos para uma posicao de timeline (ppq, em batidas). Aceita ppq negativo (contagem do Ableton).
inline StepPos locate(double ppq, double stepBeats, int steps) noexcept {
    const double cycle = stepBeats * static_cast<double>(steps);
    double p = std::fmod(ppq, cycle);
    if (p < 0.0) p += cycle;
    const double x = p / stepBeats;
    int idx = static_cast<int>(std::floor(x));
    double ph = x - static_cast<double>(idx);
    if (idx >= steps) { idx = steps - 1; ph = 0.999999; }
    if (idx < 0) { idx = 0; ph = 0.0; }
    return {idx, std::clamp(ph, 0.0, 0.999999)};
}

// ---------------------------------------------------------------- relogio: posicao exata por amostra
// No inicio de cada bloco recebe o transporte do host. Dentro do bloco avanca amostra por amostra com o BPM.
// Com o transporte parado (ou sem posicao do host) segue sozinho a partir de onde estava ("continua cortando").
class Clock {
public:
    void prepare(double sampleRate) noexcept {
        sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
        freePpq_ = 0.0;
        start_ = 0.0;
    }
    void beginBlock(bool playing, bool hasPpq, double hostPpq, bool hasBpm, double bpm) noexcept {
        if (hasBpm && std::isfinite(bpm) && bpm >= 20.0 && bpm <= 999.0) bpm_ = bpm;
        inc_ = bpm_ / 60.0 / sr_;
        start_ = (playing && hasPpq && std::isfinite(hostPpq)) ? hostPpq : freePpq_;
    }
    double ppqAt(int sampleInBlock) const noexcept { return start_ + static_cast<double>(sampleInBlock) * inc_; }
    void endBlock(int numSamples) noexcept { freePpq_ = ppqAt(numSamples); }
    double bpm() const noexcept { return bpm_; }

private:
    double sr_ = 48000.0, bpm_ = 120.0, inc_ = 0.0, start_ = 0.0, freePpq_ = 0.0;
};

// ---------------------------------------------------------------- rampa linear para AMOUNT e MIX (sem "zipper")
class Ramp {
public:
    void reset(float v) noexcept { value_ = target_ = v; left_ = 0; }
    void setTarget(float t, int rampSamples) noexcept {
        if (!(std::abs(t - target_) > 0.0f)) return;  // mesmo alvo: nada a fazer
        target_ = t;
        left_ = std::max(1, rampSamples);
        step_ = (target_ - value_) / static_cast<float>(left_);
    }
    float next() noexcept {
        if (left_ > 0) {
            if (--left_ == 0) value_ = target_;  // termina exatamente no alvo (MIX 0 = som original, sem resto)
            else value_ += step_;
        }
        return value_;
    }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 0.0f;
    int left_ = 0;
};

struct Params {
    float amount = 1.0f;  // 0..1  profundidade do corte
    float smooth = 0.12f; // 0..1  suavizacao das transicoes
    float mix = 1.0f;     // 0..1  dry/wet
    int rate = kDefaultRate;
    Shape shape = Shape::Square;
};

struct Transport {
    bool playing = false;
    bool hasPpq = false;
    double ppq = 0.0;
    bool hasBpm = false;
    double bpm = 120.0;
};

// Tempo da suavizacao: 0.5 ms (minimo anti-clique, sempre ligado) ate 40 ms.
inline double smoothTimeMs(float smooth01) noexcept {
    const double s = std::clamp(static_cast<double>(smooth01), 0.0, 1.0);
    return 0.5 + s * s * 39.5;
}

// ---------------------------------------------------------------- motor do modo GATE
// saida = entrada * (1 - mix * amount * (1 - g)), onde g e o ganho do passo (nivel * SHAPE) suavizado.
// MIX 0 ou AMOUNT 0 => ganho exatamente 1 (som original).
class GateEngine {
public:
    void prepare(double sampleRate) noexcept {
        sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
        clock_.prepare(sr_);
        g_ = 1.0f;
        lastSmooth_ = -1.0f;
        primed_ = false;
        lastStep_ = 0;
    }

    // L/R podem ser iguais (mono) ou R nulo. Retorna o passo tocando na ultima amostra do bloco.
    int process(float* L, float* R, int numSamples, const Pattern& pat, const Params& p, const Transport& t) noexcept {
        if (numSamples <= 0) return lastStep_;
        clock_.beginBlock(t.playing, t.hasPpq, t.ppq, t.hasBpm, t.bpm);

        const float amount = std::clamp(p.amount, 0.0f, 1.0f);
        const float mix = std::clamp(p.mix, 0.0f, 1.0f);
        const int ramp = static_cast<int>(sr_ * 0.02);  // 20 ms
        if (!primed_) {
            amount_.reset(amount);
            mix_.reset(mix);
            primed_ = true;
        } else {
            amount_.setTarget(amount, ramp);
            mix_.setTarget(mix, ramp);
        }
        if (std::abs(p.smooth - lastSmooth_) > 0.0f) {
            lastSmooth_ = p.smooth;
            coeff_ = static_cast<float>(std::exp(-1000.0 / (smoothTimeMs(p.smooth) * sr_)));
        }

        const double stepBeats = rateBeats(p.rate);
        StepPos pos{};
        for (int n = 0; n < numSamples; ++n) {
            pos = locate(clock_.ppqAt(n), stepBeats, kSteps);
            const Step& st = pat[static_cast<std::size_t>(pos.step)];
            const float target = st.on ? std::clamp(st.level, 0.0f, 1.0f) * shapeGain(p.shape, pos.phase) : 0.0f;
            g_ = target + coeff_ * (g_ - target);
            const float depth = mix_.next() * amount_.next();
            const float gain = 1.0f - depth * (1.0f - g_);
            L[n] *= gain;
            if (R != nullptr && R != L) R[n] *= gain;
        }
        clock_.endBlock(numSamples);
        lastStep_ = pos.step;
        return lastStep_;
    }

    float currentGain() const noexcept { return g_; }

private:
    double sr_ = 48000.0;
    Clock clock_;
    Ramp amount_, mix_;
    float g_ = 1.0f, coeff_ = 0.0f, lastSmooth_ = -1.0f;
    bool primed_ = false;
    int lastStep_ = 0;
};

}  // namespace epinox::shutter::v01
