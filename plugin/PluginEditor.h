// EPINOX SHUTTER FX - interface. Desenhada em 960x540 (16:9) e escalada junto com a janela.
// Layout segue o mockup (cabecalho com preset, aba do modo, matriz 16 passos, lista de presets, 5 controles,
// painel de modo e rodape). Na Fase 1 so aparece o que funciona: modo GATE, sem STUTTER/RHYTHM/SEQUENCER/TRIGGER.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "PluginProcessor.h"

// Matriz de 16 passos: arrastar na barra = intensidade (e liga o passo); clique no LED embaixo ou botao direito
// na barra = liga/desliga. Arrastar pelo LED pinta varios passos de uma vez.
class StepMatrix final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit StepMatrix(ShutterProcessor& p) : proc_(p) {}
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void setScale(float s) { scale_ = s; repaint(); }

    juce::Rectangle<float> barBounds(int i) const;
    juce::Rectangle<float> ledBounds(int i) const;
    int columnAt(float x) const;

private:
    void edit(const juce::MouseEvent& e, bool first);
    ShutterProcessor& proc_;
    float scale_ = 1.0f;
    enum class Drag { None, Level, Toggle } drag_ = Drag::None;
    bool toggleValue_ = true;
    int lastToggled_ = -1;
    bool edited_ = false;
};

class ShutterEditor final : public juce::AudioProcessorEditor, private juce::Timer, private juce::ListBoxModel {
public:
    explicit ShutterEditor(ShutterProcessor& p);
    ~ShutterEditor() override;
    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;  // garante o renderizador por software no Windows

    // usados pela validacao automatica
    StepMatrix& matrix() { return matrix_; }
    void refreshPresetList();
    int numPresetRows() const { return numRows(); }
    void choosePresetRow(int row);
    void stepPreset(int delta);
    juce::Array<juce::Component*> controls();

    static constexpr int kBaseW = 960, kBaseH = 540;

private:
    class Look;
    void timerCallback() override;
    void askSaveName();
    int numRows() const;
    int currentRow() const;

    // ListBoxModel (lista de presets)
    int getNumRows() override { return numRows(); }
    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { choosePresetRow(row); }

    juce::Rectangle<int> R(float x, float y, float w, float h) const;  // retangulo em coordenadas base -> tela

    ShutterProcessor& proc_;
    std::unique_ptr<Look> look_;
    StepMatrix matrix_;
    juce::ListBox presetList_;
    juce::Label presetName_;
    juce::TextButton prevBtn_{"<"}, nextBtn_{">"}, saveBtn_{"SALVAR"};
    juce::Slider amount_, smooth_, rate_, mix_;
    juce::ComboBox shapeBox_;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SA> amountA_, smoothA_, rateA_, mixA_;
    std::unique_ptr<CA> shapeA_;
    juce::TooltipWindow tooltips_{this, 700};
    juce::Array<juce::File> userFiles_;
    int lastStep_ = -2;
    std::size_t lastPatternHash_ = 0;
    juce::String lastName_;
    float scale_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShutterEditor)
};
