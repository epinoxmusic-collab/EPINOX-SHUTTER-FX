// EPINOX SHUTTER FX - testes do nucleo DSP (sem JUCE). Sai com codigo != 0 se algo falhar.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "shutter/Core.h"
#include "shutter/Presets.h"

using namespace epinox::shutter::core;

static long g_checks = 0, g_fail = 0;
#define EXPECT(cond, msg)                                                       \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_fail;                                                           \
            if (g_fail < 40) std::printf("FALHOU linha %d: %s  (%s)\n", __LINE__, #cond, std::string(msg).c_str()); \
        }                                                                       \
    } while (0)

// Roda o motor sobre `in` em blocos de tamanho `block`, simulando um host tocando a partir de ppq0.
static std::vector<float> runEngine(const std::vector<float>& in, double sr, int block, const Pattern& pat, const Params& p,
                                    double bpm, double ppq0, bool playing, std::vector<int>* steps = nullptr) {
    GateEngine e;
    e.prepare(sr);
    std::vector<float> out = in;
    const double inc = bpm / 60.0 / sr;
    for (std::size_t start = 0; start < out.size(); start += static_cast<std::size_t>(block)) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), out.size() - start));
        Transport t{playing, playing, ppq0 + static_cast<double>(start) * inc, true, bpm};
        const int s = e.process(out.data() + start, nullptr, n, pat, p, t);
        if (steps) steps->push_back(s);
    }
    return out;
}

static Pattern allOff() { Pattern p{}; for (auto& s : p) s = {false, 1.0f}; return p; }
static Pattern allOn() { Pattern p{}; for (auto& s : p) s = {true, 1.0f}; return p; }

int main() {
    // ---------------- 1. tabela de RATE e triplets
    EXPECT(std::abs(rateBeats(0) - 4.0) < 1e-12, "1/1");
    EXPECT(std::abs(rateBeats(4) - 0.25) < 1e-12, "1/16");
    EXPECT(std::abs(rateBeats(5) - 0.125) < 1e-12, "1/32");
    EXPECT(std::abs(rateBeats(7) - 1.0 / 3.0) < 1e-12, "1/8T");
    EXPECT(std::abs(rateBeats(9) - 1.0 / 12.0) < 1e-12, "1/32T");
    EXPECT(std::abs(rateBeats(99) - rateBeats(9)) < 1e-12 && std::abs(rateBeats(-3) - rateBeats(0)) < 1e-12, "indice fora da faixa");
    for (int i = 1; i < 6; ++i) EXPECT(std::abs(rateBeats(i) * 2.0 - rateBeats(i - 1)) < 1e-12, "divisoes retas dobram");
    for (int i = 6; i < 10; ++i) EXPECT(std::abs(rateBeats(i) - rateBeats(i - 4) * 2.0 / 3.0) < 1e-12, "triplet = 2/3");

    // ---------------- 2. locate: passo e fase
    for (int r = 0; r < kNumRates; ++r) {
        const double sb = rateBeats(r);
        for (int k = 0; k < 64; ++k) {
            const auto a = locate(sb * (k + 0.5), sb, kSteps);
            EXPECT(a.step == k % kSteps, "passo no meio do passo, rate " + std::to_string(r));
            EXPECT(std::abs(a.phase - 0.5) < 1e-6, "fase no meio");
        }
    }
    EXPECT(locate(-0.1, 0.25, 16).step == 15, "ppq negativo (contagem) cai no ultimo passo");
    EXPECT(locate(-4.0, 0.25, 16).step == 0, "ppq -4 = inicio do ciclo");
    for (double ppq = -10.0; ppq < 10.0; ppq += 0.0137) {
        const auto a = locate(ppq, 0.25, 16);
        EXPECT(a.step >= 0 && a.step < 16 && a.phase >= 0.0 && a.phase < 1.0, "faixa valida");
    }

    // ---------------- 3. SHAPE: ganhos em [0,1] e valores conhecidos
    for (int s = 0; s < kNumShapes; ++s)
        for (double ph = 0.0; ph < 1.0; ph += 0.01) {
            const float g = shapeGain(static_cast<Shape>(s), ph);
            EXPECT(g >= 0.0f && g <= 1.0f, "shape em [0,1]");
        }
    EXPECT(shapeGain(Shape::Square, 0.7) == 1.0f, "square");
    EXPECT(std::abs(shapeGain(Shape::RampDown, 0.25) - 0.75f) < 1e-6f, "ramp down");
    EXPECT(std::abs(shapeGain(Shape::RampUp, 0.25) - 0.25f) < 1e-6f, "ramp up");
    EXPECT(std::abs(shapeGain(Shape::Bell, 0.5) - 1.0f) < 1e-6f, "bell no pico");
    EXPECT(shapeGain(Shape::ExpDecay, 0.0) == 1.0f && shapeGain(Shape::ExpDecay, 0.9) < 0.02f, "exp decay");

    // ---------------- 4. o corte cai na amostra certa, para qualquer tamanho de bloco e taxa
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (int block : {1, 7, 32, 64, 128, 512, 2048}) {
            const double bpm = 120.0;
            const double exactPerStep = sr * 60.0 / bpm * 0.25;  // 1/16 (44,1 kHz: 5512,5 amostras)
            const int total = static_cast<int>(exactPerStep * 6.0);
            std::vector<float> dc(static_cast<std::size_t>(total), 1.0f);
            Params p; p.smooth = 0.0f; p.rate = 4;
            const auto out = runEngine(dc, sr, block, defaultPattern(), p, bpm, 0.0, true);
            // passo 1 (desligado) comeca em samplesPerStep: logo antes ~1, logo depois cai (suavizacao minima 0,5 ms)
            const int tau = static_cast<int>(sr * 0.0005);
            bool ok = true;
            for (int k = 1; k < 6; ++k) {
                const int b = static_cast<int>(std::ceil(k * exactPerStep - 1e-9));  // 1a amostra do passo k
                const bool offStep = (k % 2) == 1;
                const float before = out[static_cast<std::size_t>(b - 2)];
                const float after = out[static_cast<std::size_t>(b + 5 * tau)];
                if (offStep) ok = ok && before > 0.98f && after < 0.02f;
                else ok = ok && before < 0.02f && after > 0.98f;
                // a transicao comeca na amostra da fronteira (+-1): na amostra b-1 ainda nao mexeu
                const float atEdge = out[static_cast<std::size_t>(b + 1)];
                ok = ok && (offStep ? atEdge < out[static_cast<std::size_t>(b - 2)] : atEdge > out[static_cast<std::size_t>(b - 2)]);
            }
            EXPECT(ok, "fronteira dos passos, sr " + std::to_string(static_cast<int>(sr)) + " bloco " + std::to_string(block));
        }
    }

    // ---------------- 5. resultado identico para qualquer divisao em blocos (determinismo)
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        std::vector<float> noise(48000 * 2);
        for (auto& x : noise) x = u(rng);
        Params p; p.smooth = 0.3f; p.shape = Shape::Bell; p.amount = 0.8f; p.rate = 3;
        const auto ref = runEngine(noise, 48000.0, 1, defaultPattern(), p, 126.0, 0.0, true);
        for (int block : {16, 100, 333, 512, 4096}) {
            const auto o = runEngine(noise, 48000.0, block, defaultPattern(), p, 126.0, 0.0, true);
            double maxDiff = 0.0;
            for (std::size_t i = 0; i < o.size(); ++i) maxDiff = std::max(maxDiff, static_cast<double>(std::abs(o[i] - ref[i])));
            EXPECT(maxDiff < 1e-5, "independe do tamanho do bloco: " + std::to_string(block) + " diff " + std::to_string(maxDiff));
        }
        const auto again = runEngine(noise, 48000.0, 512, defaultPattern(), p, 126.0, 0.0, true);
        const auto again2 = runEngine(noise, 48000.0, 512, defaultPattern(), p, 126.0, 0.0, true);
        EXPECT(std::memcmp(again.data(), again2.data(), again.size() * sizeof(float)) == 0, "mesma entrada => mesma saida, bit a bit");
    }

    // ---------------- 6. MIX 0 e AMOUNT 0 devolvem o som original, bit a bit
    {
        std::mt19937 rng(11);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        std::vector<float> noise(30000);
        for (auto& x : noise) x = u(rng);
        Params p; p.mix = 0.0f;
        auto o = runEngine(noise, 48000.0, 256, allOff(), p, 128.0, 0.0, true);
        EXPECT(std::memcmp(o.data(), noise.data(), noise.size() * sizeof(float)) == 0, "MIX 0 = original");
        p = Params{}; p.amount = 0.0f;
        o = runEngine(noise, 48000.0, 256, allOff(), p, 128.0, 0.0, true);
        EXPECT(std::memcmp(o.data(), noise.data(), noise.size() * sizeof(float)) == 0, "AMOUNT 0 = original");
        {   // baixar o MIX de 100 para 0 com o plugin rodando: depois da rampa volta ao original exato
            GateEngine e; e.prepare(48000.0);
            std::vector<float> buf(256);
            bool exact = true;
            for (int b = 0; b < 100; ++b) {
                for (int i = 0; i < 256; ++i) buf[static_cast<std::size_t>(i)] = noise[static_cast<std::size_t>(b * 256 + i) % noise.size()];
                Params q; q.mix = b < 10 ? 1.0f : 0.0f; q.amount = b < 10 ? 1.0f : 0.37f;
                e.process(buf.data(), nullptr, 256, allOff(), q, Transport{true, true, b * 256 * (128.0 / 60.0 / 48000.0), true, 128.0});
                if (b >= 20)
                    for (int i = 0; i < 256; ++i) exact = exact && buf[static_cast<std::size_t>(i)] == noise[static_cast<std::size_t>(b * 256 + i) % noise.size()];
            }
            EXPECT(exact, "MIX levado a 0 em tempo real = original bit a bit");
        }
        p = Params{};
        o = runEngine(noise, 48000.0, 256, allOn(), p, 128.0, 0.0, true);
        EXPECT(std::memcmp(o.data(), noise.data(), noise.size() * sizeof(float)) == 0, "todos ligados, nivel 1, Square = original");
    }

    // ---------------- 7. AMOUNT e MIX definem a profundidade; todos desligados silenciam
    {
        std::vector<float> dc(48000, 1.0f);
        Params p;
        auto o = runEngine(dc, 48000.0, 512, allOff(), p, 120.0, 0.0, true);
        EXPECT(std::abs(o.back()) < 1e-4f, "todos desligados, AMOUNT 100 => silencio");
        p.amount = 0.5f;
        o = runEngine(dc, 48000.0, 512, allOff(), p, 120.0, 0.0, true);
        EXPECT(std::abs(o.back() - 0.5f) < 1e-3f, "AMOUNT 50 => metade");
        p = Params{}; p.mix = 0.25f;
        o = runEngine(dc, 48000.0, 512, allOff(), p, 120.0, 0.0, true);
        EXPECT(std::abs(o.back() - 0.75f) < 1e-3f, "MIX 25 => 75% do sinal");
        Pattern half = allOn();
        for (auto& s : half) s.level = 0.3f;
        o = runEngine(dc, 48000.0, 512, half, Params{}, 120.0, 0.0, true);
        EXPECT(std::abs(o.back() - 0.3f) < 1e-3f, "nivel do passo 0,3");
    }

    // ---------------- 8. sem cliques: degrau maximo limitado pela suavizacao, mesmo com SMOOTH 0
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (float sm : {0.0f, 0.12f, 0.5f, 1.0f}) {
            std::vector<float> dc(static_cast<std::size_t>(sr * 2), 1.0f);
            Params p; p.smooth = sm; p.rate = 5;  // 1/32: muitas transicoes
            const auto o = runEngine(dc, sr, 512, defaultPattern(), p, 140.0, 0.0, true);
            float maxStep = 0.0f;
            for (std::size_t i = 1; i < o.size(); ++i) maxStep = std::max(maxStep, std::abs(o[i] - o[i - 1]));
            const float bound = static_cast<float>(1.0 - std::exp(-1000.0 / (smoothTimeMs(sm) * sr))) + 1e-4f;
            EXPECT(maxStep <= bound, "degrau maximo " + std::to_string(maxStep) + " <= " + std::to_string(bound));
            EXPECT(maxStep < 0.05f, "nunca um corte seco");
        }
    }
    {   // mudar AMOUNT/MIX de repente tambem nao estala (rampa de 20 ms)
        GateEngine e; e.prepare(48000.0);
        std::vector<float> buf(512);
        float prev = 1.0f, maxStep = 0.0f;
        for (int b = 0; b < 200; ++b) {
            std::fill(buf.begin(), buf.end(), 1.0f);
            Params p; p.amount = (b / 20) % 2 ? 1.0f : 0.0f; p.mix = (b / 30) % 2 ? 0.2f : 1.0f;
            e.process(buf.data(), nullptr, 512, allOff(), p, Transport{true, true, b * 512 * (120.0 / 60.0 / 48000.0), true, 120.0});
            for (float x : buf) { maxStep = std::max(maxStep, std::abs(x - prev)); prev = x; }
        }
        EXPECT(maxStep < 0.01f, "AMOUNT/MIX sem zipper: " + std::to_string(maxStep));
    }

    // ---------------- 9. sem NaN/Inf com automacao maluca e entradas extremas
    {
        std::mt19937 rng(3);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
            GateEngine e; e.prepare(sr);
            std::vector<float> L(2048), R(2048);
            double ppq = -2.0;
            bool finite = true;
            for (int b = 0; b < 300; ++b) {
                const int n = 1 + static_cast<int>(u(rng) * 2047);
                for (int i = 0; i < n; ++i) { L[static_cast<std::size_t>(i)] = (u(rng) - 0.5f) * 4.0f; R[static_cast<std::size_t>(i)] = (b % 7 == 0) ? 0.0f : 1e-30f; }
                Params p{u(rng) * 1.2f - 0.1f, u(rng), u(rng) * 1.2f - 0.1f, static_cast<int>(u(rng) * 12) - 1, static_cast<Shape>(static_cast<int>(u(rng) * 4.99f))};
                Pattern pat{};
                for (auto& s : pat) s = {u(rng) > 0.4f, u(rng)};
                const double bpm = (b % 50 == 0) ? 0.0 : 20.0 + u(rng) * 280.0;  // inclui BPM invalido
                Transport t{b % 9 != 0, b % 11 != 0, ppq, b % 13 != 0, bpm};
                const int st = e.process(L.data(), R.data(), n, pat, p, t);
                finite = finite && st >= 0 && st < kSteps;
                for (int i = 0; i < n; ++i) finite = finite && std::isfinite(L[static_cast<std::size_t>(i)]) && std::isfinite(R[static_cast<std::size_t>(i)]) &&
                                               std::abs(L[static_cast<std::size_t>(i)]) <= 2.0001f;
                ppq += (b % 37 == 0) ? -3.0 : n * 128.0 / 60.0 / sr;  // saltos na timeline (loop do Ableton)
            }
            EXPECT(finite, "finito e dentro da faixa, sr " + std::to_string(static_cast<int>(sr)));
        }
    }

    // ---------------- 10. transporte parado: continua cortando no BPM do projeto
    {
        std::vector<float> dc(96000, 1.0f);
        std::vector<int> steps;
        Params p; p.rate = 4;
        const auto o = runEngine(dc, 48000.0, 480, defaultPattern(), p, 120.0, 0.0, false, &steps);
        float mn = 1.0f, mx = 0.0f;
        for (std::size_t i = 4800; i < o.size(); ++i) { mn = std::min(mn, o[i]); mx = std::max(mx, o[i]); }
        EXPECT(mn < 0.02f && mx > 0.98f, "parado ainda corta");
        std::set<int> distinct(steps.begin(), steps.end());
        EXPECT(distinct.size() == 16, "parado percorre os 16 passos em 2 s a 120 BPM (4 batidas)");
    }
    {   // ao dar play, alinha com a timeline do host (passo pelo ppq do host, nao pelo relogio livre)
        GateEngine e; e.prepare(48000.0);
        std::vector<float> buf(100, 1.0f);
        e.process(buf.data(), nullptr, 100, defaultPattern(), Params{}, Transport{false, false, 0.0, true, 120.0});
        const int st = e.process(buf.data(), nullptr, 1, defaultPattern(), Params{}, Transport{true, true, 2.6, true, 120.0});
        EXPECT(st == 10, "play em ppq 2,6 => passo 10 (1/16)");
    }

    // ---------------- 11. triplets: 1/8T com 16 passos ocupa 16/3 batidas
    {
        std::vector<int> steps;
        std::vector<float> dc(static_cast<std::size_t>(48000.0 * 60.0 / 120.0 * (16.0 / 3.0)), 1.0f);
        Params p; p.rate = 7;
        runEngine(dc, 48000.0, 1, defaultPattern(), p, 120.0, 0.0, true, &steps);
        std::set<int> distinct(steps.begin(), steps.end());
        EXPECT(distinct.size() == 16 && steps.front() == 0 && steps.back() == 15, "1/8T percorre 16 passos em 16/3 batidas");
    }

    // ---------------- 12. presets de fabrica
    {
        std::set<std::string> names;
        for (const auto& fp : kFactoryPresets) {
            names.insert(fp.name);
            EXPECT(fp.rate >= 0 && fp.rate < kNumRates, std::string("rate ") + fp.name);
            EXPECT(static_cast<int>(fp.shape) >= 0 && static_cast<int>(fp.shape) < kNumShapes, std::string("shape ") + fp.name);
            EXPECT(fp.amount >= 0 && fp.amount <= 100 && fp.smooth >= 0 && fp.smooth <= 100 && fp.mix >= 0 && fp.mix <= 100, std::string("faixa ") + fp.name);
            int on = 0;
            for (float v : fp.steps) { EXPECT(v >= 0.0f && v <= 1.0f, std::string("nivel ") + fp.name); on += v > 0.0f; }
            EXPECT(on >= 3 && on <= 16, std::string("passos ligados ") + fp.name);
            const auto pat = presetPattern(fp);
            for (int i = 0; i < kSteps; ++i) EXPECT(pat[static_cast<std::size_t>(i)].on == (fp.steps[static_cast<std::size_t>(i)] > 0.0f), "padrao do preset");
            std::vector<float> noise(48000, 0.5f);
            const auto o = runEngine(noise, 48000.0, 512, pat, presetParams(fp), 128.0, 0.0, true);
            bool fin = true; float mn = 1.0f;
            for (float x : o) { fin = fin && std::isfinite(x); mn = std::min(mn, x); }
            EXPECT(fin && mn < 0.45f, std::string("preset produz corte audivel: ") + fp.name);
        }
        EXPECT(names.size() == static_cast<std::size_t>(kNumFactoryPresets), "nomes unicos");
        const char* expected[] = {"Techno Shutter", "Melodic Gate", "Rhythmic Flow", "Space Cut", "Minimal Pulse",
                                  "Progressive Motion", "Dark Groove", "Industrial Sequence", "Broken Rhythm", "Deep Stutter"};
        for (const char* n : expected) EXPECT(names.count(n) == 1, std::string("preset do documento: ") + n);
    }

    std::printf("%ld verificacoes, %ld falhas\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
