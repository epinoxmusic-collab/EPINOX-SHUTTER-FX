// EPINOX SHUTTER FX - nucleo DSP (C++20 padrao, sem JUCE). Usado pelo plugin (thread de audio) e pelos testes.
// Regras: deterministico (mesma entrada => mesma saida, qualquer divisao em blocos), sem alocacao e sem trava em
// process(); a unica alocacao e o buffer do STUTTER, feito em prepare().
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace epinox::shutter::core {

inline constexpr int kMaxSteps = 32;
inline constexpr int kSteps = 16;  // comprimento padrao (v0.1)

// ---------------------------------------------------------------- RATE: duracao de um passo, em batidas (1 batida = 1/4)
inline constexpr int kNumRates = 10;
inline constexpr std::array<const char*, kNumRates> kRateNames{"1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                                               "1/4T", "1/8T", "1/16T", "1/32T"};
inline constexpr std::array<double, kNumRates> kRateBeats{4.0, 2.0, 1.0, 0.5, 0.25, 0.125,
                                                          2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.0 / 12.0};
inline constexpr int kDefaultRate = 4;  // 1/16

inline double rateBeats(int rateIndex) noexcept { return kRateBeats[static_cast<std::size_t>(std::clamp(rateIndex, 0, kNumRates - 1))]; }

// ---------------------------------------------------------------- MODOS
enum class Mode : int { Gate = 0, Stutter, Rhythm, Sequencer };
inline constexpr int kNumModes = 4;
inline constexpr std::array<const char*, kNumModes> kModeNames{"Gate", "Stutter", "Rhythm", "Sequencer"};

// ---------------------------------------------------------------- TRIGGER: o que posiciona o padrao
enum class Trigger : int { Sync = 0, Audio, Midi };
inline constexpr int kNumTriggers = 3;
inline constexpr std::array<const char*, kNumTriggers> kTriggerNames{"Sync", "Audio", "MIDI"};

// ---------------------------------------------------------------- SHAPE: forma do ganho dentro de cada passo/pulso
enum class Shape : int { Square = 0, RampDown, RampUp, Bell, ExpDecay, Triangle, SoftSquare, Swell };
inline constexpr int kNumShapes = 8;
inline constexpr std::array<const char*, kNumShapes> kShapeNames{"Square", "Ramp Down", "Ramp Up", "Bell",
                                                                 "Exp Decay", "Triangle", "Soft Square", "Swell"};

// phase em [0, 1): posicao dentro do passo. Retorna ganho em [0, 1].
inline float shapeGain(Shape s, double phase) noexcept {
    const double t = std::clamp(phase, 0.0, 1.0);
    constexpr double pi = 3.14159265358979323846;
    switch (s) {
        case Shape::Square: return 1.0f;
        case Shape::RampDown: return static_cast<float>(1.0 - t);
        case Shape::RampUp: return static_cast<float>(t);
        case Shape::Bell: return static_cast<float>(std::sin(pi * t));
        case Shape::ExpDecay: return static_cast<float>(std::exp(-5.0 * t));
        case Shape::Triangle: return static_cast<float>(1.0 - std::abs(2.0 * t - 1.0));
        case Shape::SoftSquare: {  // abre e fecha em 12% do passo com curva suave (trapezio arredondado)
            const double e = 0.12;
            double g = 1.0;
            if (t < e) g = 0.5 - 0.5 * std::cos(pi * t / e);
            else if (t > 1.0 - e) g = 0.5 - 0.5 * std::cos(pi * (1.0 - t) / e);
            return static_cast<float>(g);
        }
        case Shape::Swell: return static_cast<float>(t * t);
    }
    return 1.0f;
}

// Curva de transicao do modo RHYTHM (0 = fica no nivel do passo, 1 = chega no nivel do proximo).
inline float rhythmEase(Shape s, double phase) noexcept {
    const double t = std::clamp(phase, 0.0, 1.0);
    constexpr double pi = 3.14159265358979323846;
    switch (s) {
        case Shape::Square: return 0.0f;  // degraus: cada passo segura o proprio nivel
        case Shape::RampDown:
        case Shape::RampUp:
        case Shape::Triangle: return static_cast<float>(t);
        case Shape::Bell: return static_cast<float>(0.5 - 0.5 * std::cos(pi * t));
        case Shape::ExpDecay: return static_cast<float>((1.0 - std::exp(-5.0 * t)) / (1.0 - std::exp(-5.0)));
        case Shape::SoftSquare: return static_cast<float>(t < 0.88 ? 0.0 : 0.5 - 0.5 * std::cos(pi * (t - 0.88) / 0.12));
        case Shape::Swell: return static_cast<float>(t * t);
    }
    return 0.0f;
}

// ---------------------------------------------------------------- passo e padrao
struct Step {
    bool on = true;
    float level = 1.0f;   // 0..1    todos os modos
    float gate = 1.0f;    // 0.05..1 fracao do pulso que fica aberta (SEQUENCER)
    int repeat = 1;       // 1..8    pulsos por passo (SEQUENCER) / repeticoes (STUTTER, minimo 2)
    float chance = 1.0f;  // 0..1    probabilidade do passo tocar em cada volta (todos os modos)
};
using Pattern = std::array<Step, kMaxSteps>;

inline constexpr int kMaxRepeat = 8;
inline int stutterRepeats(int repeat) noexcept { return std::clamp(repeat, 2, kMaxRepeat); }

inline Pattern defaultPattern() noexcept {  // gate classico em 1/16: passos pares ligados
    Pattern p{};
    for (int i = 0; i < kMaxSteps; ++i) p[static_cast<std::size_t>(i)].on = (i % 2 == 0);
    return p;
}

struct StepPos {
    int step = 0;
    double phase = 0.0;      // [0, 1) dentro do passo
    double stepBeats = 0.25; // duracao deste passo (com swing os passos pares e impares tem duracoes diferentes)
    std::int64_t cycle = 0;  // numero da volta do padrao (para a chance)
};

// Posicao no padrao para uma posicao de timeline (ppq, em batidas). Aceita ppq negativo (contagem do Ableton).
// swing 0..1: o passo par de cada par fica com 50% (reto) ate 75% (shuffle forte) do tempo do par.
inline StepPos locate(double ppq, double stepBeats, int steps, float swing = 0.0f) noexcept {
    steps = std::clamp(steps, 1, kMaxSteps);
    const double cycleBeats = stepBeats * static_cast<double>(steps);
    double p = std::fmod(ppq, cycleBeats);  // mesma conta da v0.1 (compatibilidade bit a bit)
    if (p < 0.0) p += cycleBeats;
    StepPos r;
    r.cycle = static_cast<std::int64_t>(std::floor((ppq - p) / cycleBeats + 0.5));
    r.stepBeats = stepBeats;
    const double x = p / stepBeats;  // [0, steps]
    if (!(swing > 0.0f)) {           // caminho reto (identico a v0.1)
        int idx = static_cast<int>(std::floor(x));
        double ph = x - static_cast<double>(idx);
        if (idx >= steps) { idx = steps - 1; ph = 0.999999; }
        if (idx < 0) { idx = 0; ph = 0.0; }
        r.step = idx;
        r.phase = std::clamp(ph, 0.0, 0.999999);
        return r;
    }
    const double split = 0.5 + 0.25 * std::clamp(static_cast<double>(swing), 0.0, 1.0);
    const int pair = std::clamp(static_cast<int>(std::floor(x / 2.0)), 0, (steps - 1) / 2);
    const int first = 2 * pair;
    if (first + 1 >= steps) {  // ultimo passo sozinho (comprimento impar): sem swing
        r.step = std::clamp(first, 0, steps - 1);
        r.phase = std::clamp(x - static_cast<double>(first), 0.0, 0.999999);
        return r;
    }
    const double u = std::clamp((x - static_cast<double>(first)) / 2.0, 0.0, 0.9999999);  // [0, 1) dentro do par
    if (u < split) {
        r.step = first;
        r.phase = u / split;
        r.stepBeats = stepBeats * 2.0 * split;
    } else {
        r.step = first + 1;
        r.phase = (u - split) / (1.0 - split);
        r.stepBeats = stepBeats * 2.0 * (1.0 - split);
    }
    r.phase = std::clamp(r.phase, 0.0, 0.999999);
    return r;
}

// Sorteio deterministico da chance: mesmo passo + mesma volta => mesmo resultado (render/bounce iguais).
inline float hash01(std::int64_t cycle, int step) noexcept {
    std::uint64_t z = static_cast<std::uint64_t>(cycle) * 0x9E3779B97F4A7C15ull + static_cast<std::uint64_t>(step) * 0xBF58476D1CE4E5B9ull + 0x5EED5EEDull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return static_cast<float>(static_cast<double>(z >> 11) / 9007199254740992.0);
}
inline bool chancePasses(float chance, std::int64_t cycle, int step) noexcept {
    if (chance >= 1.0f) return true;
    if (!(chance > 0.0f)) return false;
    return hash01(cycle, step) < chance;
}

// ---------------------------------------------------------------- relogio: posicao exata por amostra
// No inicio de cada bloco recebe o transporte do host; dentro do bloco avanca amostra por amostra com o BPM.
// Parado (ou sem posicao do host): segue sozinho a partir de onde estava ("continua cortando").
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
    double beatsPerSample() const noexcept { return inc_; }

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
    float amount = 1.0f;   // 0..1 profundidade
    float smooth = 0.12f;  // 0..1 suavizacao das transicoes
    float mix = 1.0f;      // 0..1 dry/wet
    int rate = kDefaultRate;
    Shape shape = Shape::Square;
    Mode mode = Mode::Gate;
    int length = kSteps;   // 1..32 passos (qualquer comprimento: polirritmia contra o compasso)
    float swing = 0.0f;    // 0..1
    Trigger trigger = Trigger::Sync;
    float sens = 0.5f;     // 0..1 sensibilidade do trigger por audio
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

// Limiar do trigger por audio: sens 0 => -6 dBFS (so picos fortes) ... sens 1 => -48 dBFS.
inline float triggerThreshold(float sens01) noexcept {
    const double db = -6.0 - 42.0 * std::clamp(static_cast<double>(sens01), 0.0, 1.0);
    return static_cast<float>(std::pow(10.0, db / 20.0));
}

// Ganho alvo de um passo nos modos de volume (GATE, RHYTHM, SEQUENCER), antes da suavizacao.
inline float stepTarget(const Pattern& pat, const Params& p, const StepPos& pos, bool pass) noexcept {
    const Step& st = pat[static_cast<std::size_t>(pos.step)];
    const bool open = st.on && pass;
    switch (p.mode) {
        case Mode::Rhythm: {  // volume em movimento: vai do nivel deste passo ao do proximo, sem cortar
            const float here = open ? std::clamp(st.level, 0.0f, 1.0f) : 0.0f;
            const int len = std::clamp(p.length, 1, kMaxSteps);
            const int nx = (pos.step + 1) % len;
            const std::int64_t ncyc = nx == 0 ? pos.cycle + 1 : pos.cycle;
            const Step& ns = pat[static_cast<std::size_t>(nx)];
            const float there = (ns.on && chancePasses(ns.chance, ncyc, nx)) ? std::clamp(ns.level, 0.0f, 1.0f) : 0.0f;
            return here + (there - here) * rhythmEase(p.shape, pos.phase);
        }
        case Mode::Sequencer: {  // cada passo: N pulsos (REPEAT), cada um aberto por GATE do seu tempo
            if (!open) return 0.0f;
            const int reps = std::clamp(st.repeat, 1, kMaxRepeat);
            const double pp = pos.phase * reps;
            const double inPulse = pp - std::floor(pp);
            const double gate = std::clamp(static_cast<double>(st.gate), 0.05, 1.0);
            if (inPulse >= gate) return 0.0f;
            return std::clamp(st.level, 0.0f, 1.0f) * shapeGain(p.shape, inPulse / gate);
        }
        case Mode::Gate:
        case Mode::Stutter:
        default:
            return open ? std::clamp(st.level, 0.0f, 1.0f) * shapeGain(p.shape, pos.phase) : 0.0f;
    }
}

// ---------------------------------------------------------------- motor (os 4 modos)
// Volume (GATE/RHYTHM/SEQUENCER): saida = entrada * (1 - mix*amount*(1 - g)), g = alvo suavizado.
// STUTTER: passos ligados repetem o comeco do passo N vezes (REPEAT, minimo 2); desligados deixam o som passar.
//          saida = vivo + mix*amount*e*(nivel*repeticao - vivo), e suavizado (1 ms) e janelas de 1 ms nas emendas.
// MIX 0 ou AMOUNT 0 => som original, bit a bit, em todos os modos.
class Engine {
public:
    static constexpr double kStutterSeconds = 8.0;

    void prepare(double sampleRate) {
        sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
        clock_.prepare(sr_);
        std::size_t cap = 1;
        while (cap < static_cast<std::size_t>(sr_ * kStutterSeconds)) cap <<= 1;
        bufL_.assign(cap, 0.0f);
        bufR_.assign(cap, 0.0f);
        mask_ = cap - 1;
        w_ = 0;
        g_ = 1.0f;
        e_ = 0.0f;
        lastSmooth_ = -1.0f;
        primed_ = false;
        lastStep_ = 0;
        prevStep_ = -1;
        prevCycle_ = 0;
        trigPpq_ = 0.0;
        env_ = 0.0f;
        armed_ = true;
        sinceTrig_ = 1 << 30;
        stutActive_ = false;
        pass_ = true;
        triggered_ = 0;
        fade_ = std::max(8, static_cast<int>(sr_ * 0.001));
        eCoeff_ = static_cast<float>(std::exp(-1000.0 / (1.0 * sr_)));
        atk_ = static_cast<float>(std::exp(-1000.0 / (0.5 * sr_)));
        rel_ = static_cast<float>(std::exp(-1000.0 / (15.0 * sr_)));
        holdOff_ = static_cast<int>(sr_ * 0.030);
    }

    // L/R: audio (R nulo ou igual a L = mono). detL/detR: sinal do trigger por audio (sidechain); nulo = a propria
    // entrada. midiTrig: amostras do bloco com note-on (trigger MIDI), em ordem crescente.
    // Retorna o passo tocando na ultima amostra do bloco.
    int process(float* L, float* R, int numSamples, const Pattern& pat, const Params& p, const Transport& t,
                const float* detL = nullptr, const float* detR = nullptr, const int* midiTrig = nullptr,
                int numMidiTrig = 0) noexcept {
        if (numSamples <= 0 || bufL_.empty()) return lastStep_;
        if (R == L) R = nullptr;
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
        const int length = std::clamp(p.length, 1, kMaxSteps);
        const float thr = triggerThreshold(p.sens);
        const double bps = clock_.beatsPerSample();
        int mi = 0;

        StepPos pos{};
        for (int n = 0; n < numSamples; ++n) {
            const float inL = L[n];
            const float inR = R != nullptr ? R[n] : inL;

            // ---- trigger: reposiciona o inicio do padrao nesta amostra
            bool retrig = false;
            if (p.trigger == Trigger::Midi) {
                while (midiTrig != nullptr && mi < numMidiTrig && midiTrig[mi] <= n) {
                    if (midiTrig[mi] == n) retrig = true;
                    ++mi;
                }
            } else if (p.trigger == Trigger::Audio) {
                const float dl = detL != nullptr ? detL[n] : inL;
                const float dr = detR != nullptr ? detR[n] : (detL != nullptr ? dl : inR);
                const float x = std::max(std::abs(dl), std::abs(dr));
                env_ = x > env_ ? x + atk_ * (env_ - x) : x + rel_ * (env_ - x);
                if (sinceTrig_ < (1 << 30)) ++sinceTrig_;
                if (armed_ && env_ >= thr && sinceTrig_ >= holdOff_) {
                    retrig = true;
                    armed_ = false;
                    sinceTrig_ = 0;
                } else if (!armed_ && env_ < thr * 0.5f) {
                    armed_ = true;
                }
            }
            const double ppq = clock_.ppqAt(n);
            if (retrig) {
                trigPpq_ = ppq;
                ++triggered_;
            }
            const double local = p.trigger == Trigger::Sync ? ppq : ppq - trigPpq_;
            pos = locate(local, stepBeats, length, p.swing);
            const Step& st = pat[static_cast<std::size_t>(pos.step)];

            // ---- comeco de passo (passo novo, volta nova ou trigger)
            if (retrig || pos.step != prevStep_ || pos.cycle != prevCycle_) {
                prevStep_ = pos.step;
                prevCycle_ = pos.cycle;
                pass_ = chancePasses(st.chance, pos.cycle, pos.step);
                if (p.mode == Mode::Stutter && st.on && pass_) {
                    // o passo comecou ha phase*duracao amostras: a repeticao parte do inicio real do passo
                    const double stepSamples = pos.stepBeats / bps;
                    const auto elapsed = static_cast<std::size_t>(std::max(0.0, pos.phase * stepSamples));
                    const int reps = stutterRepeats(st.repeat);
                    slice_ = std::clamp(static_cast<int>(std::lround(stepSamples / reps)), 16, static_cast<int>(mask_ / 2));
                    stutStart_ = (w_ - std::min(elapsed, mask_ / 2)) & mask_;
                    k_ = static_cast<int>(std::min<std::size_t>(elapsed, static_cast<std::size_t>(slice_) * kMaxRepeat));
                    stutLevel_ = std::clamp(st.level, 0.0f, 1.0f);
                    stutActive_ = true;
                } else {
                    stutActive_ = false;
                }
            }

            // ---- grava a entrada no buffer do STUTTER (sempre)
            bufL_[w_] = inL;
            bufR_[w_] = inR;

            const float depth = mix_.next() * amount_.next();
            if (p.mode == Mode::Stutter) {
                float sl = inL, sr = inR, win = 1.0f;
                if (stutActive_) {
                    const int kk = k_ % slice_;
                    const std::size_t rd = (stutStart_ + static_cast<std::size_t>(kk)) & mask_;
                    sl = bufL_[rd];
                    sr = bufR_[rd];
                    const int f = std::min(fade_, std::max(1, slice_ / 8));
                    win = std::min({1.0f, static_cast<float>(kk) / static_cast<float>(f),
                                    static_cast<float>(slice_ - 1 - kk) / static_cast<float>(f)});
                    win = std::max(0.0f, win);
                    if (k_ < (1 << 30)) ++k_;
                }
                const float target = stutActive_ ? 1.0f : 0.0f;
                e_ = target + eCoeff_ * (e_ - target);
                const float a = depth * e_ * win;
                const float lv = stutActive_ ? stutLevel_ : 1.0f;
                L[n] = inL + a * (lv * sl - inL);
                if (R != nullptr) R[n] = inR + a * (lv * sr - inR);
                g_ = 1.0f;  // ao trocar para um modo de volume, parte do ganho cheio (sem salto)
            } else {
                const float target = stepTarget(pat, p, pos, pass_);
                g_ = target + coeff_ * (g_ - target);
                const float gain = 1.0f - depth * (1.0f - g_);
                L[n] = inL * gain;
                if (R != nullptr) R[n] = inR * gain;
                e_ = 0.0f;
                stutActive_ = false;
            }
            w_ = (w_ + 1) & mask_;
        }
        clock_.endBlock(numSamples);
        lastStep_ = pos.step;
        return lastStep_;
    }

    float currentGain() const noexcept { return g_; }
    int triggerCount() const noexcept { return triggered_; }

private:
    double sr_ = 48000.0;
    Clock clock_;
    Ramp amount_, mix_;
    std::vector<float> bufL_, bufR_;
    std::size_t mask_ = 0, w_ = 0, stutStart_ = 0;
    float g_ = 1.0f, coeff_ = 0.0f, lastSmooth_ = -1.0f, e_ = 0.0f, eCoeff_ = 0.0f, stutLevel_ = 1.0f;
    float env_ = 0.0f, atk_ = 0.0f, rel_ = 0.0f;
    bool primed_ = false, pass_ = true, stutActive_ = false, armed_ = true;
    int lastStep_ = 0, prevStep_ = -1, slice_ = 16, k_ = 0, fade_ = 48, holdOff_ = 1440, sinceTrig_ = 1 << 30, triggered_ = 0;
    std::int64_t prevCycle_ = 0;
    double trigPpq_ = 0.0;
};

using GateEngine = Engine;  // nome da v0.1

}  // namespace epinox::shutter::core
