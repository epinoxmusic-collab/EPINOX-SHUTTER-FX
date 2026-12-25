// EPINOX SHUTTER FX - interface. Desenhada em 960x540 (16:9) e escalada junto com a janela.
// Cabecalho com preset; abas dos 4 modos; padroes A-D, RANDOM e LIMPAR; matriz de ate 32 passos com forma de onda
// e faixas (NIVEL, GATE, REPEAT, CHANCE, FILTRO, PAN, PITCH, REVERSO, FORMA - so as que o modo usa) e botao MIDI
// (arrastar o padrao); lista de presets; paginas SOM / BANDA / ECO / MOVIMENTO; painel AVANCADO (TRIGGER, SWING,
// SENS); rodape com estado. So aparece o que funciona.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

#include "PluginProcessor.h"

enum class Lane { Level = 0, Gate, Repeat, Chance, Filter, Pan, Pitch, Reverse, Shape };
inline constexpr int kNumLanes = 9;
enum class Page { Sound = 0, Band, Echo, Motion };
inline constexpr int kNumPages = 4;

// Botao que se arrasta para o Ableton: gera o .mid do padrao selecionado. Clique = salvar o .mid onde quiser.
class MidiDragButton final : public juce::TextButton {
public:
    explicit MidiDragButton(ShutterProcessor& p) : juce::TextButton("MIDI"), proc_(p) {}
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    juce::File makeFile() const;  // arquivo temporario com o padrao selecionado

private:
    ShutterProcessor& proc_;
    bool dragging_ = false;
    std::unique_ptr<juce::FileChooser> chooser_;
};

// Matriz de passos: arrastar na barra = valor da faixa escolhida (na faixa NIVEL tambem liga o passo);
// clique no LED embaixo (ou botao direito na barra) = liga/desliga; arrastar pelos LEDs pinta varios passos.
class StepMatrix final : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit StepMatrix(ShutterProcessor& p) : proc_(p) {}
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void setScale(float s) { scale_ = s; repaint(); }
    void setLane(Lane l) { lane_ = l; repaint(); }
    Lane lane() const { return lane_; }

    int rows() const;  // 1 (ate 16 passos) ou 2
    juce::Rectangle<float> barBounds(int i) const;
    juce::Rectangle<float> ledBounds(int i) const;
    int stepAt(juce::Point<float> p) const;  // -1 = fora

    static float laneValue(Lane l, const epinox::shutter::core::Step& s, epinox::shutter::core::Mode m);  // 0..1 para desenhar

private:
    void edit(const juce::MouseEvent& e, bool first);
    ShutterProcessor& proc_;
    float scale_ = 1.0f;
    Lane lane_ = Lane::Level;
    enum class Drag { None, Value, Toggle, Reverse } drag_ = Drag::None;
    bool toggleValue_ = true, reverseValue_ = true;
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
    // cliques sincronos (o triggerClick do JUCE e assincrono)
    void clickMode(int m) { modeTabs_[static_cast<std::size_t>(m)].onClick(); }
    void clickBank(int b) { bankBtns_[static_cast<std::size_t>(b)].onClick(); }
    void clickLane(int l) { laneTabs_[static_cast<std::size_t>(l)].onClick(); }
    void clickPage(int pg) { pageTabs_[static_cast<std::size_t>(pg)].onClick(); }
    void clickChainSlot(int i) { chainSlots_[static_cast<std::size_t>(i)].onClick(); }
    void clickChainOn() { chainBtn_.onClick(); }
    void chooseChainLength(int len) { chainLenBox_.setSelectedId(len, juce::dontSendNotification); chainLenBox_.onChange(); }
    Page page() const { return page_; }
    bool isShowing(const juce::Component& c) const { return c.isVisible(); }
    MidiDragButton& midiButton() { return midiBtn_; }
    void clickRandom() { randomBtn_.onClick(); }
    void clickClear() { clearBtn_.onClick(); }
    void chooseLength(int len) { lengthBox_.setSelectedId(len, juce::dontSendNotification); lengthBox_.onChange(); }
    bool laneVisible(int l) const { return laneTabs_[static_cast<std::size_t>(l)].isVisible(); }
    void syncNow() { timerCallback(); }
    juce::Array<juce::Component*> controls();

    static constexpr int kBaseW = 960, kBaseH = 540;

private:
    class Look;
    void timerCallback() override;
    void askSaveName();
    int numRows() const;
    int currentRow() const;
    void updateLanes();
    void showPage(Page pg);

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
    std::array<juce::TextButton, 4> modeTabs_, bankBtns_, pageTabs_;
    std::array<juce::TextButton, kNumLanes> laneTabs_;
    juce::TextButton randomBtn_{"RANDOM"}, clearBtn_{"LIMPAR"};
    juce::ComboBox lengthBox_, shapeBox_, triggerBox_, bandBox_, evolveBarsBox_, chainLenBox_;
    juce::Slider amount_, smooth_, rate_, mix_, swing_, sens_, xlow_, xhigh_, reso_, echoRate_, echoFb_, echoMix_, evolve_;
    juce::TextButton chainBtn_{"OFF"};
    std::array<juce::TextButton, epinox::shutter::core::kMaxChain> chainSlots_;
    MidiDragButton midiBtn_;
    Page page_ = Page::Sound;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<SA> amountA_, smoothA_, rateA_, mixA_, swingA_, sensA_, xlowA_, xhighA_, resoA_, echoRateA_, echoFbA_, echoMixA_, evolveA_;
    std::unique_ptr<CA> shapeA_, triggerA_, bandA_, evolveBarsA_;
    juce::TooltipWindow tooltips_{this, 700};
    juce::Image logo_;  // EPINOX MUSIC
    juce::Array<juce::File> userFiles_;
    int lastStep_ = -2, lastTrig_ = 0, flash_ = 0, lastMode_ = -1, lastPlayingBank_ = -1, lastHold_ = -2;
    std::size_t lastHash_ = 0;
    juce::String lastName_;
    float scale_ = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShutterEditor)
};
