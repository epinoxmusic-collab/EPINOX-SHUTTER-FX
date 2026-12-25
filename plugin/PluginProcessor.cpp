#include "PluginProcessor.h"

#include <random>

#include "PluginEditor.h"

namespace core = epinox::shutter::core;

namespace {
constexpr const char* kStateType = "EPINOX_SHUTTER_FX";
constexpr const char* kPatternType = "PATTERN";
constexpr const char* kPresetFileType = "EPINOX_SHUTTER_PRESET";
constexpr int kPresetSchema = 3;  // 3 = v1.2 (faixas novas, banda, eco, cadeia); 2 = v0.2+; 1 = v0.1 (16 passos, so nivel)

template <std::size_t N>
juce::StringArray namesOf(const std::array<const char*, N>& names) {
    juce::StringArray a;
    for (const char* n : names) a.add(n);
    return a;
}

template <std::size_t N>
int indexOf(const std::array<const char*, N>& names, const juce::String& v, int fallback) {
    for (int i = 0; i < static_cast<int>(N); ++i)
        if (v.equalsIgnoreCase(names[static_cast<std::size_t>(i)])) return i;
    return fallback;
}

core::Step sanitize(core::Step s) {
    auto fin = [](float v, float d) { return std::isfinite(v) ? v : d; };
    s.level = juce::jlimit(0.0f, 1.0f, fin(s.level, 1.0f));
    s.gate = juce::jlimit(0.05f, 1.0f, fin(s.gate, 1.0f));
    s.chance = juce::jlimit(0.0f, 1.0f, fin(s.chance, 1.0f));
    s.repeat = juce::jlimit(1, core::kMaxRepeat, s.repeat);
    s.cutoff = juce::jlimit(0.0f, 1.0f, fin(s.cutoff, 1.0f));
    s.pan = juce::jlimit(-1.0f, 1.0f, fin(s.pan, 0.0f));
    s.pitch = juce::jlimit(static_cast<float>(core::kMinPitch), 0.0f, fin(s.pitch, 0.0f));
    s.shape = juce::jlimit(-1, core::kNumShapes - 1, s.shape);
    return s;
}

const juce::StringArray kBandLabels{"Tudo", "Graves", juce::String::fromUTF8("Médios"), "Agudos"};
}  // namespace

ShutterProcessor::ShutterProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, kStateType, createLayout()) {
    amount_ = apvts.getRawParameterValue(pid::amount);
    smooth_ = apvts.getRawParameterValue(pid::smooth);
    rate_ = apvts.getRawParameterValue(pid::rate);
    shape_ = apvts.getRawParameterValue(pid::shape);
    mix_ = apvts.getRawParameterValue(pid::mix);
    mode_ = apvts.getRawParameterValue(pid::mode);
    length_ = apvts.getRawParameterValue(pid::length);
    swing_ = apvts.getRawParameterValue(pid::swing);
    trigger_ = apvts.getRawParameterValue(pid::trigger);
    sens_ = apvts.getRawParameterValue(pid::sens);
    bank_ = apvts.getRawParameterValue(pid::bank);
    band_ = apvts.getRawParameterValue(pid::band);
    xlow_ = apvts.getRawParameterValue(pid::xlow);
    xhigh_ = apvts.getRawParameterValue(pid::xhigh);
    reso_ = apvts.getRawParameterValue(pid::reso);
    evolve_ = apvts.getRawParameterValue(pid::evolve);
    evolveBars_ = apvts.getRawParameterValue(pid::evolveBars);
    chainOn_ = apvts.getRawParameterValue(pid::chain);
    echoRate_ = apvts.getRawParameterValue(pid::echoRate);
    echoFb_ = apvts.getRawParameterValue(pid::echoFb);
    echoMix_ = apvts.getRawParameterValue(pid::echoMix);
    for (int b = 0; b < kBanks; ++b) setPattern(b, core::defaultPattern());
    setChain(4, {0, 1, 2, 3, 0, 0, 0, 0});
}

juce::AudioProcessorValueTreeState::ParameterLayout ShutterProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withLabel("%");
    // os 5 da v0.1 (mesmos IDs: projetos antigos continuam abrindo)
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::amount, 1}, "Amount", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::smooth, 1}, "Smooth", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 12.0f, pct));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::rate, 1}, "Rate", namesOf(core::kRateNames), core::kDefaultRate));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::shape, 1}, "Shape", namesOf(core::kShapeNames), 0));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::mix, 1}, "Mix", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    // Fase 2 e 3
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::mode, 2}, "Mode", namesOf(core::kModeNames), 0));
    l.add(std::make_unique<AudioParameterInt>(ParameterID{pid::length, 2}, "Length", 1, core::kMaxSteps, core::kSteps));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::swing, 2}, "Swing", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::trigger, 2}, "Trigger", namesOf(core::kTriggerNames), 0));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::sens, 2}, "Sensitivity", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f, pct));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::bank, 2}, "Pattern", StringArray{"A", "B", "C", "D"}, 0));
    // v1.2 (os padroes deixam o som igual ao da v1.1)
    auto hz = AudioParameterFloatAttributes().withLabel("Hz").withStringFromValueFunction([](float v, int) {
        return v >= 1000.0f ? String(v / 1000.0f, 1) + " kHz" : String(roundToInt(v)) + " Hz";
    });
    NormalisableRange<float> lowR(40.0f, 1000.0f, 1.0f), highR(800.0f, 12000.0f, 1.0f);
    lowR.setSkewForCentre(200.0f);
    highR.setSkewForCentre(3000.0f);
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::band, 3}, "Band", kBandLabels, 0));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::xlow, 3}, "Low Split", lowR, 150.0f, hz));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::xhigh, 3}, "High Split", highR, 2500.0f, hz));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::reso, 3}, "Filter Reso", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 30.0f, pct));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::evolve, 3}, "Evolve", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, pct));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::evolveBars, 3}, "Evolve Bars", StringArray{"2 bars", "4 bars", "8 bars", "16 bars"}, 2));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{pid::chain, 3}, "Chain", false));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::echoRate, 3}, "Echo Rate", namesOf(core::kEchoRateNames), core::kDefaultEchoRate));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::echoFb, 3}, "Echo Feedback", NormalisableRange<float>(0.0f, 95.0f, 0.1f), 45.0f, pct));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::echoMix, 3}, "Echo Mix", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 0.0f, pct));
    return l;
}

bool ShutterProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void ShutterProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate);
    const auto cap = static_cast<std::size_t>(std::max(4096, samplesPerBlock));
    pos_.assign(cap, 0.0f);
    dry_.assign(cap, 0.0f);
    lastBin_ = -1;
    pkIn_ = pkOut_ = 0.0f;
    for (auto& a : scopeIn_) a.store(0.0f, std::memory_order_relaxed);
    for (auto& a : scopeOut_) a.store(0.0f, std::memory_order_relaxed);
}

core::Params ShutterProcessor::currentParams() const noexcept {
    core::Params p;
    p.amount = amount_->load(std::memory_order_relaxed) / 100.0f;
    p.smooth = smooth_->load(std::memory_order_relaxed) / 100.0f;
    p.mix = mix_->load(std::memory_order_relaxed) / 100.0f;
    p.rate = juce::jlimit(0, core::kNumRates - 1, juce::roundToInt(rate_->load(std::memory_order_relaxed)));
    p.shape = static_cast<core::Shape>(juce::jlimit(0, core::kNumShapes - 1, juce::roundToInt(shape_->load(std::memory_order_relaxed))));
    p.mode = static_cast<core::Mode>(juce::jlimit(0, core::kNumModes - 1, juce::roundToInt(mode_->load(std::memory_order_relaxed))));
    p.length = juce::jlimit(1, core::kMaxSteps, juce::roundToInt(length_->load(std::memory_order_relaxed)));
    p.swing = swing_->load(std::memory_order_relaxed) / 100.0f;
    p.trigger = static_cast<core::Trigger>(juce::jlimit(0, core::kNumTriggers - 1, juce::roundToInt(trigger_->load(std::memory_order_relaxed))));
    p.sens = sens_->load(std::memory_order_relaxed) / 100.0f;
    p.band = static_cast<core::Band>(juce::jlimit(0, core::kNumBands - 1, juce::roundToInt(band_->load(std::memory_order_relaxed))));
    p.xLow = xlow_->load(std::memory_order_relaxed);
    p.xHigh = xhigh_->load(std::memory_order_relaxed);
    p.reso = reso_->load(std::memory_order_relaxed) / 100.0f;
    p.evolve = evolve_->load(std::memory_order_relaxed) / 100.0f;
    p.evolveBars = juce::jlimit(0, 3, juce::roundToInt(evolveBars_->load(std::memory_order_relaxed)));
    p.echoRate = juce::jlimit(0, core::kNumEchoRates - 1, juce::roundToInt(echoRate_->load(std::memory_order_relaxed)));
    p.echoFeedback = echoFb_->load(std::memory_order_relaxed) / 100.0f;
    p.echoMix = echoMix_->load(std::memory_order_relaxed) / 100.0f;
    return p;
}

int ShutterProcessor::chainSlot(int i) const noexcept {
    return chain_[static_cast<std::size_t>(juce::jlimit(0, core::kMaxChain - 1, i))].load(std::memory_order_relaxed);
}

void ShutterProcessor::setChain(int length, const std::array<int, core::kMaxChain>& slots) {
    for (int i = 0; i < core::kMaxChain; ++i) chain_[static_cast<std::size_t>(i)].store(juce::jlimit(0, kBanks - 1, slots[static_cast<std::size_t>(i)]), std::memory_order_relaxed);
    chainLen_.store(juce::jlimit(1, core::kMaxChain, length), std::memory_order_relaxed);
}

core::Banks ShutterProcessor::banksForAudio(std::array<core::Pattern, kBanks>& storage) const noexcept {
    core::Banks b;
    for (int i = 0; i < kBanks; ++i) {
        storage[static_cast<std::size_t>(i)] = getPattern(i);
        b.bank[static_cast<std::size_t>(i)] = &storage[static_cast<std::size_t>(i)];
    }
    b.selected = currentBank();
    b.chainOn = chainOn_->load(std::memory_order_relaxed) > 0.5f;
    b.chainLen = chainLength();
    for (int i = 0; i < core::kMaxChain; ++i) b.chain[static_cast<std::size_t>(i)] = chainSlot(i);
    return b;
}

void ShutterProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0) return;
    auto main = getBusBuffer(buffer, true, 0);
    const int ch = main.getNumChannels();
    for (int c = ch; c < getTotalNumOutputChannels(); ++c) buffer.clear(c, 0, n);  // saidas extras: silencio
    if (ch <= 0) return;

    // sidechain (trigger por audio de outra faixa)
    const float* scL = nullptr;
    const float* scR = nullptr;
    bool scOn = false;
    if (getBusCount(true) > 1) {
        if (auto* bus = getBus(true, 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0) {
            auto sc = getBusBuffer(buffer, true, 1);
            if (sc.getNumChannels() > 0) {
                scL = sc.getReadPointer(0);
                scR = sc.getNumChannels() > 1 ? sc.getReadPointer(1) : nullptr;
                scOn = true;
            }
        }
    }
    sidechainActive_.store(scOn, std::memory_order_relaxed);

    // notas MIDI na amostra exata: padroes (C5-D#5), stutter de performance (C6-F6), trigger (as outras)
    int nEv = 0;
    for (const auto m : midi) {
        const auto& msg = m.getMessage();
        if ((msg.isNoteOn() || msg.isNoteOff()) && nEv < static_cast<int>(events_.size()))
            events_[static_cast<std::size_t>(nEv++)] = core::MidiEvent{juce::jlimit(0, n - 1, m.samplePosition), msg.getNoteNumber(), msg.isNoteOn()};
    }
    midi.clear();

    core::Transport t;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            t.playing = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition()) { t.hasPpq = true; t.ppq = *ppq; }
            if (const auto bpm = pos->getBpm()) { t.hasBpm = true; t.bpm = *bpm; }
        }
    }
    // escolher outro padrao na interface/automacao solta o padrao escolhido por nota
    const int bankParam = currentBank();
    if (bankParam != lastBankParam_ || releaseBankNote_.exchange(false, std::memory_order_relaxed)) {
        lastBankParam_ = bankParam;
        engine_.clearBankOverride();
    }
    float* L = main.getWritePointer(0);
    float* R = ch > 1 ? main.getWritePointer(1) : nullptr;
    const int before = engine_.triggerCount();
    const int cap = static_cast<int>(pos_.size());
    if (cap <= 0) return;  // prepareToPlay ainda nao rodou
    int e0 = 0;
    for (int off = 0; off < n; off += cap) {  // blocos maiores que o previsto: em pedacos (sem alocar)
        const int len = std::min(cap, n - off);
        int e1 = e0;
        while (e1 < nEv && events_[static_cast<std::size_t>(e1)].sample < off + len) {
            events_[static_cast<std::size_t>(e1)].sample -= off;
            ++e1;
        }
        core::Transport tc = t;
        if (off > 0 && tc.hasPpq) tc.ppq += static_cast<double>(off) * (tc.hasBpm ? tc.bpm : 120.0) / 60.0 / getSampleRate();
        processChunk(L + off, R != nullptr ? R + off : nullptr, len, scL != nullptr ? scL + off : nullptr, scR != nullptr ? scR + off : nullptr,
                     e1 > e0 ? events_.data() + e0 : nullptr, e1 - e0, tc);
        e0 = e1;
    }
    playingBank_.store(engine_.activeBank(), std::memory_order_relaxed);
    holdNote_.store(engine_.holdNote(), std::memory_order_relaxed);
    if (engine_.triggerCount() != before) triggers_.fetch_add(engine_.triggerCount() - before, std::memory_order_relaxed);
}

void ShutterProcessor::processChunk(float* L, float* R, int n, const float* scL, const float* scR, const core::MidiEvent* ev, int nEv,
                                    const core::Transport& t) {
    for (int i = 0; i < n; ++i) dry_[static_cast<std::size_t>(i)] = R != nullptr ? std::max(std::abs(L[i]), std::abs(R[i])) : std::abs(L[i]);
    std::array<core::Pattern, kBanks> pats;
    const auto banks = banksForAudio(pats);
    const int step = engine_.process(L, R, n, banks, currentParams(), t, scL, scR, ev, nEv, pos_.data());
    playingStep_.store(step, std::memory_order_relaxed);
    // forma de onda: pico por 1/8 de passo
    for (int i = 0; i < n; ++i) {
        const int bin = juce::jlimit(0, kScopeBins - 1, static_cast<int>(pos_[static_cast<std::size_t>(i)] * 8.0f));
        if (bin != lastBin_) {
            if (lastBin_ >= 0) {
                scopeIn_[static_cast<std::size_t>(lastBin_)].store(pkIn_, std::memory_order_relaxed);
                scopeOut_[static_cast<std::size_t>(lastBin_)].store(pkOut_, std::memory_order_relaxed);
            }
            lastBin_ = bin;
            pkIn_ = pkOut_ = 0.0f;
        }
        pkIn_ = std::max(pkIn_, dry_[static_cast<std::size_t>(i)]);
        pkOut_ = std::max(pkOut_, R != nullptr ? std::max(std::abs(L[i]), std::abs(R[i])) : std::abs(L[i]));
    }
}

// ---------------------------------------------------------------- padroes
int ShutterProcessor::currentBank() const noexcept { return juce::jlimit(0, kBanks - 1, juce::roundToInt(bank_->load(std::memory_order_relaxed))); }

void ShutterProcessor::setStep(int bank, int index, const core::Step& s) noexcept {
    if (bank < 0 || bank >= kBanks || index < 0 || index >= core::kMaxSteps) return;
    const auto c = sanitize(s);
    auto& a = steps_[static_cast<std::size_t>(bank)][static_cast<std::size_t>(index)];
    a.on.store(c.on, std::memory_order_relaxed);
    a.level.store(c.level, std::memory_order_relaxed);
    a.gate.store(c.gate, std::memory_order_relaxed);
    a.repeat.store(c.repeat, std::memory_order_relaxed);
    a.chance.store(c.chance, std::memory_order_relaxed);
    a.cutoff.store(c.cutoff, std::memory_order_relaxed);
    a.pan.store(c.pan, std::memory_order_relaxed);
    a.pitch.store(c.pitch, std::memory_order_relaxed);
    a.reverse.store(c.reverse, std::memory_order_relaxed);
    a.shape.store(c.shape, std::memory_order_relaxed);
}

core::Step ShutterProcessor::getStep(int bank, int index) const noexcept {
    const auto& a = steps_[static_cast<std::size_t>(juce::jlimit(0, kBanks - 1, bank))][static_cast<std::size_t>(juce::jlimit(0, core::kMaxSteps - 1, index))];
    core::Step s;
    s.on = a.on.load(std::memory_order_relaxed);
    s.level = a.level.load(std::memory_order_relaxed);
    s.gate = a.gate.load(std::memory_order_relaxed);
    s.repeat = a.repeat.load(std::memory_order_relaxed);
    s.chance = a.chance.load(std::memory_order_relaxed);
    s.cutoff = a.cutoff.load(std::memory_order_relaxed);
    s.pan = a.pan.load(std::memory_order_relaxed);
    s.pitch = a.pitch.load(std::memory_order_relaxed);
    s.reverse = a.reverse.load(std::memory_order_relaxed);
    s.shape = a.shape.load(std::memory_order_relaxed);
    return s;
}

core::Pattern ShutterProcessor::getPattern(int bank) const noexcept {
    core::Pattern p{};
    for (int i = 0; i < core::kMaxSteps; ++i) p[static_cast<std::size_t>(i)] = getStep(bank, i);
    return p;
}

void ShutterProcessor::setPattern(int bank, const core::Pattern& p) noexcept {
    for (int i = 0; i < core::kMaxSteps; ++i) setStep(bank, i, p[static_cast<std::size_t>(i)]);
}

void ShutterProcessor::randomizePattern(int bank, juce::uint32 seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    const auto p = currentParams();
    core::Pattern pat{};
    for (int i = 0; i < core::kMaxSteps; ++i) {
        auto& s = pat[static_cast<std::size_t>(i)];
        const bool strong = i % 4 == 0;
        s.on = u(rng) < (strong ? 0.85f : 0.5f);
        s.level = juce::jlimit(0.05f, 1.0f, std::round((strong ? 0.75f + 0.25f * u(rng) : 0.35f + 0.65f * u(rng)) * 20.0f) / 20.0f);
        s.chance = u(rng) < 0.85f ? 1.0f : 0.5f + 0.1f * std::floor(u(rng) * 5.0f);
        s.gate = 1.0f;
        s.repeat = 1;
        if (p.mode == core::Mode::Sequencer) {
            s.gate = std::round((0.25f + 0.75f * u(rng)) * 20.0f) / 20.0f;
            const float r = u(rng);
            s.repeat = r < 0.6f ? 1 : (r < 0.8f ? 2 : (r < 0.92f ? 3 : 4));
        } else if (p.mode == core::Mode::Stutter) {
            s.on = u(rng) < 0.3f;
            constexpr int opts[] = {2, 2, 3, 4, 4, 6, 8};
            s.repeat = opts[static_cast<int>(u(rng) * 6.99f)];
        }
    }
    setPattern(bank, pat);
    patternEdited();
}

void ShutterProcessor::clearPattern(int bank) {
    core::Pattern pat{};
    for (auto& s : pat) s.on = false;
    setPattern(bank, pat);
    patternEdited();
}

void ShutterProcessor::copyPattern(int fromBank, int toBank) {
    if (fromBank == toBank) return;
    setPattern(toBank, getPattern(fromBank));
    patternEdited();
}

void ShutterProcessor::patternEdited() { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); }

juce::ValueTree ShutterProcessor::patternToTree(int bank) const {
    juce::ValueTree t(kPatternType);
    t.setProperty("bank", bank, nullptr);
    t.setProperty("steps", core::kMaxSteps, nullptr);
    for (int i = 0; i < core::kMaxSteps; ++i) {
        const auto s = getStep(bank, i);
        const auto k = juce::String(i);
        t.setProperty("on" + k, s.on, nullptr);
        t.setProperty("lv" + k, s.level, nullptr);
        t.setProperty("gt" + k, s.gate, nullptr);
        t.setProperty("rp" + k, s.repeat, nullptr);
        t.setProperty("ch" + k, s.chance, nullptr);
        t.setProperty("ct" + k, s.cutoff, nullptr);
        t.setProperty("pn" + k, s.pan, nullptr);
        t.setProperty("pt" + k, s.pitch, nullptr);
        t.setProperty("rv" + k, s.reverse, nullptr);
        t.setProperty("sh" + k, s.shape, nullptr);
    }
    return t;
}

void ShutterProcessor::patternFromTree(int bank, const juce::ValueTree& t) {
    if (!t.isValid()) return;
    for (int i = 0; i < core::kMaxSteps; ++i) {
        const auto k = juce::String(i);
        if (!t.hasProperty("on" + k)) continue;  // v0.1 tinha so 16 passos: os outros ficam como estao
        core::Step s;
        s.on = t.getProperty("on" + k);
        s.level = static_cast<float>(static_cast<double>(t.getProperty("lv" + k, 1.0)));
        s.gate = static_cast<float>(static_cast<double>(t.getProperty("gt" + k, 1.0)));
        s.repeat = static_cast<int>(t.getProperty("rp" + k, 1));
        s.chance = static_cast<float>(static_cast<double>(t.getProperty("ch" + k, 1.0)));
        s.cutoff = static_cast<float>(static_cast<double>(t.getProperty("ct" + k, 1.0)));  // projetos antigos: valores neutros
        s.pan = static_cast<float>(static_cast<double>(t.getProperty("pn" + k, 0.0)));
        s.pitch = static_cast<float>(static_cast<double>(t.getProperty("pt" + k, 0.0)));
        s.reverse = t.getProperty("rv" + k, false);
        s.shape = static_cast<int>(t.getProperty("sh" + k, -1));
        setStep(bank, i, s);
    }
}

// ---------------------------------------------------------------- estado do projeto
void ShutterProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).hasType(kPatternType)) state.removeChild(i, nullptr);
    for (int b = 0; b < kBanks; ++b) state.appendChild(patternToTree(b), nullptr);
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).hasType("CHAIN")) state.removeChild(i, nullptr);
    juce::ValueTree chain("CHAIN");
    chain.setProperty("length", chainLength(), nullptr);
    juce::String slots;
    for (int i = 0; i < core::kMaxChain; ++i) slots << chainSlot(i);
    chain.setProperty("slots", slots, nullptr);
    state.appendChild(chain, nullptr);
    state.setProperty("presetName", presetName(), nullptr);
    state.setProperty("version", JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void ShutterProcessor::setStateInformation(const void* data, int sizeInBytes) {
    try {
        std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
        if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
        auto tree = juce::ValueTree::fromXml(*xml);
        for (int i = 0; i < tree.getNumChildren(); ++i) {
            const auto c = tree.getChild(i);
            if (!c.hasType(kPatternType)) continue;
            if (c.hasProperty("bank")) {
                patternFromTree(juce::jlimit(0, kBanks - 1, static_cast<int>(c.getProperty("bank"))), c);
            } else {  // projeto da v0.1: um padrao so, vale para A-D
                for (int b = 0; b < kBanks; ++b) patternFromTree(b, c);
            }
        }
        setPresetName(tree.getProperty("presetName", "Init").toString());
        const auto chain = tree.getChildWithName("CHAIN");
        if (chain.isValid()) {
            std::array<int, core::kMaxChain> slots{};
            const auto str = chain.getProperty("slots").toString();
            for (int i = 0; i < core::kMaxChain; ++i) slots[static_cast<std::size_t>(i)] = i < str.length() ? juce::jlimit(0, 3, static_cast<int>(str[i] - '0')) : 0;
            setChain(static_cast<int>(chain.getProperty("length", 4)), slots);
        } else {
            setChain(4, {0, 1, 2, 3, 0, 0, 0, 0});
        }
        for (int i = tree.getNumChildren(); --i >= 0;)
            if (tree.getChild(i).hasType(kPatternType) || tree.getChild(i).hasType("CHAIN")) tree.removeChild(i, nullptr);
        apvts.replaceState(tree);
    } catch (...) {
        // estado corrompido: mantem o atual em vez de derrubar o host
    }
}

// ---------------------------------------------------------------- presets
juce::String ShutterProcessor::presetName() const {
    const juce::ScopedLock sl(nameLock_);
    return presetName_;
}

void ShutterProcessor::setPresetName(const juce::String& n) {
    const juce::ScopedLock sl(nameLock_);
    presetName_ = n.isEmpty() ? juce::String("Init") : n;
}

void ShutterProcessor::setParamPlain(const char* id, float plain) {
    if (auto* p = apvts.getParameter(id)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(plain));
        p->endChangeGesture();
    }
}

void ShutterProcessor::applyFactoryPreset(int index) {
    if (index < 0 || index >= core::kNumFactoryPresets) return;
    const auto& fp = core::kFactoryPresets[static_cast<std::size_t>(index)];
    setParamPlain(pid::amount, fp.amount);
    setParamPlain(pid::smooth, fp.smooth);
    setParamPlain(pid::mix, fp.mix);
    setParamPlain(pid::rate, static_cast<float>(fp.rate));
    setParamPlain(pid::shape, static_cast<float>(static_cast<int>(fp.shape)));
    setParamPlain(pid::mode, static_cast<float>(static_cast<int>(fp.mode)));
    setParamPlain(pid::length, static_cast<float>(fp.length));
    setParamPlain(pid::swing, fp.swing);
    setParamPlain(pid::trigger, static_cast<float>(static_cast<int>(fp.trigger)));
    setParamPlain(pid::sens, fp.sens);
    setParamPlain(pid::bank, 0.0f);
    setParamPlain(pid::band, static_cast<float>(static_cast<int>(fp.band)));
    setParamPlain(pid::xlow, fp.xLow);
    setParamPlain(pid::xhigh, fp.xHigh);
    setParamPlain(pid::reso, fp.reso);
    setParamPlain(pid::evolve, fp.evolve);
    setParamPlain(pid::evolveBars, static_cast<float>(fp.evolveBars));
    setParamPlain(pid::chain, fp.chainOn ? 1.0f : 0.0f);
    setParamPlain(pid::echoRate, static_cast<float>(fp.echoRate));
    setParamPlain(pid::echoFb, fp.echoFeedback);
    setParamPlain(pid::echoMix, fp.echoMix);
    std::array<int, core::kMaxChain> slots{};
    for (int i = 0; i < core::kMaxChain; ++i) slots[static_cast<std::size_t>(i)] = fp.chain[static_cast<std::size_t>(i)];
    setChain(fp.chainLen, slots);
    for (int b = 0; b < kBanks; ++b) setPattern(b, core::presetPattern(fp, b));
    setPresetName(fp.name);
    patternEdited();
}

juce::File ShutterProcessor::userPresetDirectory() {
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile("Application Support");
#endif
    return base.getChildFile("EPINOX MUSIC").getChildFile("SHUTTER FX").getChildFile("Presets");
}

juce::Array<juce::File> ShutterProcessor::userPresetFiles() const {
    auto files = userPresetDirectory().findChildFiles(juce::File::findFiles, false, "*.epxshutter");
    files.sort();
    return files;
}

bool ShutterProcessor::saveUserPreset(const juce::String& name, juce::File* savedFile) {
    const auto clean = name.trim();
    if (clean.isEmpty()) return false;
    juce::XmlElement x(kPresetFileType);
    x.setAttribute("schema", kPresetSchema);
    x.setAttribute("name", clean);
    x.setAttribute("pluginVersion", JucePlugin_VersionString);
    const auto p = currentParams();
    x.setAttribute("mode", core::kModeNames[static_cast<std::size_t>(static_cast<int>(p.mode))]);
    x.setAttribute("amount", p.amount * 100.0);
    x.setAttribute("smooth", p.smooth * 100.0);
    x.setAttribute("mix", p.mix * 100.0);
    x.setAttribute("rate", core::kRateNames[static_cast<std::size_t>(p.rate)]);
    x.setAttribute("shape", core::kShapeNames[static_cast<std::size_t>(static_cast<int>(p.shape))]);
    x.setAttribute("length", p.length);
    x.setAttribute("swing", p.swing * 100.0);
    x.setAttribute("trigger", core::kTriggerNames[static_cast<std::size_t>(static_cast<int>(p.trigger))]);
    x.setAttribute("sens", p.sens * 100.0);
    x.setAttribute("pattern", currentBank());
    x.setAttribute("band", core::kBandNames[static_cast<std::size_t>(static_cast<int>(p.band))]);
    x.setAttribute("xlow", p.xLow);
    x.setAttribute("xhigh", p.xHigh);
    x.setAttribute("reso", p.reso * 100.0);
    x.setAttribute("evolve", p.evolve * 100.0);
    x.setAttribute("evolveBars", core::kEvolveBars[static_cast<std::size_t>(p.evolveBars)]);
    x.setAttribute("echoRate", core::kEchoRateNames[static_cast<std::size_t>(p.echoRate)]);
    x.setAttribute("echoFeedback", p.echoFeedback * 100.0);
    x.setAttribute("echoMix", p.echoMix * 100.0);
    x.setAttribute("chain", chainOn_->load(std::memory_order_relaxed) > 0.5f);
    {
        juce::String slots;
        for (int i = 0; i < chainLength(); ++i) slots << juce::String::charToString(static_cast<juce::juce_wchar>('A' + chainSlot(i)));
        x.setAttribute("chainSlots", slots);
    }
    for (int b = 0; b < kBanks; ++b) {
        auto* be = x.createNewChildElement("BANK");
        be->setAttribute("index", b);
        for (int i = 0; i < core::kMaxSteps; ++i) {
            auto* s = be->createNewChildElement("STEP");
            const auto st = getStep(b, i);
            s->setAttribute("index", i);
            s->setAttribute("on", st.on);
            s->setAttribute("level", st.level);
            s->setAttribute("gate", st.gate);
            s->setAttribute("repeat", st.repeat);
            s->setAttribute("chance", st.chance);
            s->setAttribute("cutoff", st.cutoff);
            s->setAttribute("pan", st.pan);
            s->setAttribute("pitch", st.pitch);
            s->setAttribute("reverse", st.reverse);
            s->setAttribute("shape", st.shape);
        }
    }
    const auto dir = userPresetDirectory();
    if (!dir.createDirectory()) return false;
    const auto file = dir.getChildFile(juce::File::createLegalFileName(clean) + ".epxshutter");
    if (!x.writeTo(file)) return false;
    setPresetName(clean);
    if (savedFile != nullptr) *savedFile = file;
    return true;
}

bool ShutterProcessor::loadUserPreset(const juce::File& file) {
    auto x = juce::XmlDocument::parse(file);
    if (x == nullptr || !x->hasTagName(kPresetFileType)) return false;
    auto num = [&](const char* a, double d, double lo, double hi) {
        const double v = x->getDoubleAttribute(a, d);
        return static_cast<float>(juce::jlimit(lo, hi, std::isfinite(v) ? v : d));
    };
    setParamPlain(pid::amount, num("amount", 100.0, 0.0, 100.0));
    setParamPlain(pid::smooth, num("smooth", 12.0, 0.0, 100.0));
    setParamPlain(pid::mix, num("mix", 100.0, 0.0, 100.0));
    setParamPlain(pid::rate, static_cast<float>(indexOf(core::kRateNames, x->getStringAttribute("rate"), core::kDefaultRate)));
    setParamPlain(pid::shape, static_cast<float>(indexOf(core::kShapeNames, x->getStringAttribute("shape"), 0)));
    setParamPlain(pid::mode, static_cast<float>(indexOf(core::kModeNames, x->getStringAttribute("mode", "Gate"), 0)));
    setParamPlain(pid::length, num("length", core::kSteps, 1.0, core::kMaxSteps));
    setParamPlain(pid::swing, num("swing", 0.0, 0.0, 100.0));
    setParamPlain(pid::trigger, static_cast<float>(indexOf(core::kTriggerNames, x->getStringAttribute("trigger", "Sync"), 0)));
    setParamPlain(pid::sens, num("sens", 50.0, 0.0, 100.0));
    setParamPlain(pid::bank, num("pattern", 0.0, 0.0, kBanks - 1));
    // v1.2 (presets antigos: valores neutros = mesmo som)
    setParamPlain(pid::band, static_cast<float>(indexOf(core::kBandNames, x->getStringAttribute("band", "Full"), 0)));
    setParamPlain(pid::xlow, num("xlow", 150.0, 40.0, 1000.0));
    setParamPlain(pid::xhigh, num("xhigh", 2500.0, 800.0, 12000.0));
    setParamPlain(pid::reso, num("reso", 30.0, 0.0, 100.0));
    setParamPlain(pid::evolve, num("evolve", 0.0, 0.0, 100.0));
    {
        const int bars = x->getIntAttribute("evolveBars", 8);
        int bi = 2;
        for (int i = 0; i < 4; ++i)
            if (core::kEvolveBars[static_cast<std::size_t>(i)] == bars) bi = i;
        setParamPlain(pid::evolveBars, static_cast<float>(bi));
    }
    setParamPlain(pid::echoRate, static_cast<float>(indexOf(core::kEchoRateNames, x->getStringAttribute("echoRate", "1/8D"), core::kDefaultEchoRate)));
    setParamPlain(pid::echoFb, num("echoFeedback", 45.0, 0.0, 95.0));
    setParamPlain(pid::echoMix, num("echoMix", 0.0, 0.0, 100.0));
    setParamPlain(pid::chain, x->getBoolAttribute("chain", false) ? 1.0f : 0.0f);
    {
        const auto str = x->getStringAttribute("chainSlots", "ABCD").toUpperCase();
        std::array<int, core::kMaxChain> slots{};
        int len = 0;
        for (int i = 0; i < str.length() && len < core::kMaxChain; ++i)
            if (str[i] >= 'A' && str[i] <= 'D') slots[static_cast<std::size_t>(len++)] = static_cast<int>(str[i] - 'A');
        setChain(std::max(1, len), slots);
    }
    auto readSteps = [this](const juce::XmlElement& parent, int bank) {
        for (auto* s : parent.getChildWithTagNameIterator("STEP")) {
            const int i = s->getIntAttribute("index", -1);
            if (i < 0 || i >= core::kMaxSteps) continue;
            core::Step st;
            st.on = s->getBoolAttribute("on", true);
            st.level = static_cast<float>(s->getDoubleAttribute("level", 1.0));
            st.gate = static_cast<float>(s->getDoubleAttribute("gate", 1.0));
            st.repeat = s->getIntAttribute("repeat", 1);
            st.chance = static_cast<float>(s->getDoubleAttribute("chance", 1.0));
            st.cutoff = static_cast<float>(s->getDoubleAttribute("cutoff", 1.0));
            st.pan = static_cast<float>(s->getDoubleAttribute("pan", 0.0));
            st.pitch = static_cast<float>(s->getDoubleAttribute("pitch", 0.0));
            st.reverse = s->getBoolAttribute("reverse", false);
            st.shape = s->getIntAttribute("shape", -1);
            setStep(bank, i, st);
        }
    };
    bool anyBank = false;
    for (auto* be : x->getChildWithTagNameIterator("BANK")) {
        const int b = be->getIntAttribute("index", -1);
        if (b < 0 || b >= kBanks) continue;
        readSteps(*be, b);
        anyBank = true;
    }
    if (!anyBank)  // preset da v0.1 (schema 1): passos direto no topo, valem para A-D
        for (int b = 0; b < kBanks; ++b) readSteps(*x, b);
    setPresetName(x->getStringAttribute("name", file.getFileNameWithoutExtension()));
    patternEdited();
    return true;
}

// ---------------------------------------------------------------- MIDI do padrao
// Uma volta do padrao em notas (C3 = 60), com o swing, o comprimento e o RATE atuais. Velocity = nivel do passo.
// GATE/RHYTHM: uma nota por passo ligado (duracao do passo). SEQUENCER: uma nota por pulso (REPEAT), com o GATE.
// STUTTER: uma nota por repeticao. Chance e evolve nao entram (o MIDI mostra o desenho do padrao).
juce::MidiMessageSequence ShutterProcessor::patternMidi(int bank) const {
    juce::MidiMessageSequence seq;
    const auto prm = currentParams();
    const auto pat = getPattern(bank);
    const double sb = core::rateBeats(prm.rate);
    constexpr double tpq = 960.0;
    auto stepStart = [&](int i) {  // inicio do passo i em batidas (com swing)
        const double split = 0.5 + 0.25 * juce::jlimit(0.0, 1.0, static_cast<double>(prm.swing));
        const int pair = i / 2;
        const bool odd = i % 2 == 1 && (2 * pair + 1) < prm.length && prm.swing > 0.0f;
        return 2.0 * sb * pair + (i % 2 == 1 ? (odd ? 2.0 * sb * split : sb) : 0.0);
    };
    for (int i = 0; i < prm.length; ++i) {
        const auto& st = pat[static_cast<std::size_t>(i)];
        if (!st.on) continue;
        const double t0 = stepStart(i), t1 = i + 1 < prm.length ? stepStart(i + 1) : sb * prm.length;
        const double len = t1 - t0;
        const auto vel = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(st.level * 127.0f)));
        int pulses = 1;
        double open = 1.0;
        if (prm.mode == core::Mode::Sequencer) {
            pulses = juce::jlimit(1, core::kMaxRepeat, st.repeat);
            open = juce::jlimit(0.05, 1.0, static_cast<double>(st.gate));
        } else if (prm.mode == core::Mode::Stutter) {
            pulses = core::stutterRepeats(st.repeat);
            open = 0.9;
        }
        for (int k = 0; k < pulses; ++k) {
            const double a = t0 + len * k / pulses, b = a + len / pulses * open;
            seq.addEvent(juce::MidiMessage::noteOn(1, 60, vel), a * tpq);
            seq.addEvent(juce::MidiMessage::noteOff(1, 60), std::max(a + 1.0 / tpq, b - 1.0 / tpq) * tpq);
        }
    }
    seq.updateMatchedPairs();
    return seq;
}

juce::File ShutterProcessor::writePatternMidi(int bank, const juce::File& target) const {
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote(960);
    auto seq = patternMidi(bank);
    juce::MidiMessageSequence track;
    track.addEvent(juce::MidiMessage::textMetaEvent(3, "EPINOX SHUTTER FX - padrao " + juce::String::charToString(static_cast<juce::juce_wchar>('A' + bank))), 0.0);
    track.addSequence(seq, 0.0);
    track.addEvent(juce::MidiMessage::endOfTrack(), std::max(seq.getEndTime(), core::rateBeats(currentParams().rate) * currentParams().length * 960.0));
    mf.addTrack(track);
    target.deleteFile();
    if (auto out = target.createOutputStream()) {
        if (mf.writeTo(*out)) return target;
    }
    return {};
}

juce::AudioProcessorEditor* ShutterProcessor::createEditor() { return new ShutterEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShutterProcessor(); }
