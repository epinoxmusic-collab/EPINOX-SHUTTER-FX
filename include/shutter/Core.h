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

// ---------------------------------------------------------------- BAND (v1.2): onde o efeito age
// Tudo, ou so uma faixa de frequencias (crossover Linkwitz-Riley de 4a ordem: as faixas somadas dao o som original).
enum class Band : int { Full = 0, Low, Mid, High };
inline constexpr int kNumBands = 4;
inline constexpr std::array<const char*, kNumBands> kBandNames{"Full", "Low", "Mid", "High"};

// ---------------------------------------------------------------- performance por MIDI (v1.2)
// Notas reservadas (numero MIDI; nomes como no Ableton, C3 = 60). As outras notas reiniciam o padrao (TRIGGER MIDI).
inline constexpr int kBankNoteFirst = 84;   // C5, C#5, D5, D#5 = padroes A, B, C, D
inline constexpr int kHoldNoteFirst = 96;   // C6 ... F6 = stutter enquanto a tecla estiver apertada
inline constexpr int kNumHoldNotes = 6;
inline constexpr std::array<int, kNumHoldNotes> kHoldRates{2, 3, 4, 5, 7, 8};  // 1/4, 1/8, 1/16, 1/32, 1/8T, 1/16T
inline constexpr int kMaxChain = 8;          // CADEIA: ate 8 compassos (1 padrao por compasso)
inline constexpr std::array<int, 4> kEvolveBars{2, 4, 8, 16};
inline constexpr double kMinPitch = -24.0;

// ---------------------------------------------------------------- ECHO (v1.2): eco sincronizado depois do corte
inline constexpr int kNumEchoRates = 10;
inline constexpr std::array<const char*, kNumEchoRates> kEchoRateNames{"1/32", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
                                                                       "1/4T", "1/4", "1/4D", "1/2"};
inline constexpr std::array<double, kNumEchoRates> kEchoRateBeats{0.125, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75,
                                                                  2.0 / 3.0, 1.0, 1.5, 2.0};
inline constexpr int kDefaultEchoRate = 5;  // 1/8D
inline constexpr float kMaxFeedback = 0.95f;

struct MidiEvent {
    int sample = 0;  // amostra dentro do bloco
    int note = 60;
    bool on = true;
};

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
    // v1.2
    float cutoff = 1.0f;   // 0..1    FILTRO passa-baixa deste passo (1 = aberto, filtro desligado)
    float pan = 0.0f;      // -1..1   PAN deste passo (0 = centro)
    float pitch = 0.0f;    // -24..0  STUTTER: semitons da ultima repeticao (desce aos poucos: "tape stop")
    bool reverse = false;  //         STUTTER: repeticoes tocadas ao contrario
    int shape = -1;        // -1..7   FORMA deste passo (-1 = segue o SHAPE geral)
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
    // v1.2 (padroes = som da v1.1)
    Band band = Band::Full;
    float xLow = 150.0f;   // Hz, divisao graves/medios (40..1000)
    float xHigh = 2500.0f; // Hz, divisao medios/agudos (800..12000)
    float reso = 0.3f;     // 0..1 ressonancia do FILTRO por passo
    float evolve = 0.0f;   // 0..1 quanto o padrao muda a cada periodo
    int evolveBars = 2;    // indice em kEvolveBars (2 = 8 compassos)
    int echoRate = kDefaultEchoRate;  // indice em kEchoRateNames
    float echoFeedback = 0.45f;       // 0..0.95
    float echoMix = 0.0f;             // 0..1 (0 = sem eco)
};

// Padroes A-D, o selecionado e a CADEIA (um padrao por compasso, de 4 batidas).
struct Banks {
    std::array<const Pattern*, 4> bank{nullptr, nullptr, nullptr, nullptr};
    int selected = 0;
    bool chainOn = false;
    int chainLen = 0;  // 0..kMaxChain
    std::array<int, kMaxChain> chain{0, 0, 0, 0, 0, 0, 0, 0};
};

// Padrao da CADEIA tocando num ponto da timeline (ppq em batidas; 1 compasso = 4 batidas).
inline int chainBankAt(const Banks& b, double ppq) noexcept {
    const int len = std::clamp(b.chainLen, 1, kMaxChain);
    const double bar = std::floor(ppq / 4.0);
    int slot = static_cast<int>(std::fmod(bar, static_cast<double>(len)));
    if (slot < 0) slot += len;
    return std::clamp(b.chain[static_cast<std::size_t>(slot)], 0, 3);
}

// EVOLVE: a cada periodo (2..16 compassos) alguns passos mudam (liga/desliga e nivel), sempre a partir do padrao
// original e com sorteio fixo pelo numero do periodo (o render sai sempre igual). amount 0 = padrao intacto.
inline Step evolvedStep(const Step& st, int index, std::int64_t period, float amount) noexcept {
    if (!(amount > 0.0f)) return st;
    Step r = st;
    const float a = std::clamp(amount, 0.0f, 1.0f);
    if (hash01(period * 7919 + 13, index) < a * 0.35f) {
        r.on = !st.on;
        if (r.on && r.level < 0.3f) r.level = 0.7f;
    } else if (hash01(period * 104729 + 7, index) < a * 0.5f) {
        const float u = hash01(period * 15485863 + 3, index);
        r.level = std::clamp(st.level * (0.45f + 0.75f * u), 0.05f, 1.0f);
    }
    return r;
}
inline std::int64_t evolvePeriod(double ppq, int evolveBarsIndex) noexcept {
    const double beats = 4.0 * static_cast<double>(kEvolveBars[static_cast<std::size_t>(std::clamp(evolveBarsIndex, 0, 3))]);
    return static_cast<std::int64_t>(std::floor(ppq / beats));
}

// Hz do FILTRO por passo: 0 => 40 Hz ... 1 => 20,5 kHz (exponencial).
inline double cutoffHz(double c01) noexcept { return 40.0 * std::pow(2.0, 9.0 * std::clamp(c01, 0.0, 1.0)); }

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

inline Shape stepShape(const Step& st, Shape global) noexcept {
    return st.shape >= 0 && st.shape < kNumShapes ? static_cast<Shape>(st.shape) : global;
}

// Ganho alvo de um passo nos modos de volume (GATE, RHYTHM, SEQUENCER), antes da suavizacao.
// stepAt(i) devolve o passo i ja com o EVOLVE aplicado.
template <class StepAt>
inline float stepTargetWith(StepAt&& stepAt, const Params& p, const StepPos& pos, bool pass) noexcept {
    const Step st = stepAt(pos.step);
    const bool open = st.on && pass;
    const Shape shp = stepShape(st, p.shape);
    switch (p.mode) {
        case Mode::Rhythm: {  // volume em movimento: vai do nivel deste passo ao do proximo, sem cortar
            const float here = open ? std::clamp(st.level, 0.0f, 1.0f) : 0.0f;
            const int len = std::clamp(p.length, 1, kMaxSteps);
            const int nx = (pos.step + 1) % len;
            const std::int64_t ncyc = nx == 0 ? pos.cycle + 1 : pos.cycle;
            const Step ns = stepAt(nx);
            const float there = (ns.on && chancePasses(ns.chance, ncyc, nx)) ? std::clamp(ns.level, 0.0f, 1.0f) : 0.0f;
            return here + (there - here) * rhythmEase(shp, pos.phase);
        }
        case Mode::Sequencer: {  // cada passo: N pulsos (REPEAT), cada um aberto por GATE do seu tempo
            if (!open) return 0.0f;
            const int reps = std::clamp(st.repeat, 1, kMaxRepeat);
            const double pp = pos.phase * reps;
            const double inPulse = pp - std::floor(pp);
            const double gate = std::clamp(static_cast<double>(st.gate), 0.05, 1.0);
            if (inPulse >= gate) return 0.0f;
            return std::clamp(st.level, 0.0f, 1.0f) * shapeGain(shp, inPulse / gate);
        }
        case Mode::Gate:
        case Mode::Stutter:
        default:
            return open ? std::clamp(st.level, 0.0f, 1.0f) * shapeGain(shp, pos.phase) : 0.0f;
    }
}

inline float stepTarget(const Pattern& pat, const Params& p, const StepPos& pos, bool pass) noexcept {
    return stepTargetWith([&pat](int i) -> const Step& { return pat[static_cast<std::size_t>(i)]; }, p, pos, pass);
}

// ---------------------------------------------------------------- filtros (v1.2)
struct Biquad {  // forma direta transposta II
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setLowpass(double sr, double f) noexcept { set(sr, f, true); }
    void setHighpass(double sr, double f) noexcept { set(sr, f, false); }
    void reset() noexcept { z1 = z2 = 0.0; }
    double process(double x) noexcept {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

private:
    void set(double sr, double f, bool low) noexcept {  // Butterworth (Q = 0,7071)
        constexpr double pi = 3.14159265358979323846;
        const double w = 2.0 * pi * std::clamp(f, 10.0, sr * 0.45) / sr;
        const double cw = std::cos(w), alpha = std::sin(w) / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + alpha;
        if (low) {
            b0 = (1.0 - cw) * 0.5 / a0; b1 = (1.0 - cw) / a0; b2 = b0;
        } else {
            b0 = (1.0 + cw) * 0.5 / a0; b1 = -(1.0 + cw) / a0; b2 = b0;
        }
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - alpha) / a0;
    }
};

// Crossover Linkwitz-Riley 4a ordem (2 Butterworth em serie). low + high = passa-tudo (mesmo volume em todas as
// frequencias).
struct LR4 {
    Biquad l1, l2, h1, h2;
    void set(double sr, double f) noexcept { l1.setLowpass(sr, f); l2.setLowpass(sr, f); h1.setHighpass(sr, f); h2.setHighpass(sr, f); }
    void reset() noexcept { l1.reset(); l2.reset(); h1.reset(); h2.reset(); }
    void split(double x, double& low, double& high) noexcept { low = l2.process(l1.process(x)); high = h2.process(h1.process(x)); }
};

// Divide em 3 faixas (graves | medios | agudos). Os graves passam por um passa-tudo na 2a divisao para ficarem em
// fase com as outras duas (a soma das 3 = passa-tudo).
struct ThreeBand {
    LR4 x1, x2, comp;
    void set(double sr, double fLow, double fHigh) noexcept { x1.set(sr, fLow); x2.set(sr, fHigh); comp.set(sr, fHigh); }
    void reset() noexcept { x1.reset(); x2.reset(); comp.reset(); }
    void process(double x, double& lo, double& mid, double& hi) noexcept {
        double l = 0, rest = 0, cl = 0, ch = 0;
        x1.split(x, l, rest);
        x2.split(rest, mid, hi);
        comp.split(l, cl, ch);
        lo = cl + ch;
    }
};

// Passa-baixa ressonante (state variable, topologia TPT): estavel com o corte mudando a cada amostra.
struct Svf {
    double ic1 = 0, ic2 = 0;
    void reset() noexcept { ic1 = ic2 = 0.0; }
    double lowpass(double x, double g, double k) noexcept {
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return v2;
    }
};

// ---------------------------------------------------------------- motor (os 4 modos)
// Volume (GATE/RHYTHM/SEQUENCER): saida = entrada * (1 - mix*amount*(1 - g)), g = alvo suavizado.
// STUTTER: passos ligados repetem o comeco do passo N vezes (REPEAT, minimo 2); desligados deixam o som passar.
//          saida = vivo + mix*amount*e*(nivel*repeticao - vivo), e suavizado (1 ms) e janelas de 1 ms nas emendas.
// v1.2, em ordem: BAND (o efeito age so numa faixa; o resto passa direto) -> FILTRO por passo -> modo -> PAN por
// passo -> ECHO sincronizado (RATE e FEEDBACK) -> soma com as outras faixas -> STUTTER de performance (notas C6-F6).
// Com tudo da v1.2 no padrao, o caminho e o mesmo da v1.1 (GATE bit a bit igual a v0.1).
// MIX 0 ou AMOUNT 0 => som original, bit a bit, em todos os modos (o STUTTER de performance e a parte: so toca
// enquanto a tecla estiver apertada).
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
        holdL_.assign(cap, 0.0f);
        holdR_.assign(cap, 0.0f);
        mask_ = cap - 1;
        w_ = 0;
        g_ = 1.0f;
        e_ = 0.0f;
        lastSmooth_ = -1.0f;
        primed_ = false;
        lastStep_ = 0;
        prevStep_ = -1;
        prevCycle_ = 0;
        prevBank_ = -1;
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
        // v1.2
        bandL_.reset();
        bandR_.reset();
        lastXLow_ = lastXHigh_ = -1.0f;
        svfL_.reset();
        svfR_.reset();
        cut_ = 1.0f;
        filterOn_ = false;
        pan_ = 0.0f;
        panOn_ = false;
        perfBank_ = -1;
        activeBank_ = 0;
        for (auto& h : held_) h = 0;
        heldOrder_ = 0;
        holdNote_ = -1;
        holdK_ = 0;
        holdSlice_ = 16;
        holdStart_ = 0;
        holdE_ = 0.0f;
        echoL_.assign(cap, 0.0f);
        echoR_.assign(cap, 0.0f);
        echoMix_.reset(0.0f);
        echoPrimed_ = false;
        dly_ = 0.0;
        dampL_ = dampR_ = 0.0f;
        dampC_ = static_cast<float>(std::exp(-2.0 * 3.14159265358979323846 * 6000.0 / sr_));
        dlyC_ = std::exp(-1000.0 / (60.0 * sr_));
    }

    // Compatibilidade (v1.1): um padrao so; midiTrig = amostras com note-on (todas reiniciam o padrao).
    int process(float* L, float* R, int numSamples, const Pattern& pat, const Params& p, const Transport& t,
                const float* detL = nullptr, const float* detR = nullptr, const int* midiTrig = nullptr,
                int numMidiTrig = 0) noexcept {
        Banks b;
        b.bank = {&pat, &pat, &pat, &pat};
        std::array<MidiEvent, 256> ev{};
        const int ne = std::clamp(numMidiTrig, 0, static_cast<int>(ev.size()));
        for (int i = 0; i < ne; ++i) ev[static_cast<std::size_t>(i)] = MidiEvent{midiTrig[i], -1, true};  // nota -1: so reinicia
        return process(L, R, numSamples, b, p, t, detL, detR, midiTrig != nullptr ? ev.data() : nullptr, ne);
    }

    // L/R: audio (R nulo ou igual a L = mono). detL/detR: sinal do trigger por audio (sidechain); nulo = a propria
    // entrada. events: notas MIDI do bloco em ordem de amostra (padroes A-D, stutter de performance, trigger).
    // posOut (opcional, numSamples valores): passo + fase de cada amostra (para a forma de onda da interface).
    // Retorna o passo tocando na ultima amostra do bloco.
    int process(float* L, float* R, int numSamples, const Banks& banks, const Params& p, const Transport& t,
                const float* detL, const float* detR, const MidiEvent* events, int numEvents, float* posOut = nullptr) noexcept {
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
        const bool split = p.band != Band::Full;
        if (split) {
            const float lo = std::clamp(p.xLow, 40.0f, 1000.0f);
            const float hi = std::clamp(p.xHigh, std::max(800.0f, lo * 1.5f), 12000.0f);
            if (lo != lastXLow_ || hi != lastXHigh_) {
                lastXLow_ = lo;
                lastXHigh_ = hi;
                bandL_.set(sr_, lo, hi);
                bandR_.set(sr_, lo, hi);
            }
        } else if (lastXLow_ >= 0.0f) {  // voltou para FULL: zera os filtros (sem resto da faixa antiga)
            bandL_.reset();
            bandR_.reset();
            lastXLow_ = lastXHigh_ = -1.0f;
        }
        const double svfK = 2.0 - 1.9 * std::clamp(static_cast<double>(p.reso), 0.0, 1.0);
        const float echoMixT = std::clamp(p.echoMix, 0.0f, 1.0f);
        if (!echoPrimed_) {
            echoMix_.reset(echoMixT);
            echoPrimed_ = true;
        } else {
            echoMix_.setTarget(echoMixT, ramp);
        }
        const float fb = std::clamp(p.echoFeedback, 0.0f, kMaxFeedback);
        const double echoTarget = std::clamp(kEchoRateBeats[static_cast<std::size_t>(std::clamp(p.echoRate, 0, kNumEchoRates - 1))] / std::max(bps, 1.0e-9),
                                             1.0, static_cast<double>(mask_ - 2));
        if (!(dly_ > 0.0)) dly_ = echoTarget;
        const bool evolveOn = p.evolve > 0.0f;
        const auto patFor = [&banks](int b) -> const Pattern* {
            const Pattern* q = banks.bank[static_cast<std::size_t>(std::clamp(b, 0, 3))];
            return q != nullptr ? q : banks.bank[0];
        };
        int ei = 0;

        StepPos pos{};
        for (int n = 0; n < numSamples; ++n) {
            const float inL = L[n];
            const float inR = R != nullptr ? R[n] : inL;

            // ---- notas MIDI desta amostra
            bool retrig = false;
            while (events != nullptr && ei < numEvents && events[ei].sample <= n) {
                const MidiEvent& m = events[ei++];
                const int note = m.note;
                if (note >= kBankNoteFirst && note < kBankNoteFirst + 4) {
                    if (m.on) perfBank_ = note - kBankNoteFirst;
                } else if (note >= kHoldNoteFirst && note < kHoldNoteFirst + kNumHoldNotes) {
                    held_[static_cast<std::size_t>(note - kHoldNoteFirst)] = m.on ? ++heldOrder_ : 0;
                } else if (m.on && p.trigger == Trigger::Midi) {
                    retrig = true;
                }
            }
            if (p.trigger == Trigger::Audio) {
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
            // ---- padrao tocando: CADEIA (por compasso) > nota de padrao (C5-D#5) > parametro PATTERN
            const int bankNow = (banks.chainOn && banks.chainLen > 0) ? chainBankAt(banks, ppq)
                                                                       : (perfBank_ >= 0 ? perfBank_ : std::clamp(banks.selected, 0, 3));
            activeBank_ = bankNow;
            const Pattern& pat = *patFor(bankNow);
            const std::int64_t period = evolveOn ? evolvePeriod(ppq, p.evolveBars) : 0;
            const auto stepAt = [&](int i) -> Step {
                const Step& raw = pat[static_cast<std::size_t>(i)];
                return evolveOn ? evolvedStep(raw, i, period, p.evolve) : raw;
            };

            const double local = p.trigger == Trigger::Sync ? ppq : ppq - trigPpq_;
            pos = locate(local, stepBeats, length, p.swing);
            if (posOut != nullptr) posOut[n] = static_cast<float>(static_cast<double>(pos.step) + pos.phase);
            const Step st = stepAt(pos.step);

            // ---- comeco de passo (passo novo, volta nova, padrao novo ou trigger)
            if (retrig || pos.step != prevStep_ || pos.cycle != prevCycle_ || bankNow != prevBank_) {
                const bool stepChanged = retrig || pos.step != prevStep_ || pos.cycle != prevCycle_;
                prevStep_ = pos.step;
                prevCycle_ = pos.cycle;
                prevBank_ = bankNow;
                if (stepChanged) {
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
                        stutReps_ = reps;
                        stutPitch_ = static_cast<float>(std::clamp(static_cast<double>(st.pitch), kMinPitch, 0.0));
                        stutRev_ = st.reverse;
                        stutActive_ = true;
                    } else {
                        stutActive_ = false;
                    }
                }
            }

            // ---- BAND: b = parte que recebe o efeito; rest = o resto (passa direto)
            float bL = inL, bR = inR, restL = 0.0f, restR = 0.0f;
            if (split) {
                double lo = 0, mi = 0, hi = 0;
                bandL_.process(inL, lo, mi, hi);
                pickBand(p.band, lo, mi, hi, bL, restL);
                if (R != nullptr) {
                    bandR_.process(inR, lo, mi, hi);
                    pickBand(p.band, lo, mi, hi, bR, restR);
                } else {
                    bR = bL;
                    restR = restL;
                }
            }

            const float mv = mix_.next();
            const float av = amount_.next();
            const float depth = mv * av;

            // ---- FILTRO por passo (passa-baixa ressonante), so enquanto algum passo usa
            const float ct = std::clamp(st.cutoff, 0.0f, 1.0f);
            if (filterOn_ || ct < 1.0f) {
                cut_ = ct + coeff_ * (cut_ - ct);
                if (ct >= 1.0f && cut_ > 0.9995f) {
                    filterOn_ = false;
                    cut_ = 1.0f;
                    svfL_.reset();
                    svfR_.reset();
                } else {
                    filterOn_ = true;
                    constexpr double pi = 3.14159265358979323846;
                    const double f = std::min(cutoffHz(cut_), sr_ * 0.45);
                    const double g = std::tan(pi * f / sr_);
                    const double lpL = svfL_.lowpass(bL, g, svfK);
                    bL = static_cast<float>(bL + mv * (lpL - bL));
                    if (R != nullptr) {
                        const double lpR = svfR_.lowpass(bR, g, svfK);
                        bR = static_cast<float>(bR + mv * (lpR - bR));
                    } else {
                        bR = bL;
                    }
                }
            }

            // ---- grava a faixa processada no buffer do STUTTER (sempre)
            bufL_[w_] = bL;
            bufR_[w_] = bR;

            float yL = bL, yR = bR;
            if (p.mode == Mode::Stutter) {
                float sl = bL, sr = bR, win = 1.0f;
                if (stutActive_) {
                    const int kk = k_ % slice_;
                    const int rep = k_ / slice_;
                    if (rep == 0 || (!stutRev_ && !(stutPitch_ < 0.0f))) {  // 1a repeticao = o proprio som
                        const std::size_t rd = (stutStart_ + static_cast<std::size_t>(kk)) & mask_;
                        sl = bufL_[rd];
                        sr = bufR_[rd];
                    } else {  // PITCH (desce ate stutPitch na ultima repeticao) e/ou REVERSO
                        const int last = std::max(1, stutReps_ - 1);
                        const double semis = static_cast<double>(stutPitch_) * std::min(1.0, static_cast<double>(rep) / last);
                        const double speed = std::pow(2.0, semis / 12.0);
                        double ph = static_cast<double>(kk) * speed;
                        if (stutRev_) ph = static_cast<double>(slice_ - 1) - ph;
                        ph = std::clamp(ph, 0.0, static_cast<double>(slice_ - 1));
                        const auto i0 = static_cast<std::size_t>(ph);
                        const float fr = static_cast<float>(ph - static_cast<double>(i0));
                        const std::size_t r0 = (stutStart_ + i0) & mask_, r1 = (r0 + 1) & mask_;
                        sl = bufL_[r0] + fr * (bufL_[r1] - bufL_[r0]);
                        sr = bufR_[r0] + fr * (bufR_[r1] - bufR_[r0]);
                    }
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
                yL = bL + a * (lv * sl - bL);
                yR = bR + a * (lv * sr - bR);
                g_ = 1.0f;  // ao trocar para um modo de volume, parte do ganho cheio (sem salto)
            } else {
                const float target = stepTargetWith(stepAt, p, pos, pass_);
                g_ = target + coeff_ * (g_ - target);
                const float gain = 1.0f - depth * (1.0f - g_);
                yL = bL * gain;
                yR = bR * gain;
                e_ = 0.0f;
                stutActive_ = false;
            }

            // ---- PAN por passo (balanco; 0 = centro, nada muda)
            const float pt = std::clamp(st.pan, -1.0f, 1.0f);
            if (R != nullptr && (panOn_ || pt != 0.0f)) {
                pan_ = pt + coeff_ * (pan_ - pt);
                if (pt == 0.0f && std::abs(pan_) < 1.0e-5f) {
                    pan_ = 0.0f;
                    panOn_ = false;
                } else {
                    panOn_ = true;
                    const float q = mv * pan_;
                    if (q > 0.0f) yL *= 1.0f - q;
                    else yR *= 1.0f + q;
                }
            }

            // ---- ECHO sincronizado (depois do corte: os passos fechados deixam rastro). Sempre grava; so soma com ECHO MIX > 0.
            {
                dly_ = echoTarget + dlyC_ * (dly_ - echoTarget);
                const double rp = static_cast<double>(w_) - dly_ + static_cast<double>(mask_ + 1);
                const auto i0 = static_cast<std::size_t>(rp);
                const float fr = static_cast<float>(rp - std::floor(rp));
                const std::size_t r0 = i0 & mask_, r1 = (i0 + 1) & mask_;
                const float dL = echoL_[r0] + fr * (echoL_[r1] - echoL_[r0]);
                const float dR = echoR_[r0] + fr * (echoR_[r1] - echoR_[r0]);
                dampL_ = dL + dampC_ * (dampL_ - dL);  // agudos do eco caem a cada volta (som mais natural)
                dampR_ = dR + dampC_ * (dampR_ - dR);
                const float emv = echoMix_.next();
                echoL_[w_] = yL + fb * dampL_;
                echoR_[w_] = yR + fb * dampR_;
                if (emv > 0.0f) {
                    yL += mv * emv * dL;
                    yR += mv * emv * dR;
                }
            }

            if (split) {
                yL += restL;
                yR += restR;
            }

            // ---- STUTTER de performance (C6-F6): repete o trecho logo depois de apertar a tecla
            holdL_[w_] = yL;
            holdR_[w_] = yR;
            int want = -1;
            unsigned best = 0;
            for (int h = 0; h < kNumHoldNotes; ++h)
                if (held_[static_cast<std::size_t>(h)] > best) { best = held_[static_cast<std::size_t>(h)]; want = h; }
            if (want != holdNote_) {
                holdNote_ = want;
                if (want >= 0) {
                    const double beats = rateBeats(kHoldRates[static_cast<std::size_t>(want)]);
                    holdSlice_ = std::clamp(static_cast<int>(std::lround(beats / std::max(bps, 1.0e-9))), 16, static_cast<int>(mask_ / 2));
                    holdStart_ = w_;
                    holdK_ = 0;
                }
            }
            if (holdNote_ >= 0 || holdE_ > 1.0e-6f) {
                const float target = holdNote_ >= 0 ? 1.0f : 0.0f;
                holdE_ = target + eCoeff_ * (holdE_ - target);
                if (holdNote_ < 0 && holdE_ <= 1.0e-6f) holdE_ = 0.0f;
                const int kk = holdK_ % holdSlice_;
                const std::size_t rd = (holdStart_ + static_cast<std::size_t>(kk)) & mask_;
                const int f = std::min(fade_, std::max(1, holdSlice_ / 8));
                float win = std::min({1.0f, static_cast<float>(kk) / static_cast<float>(f),
                                      static_cast<float>(holdSlice_ - 1 - kk) / static_cast<float>(f)});
                win = holdK_ < holdSlice_ ? 1.0f : std::max(0.0f, win);  // 1a passada = o proprio som
                const float a = holdE_ * win;
                yL += a * (holdL_[rd] - yL);
                yR += a * (holdR_[rd] - yR);
                if (holdK_ < (1 << 30)) ++holdK_;
            }

            L[n] = yL;
            if (R != nullptr) R[n] = yR;
            w_ = (w_ + 1) & mask_;
        }
        clock_.endBlock(numSamples);
        lastStep_ = pos.step;
        return lastStep_;
    }

    float currentGain() const noexcept { return g_; }
    int triggerCount() const noexcept { return triggered_; }
    int activeBank() const noexcept { return activeBank_; }  // padrao tocando (CADEIA / nota / parametro)
    int bankOverride() const noexcept { return perfBank_; }
    void clearBankOverride() noexcept { perfBank_ = -1; }  // chamado quando o usuario escolhe outro padrao
    int holdNote() const noexcept { return holdNote_; }    // -1 = nenhum stutter de performance

private:
    static void pickBand(Band b, double lo, double mi, double hi, float& sel, float& rest) noexcept {
        switch (b) {
            case Band::Low: sel = static_cast<float>(lo); rest = static_cast<float>(mi + hi); break;
            case Band::Mid: sel = static_cast<float>(mi); rest = static_cast<float>(lo + hi); break;
            case Band::High: sel = static_cast<float>(hi); rest = static_cast<float>(lo + mi); break;
            case Band::Full:
            default: sel = static_cast<float>(lo + mi + hi); rest = 0.0f; break;
        }
    }

    double sr_ = 48000.0;
    Clock clock_;
    Ramp amount_, mix_;
    std::vector<float> bufL_, bufR_, holdL_, holdR_;
    std::size_t mask_ = 0, w_ = 0, stutStart_ = 0, holdStart_ = 0;
    float g_ = 1.0f, coeff_ = 0.0f, lastSmooth_ = -1.0f, e_ = 0.0f, eCoeff_ = 0.0f, stutLevel_ = 1.0f, stutPitch_ = 0.0f;
    float env_ = 0.0f, atk_ = 0.0f, rel_ = 0.0f;
    bool primed_ = false, pass_ = true, stutActive_ = false, armed_ = true, stutRev_ = false;
    int lastStep_ = 0, prevStep_ = -1, prevBank_ = -1, slice_ = 16, k_ = 0, fade_ = 48, holdOff_ = 1440, sinceTrig_ = 1 << 30,
        triggered_ = 0, stutReps_ = 2;
    std::int64_t prevCycle_ = 0;
    double trigPpq_ = 0.0;
    // v1.2
    ThreeBand bandL_, bandR_;
    float lastXLow_ = -1.0f, lastXHigh_ = -1.0f;
    Svf svfL_, svfR_;
    float cut_ = 1.0f, pan_ = 0.0f, holdE_ = 0.0f;
    bool filterOn_ = false, panOn_ = false;
    int perfBank_ = -1, activeBank_ = 0, holdNote_ = -1, holdK_ = 0, holdSlice_ = 16;
    std::array<unsigned, kNumHoldNotes> held_{};
    unsigned heldOrder_ = 0;
    std::vector<float> echoL_, echoR_;
    Ramp echoMix_;
    bool echoPrimed_ = false;
    double dly_ = 0.0, dlyC_ = 0.0;
    float dampL_ = 0.0f, dampR_ = 0.0f, dampC_ = 0.0f;
};

using GateEngine = Engine;  // nome da v0.1

}  // namespace epinox::shutter::core
