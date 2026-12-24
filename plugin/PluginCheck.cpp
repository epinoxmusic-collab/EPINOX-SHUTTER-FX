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
        p.processBlock(buf, midi);
        ref.process(rl.data(), rr.data(), block, p.getPattern(), p.currentParams(), t);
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
    for (int b = 0; b < 30; ++b) { p.processBlock(buf, midi); host.ppq += 512 * 128.0 / 60.0 / 48000.0; }
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
    pump(200);
    for (int w : {960, 1366}) {
        ed->setSize(w, w * ShutterEditor::kBaseH / ShutterEditor::kBaseW);
        pump(100);
        const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream out(dir.getChildFile("shutter-ui-" + juce::String(w) + ".png"));
        out.setPosition(0);
        out.truncate();
        juce::PNGImageFormat().writeImageToStream(img, out);
    }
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
        EXPECT(p.getParameters().size() == 5, "5 parametros automatizaveis (AMOUNT, SMOOTH, RATE, SHAPE, MIX): " + juce::String(p.getParameters().size()));
        const auto pr = p.currentParams();
        EXPECT(std::abs(pr.amount - 1.0f) < 1e-6f && std::abs(pr.smooth - 0.12f) < 1e-6f && std::abs(pr.mix - 1.0f) < 1e-6f, "valores padrao");
        EXPECT(pr.rate == core::kDefaultRate && pr.shape == core::Shape::Square, "rate 1/16, shape Square");
        const auto pat = p.getPattern();
        const auto def = core::defaultPattern();
        for (int i = 0; i < core::kSteps; ++i) EXPECT(pat[static_cast<std::size_t>(i)].on == def[static_cast<std::size_t>(i)].on, "padrao inicial");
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
        a.setStep(3, false, 0.42f);
        a.setStep(5, true, 0.17f);
        juce::MemoryBlock mb;
        a.getStateInformation(mb);
        ShutterProcessor b;
        b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
        const auto pa = a.currentParams(), pb = b.currentParams();
        EXPECT(std::abs(pa.amount - pb.amount) < 1e-4f && std::abs(pa.smooth - pb.smooth) < 1e-4f && std::abs(pa.mix - pb.mix) < 1e-4f, "parametros restaurados");
        EXPECT(pa.rate == pb.rate && pa.shape == pb.shape, "rate/shape restaurados");
        for (int i = 0; i < core::kSteps; ++i) {
            const auto sa = a.getStep(i), sb = b.getStep(i);
            EXPECT(sa.on == sb.on && std::abs(sa.level - sb.level) < 1e-6f, "passo " + juce::String(i) + " restaurado");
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
        EXPECT(patterns == 1, "um unico PATTERN no estado: " + juce::String(patterns));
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
        for (int i = 0; i < core::kSteps; ++i)
            EXPECT(p.getStep(i).on == pat[static_cast<std::size_t>(i)].on && std::abs(p.getStep(i).level - pat[static_cast<std::size_t>(i)].level) < 1e-6f,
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
        a.setStep(0, false, 0.3f);
        a.setStep(9, true, 0.66f);
        juce::File f;
        EXPECT(a.saveUserPreset(name, &f), "salvou preset em " + ShutterProcessor::userPresetDirectory().getFullPathName());
        EXPECT(f.existsAsFile(), "arquivo existe");
        EXPECT(a.userPresetFiles().contains(f), "aparece na lista");
        ShutterProcessor b;
        EXPECT(b.loadUserPreset(f), "carregou");
        EXPECT(std::abs(b.currentParams().smooth - 0.44f) < 1e-3f && b.currentParams().rate == 7, "parametros do preset de usuario");
        for (int i = 0; i < core::kSteps; ++i)
            EXPECT(b.getStep(i).on == a.getStep(i).on && std::abs(b.getStep(i).level - a.getStep(i).level) < 1e-4f, "passo do preset de usuario");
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
            EXPECT(ed->numPresetRows() == core::kNumFactoryPresets ? p.presetName() == core::kFactoryPresets[9].name : true, "seta < no primeiro da a volta");
            // edicao na matriz com o mouse: arrastar define nivel, LED liga/desliga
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
            pump(100);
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
