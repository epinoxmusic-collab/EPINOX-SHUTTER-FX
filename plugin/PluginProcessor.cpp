#include "PluginProcessor.h"

#include "PluginEditor.h"

namespace core = epinox::shutter::core;

namespace {
constexpr const char* kStateType = "EPINOX_SHUTTER_FX";
constexpr const char* kPatternType = "PATTERN";
constexpr const char* kPresetFileType = "EPINOX_SHUTTER_PRESET";
constexpr int kPresetSchema = 1;

juce::StringArray namesOf(const char* const* names, int n) {
    juce::StringArray a;
    for (int i = 0; i < n; ++i) a.add(names[i]);
    return a;
}
}  // namespace

ShutterProcessor::ShutterProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, kStateType, createLayout()) {
    amount_ = apvts.getRawParameterValue(pid::amount);
    smooth_ = apvts.getRawParameterValue(pid::smooth);
    rate_ = apvts.getRawParameterValue(pid::rate);
    shape_ = apvts.getRawParameterValue(pid::shape);
    mix_ = apvts.getRawParameterValue(pid::mix);
    setPattern(core::defaultPattern());
}

juce::AudioProcessorValueTreeState::ParameterLayout ShutterProcessor::createLayout() {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = AudioParameterFloatAttributes().withLabel("%");
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::amount, 1}, "Amount", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::smooth, 1}, "Smooth", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 12.0f, pct));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::rate, 1}, "Rate", namesOf(core::kRateNames.data(), core::kNumRates), core::kDefaultRate));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{pid::shape, 1}, "Shape", namesOf(core::kShapeNames.data(), core::kNumShapes), 0));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{pid::mix, 1}, "Mix", NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f, pct));
    return l;
}

bool ShutterProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void ShutterProcessor::prepareToPlay(double sampleRate, int) { engine_.prepare(sampleRate); }

core::Params ShutterProcessor::currentParams() const noexcept {
    core::Params p;
    p.amount = amount_->load(std::memory_order_relaxed) / 100.0f;
    p.smooth = smooth_->load(std::memory_order_relaxed) / 100.0f;
    p.mix = mix_->load(std::memory_order_relaxed) / 100.0f;
    p.rate = juce::jlimit(0, core::kNumRates - 1, juce::roundToInt(rate_->load(std::memory_order_relaxed)));
    p.shape = static_cast<core::Shape>(juce::jlimit(0, core::kNumShapes - 1, juce::roundToInt(shape_->load(std::memory_order_relaxed))));
    return p;
}

void ShutterProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels();
    for (int ch = inCh; ch < getTotalNumOutputChannels(); ++ch) buffer.clear(ch, 0, n);
    if (n <= 0 || inCh <= 0) return;

    core::Transport t;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            t.playing = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition()) { t.hasPpq = true; t.ppq = *ppq; }
            if (const auto bpm = pos->getBpm()) { t.hasBpm = true; t.bpm = *bpm; }
        }
    }
    const core::Pattern pat = getPattern();
    float* L = buffer.getWritePointer(0);
    float* R = inCh > 1 ? buffer.getWritePointer(1) : nullptr;
    const int step = engine_.process(L, R, n, pat, currentParams(), t);
    playingStep_.store(step, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- padrao
void ShutterProcessor::setStep(int index, bool on, float level) noexcept {
    if (index < 0 || index >= core::kSteps) return;
    stepOn_[static_cast<std::size_t>(index)].store(on, std::memory_order_relaxed);
    stepLevel_[static_cast<std::size_t>(index)].store(juce::jlimit(0.0f, 1.0f, level), std::memory_order_relaxed);
}

core::Step ShutterProcessor::getStep(int index) const noexcept {
    const auto i = static_cast<std::size_t>(juce::jlimit(0, core::kSteps - 1, index));
    return {stepOn_[i].load(std::memory_order_relaxed), stepLevel_[i].load(std::memory_order_relaxed)};
}

core::Pattern ShutterProcessor::getPattern() const noexcept {
    core::Pattern p{};
    for (int i = 0; i < core::kSteps; ++i) p[static_cast<std::size_t>(i)] = getStep(i);
    return p;
}

void ShutterProcessor::setPattern(const core::Pattern& p) noexcept {
    for (int i = 0; i < core::kSteps; ++i) setStep(i, p[static_cast<std::size_t>(i)].on, p[static_cast<std::size_t>(i)].level);
}

void ShutterProcessor::patternEdited() { updateHostDisplay(ChangeDetails{}.withNonParameterStateChanged(true)); }

juce::ValueTree ShutterProcessor::patternToTree() const {
    juce::ValueTree t(kPatternType);
    t.setProperty("steps", core::kSteps, nullptr);
    for (int i = 0; i < core::kSteps; ++i) {
        const auto s = getStep(i);
        t.setProperty("on" + juce::String(i), s.on, nullptr);
        t.setProperty("lv" + juce::String(i), s.level, nullptr);
    }
    return t;
}

void ShutterProcessor::patternFromTree(const juce::ValueTree& t) {
    if (!t.isValid()) return;
    for (int i = 0; i < core::kSteps; ++i) {
        const auto cur = getStep(i);
        const bool on = t.getProperty("on" + juce::String(i), cur.on);
        const float lv = static_cast<float>(static_cast<double>(t.getProperty("lv" + juce::String(i), cur.level)));
        setStep(i, on, std::isfinite(lv) ? lv : 1.0f);
    }
}

// ---------------------------------------------------------------- estado do projeto
void ShutterProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    state.removeChild(state.getChildWithName(kPatternType), nullptr);
    state.appendChild(patternToTree(), nullptr);
    state.setProperty("presetName", presetName(), nullptr);
    state.setProperty("version", JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void ShutterProcessor::setStateInformation(const void* data, int sizeInBytes) {
    try {
        std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
        if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
        auto tree = juce::ValueTree::fromXml(*xml);
        patternFromTree(tree.getChildWithName(kPatternType));
        setPresetName(tree.getProperty("presetName", "Init").toString());
        tree.removeChild(tree.getChildWithName(kPatternType), nullptr);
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
    setPattern(core::presetPattern(fp));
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
    x.setAttribute("mode", "Gate");
    const auto p = currentParams();
    x.setAttribute("amount", p.amount * 100.0);
    x.setAttribute("smooth", p.smooth * 100.0);
    x.setAttribute("mix", p.mix * 100.0);
    x.setAttribute("rate", core::kRateNames[static_cast<std::size_t>(p.rate)]);
    x.setAttribute("shape", core::kShapeNames[static_cast<std::size_t>(static_cast<int>(p.shape))]);
    for (int i = 0; i < core::kSteps; ++i) {
        auto* s = x.createNewChildElement("STEP");
        const auto st = getStep(i);
        s->setAttribute("index", i);
        s->setAttribute("on", st.on);
        s->setAttribute("level", st.level);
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
    auto indexOf = [](const auto& names, const juce::String& v, int fallback) {
        for (int i = 0; i < static_cast<int>(names.size()); ++i)
            if (v.equalsIgnoreCase(names[static_cast<std::size_t>(i)])) return i;
        return fallback;
    };
    setParamPlain(pid::amount, static_cast<float>(juce::jlimit(0.0, 100.0, x->getDoubleAttribute("amount", 100.0))));
    setParamPlain(pid::smooth, static_cast<float>(juce::jlimit(0.0, 100.0, x->getDoubleAttribute("smooth", 12.0))));
    setParamPlain(pid::mix, static_cast<float>(juce::jlimit(0.0, 100.0, x->getDoubleAttribute("mix", 100.0))));
    setParamPlain(pid::rate, static_cast<float>(indexOf(core::kRateNames, x->getStringAttribute("rate"), core::kDefaultRate)));
    setParamPlain(pid::shape, static_cast<float>(indexOf(core::kShapeNames, x->getStringAttribute("shape"), 0)));
    for (auto* s : x->getChildWithTagNameIterator("STEP")) {
        const int i = s->getIntAttribute("index", -1);
        const double lv = s->getDoubleAttribute("level", 1.0);
        setStep(i, s->getBoolAttribute("on", true), static_cast<float>(std::isfinite(lv) ? lv : 1.0));
    }
    setPresetName(x->getStringAttribute("name", file.getFileNameWithoutExtension()));
    patternEdited();
    return true;
}

juce::AudioProcessorEditor* ShutterProcessor::createEditor() { return new ShutterEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShutterProcessor(); }
