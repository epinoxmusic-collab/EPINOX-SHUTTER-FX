// EPINOX SHUTTER FX - processador (JUCE). O som vem de shutter::core::Engine; aqui ficam parametros, os 4 padroes
// (A-D, em atomics: a thread de audio nunca trava), sidechain, MIDI, estado salvo no projeto e presets.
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
inline constexpr const char* mode = "mode";
inline constexpr const char* length = "length";
inline constexpr const char* swing = "swing";
inline constexpr const char* trigger = "trigger";
inline constexpr const char* sens = "sens";
inline constexpr const char* bank = "pattern";
}  // namespace pid

class ShutterProcessor final : public juce::AudioProcessor {
public:
    static constexpr int kBanks = 4;  // padroes A, B, C, D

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
    bool acceptsMidi() const override { return true; }  // trigger por MIDI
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

    // ---- padroes (salvos no projeto; nao automatizaveis). Chamado pela interface.
    int currentBank() const noexcept;
    void setStep(int bank, int index, const epinox::shutter::core::Step& s) noexcept;
    epinox::shutter::core::Step getStep(int bank, int index) const noexcept;
    epinox::shutter::core::Pattern getPattern(int bank) const noexcept;
    void setPattern(int bank, const epinox::shutter::core::Pattern& p) noexcept;
    // atalhos para o padrao selecionado
    void setStep(int index, const epinox::shutter::core::Step& s) noexcept { setStep(currentBank(), index, s); }
    epinox::shutter::core::Step getStep(int index) const noexcept { return getStep(currentBank(), index); }
    epinox::shutter::core::Pattern getPattern() const noexcept { return getPattern(currentBank()); }

    void randomizePattern(int bank, juce::uint32 seed);  // RANDOM (respeita o modo atual)
    void clearPattern(int bank);                          // LIMPAR
    void copyPattern(int fromBank, int toBank);
    void patternEdited();  // avisa o host que o projeto mudou (fim de um arrasto, preset)
    int playingStep() const noexcept { return playingStep_.load(std::memory_order_relaxed); }
    int triggerCount() const noexcept { return triggers_.load(std::memory_order_relaxed); }
    bool sidechainConnected() const noexcept { return sidechainActive_.load(std::memory_order_relaxed); }

    // ---- presets
    void applyFactoryPreset(int index);
    juce::String presetName() const;
    void setPresetName(const juce::String& n);
    static juce::File userPresetDirectory();
    juce::Array<juce::File> userPresetFiles() const;
    bool saveUserPreset(const juce::String& name, juce::File* savedFile = nullptr);
    bool loadUserPreset(const juce::File& file);

    juce::AudioProcessorValueTreeState apvts;

    epinox::shutter::core::Params currentParams() const noexcept;  // a mesma conta que o processBlock faz
    void setParamPlain(const char* id, float plain);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::ValueTree patternToTree(int bank) const;
    void patternFromTree(int bank, const juce::ValueTree& t);

    struct AtomicStep {
        std::atomic<bool> on{true};
        std::atomic<float> level{1.0f}, gate{1.0f}, chance{1.0f};
        std::atomic<int> repeat{1};
    };
    std::array<std::array<AtomicStep, epinox::shutter::core::kMaxSteps>, kBanks> steps_{};
    std::atomic<int> playingStep_{-1}, triggers_{0};
    std::atomic<bool> sidechainActive_{false};

    std::atomic<float>* amount_ = nullptr;
    std::atomic<float>* smooth_ = nullptr;
    std::atomic<float>* rate_ = nullptr;
    std::atomic<float>* shape_ = nullptr;
    std::atomic<float>* mix_ = nullptr;
    std::atomic<float>* mode_ = nullptr;
    std::atomic<float>* length_ = nullptr;
    std::atomic<float>* swing_ = nullptr;
    std::atomic<float>* trigger_ = nullptr;
    std::atomic<float>* sens_ = nullptr;
    std::atomic<float>* bank_ = nullptr;

    epinox::shutter::core::Engine engine_;
    std::array<int, 256> midiTrig_{};
    juce::CriticalSection nameLock_;
    juce::String presetName_{"Init"};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShutterProcessor)
};
