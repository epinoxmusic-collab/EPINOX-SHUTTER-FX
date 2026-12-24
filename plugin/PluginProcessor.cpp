#include "PluginProcessor.h"

#include <random>

#include "PluginEditor.h"

namespace core = epinox::shutter::core;

namespace {
constexpr const char* kStateType = "EPINOX_SHUTTER_FX";
constexpr const char* kPatternType = "PATTERN";
constexpr const char* kPresetFileType = "EPINOX_SHUTTER_PRESET";
constexpr int kPresetSchema = 2;  // 2 = v0.2+ (modos, 32 passos, 4 padroes); 1 = v0.1 (16 passos, so nivel)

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
    return s;
}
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
    for (int b = 0; b < kBanks; ++b) setPattern(b, core::defaultPattern());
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

void ShutterProcessor::prepareToPlay(double sampleRate, int) { engine_.prepare(sampleRate); }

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
    return p;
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

    // note-on (trigger por MIDI), na amostra exata
    int nTrig = 0;
    for (const auto m : midi)
        if (m.getMessage().isNoteOn() && nTrig < static_cast<int>(midiTrig_.size()))
            midiTrig_[static_cast<std::size_t>(nTrig++)] = juce::jlimit(0, n - 1, m.samplePosition);
    midi.clear();

    core::Transport t;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            t.playing = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition()) { t.hasPpq = true; t.ppq = *ppq; }
            if (const auto bpm = pos->getBpm()) { t.hasBpm = true; t.bpm = *bpm; }
        }
    }
    const core::Pattern pat = getPattern(currentBank());
    float* L = main.getWritePointer(0);
    float* R = ch > 1 ? main.getWritePointer(1) : nullptr;
    const int before = engine_.triggerCount();
    const int step = engine_.process(L, R, n, pat, currentParams(), t, scL, scR, nTrig > 0 ? midiTrig_.data() : nullptr, nTrig);
    playingStep_.store(step, std::memory_order_relaxed);
    if (engine_.triggerCount() != before) triggers_.fetch_add(engine_.triggerCount() - before, std::memory_order_relaxed);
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
}

core::Step ShutterProcessor::getStep(int bank, int index) const noexcept {
    const auto& a = steps_[static_cast<std::size_t>(juce::jlimit(0, kBanks - 1, bank))][static_cast<std::size_t>(juce::jlimit(0, core::kMaxSteps - 1, index))];
    core::Step s;
    s.on = a.on.load(std::memory_order_relaxed);
    s.level = a.level.load(std::memory_order_relaxed);
    s.gate = a.gate.load(std::memory_order_relaxed);
    s.repeat = a.repeat.load(std::memory_order_relaxed);
    s.chance = a.chance.load(std::memory_order_relaxed);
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
        setStep(bank, i, s);
    }
}

// ---------------------------------------------------------------- estado do projeto
void ShutterProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    for (int i = state.getNumChildren(); --i >= 0;)
        if (state.getChild(i).hasType(kPatternType)) state.removeChild(i, nullptr);
    for (int b = 0; b < kBanks; ++b) state.appendChild(patternToTree(b), nullptr);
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
        for (int i = tree.getNumChildren(); --i >= 0;)
            if (tree.getChild(i).hasType(kPatternType)) tree.removeChild(i, nullptr);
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
    const auto pat = core::presetPattern(fp);
    for (int b = 0; b < kBanks; ++b) setPattern(b, pat);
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

juce::AudioProcessorEditor* ShutterProcessor::createEditor() { return new ShutterEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShutterProcessor(); }
