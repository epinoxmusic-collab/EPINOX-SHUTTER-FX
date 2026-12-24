// EPINOX SHUTTER FX - processador (JUCE). O som vem de shutter::core::GateEngine; aqui ficam parametros,
// padrao de passos (atomics: a thread de audio nunca trava), estado salvo no projeto e presets.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include "shutter/Core.h"
#include "shutter/Presets.h"

namespace pid {
inline constexpr const char* amount = "amount";
inline constexpr const char* smooth = "smooth";
inline constexpr const char* rate = "rate";
inline constexpr const char* shape = "shape";
inline constexpr const char* mix = "mix";
}  // namespace pid

class ShutterProcessor final : public juce::AudioProcessor {
public:
    ShutterProcessor();
    ~ShutterProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "EPINOX SHUTTER FX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // ---- padrao de passos (salvo no projeto; nao automatizavel). Chamado pela interface.
    void setStep(int index, bool on, float level) noexcept;
    epinox::shutter::core::Step getStep(int index) const noexcept;
    epinox::shutter::core::Pattern getPattern() const noexcept;
    void setPattern(const epinox::shutter::core::Pattern& p) noexcept;
    void patternEdited();  // avisa o host que o projeto mudou (fim de um arrasto, preset)
    int playingStep() const noexcept { return playingStep_.load(std::memory_order_relaxed); }

    // ---- presets
    void applyFactoryPreset(int index);
    juce::String presetName() const;
    void setPresetName(const juce::String& n);
    static juce::File userPresetDirectory();
    juce::Array<juce::File> userPresetFiles() const;
    bool saveUserPreset(const juce::String& name, juce::File* savedFile = nullptr);
    bool loadUserPreset(const juce::File& file);

    juce::AudioProcessorValueTreeState apvts;

    // usado pela validacao: a mesma conta que o processBlock faz
    epinox::shutter::core::Params currentParams() const noexcept;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree patternToTree() const;
    void patternFromTree(const juce::ValueTree& t);
    void setParamPlain(const char* id, float plain);

    std::array<std::atomic<bool>, epinox::shutter::core::kSteps> stepOn_{};
    std::array<std::atomic<float>, epinox::shutter::core::kSteps> stepLevel_{};
    std::atomic<int> playingStep_{-1};

    std::atomic<float>* amount_ = nullptr;
    std::atomic<float>* smooth_ = nullptr;
    std::atomic<float>* rate_ = nullptr;
    std::atomic<float>* shape_ = nullptr;
    std::atomic<float>* mix_ = nullptr;

    epinox::shutter::core::GateEngine engine_;
    juce::CriticalSection nameLock_;
    juce::String presetName_{"Init"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShutterProcessor)
};
