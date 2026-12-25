// EPINOX SHUTTER FX - validacao automatica do plugin (nao faz parte do plugin). Roda o processador de verdade com um
// host falso e confere: som igual ao nucleo testado, MIX 0 = original, estado salvo/restaurado, presets de fabrica e de
// usuario, varios sample rates e tamanhos de buffer, transporte parado, e a interface em varios tamanhos.
// Sai com codigo != 0 se algo falhar. Uso: ShutterPluginCheck
#include <juce_audio_utils/juce_audio_utils.h>

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Wfloat-equal"  // aqui comparamos de proposito bit a bit
#endif

#include <cstdio>
#include <random>

#include "PluginEditor.h"
#include "PluginProcessor.h"

namespace core = epinox::shutter::core;

static int g_checks = 0, g_fail = 0;
#define EXPECT(cond, ...)                                                                                     \
    do {                                                                                                      \
        ++g_checks;                                                                                           \
        if (!(cond)) {                                                                                        \
            ++g_fail;                                                                                         \
            std::printf("FALHOU linha %d: %s  %s\n", __LINE__, #cond, juce::String(__VA_ARGS__).toRawUTF8()); \
        }                                                                                                     \
    } while (0)

struct FakeHost final : juce::AudioPlayHead {
    double bpm = 128.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo p;
        p.setBpm(bpm);
        p.setPpqPosition(ppq);
        p.setIsPlaying(playing);
        p.setTimeSignature(TimeSignature{4, 4});
        return p;
    }
};

static void pump(int ms) {
    struct Stopper final : juce::Timer {
        void timerCallback() override {
            stopTimer();
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    } stopper;
    stopper.startTimer(ms);
    juce::MessageManager::getInstance()->runDispatchLoop();
}

static void setPlain(ShutterProcessor& p, const char* id, float v) {
    auto* prm = p.apvts.getParameter(id);
    prm->setValueNotifyingHost(prm->convertTo0to1(v));
}

// processa `seconds` de ruido estereo no plugin e, em paralelo, no nucleo puro; devolve a maior diferenca
static float compareWithCore(ShutterProcessor& p, double sr, int block, double seconds, bool playing, unsigned seed) {
    FakeHost host;
    host.playing = playing;
    p.setPlayHead(&host);
    p.setRateAndBufferSizeDetails(sr, block);
    p.prepareToPlay(sr, block);
    core::GateEngine ref;
    ref.prepare(sr);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    std::vector<float> rl(static_cast<std::size_t>(block)), rr(static_cast<std::size_t>(block));
    float maxDiff = 0.0f;
    const int blocks = static_cast<int>(seconds * sr / block);
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < block; ++i) {
            const float l = u(rng), r = u(rng);
            buf.setSample(0, i, l);
            buf.setSample(1, i, r);
            rl[static_cast<std::size_t>(i)] = l;
            rr[static_cast<std::size_t>(i)] = r;
        }
        core::Transport t{host.playing, true, host.ppq, true, host.bpm};
        std::array<core::Pattern, ShutterProcessor::kBanks> pats;
        const auto banks = p.banksForAudio(pats);  // os 4 padroes, o selecionado e a CADEIA
        p.processBlock(buf, midi);
        ref.process(rl.data(), rr.data(), block, banks, p.currentParams(), t, nullptr, nullptr, nullptr, 0);
        for (int i = 0; i < block; ++i) {
            maxDiff = std::max(maxDiff, std::abs(buf.getSample(0, i) - rl[static_cast<std::size_t>(i)]));
            maxDiff = std::max(maxDiff, std::abs(buf.getSample(1, i) - rr[static_cast<std::size_t>(i)]));
            if (!std::isfinite(buf.getSample(0, i)) || !std::isfinite(buf.getSample(1, i))) maxDiff = 1e9f;
        }
        host.ppq += block * host.bpm / 60.0 / sr;
    }
    p.setPlayHead(nullptr);
    return maxDiff;
}

// Grava PNGs da interface (usado no CI para conferir o layout): ShutterPluginCheck --snapshot <pasta>
static int snapshots(const juce::File& dir) {
    dir.createDirectory();
    ShutterProcessor p;
    p.applyFactoryPreset(0);
    FakeHost host;
    p.setPlayHead(&host);
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    std::mt19937 rng(5);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    long t = 0;
    auto feed = [&](int blocks) {  // musica de teste: kick a cada batida + chimbal, para a forma de onda aparecer
        for (int b = 0; b < blocks; ++b) {
            for (int i = 0; i < 512; ++i, ++t) {
                const double beat = std::fmod(static_cast<double>(t) * 128.0 / 60.0 / 48000.0, 1.0);
                const float kick = static_cast<float>(0.8 * std::exp(-beat * 9.0) * std::sin(2.0 * 3.14159265 * 55.0 * beat * 0.469));
                const float hat = 0.25f * u(rng) * static_cast<float>(std::exp(-std::fmod(beat * 2.0, 1.0) * 12.0));
                buf.setSample(0, i, kick + hat);
                buf.setSample(1, i, kick + hat * 0.8f);
            }
            p.processBlock(buf, midi);
            host.ppq += 512 * 128.0 / 60.0 / 48000.0;
        }
    };
    feed(400);
    std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
    auto* ed = dynamic_cast<ShutterEditor*>(base.get());
    pump(200);
    auto save = [&](const juce::String& name) {
        feed(200);
        ed->syncNow();
        pump(60);
        const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out(dir.getChildFile("shutter-ui-" + name + ".png"));
        out.setPosition(0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream(img, out);
    };
    for (int w : {960, 1366}) {
        ed->setSize(w, w * ShutterEditor::kBaseH / ShutterEditor::kBaseW);
        save(juce::String(w));
    }
    ed->setSize(960, 540);
    auto findPreset = [](const char* n) { for (int i = 0; i < core::kNumFactoryPresets; ++i) if (juce::String(core::kFactoryPresets[static_cast<std::size_t>(i)].name) == n) return i; return 0; };
    ed->choosePresetRow(findPreset("Ratchet Run"));
    ed->clickLane(2);
    save("sequencer-repeat");
    ed->choosePresetRow(findPreset("Warehouse Chop"));
    save("gate-32");
    ed->choosePresetRow(findPreset("Build Roll"));
    ed->clickLane(2);
    save("stutter");
    ed->choosePresetRow(findPreset("Kick Ducker"));
    save("trigger-audio");
    // v1.2
    ed->choosePresetRow(findPreset("Acid Filter Steps"));
    ed->clickLane(static_cast<int>(Lane::Filter));
    ed->clickPage(static_cast<int>(Page::Band));
    save("filtro-banda");
    ed->choosePresetRow(findPreset("Pan Ping Gate"));
    ed->clickLane(static_cast<int>(Lane::Pan));
    ed->clickPage(static_cast<int>(Page::Echo));
    save("pan-eco");
    ed->choosePresetRow(findPreset("Pitch Dive Glitch"));
    ed->clickLane(static_cast<int>(Lane::Pitch));
    save("stutter-pitch");
    ed->clickLane(static_cast<int>(Lane::Reverse));
    save("stutter-reverso");
    ed->choosePresetRow(findPreset("Shape Shifter"));
    ed->clickLane(static_cast<int>(Lane::Shape));
    save("forma");
    ed->choosePresetRow(findPreset("Chain A-B Break"));
    ed->clickPage(static_cast<int>(Page::Motion));
    save("cadeia");
    p.setPlayHead(nullptr);
    std::printf("capturas em %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI juceInit;
    if (argc >= 3 && juce::String(argv[1]) == "--snapshot") return snapshots(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));

    // ---------------- 1. parametros e padrao inicial
    {
        ShutterProcessor p;
        EXPECT(p.getName() == "EPINOX SHUTTER FX", "nome");
        EXPECT(p.getParameters().size() == 21, "21 parametros automatizaveis: " + juce::String(p.getParameters().size()));
        EXPECT(p.acceptsMidi() && !p.producesMidi(), "aceita MIDI (trigger), nao gera");
        EXPECT(p.getBusCount(true) == 2 && !p.getBus(true, 1)->isEnabled(), "sidechain existe e comeca desligado");
        const auto pr = p.currentParams();
        EXPECT(std::abs(pr.amount - 1.0f) < 1e-6f && std::abs(pr.smooth - 0.12f) < 1e-6f && std::abs(pr.mix - 1.0f) < 1e-6f, "valores padrao");
        EXPECT(pr.rate == core::kDefaultRate && pr.shape == core::Shape::Square, "rate 1/16, shape Square");
        const auto pat = p.getPattern();
        const auto def = core::defaultPattern();
        for (int i = 0; i < core::kMaxSteps; ++i) EXPECT(pat[static_cast<std::size_t>(i)].on == def[static_cast<std::size_t>(i)].on, "padrao inicial");
        EXPECT(pr.mode == core::Mode::Gate && pr.length == 16 && pr.swing == 0.0f && pr.trigger == core::Trigger::Sync && p.currentBank() == 0, "padroes da v0.1 nos novos parametros");
        EXPECT(p.isBusesLayoutSupported({{juce::AudioChannelSet::stereo()}, {juce::AudioChannelSet::stereo()}}), "estereo");
        EXPECT(p.isBusesLayoutSupported({{juce::AudioChannelSet::mono()}, {juce::AudioChannelSet::mono()}}), "mono");
        EXPECT(!p.isBusesLayoutSupported({{juce::AudioChannelSet::mono()}, {juce::AudioChannelSet::stereo()}}), "mono->estereo nao");
    }

    // ---------------- 2. o som do plugin e exatamente o do nucleo testado, em varias taxas e buffers
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (int block : {1, 32, 64, 128, 441, 512, 2048}) {
            ShutterProcessor p;
            p.applyFactoryPreset(1);  // Melodic Gate: Bell, niveis variados
            const float d = compareWithCore(p, sr, block, block == 1 ? 0.2 : 1.0, true, static_cast<unsigned>(block));
            EXPECT(d == 0.0f, "plugin == nucleo, sr " + juce::String(sr) + " bloco " + juce::String(block) + " diff " + juce::String(d));
        }
    }

    // ---------------- 3. transporte parado continua cortando
    {
        ShutterProcessor p;
        FakeHost host;
        host.playing = false;
        p.setPlayHead(&host);
        p.prepareToPlay(48000.0, 480);
        juce::AudioBuffer<float> buf(2, 480);
        juce::MidiBuffer midi;
        float mn = 1.0f, mx = 0.0f;
        for (int b = 0; b < 200; ++b) {
            for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill(buf.getWritePointer(ch), 1.0f, 480);
            p.processBlock(buf, midi);
            if (b > 20)
                for (int i = 0; i < 480; ++i) { mn = std::min(mn, buf.getSample(0, i)); mx = std::max(mx, buf.getSample(0, i)); }
        }
        EXPECT(mn < 0.02f && mx > 0.98f, "parado ainda corta no BPM do projeto");
        p.setPlayHead(nullptr);
    }

    // ---------------- 4. MIX 0: som original, bit a bit; sem playhead tambem funciona
    {
        ShutterProcessor p;
        setPlain(p, pid::mix, 0.0f);
        p.prepareToPlay(48000.0, 256);
        std::mt19937 rng(5);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        juce::AudioBuffer<float> buf(2, 256), orig(2, 256);
        juce::MidiBuffer midi;
        bool exact = true;
        for (int b = 0; b < 100; ++b) {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i) buf.setSample(ch, i, u(rng));
            orig.makeCopyOf(buf);
            p.processBlock(buf, midi);  // sem playhead (host nenhum)
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 256; ++i) exact = exact && buf.getSample(ch, i) == orig.getSample(ch, i);
        }
        EXPECT(exact, "MIX 0 = original");
        juce::AudioBuffer<float> empty(2, 0);
        p.processBlock(empty, midi);  // bloco de 0 amostras nao derruba
        EXPECT(true, "bloco vazio");
    }

    // ---------------- 5. estado do projeto: salva e restaura parametros, padrao e nome do preset
    {
        ShutterProcessor a;
        a.applyFactoryPreset(7);
        setPlain(a, pid::amount, 63.0f);
        a.setStep(3, core::Step{false, 0.42f, 0.5f, 3, 0.7f});
        a.setStep(5, core::Step{true, 0.17f, 0.9f, 6, 0.25f});
        a.setStep(2, 20, core::Step{true, 0.33f, 0.4f, 2, 0.6f});  // padrao C, passo 21
        setPlain(a, pid::mode, 3.0f);
        setPlain(a, pid::length, 27.0f);
        setPlain(a, pid::swing, 41.0f);
        setPlain(a, pid::trigger, 1.0f);
        setPlain(a, pid::sens, 66.0f);
        setPlain(a, pid::bank, 2.0f);
        juce::MemoryBlock mb;
        a.getStateInformation(mb);
        ShutterProcessor b;
        b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
        const auto pa = a.currentParams(), pb = b.currentParams();
        EXPECT(std::abs(pa.amount - pb.amount) < 1e-4f && std::abs(pa.smooth - pb.smooth) < 1e-4f && std::abs(pa.mix - pb.mix) < 1e-4f, "parametros restaurados");
        EXPECT(pa.rate == pb.rate && pa.shape == pb.shape, "rate/shape restaurados");
        EXPECT(pb.mode == core::Mode::Sequencer && pb.length == 27 && std::abs(pb.swing - 0.41f) < 1e-4f && pb.trigger == core::Trigger::Audio &&
                   std::abs(pb.sens - 0.66f) < 1e-4f && b.currentBank() == 2,
               "modo, passos, swing, trigger, sens e padrao restaurados");
        for (int i = 0; i < core::kMaxSteps; ++i) {
            for (int bk = 0; bk < ShutterProcessor::kBanks; ++bk) {
                const auto sa = a.getStep(bk, i), sb = b.getStep(bk, i);
                EXPECT(sa.on == sb.on && std::abs(sa.level - sb.level) < 1e-6f && std::abs(sa.gate - sb.gate) < 1e-6f && sa.repeat == sb.repeat &&
                           std::abs(sa.chance - sb.chance) < 1e-6f,
                       "padrao " + juce::String(bk) + " passo " + juce::String(i) + " restaurado");
            }
        }
        EXPECT(b.presetName() == a.presetName(), "nome do preset restaurado");
        // salvar duas vezes nao acumula copias do padrao no estado
        juce::MemoryBlock mb2;
        b.getStateInformation(mb2);
        auto xml = juce::AudioProcessor::getXmlFromBinary(mb2.getData(), static_cast<int>(mb2.getSize()));
        EXPECT(xml != nullptr && xml->getNumChildElements() > 0, "estado e XML valido");
        int patterns = 0;
        if (xml != nullptr)
            for (auto* c : xml->getChildIterator()) patterns += c->hasTagName("PATTERN") ? 1 : 0;
        EXPECT(patterns == ShutterProcessor::kBanks, "um PATTERN por padrao (A-D) no estado: " + juce::String(patterns));
        // estado lixo nao derruba e nao muda nada
        const char junk[] = "nada a ver com o plugin";
        b.setStateInformation(junk, static_cast<int>(sizeof(junk)));
        EXPECT(b.getStep(5).level == a.getStep(5).level, "estado invalido ignorado");
    }

    // ---------------- 6. presets de fabrica aplicam tudo
    for (int k = 0; k < core::kNumFactoryPresets; ++k) {
        ShutterProcessor p;
        p.applyFactoryPreset(k);
        const auto& fp = core::kFactoryPresets[static_cast<std::size_t>(k)];
        const auto pr = p.currentParams();
        EXPECT(std::abs(pr.amount * 100.0f - fp.amount) < 0.11f && std::abs(pr.smooth * 100.0f - fp.smooth) < 0.11f && std::abs(pr.mix * 100.0f - fp.mix) < 0.11f,
               juce::String("parametros do preset ") + fp.name);
        EXPECT(pr.rate == fp.rate && pr.shape == fp.shape, juce::String("rate/shape do preset ") + fp.name);
        const auto pat = core::presetPattern(fp);
        for (int i = 0; i < core::kMaxSteps; ++i)
            EXPECT(p.getStep(i).on == pat[static_cast<std::size_t>(i)].on && std::abs(p.getStep(i).level - pat[static_cast<std::size_t>(i)].level) < 1e-6f &&
                       std::abs(p.getStep(i).gate - pat[static_cast<std::size_t>(i)].gate) < 1e-6f && p.getStep(i).repeat == pat[static_cast<std::size_t>(i)].repeat &&
                       std::abs(p.getStep(i).chance - pat[static_cast<std::size_t>(i)].chance) < 1e-6f,
                   juce::String("padrao do preset ") + fp.name);
        EXPECT(p.presetName() == fp.name, "nome");
        EXPECT(compareWithCore(p, 48000.0, 512, 0.5, true, static_cast<unsigned>(k)) == 0.0f, juce::String("som do preset ") + fp.name);
    }

    // ---------------- 7. presets do usuario: salvar, listar, carregar
    {
        const juce::String name = "ZZ Teste Validacao " + juce::String(juce::Random::getSystemRandom().nextInt(1000000));
        ShutterProcessor a;
        a.applyFactoryPreset(3);
        setPlain(a, pid::smooth, 44.0f);
        setPlain(a, pid::rate, 7.0f);
        a.setStep(0, core::Step{false, 0.3f, 0.5f, 4, 0.8f});
        a.setStep(9, core::Step{true, 0.66f, 0.35f, 7, 0.45f});
        a.setStep(3, 30, core::Step{true, 0.12f, 0.2f, 2, 0.9f});
        setPlain(a, pid::mode, 1.0f);
        setPlain(a, pid::length, 31.0f);
        setPlain(a, pid::bank, 3.0f);
        juce::File f;
        EXPECT(a.saveUserPreset(name, &f), "salvou preset em " + ShutterProcessor::userPresetDirectory().getFullPathName());
        EXPECT(f.existsAsFile(), "arquivo existe");
        EXPECT(a.userPresetFiles().contains(f), "aparece na lista");
        ShutterProcessor b;
        EXPECT(b.loadUserPreset(f), "carregou");
        EXPECT(std::abs(b.currentParams().smooth - 0.44f) < 1e-3f && b.currentParams().rate == 7, "parametros do preset de usuario");
        for (int i = 0; i < core::kMaxSteps; ++i)
            for (int bk = 0; bk < ShutterProcessor::kBanks; ++bk)
                EXPECT(b.getStep(bk, i).on == a.getStep(bk, i).on && std::abs(b.getStep(bk, i).level - a.getStep(bk, i).level) < 1e-4f &&
                           std::abs(b.getStep(bk, i).gate - a.getStep(bk, i).gate) < 1e-4f && b.getStep(bk, i).repeat == a.getStep(bk, i).repeat &&
                           std::abs(b.getStep(bk, i).chance - a.getStep(bk, i).chance) < 1e-4f,
                       "passo do preset de usuario");
        EXPECT(b.currentParams().mode == core::Mode::Stutter && b.currentParams().length == 31 && b.currentBank() == 3, "modo/passos/padrao do preset de usuario");
        EXPECT(b.presetName() == name, "nome do preset de usuario");
        EXPECT(!a.saveUserPreset("   "), "nome vazio recusado");
        f.deleteFile();
        auto bad = juce::File::createTempFile(".epxshutter");
        bad.replaceWithText("<lixo/>");
        EXPECT(!b.loadUserPreset(bad), "arquivo invalido recusado");
        bad.deleteFile();
    }

    // ---------------- 8. interface: cria, escala, troca preset pela lista e pelas setas, nada fora da janela
    {
        ShutterProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> base(p.createEditor());
        auto* ed = dynamic_cast<ShutterEditor*>(base.get());
        EXPECT(ed != nullptr, "createEditor");
        if (ed != nullptr) {
            EXPECT(ed->getWidth() == ShutterEditor::kBaseW && ed->getHeight() == ShutterEditor::kBaseH, "tamanho inicial 960x540");
            for (int w : {576, 768, 960, 1152, 1366, 1440}) {
                ed->setSize(w, w * ShutterEditor::kBaseH / ShutterEditor::kBaseW);
                pump(20);
                const auto area = ed->getLocalBounds();
                for (auto* c : ed->controls()) {
                    EXPECT(area.contains(c->getBounds()), "controle dentro da janela em " + juce::String(w) + ": " + c->getBounds().toString());
                    EXPECT(c->getWidth() > 0 && c->getHeight() > 0, "controle visivel");
                }
                // nenhum controle sobreposto a outro (exceto o nome sobre a caixa, que e desenho)
                auto ctrls = ed->controls();
                for (int i = 0; i < ctrls.size(); ++i)
                    for (int j = i + 1; j < ctrls.size(); ++j)
                        EXPECT(!ctrls[i]->getBounds().intersects(ctrls[j]->getBounds()), "sobreposicao em " + juce::String(w) + " entre " + juce::String(i) + " e " + juce::String(j));
                const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
                EXPECT(img.isValid() && img.getWidth() == ed->getWidth(), "desenho da interface");
            }
            EXPECT(ed->numPresetRows() >= core::kNumFactoryPresets, "lista de presets");
            ed->choosePresetRow(4);
            EXPECT(p.presetName() == core::kFactoryPresets[4].name, "lista aplica o preset");
            ed->stepPreset(+1);
            EXPECT(p.presetName() == core::kFactoryPresets[5].name, "seta > vai para o proximo");
            ed->stepPreset(-1);
            ed->stepPreset(-1);
            EXPECT(p.presetName() == core::kFactoryPresets[3].name, "seta < volta");
            ed->choosePresetRow(0);
            ed->stepPreset(-1);
            EXPECT(ed->numPresetRows() == core::kNumFactoryPresets ? p.presetName() == core::kFactoryPresets[core::kNumFactoryPresets - 1].name : true, "seta < no primeiro da a volta");
            // edicao na matriz com o mouse: arrastar define nivel, LED liga/desliga
            ed->choosePresetRow(0);  // Techno Shutter: GATE, 16 passos
            ed->syncNow();
            auto& m = ed->matrix();
            ed->setSize(ShutterEditor::kBaseW, ShutterEditor::kBaseH);
            pump(20);
            const auto bar = m.barBounds(6);
            const auto src = juce::Desktop::getInstance().getMainMouseSource();
            auto ev = [&](juce::Point<float> pt, juce::ModifierKeys mods) {
                return juce::MouseEvent(src, pt, mods, 1.0f, 0, 0, 0, 0, &m, &m, juce::Time::getCurrentTime(), pt, juce::Time::getCurrentTime(), 1, false);
            };
            const juce::Point<float> at(bar.getCentreX(), bar.getY() + bar.getHeight() * 0.25f);
            m.mouseDown(ev(at, juce::ModifierKeys::leftButtonModifier));
            m.mouseUp(ev(at, juce::ModifierKeys::leftButtonModifier));
            EXPECT(p.getStep(6).on && std::abs(p.getStep(6).level - 0.75f) < 0.03f, "arrastar na barra define 75%: " + juce::String(p.getStep(6).level));
            const auto led = m.ledBounds(6);
            const bool before = p.getStep(6).on;
            m.mouseDown(ev(led.getCentre(), juce::ModifierKeys::leftButtonModifier));
            m.mouseUp(ev(led.getCentre(), juce::ModifierKeys::leftButtonModifier));
            EXPECT(p.getStep(6).on != before, "LED liga/desliga");
            // arrastar pelos LEDs pinta varios passos com o mesmo estado
            const bool target = !p.getStep(0).on;
            m.mouseDown(ev(m.ledBounds(0).getCentre(), juce::ModifierKeys::leftButtonModifier));
            for (int i = 1; i < 4; ++i) m.mouseDrag(ev(m.ledBounds(i).getCentre(), juce::ModifierKeys::leftButtonModifier));
            m.mouseUp(ev(m.ledBounds(3).getCentre(), juce::ModifierKeys::leftButtonModifier));
            bool same = true;
            for (int i = 0; i < 4; ++i) same = same && p.getStep(i).on == target;
            EXPECT(same, "arrastar pelos LEDs pinta 4 passos");

            // abas de modo e faixas: cada modo mostra so as faixas que usa
            const bool lanesGate[] = {true, false, false, true}, lanesStut[] = {true, false, true, true}, lanesRhy[] = {true, false, false, true}, lanesSeq[] = {true, true, true, true};
            const bool* expect[] = {lanesGate, lanesStut, lanesRhy, lanesSeq};
            for (int md = 0; md < 4; ++md) {
                ed->clickMode(md);
                ed->syncNow();
                EXPECT(p.currentParams().mode == static_cast<core::Mode>(md), "aba de modo " + juce::String(md));
                for (int l = 0; l < 4; ++l) EXPECT(ed->laneVisible(l) == expect[md][l], "faixa " + juce::String(l) + " no modo " + juce::String(md));
                const auto area = ed->getLocalBounds();
                auto ctrls = ed->controls();
                for (int i = 0; i < ctrls.size(); ++i) {
                    EXPECT(area.contains(ctrls[i]->getBounds()), "controle dentro da janela no modo " + juce::String(md));
                    for (int j = i + 1; j < ctrls.size(); ++j)
                        EXPECT(!ctrls[i]->getBounds().intersects(ctrls[j]->getBounds()), "sobreposicao no modo " + juce::String(md) + ": " + juce::String(i) + "/" + juce::String(j));
                }
            }
            // SEQUENCER: faixa REPEAT editada com o mouse
            ed->clickMode(3);
            ed->clickLane(2);
            ed->syncNow();
            EXPECT(m.lane() == Lane::Repeat, "faixa REPEAT selecionada");
            {
                const auto b8 = m.barBounds(8);
                const juce::Point<float> top(b8.getCentreX(), b8.getY() + 1.0f);
                m.mouseDown(ev(top, juce::ModifierKeys::leftButtonModifier));
                m.mouseUp(ev(top, juce::ModifierKeys::leftButtonModifier));
                EXPECT(p.getStep(8).repeat == 8, "REPEAT no topo = 8: " + juce::String(p.getStep(8).repeat));
            }
            // STUTTER esconde GATE: a faixa escolhida volta para NIVEL se sumir
            ed->clickLane(1);
            ed->clickMode(1);
            ed->syncNow();
            EXPECT(m.lane() == Lane::Level, "faixa GATE some no STUTTER e volta para NIVEL");
            // 32 passos = duas linhas; passos alem do LENGTH nao sao editaveis
            ed->chooseLength(32);
            ed->syncNow();
            EXPECT(p.currentParams().length == 32 && m.rows() == 2, "32 passos em duas linhas");
            {
                const auto b25 = m.barBounds(25);
                const juce::Point<float> mid(b25.getCentreX(), b25.getCentreY());
                m.mouseDown(ev(mid, juce::ModifierKeys::leftButtonModifier));
                m.mouseUp(ev(mid, juce::ModifierKeys::leftButtonModifier));
                EXPECT(p.getStep(25).on && std::abs(p.getStep(25).level - 0.5f) < 0.06f, "edita o passo 26 na segunda linha: " + juce::String(p.getStep(25).level));
            }
            ed->chooseLength(5);
            ed->syncNow();
            EXPECT(m.rows() == 1, "5 passos = uma linha");
            {
                const auto st9 = p.getStep(9);
                const auto b9 = m.barBounds(9);
                m.mouseDown(ev({b9.getCentreX(), b9.getY() + 3.0f}, juce::ModifierKeys::leftButtonModifier));
                m.mouseUp(ev({b9.getCentreX(), b9.getY() + 3.0f}, juce::ModifierKeys::leftButtonModifier));
                EXPECT(p.getStep(9).level == st9.level && p.getStep(9).on == st9.on, "passo alem do LENGTH nao e editado");
            }
            // padroes A-D, RANDOM, LIMPAR, copia com Shift
            ed->clickBank(1);
            ed->syncNow();
            EXPECT(p.currentBank() == 1, "botao B seleciona o padrao B");
            ed->clickClear();
            bool allOff = true;
            for (int i = 0; i < core::kMaxSteps; ++i) allOff = allOff && !p.getStep(1, i).on;
            EXPECT(allOff, "LIMPAR desliga o padrao B");
            bool aUntouched = false;
            for (int i = 0; i < core::kMaxSteps; ++i) aUntouched = aUntouched || p.getStep(0, i).on;
            EXPECT(aUntouched, "LIMPAR nao mexe no padrao A");
            ed->clickRandom();
            int onCount = 0;
            for (int i = 0; i < core::kMaxSteps; ++i) onCount += p.getStep(1, i).on;
            EXPECT(onCount > 0, "RANDOM liga passos no padrao B");
            p.copyPattern(1, 3);
            bool copied = true;
            for (int i = 0; i < core::kMaxSteps; ++i) copied = copied && p.getStep(3, i).on == p.getStep(1, i).on && p.getStep(3, i).level == p.getStep(1, i).level;
            EXPECT(copied, "copiar padrao B para D");
            ed->clickBank(0);
            ed->setSize(1366, 1366 * ShutterEditor::kBaseH / ShutterEditor::kBaseW);
            pump(50);
            const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
            EXPECT(img.isValid(), "desenho com 32 passos/sequencer");
            pump(100);
        }
    }

    // ---------------- 10. trigger por MIDI pelo processBlock: note-on reinicia o padrao na amostra exata
    {
        ShutterProcessor p;
        setPlain(p, pid::trigger, 2.0f);
        FakeHost host;
        p.setPlayHead(&host);
        p.prepareToPlay(48000.0, 480);
        juce::AudioBuffer<float> buf(2, 480);
        juce::MidiBuffer midi;
        int firstStepAfter = -1;
        core::Engine ref;
        ref.prepare(48000.0);
        float maxDiff = 0.0f;
        for (int b = 0; b < 100; ++b) {
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(buf.getWritePointer(c), 0.7f, 480);
            midi.clear();
            const int at = 123;
            if (b == 50) midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(100)), at);
            if (b == 50) midi.addEvent(juce::MidiMessage::noteOff(1, 36), at + 50);
            p.processBlock(buf, midi);
            std::vector<float> rl(480, 0.7f), rr(480, 0.7f);
            int trig[] = {at};
            ref.process(rl.data(), rr.data(), 480, p.getPattern(), p.currentParams(), core::Transport{true, true, host.ppq, true, host.bpm}, nullptr, nullptr,
                        b == 50 ? trig : nullptr, b == 50 ? 1 : 0);
            for (int i = 0; i < 480; ++i) maxDiff = std::max(maxDiff, std::abs(buf.getSample(0, i) - rl[static_cast<std::size_t>(i)]));
            if (b == 50) firstStepAfter = p.playingStep();
            EXPECT(midi.isEmpty(), "o plugin nao repassa MIDI (efeito de audio)");
            host.ppq += 480 * host.bpm / 60.0 / 48000.0;
        }
        EXPECT(p.triggerCount() == 1, "um note-on => um trigger: " + juce::String(p.triggerCount()));
        EXPECT(maxDiff == 0.0f, "plugin == nucleo com trigger MIDI: " + juce::String(maxDiff));
        EXPECT(firstStepAfter == 0, "logo depois do note-on o padrao esta no passo 0 (bloco de 480 = 0,6 passo): " + juce::String(firstStepAfter));
        p.setPlayHead(nullptr);
    }

    // ---------------- 11. sidechain ligado + trigger por audio: ataques no sidechain reiniciam o padrao
    {
        ShutterProcessor p;
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference(1) = juce::AudioChannelSet::stereo();
        EXPECT(p.setBusesLayout(layout), "liga o sidechain estereo");
        setPlain(p, pid::trigger, 1.0f);
        FakeHost host;
        p.setPlayHead(&host);
        p.setRateAndBufferSizeDetails(48000.0, 512);
        p.prepareToPlay(48000.0, 512);
        EXPECT(p.getTotalNumInputChannels() == 4, "4 canais de entrada (2 + sidechain 2)");
        juce::AudioBuffer<float> buf(4, 512);
        juce::MidiBuffer midi;
        for (int b = 0; b < 200; ++b) {
            buf.clear();
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(buf.getWritePointer(c), 0.5f, 512);
            if (b % 20 == 5)
                for (int c = 2; c < 4; ++c)
                    for (int i = 100; i < 160; ++i) buf.setSample(c, i, 0.9f);
            p.processBlock(buf, midi);
            host.ppq += 512 * host.bpm / 60.0 / 48000.0;
        }
        EXPECT(p.sidechainConnected(), "sidechain detectado");
        EXPECT(p.triggerCount() == 10, "10 ataques no sidechain => 10 triggers: " + juce::String(p.triggerCount()));
        // os ataques no sidechain nao vazam para a saida
        bool clean = true;
        for (int i = 0; i < 512; ++i) clean = clean && std::abs(buf.getSample(0, i)) <= 0.5001f;
        EXPECT(clean, "saida so com o sinal principal");
        p.setPlayHead(nullptr);
    }

    // ---------------- 12. projeto e preset da v0.1 abrem na v1.0 (um padrao de 16 passos vira A-D)
    {
        juce::ValueTree st("EPINOX_SHUTTER_FX");
        auto pv = [&](const char* id, double v) { juce::ValueTree c("PARAM"); c.setProperty("id", id, nullptr); c.setProperty("value", v, nullptr); st.appendChild(c, nullptr); };
        pv("amount", 72.0); pv("smooth", 9.0); pv("rate", 3.0); pv("shape", 3.0); pv("mix", 88.0);
        juce::ValueTree pt("PATTERN");
        pt.setProperty("steps", 16, nullptr);
        for (int i = 0; i < 16; ++i) { pt.setProperty("on" + juce::String(i), i % 3 == 0, nullptr); pt.setProperty("lv" + juce::String(i), 0.25 + 0.05 * i, nullptr); }
        st.appendChild(pt, nullptr);
        st.setProperty("presetName", "Projeto Antigo", nullptr);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary(*st.createXml(), mb);
        ShutterProcessor p;
        p.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
        const auto pr = p.currentParams();
        EXPECT(std::abs(pr.amount - 0.72f) < 1e-4f && std::abs(pr.mix - 0.88f) < 1e-4f && pr.rate == 3 && pr.shape == core::Shape::Bell, "parametros do projeto v0.1");
        EXPECT(pr.mode == core::Mode::Gate && pr.length == 16 && pr.trigger == core::Trigger::Sync, "projeto v0.1 abre em GATE/16/SYNC");
        bool ok = true;
        for (int bk = 0; bk < ShutterProcessor::kBanks; ++bk)
            for (int i = 0; i < 16; ++i) ok = ok && p.getStep(bk, i).on == (i % 3 == 0) && std::abs(p.getStep(bk, i).level - static_cast<float>(0.25 + 0.05 * i)) < 1e-5f;
        EXPECT(ok, "padrao v0.1 em A-D");
        EXPECT(p.presetName() == "Projeto Antigo", "nome do preset do projeto v0.1");

        auto f = juce::File::createTempFile(".epxshutter");
        f.replaceWithText("<EPINOX_SHUTTER_PRESET schema=\"1\" name=\"Antigo\" mode=\"Gate\" amount=\"55\" smooth=\"20\" mix=\"90\" rate=\"1/8\" shape=\"Bell\">"
                          "<STEP index=\"0\" on=\"1\" level=\"0.4\"/><STEP index=\"1\" on=\"0\" level=\"0.9\"/></EPINOX_SHUTTER_PRESET>");
        ShutterProcessor q;
        EXPECT(q.loadUserPreset(f), "preset schema 1 carrega");
        EXPECT(std::abs(q.currentParams().amount - 0.55f) < 1e-3f && q.currentParams().rate == 3 && q.getStep(2, 0).on && std::abs(q.getStep(3, 0).level - 0.4f) < 1e-5f && !q.getStep(1, 1).on,
               "preset schema 1 vale para A-D");
        f.deleteFile();
    }

    // ---------------- 13. automacao do padrao (A-D) troca o som na hora, sem nota presa nem NaN
    {
        ShutterProcessor p;
        p.setPattern(1, [] { core::Pattern x{}; for (auto& s : x) s.on = false; return x; }());
        FakeHost host;
        p.setPlayHead(&host);
        p.prepareToPlay(48000.0, 256);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        float lastA = 0.0f, lastB = 1.0f;
        for (int b = 0; b < 400; ++b) {
            setPlain(p, pid::bank, b < 200 ? 0.0f : 1.0f);
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(buf.getWritePointer(c), 1.0f, 256);
            p.processBlock(buf, midi);
            if (b == 150) lastA = buf.getMagnitude(0, 0, 256);
            if (b == 399) lastB = buf.getMagnitude(0, 0, 256);
            host.ppq += 256 * host.bpm / 60.0 / 48000.0;
        }
        EXPECT(lastA > 0.9f && lastB < 1e-3f, "padrao A toca, padrao B (vazio) silencia: " + juce::String(lastA) + " / " + juce::String(lastB));
        p.setPlayHead(nullptr);
    }


    // ---------------- 14. v1.2: faixas novas, banda, eco, evolve, cadeia, notas MIDI, MIDI do padrao, paginas
    {
        // valores padrao neutros (projeto/preset antigo soa igual)
        ShutterProcessor p;
        const auto pr = p.currentParams();
        EXPECT(pr.band == core::Band::Full && pr.echoMix == 0.0f && pr.evolve == 0.0f && p.apvts.getRawParameterValue(pid::chain)->load() < 0.5f,
               "recursos da v1.2 desligados por padrao");
        const auto st0 = p.getStep(0);
        EXPECT(st0.cutoff == 1.0f && st0.pan == 0.0f && st0.pitch == 0.0f && !st0.reverse && st0.shape == -1, "faixas novas neutras por padrao");

        // estado: salva e restaura faixas novas, cadeia e parametros novos
        ShutterProcessor a;
        core::Step s;
        s.on = true;
        s.level = 0.7f;
        s.cutoff = 0.42f;
        s.pan = -0.6f;
        s.pitch = -7.0f;
        s.reverse = true;
        s.shape = 4;
        a.setStep(2, 9, s);
        a.setChain(6, {0, 1, 1, 3, 2, 0, 0, 0});
        setPlain(a, pid::band, 2.0f);
        setPlain(a, pid::xlow, 220.0f);
        setPlain(a, pid::xhigh, 4100.0f);
        setPlain(a, pid::reso, 66.0f);
        setPlain(a, pid::evolve, 35.0f);
        setPlain(a, pid::evolveBars, 1.0f);
        setPlain(a, pid::chain, 1.0f);
        setPlain(a, pid::echoRate, 7.0f);
        setPlain(a, pid::echoFb, 72.0f);
        setPlain(a, pid::echoMix, 40.0f);
        juce::MemoryBlock mb;
        a.getStateInformation(mb);
        ShutterProcessor b;
        b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
        const auto sb = b.getStep(2, 9);
        EXPECT(std::abs(sb.cutoff - 0.42f) < 1e-5f && std::abs(sb.pan + 0.6f) < 1e-5f && sb.pitch == -7.0f && sb.reverse && sb.shape == 4, "faixas novas restauradas do projeto");
        EXPECT(b.chainLength() == 6 && b.chainSlot(3) == 3 && b.chainSlot(4) == 2, "cadeia restaurada do projeto");
        const auto pb = b.currentParams();
        EXPECT(pb.band == core::Band::Mid && std::abs(pb.xLow - 220.0f) < 0.6f && std::abs(pb.xHigh - 4100.0f) < 0.6f && std::abs(pb.reso - 0.66f) < 1e-3f &&
                   std::abs(pb.evolve - 0.35f) < 1e-3f && pb.evolveBars == 1 && pb.echoRate == 7 && std::abs(pb.echoFeedback - 0.72f) < 1e-3f &&
                   std::abs(pb.echoMix - 0.4f) < 1e-3f && b.apvts.getRawParameterValue(pid::chain)->load() > 0.5f,
               "parametros da v1.2 restaurados");
        EXPECT(compareWithCore(b, 48000.0, 512, 1.0, true, 99) == 0.0f, "v1.2: plugin == nucleo com tudo ligado (banda, eco, evolve, cadeia)");
        EXPECT(compareWithCore(b, 44100.0, 1, 0.1, true, 98) == 0.0f, "v1.2: plugin == nucleo, blocos de 1 amostra");

        // projeto da v1.1 (sem as propriedades novas): faixas neutras
        {
            juce::MemoryBlock old;
            ShutterProcessor c;
            c.getStateInformation(old);
            auto xml = juce::AudioProcessor::getXmlFromBinary(old.getData(), static_cast<int>(old.getSize()));
            for (auto* pe : xml->getChildWithTagNameIterator("PATTERN"))
                for (int i = 0; i < core::kMaxSteps; ++i)
                    for (const char* k : {"ct", "pn", "pt", "rv", "sh"}) pe->removeAttribute(juce::String(k) + juce::String(i));
            if (auto* ch = xml->getChildByName("CHAIN")) xml->removeChildElement(ch, true);
            juce::MemoryBlock mb2;
            juce::AudioProcessor::copyXmlToBinary(*xml, mb2);
            ShutterProcessor d;
            d.setStep(0, 0, s);  // sujo antes de carregar
            d.setStateInformation(mb2.getData(), static_cast<int>(mb2.getSize()));
            const auto x = d.getStep(0, 0);
            EXPECT(x.cutoff == 1.0f && x.pan == 0.0f && x.pitch == 0.0f && !x.reverse && x.shape == -1 && d.chainLength() == 4, "projeto da v1.1 abre com as faixas novas neutras");
        }

        // presets da v1.2 aplicam os recursos e soam como o nucleo
        int checked = 0;
        for (int k = 90; k < core::kNumFactoryPresets; ++k) {
            ShutterProcessor q;
            q.applyFactoryPreset(k);
            const auto& fp = core::kFactoryPresets[static_cast<std::size_t>(k)];
            const auto qp = q.currentParams();
            EXPECT(qp.band == fp.band && std::abs(qp.echoMix * 100.0f - fp.echoMix) < 0.06f && std::abs(qp.evolve * 100.0f - fp.evolve) < 0.06f &&
                       (q.apvts.getRawParameterValue(pid::chain)->load() > 0.5f) == fp.chainOn && q.chainLength() == fp.chainLen,
                   juce::String("preset da v1.2 aplica tudo: ") + fp.name);
            for (int i = 0; i < core::kMaxSteps; ++i) {
                const auto st = q.getStep(1, i);
                const auto want = core::presetPattern(fp, 1)[static_cast<std::size_t>(i)];
                EXPECT(st.on == want.on && st.cutoff == want.cutoff && st.pan == want.pan && st.pitch == want.pitch && st.reverse == want.reverse && st.shape == want.shape,
                       juce::String("passos do preset ") + fp.name);
            }
            EXPECT(compareWithCore(q, 48000.0, 512, 0.5, true, static_cast<unsigned>(k)) == 0.0f, juce::String("som do preset ") + fp.name);
            ++checked;
        }
        EXPECT(checked == core::kNumFactoryPresets - 90, "presets da v1.2 em diante: " + juce::String(checked));

        // presets do usuario guardam os recursos novos
        {
            const auto name = juce::String("zz teste v12 ") + juce::String(juce::Random::getSystemRandom().nextInt(100000));
            juce::File saved;
            EXPECT(a.saveUserPreset(name, &saved), "salvar preset de usuario v1.2");
            ShutterProcessor u;
            EXPECT(u.loadUserPreset(saved), "carregar preset de usuario v1.2");
            const auto us = u.getStep(2, 9);
            const auto up = u.currentParams();
            EXPECT(std::abs(us.cutoff - 0.42f) < 1e-4f && std::abs(us.pan + 0.6f) < 1e-4f && us.pitch == -7.0f && us.reverse && us.shape == 4 && up.band == core::Band::Mid &&
                       up.echoRate == 7 && std::abs(up.echoMix - 0.4f) < 1e-3f && u.chainLength() == 6 && u.chainSlot(3) == 3 &&
                       u.apvts.getRawParameterValue(pid::chain)->load() > 0.5f && up.evolveBars == 1,
                   "preset de usuario v1.2 completo");
            saved.deleteFile();
        }

        // notas MIDI no plugin: C#5 troca para B; mexer no PATTERN solta; C6 segurado = stutter de performance
        {
            ShutterProcessor m;
            m.setPattern(1, [] { core::Pattern x{}; for (auto& st : x) st.on = false; return x; }());
            m.setPattern(0, [] { core::Pattern x{}; for (auto& st : x) { st.on = true; st.level = 1.0f; } return x; }());
            FakeHost host;
            m.setPlayHead(&host);
            m.prepareToPlay(48000.0, 256);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            auto run = [&](int blocks) {
                float mag = 0.0f;
                for (int bk = 0; bk < blocks; ++bk) {
                    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(buf.getWritePointer(c), 0.5f, 256);
                    m.processBlock(buf, midi);
                    midi.clear();
                    mag = buf.getMagnitude(0, 0, 256);
                    host.ppq += 256 * host.bpm / 60.0 / 48000.0;
                }
                return mag;
            };
            EXPECT(run(20) > 0.49f, "padrao A tocando");
            midi.addEvent(juce::MidiMessage::noteOn(1, core::kBankNoteFirst + 1, 1.0f), 10);
            EXPECT(run(20) < 1e-3f && m.playingBank() == 1, "nota C#5 troca para o padrao B");
            setPlain(m, pid::bank, 2.0f);
            run(1);
            setPlain(m, pid::bank, 0.0f);
            EXPECT(run(20) > 0.49f && m.playingBank() == 0, "automacao do PATTERN solta a nota");
            midi.addEvent(juce::MidiMessage::noteOn(1, core::kBankNoteFirst + 1, 1.0f), 0);
            EXPECT(run(4) < 1e-3f && m.playingBank() == 1, "nota C#5 de novo");
            m.releaseBankNote();  // clique no botao do padrao que ja estava selecionado
            EXPECT(run(20) > 0.49f && m.playingBank() == 0, "clicar no padrao solta a nota");
            midi.addEvent(juce::MidiMessage::noteOn(1, core::kHoldNoteFirst + 2, 1.0f), 0);
            run(1);
            EXPECT(m.holdNote() == 2, "C6+2 (E6) segurado = stutter 1/16 ao vivo");
            midi.addEvent(juce::MidiMessage::noteOff(1, core::kHoldNoteFirst + 2), 0);
            run(2);
            EXPECT(m.holdNote() == -1, "soltou a tecla: sem stutter");
            m.setPlayHead(nullptr);
        }

        // MIDI do padrao
        {
            ShutterProcessor m;
            core::Pattern x{};
            for (int i = 0; i < core::kMaxSteps; ++i) { x[static_cast<std::size_t>(i)].on = i % 4 == 0; x[static_cast<std::size_t>(i)].level = 0.5f; }
            m.setPattern(0, x);
            auto seq = m.patternMidi(0);
            int ons = 0;
            for (int i = 0; i < seq.getNumEvents(); ++i)
                if (seq.getEventPointer(i)->message.isNoteOn()) {
                    ++ons;
                    EXPECT(seq.getEventPointer(i)->message.getVelocity() == 64 && seq.getEventPointer(i)->message.getNoteNumber() == 60, "nota C3, velocity do nivel");
                }
            EXPECT(ons == 4, "GATE: uma nota por passo ligado (16 passos, 4 ligados): " + juce::String(ons));
            EXPECT(std::abs(seq.getEventTime(0) - 0.0) < 1e-6 && seq.getEventTime(seq.getNumEvents() - 1) <= 4.0 * 960.0, "1 volta (1 compasso) em 960 ticks por batida");
            setPlain(m, pid::mode, 3.0f);
            x[0].repeat = 3;
            m.setPattern(0, x);
            seq = m.patternMidi(0);
            ons = 0;
            for (int i = 0; i < seq.getNumEvents(); ++i) ons += seq.getEventPointer(i)->message.isNoteOn();
            EXPECT(ons == 6, "SEQUENCER: uma nota por pulso (3 + 1 + 1 + 1): " + juce::String(ons));
            const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("shutter-check.mid");
            const auto w = m.writePatternMidi(0, f);
            juce::MidiFile mf;
            juce::FileInputStream in(f);
            EXPECT(w.existsAsFile() && mf.readFrom(in) && mf.getNumTracks() == 1 && mf.getTimeFormat() == 960, "arquivo .mid valido");
            f.deleteFile();
        }

        // interface: paginas, faixas por modo, cadeia, nada sobreposto em nenhuma pagina
        {
            ShutterProcessor e;
            std::unique_ptr<juce::AudioProcessorEditor> base(e.createEditor());
            auto* ed = dynamic_cast<ShutterEditor*>(base.get());
            EXPECT(ed != nullptr, "editor");
            if (ed != nullptr) {
                const int lanesPerMode[] = {5, 7, 5, 7};
                for (int md = 0; md < 4; ++md) {
                    ed->clickMode(md);
                    int vis = 0;
                    for (int l = 0; l < kNumLanes; ++l) vis += ed->laneVisible(l);
                    EXPECT(vis == lanesPerMode[md], "faixas do modo " + juce::String(md) + ": " + juce::String(vis));
                    for (int pg = 0; pg < kNumPages; ++pg) {
                        ed->clickPage(pg);
                        for (int w : {960, 1440}) {
                            ed->setSize(w, w * ShutterEditor::kBaseH / ShutterEditor::kBaseW);
                            auto ctrls = ed->controls();
                            for (int i = 0; i < ctrls.size(); ++i) {
                                EXPECT(ed->getLocalBounds().contains(ctrls[i]->getBounds()), "fora da janela: pagina " + juce::String(pg) + " controle " + juce::String(i));
                                for (int j = i + 1; j < ctrls.size(); ++j)
                                    EXPECT(!ctrls[i]->getBounds().intersects(ctrls[j]->getBounds()),
                                           "sobreposicao modo " + juce::String(md) + " pagina " + juce::String(pg) + ": " + juce::String(i) + "/" + juce::String(j));
                            }
                        }
                        ed->setSize(960, 540);
                    }
                }
                ed->clickMode(0);
                ed->clickPage(static_cast<int>(Page::Motion));
                EXPECT(ed->page() == Page::Motion, "pagina MOVIMENTO");
                ed->clickChainOn();
                EXPECT(e.apvts.getRawParameterValue(pid::chain)->load() > 0.5f, "botao liga a CADEIA");
                const int before = e.chainSlot(2);
                ed->clickChainSlot(2);
                EXPECT(e.chainSlot(2) == (before + 1) % 4, "clique no compasso troca o padrao da cadeia");
                ed->chooseChainLength(7);
                EXPECT(e.chainLength() == 7, "tamanho da cadeia");
                ed->clickPage(static_cast<int>(Page::Sound));
                ed->clickLane(static_cast<int>(Lane::Filter));
                // arrastar na faixa FILTRO muda o corte do passo
                auto& mx = ed->matrix();
                const auto bb = mx.barBounds(3);
                const juce::Point<float> at(bb.getCentreX(), bb.getY() + bb.getHeight() * 0.7f);
                mx.mouseDown(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0, 0, 0, 0, &mx, &mx, juce::Time::getCurrentTime(), at,
                                              juce::Time::getCurrentTime(), 1, false));
                mx.mouseUp(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 1.0f, 0, 0, 0, 0, &mx, &mx, juce::Time::getCurrentTime(), at,
                                            juce::Time::getCurrentTime(), 1, false));
                EXPECT(e.getStep(3).cutoff < 0.5f && e.getStep(3).cutoff > 0.1f, "arrastar na faixa FILTRO: " + juce::String(e.getStep(3).cutoff));
                auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
                EXPECT(img.isValid(), "desenho com as faixas novas");
            }
        }
    }

#if JUCE_WINDOWS
    // ---------------- 9. janela de verdade no Windows: renderizador por software (correcao do crash com driver antigo)
    {
        ShutterProcessor p;
        std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
        ed->addToDesktop(juce::ComponentPeer::windowHasTitleBar);
        ed->setVisible(true);
        pump(300);
        auto* peer = ed->getPeer();
        EXPECT(peer != nullptr, "janela nao abriu");
        if (peer != nullptr) {
            const auto name = peer->getAvailableRenderingEngines()[peer->getCurrentRenderingEngine()];
            std::printf("renderizador da janela: %s\n", name.toRawUTF8());
            EXPECT(name == "Software Renderer", "renderizador errado: " + name);
        }
        ed->removeFromDesktop();
    }
#endif

    std::printf("%d verificacoes, %d falhas\n", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
