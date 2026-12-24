#include "PluginEditor.h"

#include <functional>

namespace core = epinox::shutter::core;

namespace {
const juce::Colour kBg{0xff06080a}, kPanel{0xff0d1114}, kPanel2{0xff11171b}, kEdge{0xff1f2a2c}, kEdgeHi{0xff2c3d3a};
const juce::Colour kNeon{0xff39ff6a}, kNeonDim{0xff1d7a3d}, kText{0xffe8efe9}, kDim{0xff7f8c86}, kCellOff{0xff121a1c};

juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::String T(const char* utf8) { return juce::String::fromUTF8(utf8); }  // textos com acento

void drawShapeIcon(juce::Graphics& g, juce::Rectangle<float> r, core::Shape shape, juce::Colour c, float thick) {
    juce::Path p;
    const int n = 48;
    for (int cyc = 0; cyc < 2; ++cyc) {
        for (int i = 0; i <= n; ++i) {
            const double ph = static_cast<double>(i) / n;
            const float gain = shape == core::Shape::Square ? (ph < 0.5 ? 1.0f : 0.0f) : core::shapeGain(shape, ph);
            const float x = r.getX() + r.getWidth() * (static_cast<float>(cyc) + static_cast<float>(ph)) * 0.5f;
            const float y = r.getBottom() - r.getHeight() * gain;
            if (cyc == 0 && i == 0) p.startNewSubPath(x, y);
            else p.lineTo(x, y);
        }
    }
    g.setColour(c);
    g.strokePath(p, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

const char* kLaneNames[] = {"NÍVEL", "GATE", "REPEAT", "CHANCE"};
const char* kLaneTips[] = {"Intensidade de cada passo (arrastar tambem liga o passo).",
                           "SEQUENCER: quanto de cada pulso fica aberto (5% a 100%).",
                           "SEQUENCER: pulsos dentro do passo (1 a 8). STUTTER: repeticoes do comeco do passo (2 a 8).",
                           "Probabilidade de o passo tocar a cada volta (sorteio fixo: o render sai sempre igual)."};
const char* kModeTips[] = {"GATE: corta e abre o som no ritmo dos passos.",
                           "STUTTER: os passos ligados repetem o comeco do passo (REPEAT vezes); os desligados deixam o som passar.",
                           "RHYTHM: o volume anda de um passo para o outro, sem cortes secos (SHAPE escolhe a curva).",
                           "SEQUENCER: cada passo com pulsos (REPEAT), tempo aberto (GATE) e chance proprios."};

bool laneUsed(Lane l, core::Mode m) {
    switch (l) {
        case Lane::Level:
        case Lane::Chance: return true;
        case Lane::Gate: return m == core::Mode::Sequencer;
        case Lane::Repeat: return m == core::Mode::Sequencer || m == core::Mode::Stutter;
    }
    return true;
}
}  // namespace

// ================================================================= visual (knobs, botoes, combos)
class ShutterEditor::Look final : public juce::LookAndFeel_V4 {
public:
    float scale = 1.0f;
    Look() {
        setColour(juce::ComboBox::backgroundColourId, kPanel2);
        setColour(juce::ComboBox::outlineColourId, kEdge);
        setColour(juce::ComboBox::textColourId, kText);
        setColour(juce::ComboBox::arrowColourId, kNeon);
        setColour(juce::PopupMenu::backgroundColourId, kPanel);
        setColour(juce::PopupMenu::textColourId, kText);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kNeonDim);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextButton::buttonColourId, kPanel2);
        setColour(juce::TextButton::buttonOnColourId, kNeon);
        setColour(juce::TextButton::textColourOffId, kText);
        setColour(juce::TextButton::textColourOnId, kBg);
        setColour(juce::Slider::textBoxTextColourId, kText);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::Label::textColourId, kText);
        setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::ScrollBar::thumbColourId, kNeonDim);
        setColour(juce::ScrollBar::trackColourId, kPanel2);
        setColour(juce::TooltipWindow::backgroundColourId, kPanel2);
        setColour(juce::TooltipWindow::textColourId, kText);
        setColour(juce::TooltipWindow::outlineColourId, kNeonDim);
        setColour(juce::AlertWindow::backgroundColourId, kPanel);
        setColour(juce::AlertWindow::textColourId, kText);
        setColour(juce::AlertWindow::outlineColourId, kNeonDim);
        setColour(juce::TextEditor::backgroundColourId, kPanel2);
        setColour(juce::TextEditor::textColourId, kText);
        setColour(juce::TextEditor::outlineColourId, kEdge);
        setColour(juce::TextEditor::focusedOutlineColourId, kNeon);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& sl) override {
        const auto b = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)).reduced(4.0f * scale);
        const float rad = std::min(b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const float th = std::max(2.0f, 4.0f * scale * std::min(1.0f, rad / (40.0f * scale)));
        const bool on = sl.isEnabled();
        juce::Path track, val;
        track.addCentredArc(c.x, c.y, rad - th, rad - th, 0.0f, a0, a1, true);
        val.addCentredArc(c.x, c.y, rad - th, rad - th, 0.0f, a0, ang, true);
        g.setColour(kEdge);
        g.strokePath(track, juce::PathStrokeType(th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (on) {
            g.setColour(kNeon.withAlpha(0.25f));
            g.strokePath(val, juce::PathStrokeType(th * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(on ? kNeon : kDim.withAlpha(0.5f));
        g.strokePath(val, juce::PathStrokeType(th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float inner = rad - th * 3.2f;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff222a2c), c.x, c.y - inner, juce::Colour(0xff0a0e10), c.x, c.y + inner, false));
        g.fillEllipse(c.x - inner, c.y - inner, inner * 2.0f, inner * 2.0f);
        g.setColour(kEdgeHi);
        g.drawEllipse(c.x - inner, c.y - inner, inner * 2.0f, inner * 2.0f, 1.0f);
        const auto tip = c.getPointOnCircumference(inner * 0.78f, ang);
        const auto base = c.getPointOnCircumference(inner * 0.30f, ang);
        g.setColour(on ? kText : kDim);
        g.drawLine(base.x, base.y, tip.x, tip.y, std::max(1.5f, 2.2f * scale));
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = b.getToggleState();
        if (on) {
            g.setColour(kNeon.withAlpha(0.18f));
            g.fillRoundedRectangle(r, 6.0f * scale);
            g.setColour(kNeon);
            g.fillRoundedRectangle(r.reduced(1.5f * scale), 5.0f * scale);
            return;
        }
        g.setColour(down ? kNeonDim : (over ? kPanel2.brighter(0.08f) : kPanel2));
        g.fillRoundedRectangle(r, 5.0f * scale);
        g.setColour(over ? kNeon.withAlpha(0.7f) : kEdge);
        g.drawRoundedRectangle(r, 5.0f * scale, 1.0f);
    }
    juce::Font getTextButtonFont(juce::TextButton&, int h) override { return font(std::min(13.0f * scale, h * 0.55f), true); }

    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override {
        const auto r = juce::Rectangle<float>(0, 0, static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
        g.setColour(kPanel2);
        g.fillRoundedRectangle(r, 5.0f * scale);
        g.setColour(kEdge);
        g.drawRoundedRectangle(r, 5.0f * scale, 1.0f);
        juce::Path arrow;
        const float ax = static_cast<float>(w) - 12.0f * scale, ay = static_cast<float>(h) * 0.5f, s = 3.5f * scale;
        arrow.addTriangle(ax - s, ay - s * 0.6f, ax + s, ay - s * 0.6f, ax, ay + s * 0.7f);
        g.setColour(kNeon);
        g.fillPath(arrow);
    }
    juce::Font getComboBoxFont(juce::ComboBox& b) override { return font(std::min(14.0f * scale, b.getHeight() * 0.58f)); }
    void positionComboBoxText(juce::ComboBox& b, juce::Label& l) override {
        l.setBounds(4, 1, b.getWidth() - static_cast<int>(22 * scale), b.getHeight() - 2);
        l.setFont(getComboBoxFont(b));
        l.setJustificationType(juce::Justification::centred);
    }
    juce::Font getPopupMenuFont() override { return font(14.0f * scale); }
    juce::Font getSliderPopupFont(juce::Slider&) override { return font(13.0f * scale); }
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(font((s.getHeight() < 80 * scale ? 12.5f : 15.0f) * scale, true));
        l->setJustificationType(juce::Justification::centred);
        return l;
    }
};

// ================================================================= matriz de passos
int StepMatrix::rows() const { return proc_.currentParams().length > 16 ? 2 : 1; }

juce::Rectangle<float> StepMatrix::barBounds(int i) const {
    const float s = scale_, gap = 4.0f * s;
    const int nr = rows();
    const float rowH = static_cast<float>(getHeight()) / static_cast<float>(nr);
    const int row = i / 16, col = i % 16;
    const float numH = (nr == 1 ? 18.0f : 14.0f) * s, ledH = (nr == 1 ? 18.0f : 12.0f) * s;
    const float w = (static_cast<float>(getWidth()) - gap * 17.0f) / 16.0f;
    const float x = gap + static_cast<float>(col) * (w + gap);
    const float y = static_cast<float>(row) * rowH + numH;
    return {x, y, w, rowH - numH - ledH - gap * 1.5f};
}

juce::Rectangle<float> StepMatrix::ledBounds(int i) const {
    const auto b = barBounds(i);
    const float s = scale_;
    const float ledH = (rows() == 1 ? 18.0f : 12.0f) * s;
    return {b.getX(), b.getBottom() + 3.0f * s, b.getWidth(), ledH - 1.0f * s};
}

int StepMatrix::stepAt(juce::Point<float> p) const {
    const int nr = rows();
    const float rowH = static_cast<float>(getHeight()) / static_cast<float>(nr);
    const int row = juce::jlimit(0, nr - 1, static_cast<int>(p.y / rowH));
    for (int c = 0; c < 16; ++c) {
        const auto b = barBounds(row * 16 + c);
        if (p.x < b.getRight() + 2.0f * scale_) return row * 16 + c;
    }
    return row * 16 + 15;
}

float StepMatrix::laneValue(Lane l, const core::Step& s, core::Mode m) {
    switch (l) {
        case Lane::Level: return s.level;
        case Lane::Gate: return s.gate;
        case Lane::Repeat: {
            const int r = m == core::Mode::Stutter ? core::stutterRepeats(s.repeat) : s.repeat;
            return static_cast<float>(r - 1) / 7.0f;
        }
        case Lane::Chance: return s.chance;
    }
    return s.level;
}

void StepMatrix::paint(juce::Graphics& g) {
    const float s = scale_;
    const auto prm = proc_.currentParams();
    const int playing = proc_.playingStep();
    const int nr = rows();
    const int shown = nr * 16;
    for (int i = 0; i < shown; ++i) {
        const auto b = barBounds(i);
        const auto st = proc_.getStep(i);
        const bool active = i < prm.length;
        const bool isPlay = active && i == playing;
        const float alpha = active ? 1.0f : 0.25f;
        // numero do passo (tempo forte a cada 4)
        g.setColour((isPlay ? kNeon : (i % 4 == 0 ? kText : kDim)).withMultipliedAlpha(alpha));
        g.setFont(font((nr == 1 ? 13.0f : 10.5f) * s, i % 4 == 0));
        g.drawText(juce::String(i + 1), juce::Rectangle<float>(b.getX(), b.getY() - (nr == 1 ? 18.0f : 14.0f) * s, b.getWidth(), (nr == 1 ? 18.0f : 14.0f) * s),
                   juce::Justification::centred);
        // fundo segmentado
        g.setColour(kCellOff.withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(b, 3.0f * s);
        g.setColour(kBg.withAlpha(0.55f));
        for (int k = 1; k < 8; ++k) g.fillRect(b.getX(), b.getY() + b.getHeight() * static_cast<float>(k) / 8.0f, b.getWidth(), std::max(1.0f, 1.2f * s));
        // valor da faixa
        const float v = juce::jlimit(0.0f, 1.0f, laneValue(lane_, st, prm.mode));
        const float hh = std::max(2.0f * s, b.getHeight() * (lane_ == Lane::Repeat ? (0.12f + 0.88f * v) : v));
        const auto bar = b.withTop(b.getBottom() - hh);
        if (st.on && active) {
            const auto top = lane_ == Lane::Level ? kNeon : (lane_ == Lane::Chance ? juce::Colour(0xff5ce1ff) : juce::Colour(0xffb8ff3a));
            g.setGradientFill(juce::ColourGradient(top.withAlpha(isPlay ? 1.0f : 0.9f), bar.getX(), bar.getY(), kNeonDim.withAlpha(0.85f), bar.getX(), bar.getBottom(), false));
            g.fillRoundedRectangle(bar, 3.0f * s);
            g.setColour(juce::Colours::white.withAlpha(isPlay ? 0.9f : 0.5f));
            g.fillRect(bar.getX() + 2.0f * s, bar.getY(), bar.getWidth() - 4.0f * s, std::max(1.0f, 1.5f * s));
        } else {
            g.setColour(kDim.withAlpha(0.35f * alpha));
            g.drawRoundedRectangle(bar.reduced(1.0f), 3.0f * s, 1.0f);
        }
        // numero da faixa (REPEAT / CHANCE / GATE)
        if (lane_ != Lane::Level && active) {
            juce::String t;
            if (lane_ == Lane::Repeat) t = juce::String(prm.mode == core::Mode::Stutter ? core::stutterRepeats(st.repeat) : st.repeat) + "x";
            else if (lane_ == Lane::Chance) t = juce::String(juce::roundToInt(st.chance * 100.0f));
            else t = juce::String(juce::roundToInt(st.gate * 100.0f));
            g.setColour(st.on ? kBg : kDim);
            g.setFont(font((nr == 1 ? 11.0f : 9.5f) * s, true));
            g.drawText(t, b.withHeight(14.0f * s).withY(b.getBottom() - 15.0f * s), juce::Justification::centred);
        }
        g.setColour(isPlay ? kNeon : kEdge.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(b, 3.0f * s, isPlay ? 2.0f * s : 1.0f);
        // LED liga/desliga
        const auto led = ledBounds(i);
        const bool lit = st.on && active;
        g.setColour(lit ? kNeon.withAlpha(isPlay ? 1.0f : 0.8f) : kPanel2.withMultipliedAlpha(active ? 1.0f : 0.5f));
        g.fillRoundedRectangle(led, 3.0f * s);
        g.setColour((lit ? kNeon : kEdge).withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(led, 3.0f * s, 1.0f);
    }
}

void StepMatrix::edit(const juce::MouseEvent& e, bool first) {
    const auto pos = e.position;
    const int i = stepAt(pos);
    const auto prm = proc_.currentParams();
    if (i < 0 || i >= prm.length) return;  // passos alem do LENGTH nao tocam: nao editaveis
    auto st = proc_.getStep(i);
    if (first) {
        const auto led = ledBounds(i);
        const bool inLed = pos.y >= led.getY() - 2.0f * scale_ && pos.y <= led.getBottom() + 3.0f * scale_;
        if (inLed || e.mods.isRightButtonDown()) {
            drag_ = Drag::Toggle;
            toggleValue_ = !st.on;
        } else {
            drag_ = Drag::Value;
        }
        lastToggled_ = -1;
    }
    if (drag_ == Drag::Toggle) {
        if (i != lastToggled_) {
            st.on = toggleValue_;
            proc_.setStep(i, st);
            lastToggled_ = i;
            edited_ = true;
        }
    } else if (drag_ == Drag::Value) {
        const auto b = barBounds(i);
        const float norm = juce::jlimit(0.0f, 1.0f, (b.getBottom() - pos.y) / b.getHeight());
        switch (lane_) {
            case Lane::Level: st.level = std::max(0.05f, norm); st.on = true; break;
            case Lane::Gate: st.gate = juce::jlimit(0.05f, 1.0f, std::round(norm * 20.0f) / 20.0f); break;
            case Lane::Repeat: {
                st.repeat = 1 + juce::roundToInt(norm * 7.0f);
                if (prm.mode == core::Mode::Stutter) st.repeat = std::max(2, st.repeat);
                break;
            }
            case Lane::Chance: st.chance = std::round(norm * 20.0f) / 20.0f; break;
        }
        proc_.setStep(i, st);
        edited_ = true;
    }
    repaint();
}

void StepMatrix::mouseDown(const juce::MouseEvent& e) { edit(e, true); }
void StepMatrix::mouseDrag(const juce::MouseEvent& e) { edit(e, false); }
void StepMatrix::mouseUp(const juce::MouseEvent&) {
    drag_ = Drag::None;
    if (edited_) proc_.patternEdited();
    edited_ = false;
}

// ================================================================= editor
ShutterEditor::ShutterEditor(ShutterProcessor& p) : AudioProcessorEditor(&p), proc_(p), look_(std::make_unique<Look>()), matrix_(p) {
    setLookAndFeel(look_.get());

    addAndMakeVisible(matrix_);
    matrix_.setTooltip("Arraste na barra para mudar o valor da faixa escolhida. Clique no LED (ou botao direito na barra) para ligar/desligar o passo.");

    presetList_.setModel(this);
    presetList_.setRowHeight(28);
    presetList_.setOutlineThickness(0);
    addAndMakeVisible(presetList_);

    presetName_.setJustificationType(juce::Justification::centred);
    presetName_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(presetName_);
    for (auto* b : {&prevBtn_, &nextBtn_, &saveBtn_, &randomBtn_, &clearBtn_}) addAndMakeVisible(*b);
    prevBtn_.onClick = [this] { stepPreset(-1); };
    nextBtn_.onClick = [this] { stepPreset(+1); };
    saveBtn_.onClick = [this] { askSaveName(); };
    prevBtn_.setTooltip("Preset anterior");
    nextBtn_.setTooltip("Proximo preset");
    saveBtn_.setTooltip("Salvar o som atual (com os 4 padroes) como preset seu");
    randomBtn_.setTooltip("Sorteia um padrao novo para o padrao selecionado, de acordo com o modo");
    clearBtn_.setTooltip("Desliga todos os passos do padrao selecionado");
    randomBtn_.onClick = [this] {
        proc_.randomizePattern(proc_.currentBank(), static_cast<juce::uint32>(juce::Time::getMillisecondCounterHiRes() * 1000.0));
        matrix_.repaint();
    };
    clearBtn_.onClick = [this] { proc_.clearPattern(proc_.currentBank()); matrix_.repaint(); };

    for (int i = 0; i < 4; ++i) {
        auto& m = modeTabs_[static_cast<std::size_t>(i)];
        m.setButtonText(juce::String(core::kModeNames[static_cast<std::size_t>(i)]).toUpperCase());
        m.setClickingTogglesState(false);
        m.setTooltip(kModeTips[i]);
        m.onClick = [this, i] { proc_.setParamPlain(pid::mode, static_cast<float>(i)); syncNow(); };
        addAndMakeVisible(m);
        auto& b = bankBtns_[static_cast<std::size_t>(i)];
        b.setButtonText(juce::String::charToString(static_cast<juce::juce_wchar>('A' + i)));
        b.setTooltip("Padrao " + b.getButtonText() + " (automatizavel: troque de padrao durante a musica). Clique com Shift copia o padrao atual para este.");
        b.onClick = [this, i] {
            if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc_.copyPattern(proc_.currentBank(), i);
            proc_.setParamPlain(pid::bank, static_cast<float>(i));
            syncNow();
        };
        addAndMakeVisible(b);
        auto& l = laneTabs_[static_cast<std::size_t>(i)];
        l.setButtonText(T(kLaneNames[i]));
        l.setTooltip(kLaneTips[i]);
        l.onClick = [this, i] { matrix_.setLane(static_cast<Lane>(i)); syncNow(); };
        addAndMakeVisible(l);
    }

    auto knob = [this](juce::Slider& s, const char* tip) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 22);
        s.setTooltip(tip);
        addAndMakeVisible(s);
    };
    knob(amount_, "AMOUNT: profundidade do efeito (0% = sem efeito).");
    knob(smooth_, "SMOOTH: suaviza as aberturas e fechamentos (evita cliques).");
    knob(rate_, "RATE: duracao de cada passo, sincronizada com o BPM do projeto (T = tercina).");
    knob(mix_, "MIX: mistura entre o som original e o processado.");
    knob(swing_, "SWING: atrasa os passos pares (2, 4, 6...) para dar balanco. 0% = reto.");
    knob(sens_, "SENS: sensibilidade do trigger por audio (mais alto = dispara com sons mais fracos).");
    shapeBox_.setTooltip("SHAPE: forma do volume dentro de cada passo (no RHYTHM: a curva de um passo ao outro).");
    for (int i = 0; i < core::kNumShapes; ++i) shapeBox_.addItem(core::kShapeNames[static_cast<std::size_t>(i)], i + 1);
    addAndMakeVisible(shapeBox_);
    triggerBox_.setTooltip("TRIGGER: SYNC segue a timeline; AUDIO reinicia o padrao a cada ataque (sidechain ou a propria entrada); MIDI reinicia a cada nota.");
    for (int i = 0; i < core::kNumTriggers; ++i) triggerBox_.addItem(core::kTriggerNames[static_cast<std::size_t>(i)], i + 1);
    addAndMakeVisible(triggerBox_);
    lengthBox_.setTooltip("Quantidade de passos do padrao (1 a 32). Comprimentos como 5, 7 ou 12 criam polirritmia contra o compasso.");
    for (int i = 1; i <= core::kMaxSteps; ++i) lengthBox_.addItem(juce::String(i), i);
    lengthBox_.onChange = [this] {
        const int len = lengthBox_.getSelectedId();
        if (len >= 1 && len != proc_.currentParams().length) proc_.setParamPlain(pid::length, static_cast<float>(len));
        matrix_.repaint();
    };
    addAndMakeVisible(lengthBox_);

    auto& st = proc_.apvts;
    amountA_ = std::make_unique<SA>(st, pid::amount, amount_);
    smoothA_ = std::make_unique<SA>(st, pid::smooth, smooth_);
    rateA_ = std::make_unique<SA>(st, pid::rate, rate_);
    mixA_ = std::make_unique<SA>(st, pid::mix, mix_);
    swingA_ = std::make_unique<SA>(st, pid::swing, swing_);
    sensA_ = std::make_unique<SA>(st, pid::sens, sens_);
    shapeA_ = std::make_unique<CA>(st, pid::shape, shapeBox_);
    triggerA_ = std::make_unique<CA>(st, pid::trigger, triggerBox_);
    for (auto* s : {&amount_, &smooth_, &mix_, &swing_, &sens_}) {
        s->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)) + "%"; };
        s->updateText();
    }
    rate_.textFromValueFunction = [](double v) { return juce::String(core::kRateNames[static_cast<std::size_t>(juce::jlimit(0, core::kNumRates - 1, juce::roundToInt(v)))]); };
    rate_.updateText();
    shapeBox_.onChange = [this] { repaint(); };

    refreshPresetList();
    setResizable(true, true);
    if (auto* c = getConstrainer()) {
        c->setFixedAspectRatio(static_cast<double>(kBaseW) / kBaseH);
        c->setSizeLimits(kBaseW * 6 / 10, kBaseH * 6 / 10, kBaseW * 3 / 2, kBaseH * 3 / 2);
    }
    setSize(kBaseW, kBaseH);
    syncNow();
    startTimerHz(30);
}

ShutterEditor::~ShutterEditor() {
    stopTimer();
    presetList_.setModel(nullptr);
    setLookAndFeel(nullptr);
}

void ShutterEditor::parentHierarchyChanged() {
    juce::AudioProcessorEditor::parentHierarchyChanged();
#if JUCE_WINDOWS
    if (auto* peer = getPeer())
        if (peer->getCurrentRenderingEngine() != 0) peer->setCurrentRenderingEngine(0);
#endif
}

juce::Rectangle<int> ShutterEditor::R(float x, float y, float w, float h) const {
    return juce::Rectangle<float>(x * scale_, y * scale_, w * scale_, h * scale_).toNearestInt();
}

juce::Array<juce::Component*> ShutterEditor::controls() {
    juce::Array<juce::Component*> c{&matrix_, &presetList_, &presetName_, &prevBtn_, &nextBtn_, &saveBtn_, &randomBtn_, &clearBtn_,
                                    &lengthBox_, &amount_, &smooth_, &rate_, &shapeBox_, &mix_, &triggerBox_, &swing_, &sens_};
    for (auto& b : modeTabs_) c.add(&b);
    for (auto& b : bankBtns_) c.add(&b);
    for (auto& b : laneTabs_)
        if (b.isVisible()) c.add(&b);
    return c;
}

void ShutterEditor::resized() {
    scale_ = static_cast<float>(getWidth()) / kBaseW;
    look_->scale = scale_;
    matrix_.setScale(scale_);
    // cabecalho
    prevBtn_.setBounds(R(560, 14, 28, 30));
    presetName_.setBounds(R(590, 14, 182, 30));
    presetName_.setFont(font(15.0f * scale_, true));
    nextBtn_.setBounds(R(774, 14, 28, 30));
    saveBtn_.setBounds(R(814, 14, 122, 30));
    // modos, padroes, random, limpar
    for (int i = 0; i < 4; ++i) modeTabs_[static_cast<std::size_t>(i)].setBounds(R(30 + i * 108.0f, 64, 102, 32));
    for (int i = 0; i < 4; ++i) bankBtns_[static_cast<std::size_t>(i)].setBounds(R(540 + i * 37.0f, 64, 33, 32));
    randomBtn_.setBounds(R(712, 64, 108, 32));
    clearBtn_.setBounds(R(828, 64, 108, 32));
    // faixas e comprimento (dentro do painel da matriz)
    for (int i = 0; i < 4; ++i) laneTabs_[static_cast<std::size_t>(i)].setBounds(R(36 + i * 82.0f, 112, 76, 24));
    lengthBox_.setBounds(R(604, 112, 76, 24));
    matrix_.setBounds(R(30, 142, 654, 190));
    presetList_.setBounds(R(712, 140, 220, 190));
    presetList_.setRowHeight(std::max(16, juce::roundToInt(30.0f * scale_)));
    // controles (5 paineis de 126 x 150)
    const float px = 24, pw = 126, gap = 7.5f, py = 346;
    auto panel = [&](int k) { return px + static_cast<float>(k) * (pw + gap); };
    amount_.setBounds(R(panel(0) + 13, py + 28, 100, 112));
    smooth_.setBounds(R(panel(1) + 13, py + 28, 100, 112));
    rate_.setBounds(R(panel(2) + 13, py + 28, 100, 112));
    shapeBox_.setBounds(R(panel(3) + 13, py + 110, 100, 26));
    mix_.setBounds(R(panel(4) + 13, py + 28, 100, 112));
    // avancado
    triggerBox_.setBounds(R(812, 352, 116, 24));
    swing_.setBounds(R(716, 398, 100, 94));
    sens_.setBounds(R(824, 398, 100, 94));
    for (auto* s : {&amount_, &smooth_, &rate_, &mix_}) s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, juce::roundToInt(90 * scale_), juce::roundToInt(24 * scale_));
    for (auto* s : {&swing_, &sens_}) s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, juce::roundToInt(80 * scale_), juce::roundToInt(20 * scale_));
    for (auto* s : {&amount_, &smooth_, &rate_, &mix_, &swing_, &sens_}) s->lookAndFeelChanged();  // fonte acompanha a escala
    presetList_.updateContent();
    presetList_.repaint();
}

void ShutterEditor::paint(juce::Graphics& g) {
    const float s = scale_;
    const auto all = getLocalBounds().toFloat();
    // fundo escuro com brilho verde discreto (nebulosa) nos cantos
    g.fillAll(kBg);
    g.setGradientFill(juce::ColourGradient(kNeon.withAlpha(0.13f), all.getRight() * 0.98f, all.getY(), kNeon.withAlpha(0.0f), all.getRight() * 0.55f, all.getHeight() * 0.45f, true));
    g.fillRect(all);
    g.setGradientFill(juce::ColourGradient(kNeon.withAlpha(0.09f), all.getX(), all.getBottom(), kNeon.withAlpha(0.0f), all.getWidth() * 0.35f, all.getHeight() * 0.55f, true));
    g.fillRect(all);

    auto rf = [&](float x, float y, float w, float h) { return juce::Rectangle<float>(x * s, y * s, w * s, h * s); };
    auto panelBox = [&](juce::Rectangle<float> r) {
        g.setColour(kPanel.withAlpha(0.92f));
        g.fillRoundedRectangle(r, 9.0f * s);
        g.setColour(kEdge);
        g.drawRoundedRectangle(r, 9.0f * s, 1.0f);
    };
    auto text = [&](const juce::String& t, juce::Rectangle<float> r, float h, juce::Colour c, bool bold = false,
                    juce::Justification j = juce::Justification::centred) {
        g.setColour(c);
        g.setFont(font(h * s, bold));
        g.drawText(t, r, j, false);
    };
    const auto prm = proc_.currentParams();

    // ---- cabecalho: logo
    {
        juce::Path logo;
        const auto lr = rf(24, 13, 30, 30);
        logo.startNewSubPath(lr.getX(), lr.getBottom());
        logo.lineTo(lr.getCentreX(), lr.getY());
        logo.lineTo(lr.getRight(), lr.getBottom());
        logo.closeSubPath();
        g.setColour(kNeon);
        g.strokePath(logo, juce::PathStrokeType(2.6f * s));
        juce::Path inner;
        inner.startNewSubPath(lr.getCentreX() - 6 * s, lr.getBottom() - 4 * s);
        inner.lineTo(lr.getCentreX(), lr.getY() + 11 * s);
        inner.lineTo(lr.getCentreX() + 6 * s, lr.getBottom() - 4 * s);
        g.strokePath(inner, juce::PathStrokeType(2.0f * s));
        text("E P I N O X", rf(64, 13, 120, 30), 16, kText, false, juce::Justification::centredLeft);
        g.setColour(kEdgeHi);
        g.fillRect(rf(186, 15, 1.2f, 26));
        text("S H U T T E R", rf(202, 10, 210, 36), 26, kText, false, juce::Justification::centredLeft);
        text("F X", rf(366, 10, 60, 36), 26, kNeon, true, juce::Justification::centredLeft);
    }
    g.setColour(kPanel2);
    g.fillRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s);
    g.setColour(kEdge);
    g.drawRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s, 1.0f);
    text(T("PADRÃO"), rf(474, 64, 62, 32), 11.5f, kDim, true, juce::Justification::centredRight);

    // ---- painel da matriz e painel de presets
    panelBox(rf(24, 104, 666, 234));
    text("PASSOS", rf(530, 112, 70, 24), 11.5f, kDim, true, juce::Justification::centredRight);
    panelBox(rf(704, 104, 232, 234));
    text("PRESETS", rf(718, 110, 120, 28), 13, kText, true, juce::Justification::centredLeft);
    text(juce::String(numRows()), rf(860, 110, 64, 28), 12, kDim, false, juce::Justification::centredRight);

    // ---- 5 paineis de controle
    const float px = 24, pw = 126, gap = 7.5f, py = 346;
    const char* titles[] = {"AMOUNT", "SMOOTH", "RATE", "SHAPE", "MIX"};
    for (int k = 0; k < 5; ++k) {
        const float x = px + static_cast<float>(k) * (pw + gap);
        panelBox(rf(x, py, pw, 150));
        text(titles[k], rf(x, py + 6, pw, 22), 13, kText, true);
    }
    {   // icone do SHAPE
        const float x = px + 3.0f * (pw + gap);
        const auto box = rf(x + 23, py + 36, 80, 62);
        g.setColour(kPanel2);
        g.fillEllipse(box.withSizeKeepingCentre(box.getHeight() + 8 * s, box.getHeight() + 8 * s));
        g.setColour(kNeon.withAlpha(0.6f));
        g.drawEllipse(box.withSizeKeepingCentre(box.getHeight() + 8 * s, box.getHeight() + 8 * s), 2.0f * s);
        drawShapeIcon(g, box.reduced(12 * s, 18 * s), prm.shape, kNeon, 2.4f * s);
    }

    // ---- painel AVANCADO
    panelBox(rf(704, 346, 232, 150));
    text(T("AVANÇADO"), rf(716, 352, 96, 24), 13, kText, true, juce::Justification::centredLeft);
    text("SWING", rf(716, 382, 100, 16), 11.5f, kDim, true);
    text("SENS", rf(824, 382, 100, 16), 11.5f, prm.trigger == core::Trigger::Audio ? kDim : kDim.withAlpha(0.4f), true);

    // ---- rodape
    g.setColour(kEdge);
    g.fillRect(rf(24, 506, 912, 1));
    g.setColour(kNeon);
    g.fillEllipse(rf(30, 517, 9, 9));
    text("ACTIVE", rf(46, 510, 60, 22), 12, kNeon, true, juce::Justification::centredLeft);
    juce::String status = juce::String(core::kModeNames[static_cast<std::size_t>(static_cast<int>(prm.mode))]).toUpperCase() + "  -  " +
                          juce::String(prm.length) + " passos  -  " + core::kRateNames[static_cast<std::size_t>(prm.rate)];
    if (prm.swing > 0.0f) status << "  -  swing " << juce::roundToInt(prm.swing * 100.0f) << "%";
    if (prm.trigger == core::Trigger::Sync) status << "  -  segue o BPM do projeto";
    else if (prm.trigger == core::Trigger::Audio) status << (proc_.sidechainConnected() ? "  -  trigger: sidechain" : "  -  trigger: audio da propria faixa");
    else status << "  -  trigger: notas MIDI";
    text(status, rf(110, 510, 560, 22), 11.5f, kDim, false, juce::Justification::centredLeft);
    if (prm.trigger != core::Trigger::Sync) {
        g.setColour(flash_ > 0 ? kNeon : kEdgeHi);
        g.fillEllipse(rf(700, 517, 9, 9));
        text("TRIG", rf(714, 510, 40, 22), 11.5f, flash_ > 0 ? kNeon : kDim, true, juce::Justification::centredLeft);
    }
    text("v" JucePlugin_VersionString, rf(820, 510, 112, 22), 12, kDim, false, juce::Justification::centredRight);
}

// ---------------------------------------------------------------- presets
int ShutterEditor::numRows() const { return core::kNumFactoryPresets + userFiles_.size(); }

void ShutterEditor::refreshPresetList() {
    userFiles_ = proc_.userPresetFiles();
    presetList_.updateContent();
    presetList_.repaint();
    lastName_ = {};
}

int ShutterEditor::currentRow() const {
    const auto name = proc_.presetName();
    for (int i = 0; i < core::kNumFactoryPresets; ++i)
        if (name == core::kFactoryPresets[static_cast<std::size_t>(i)].name) return i;
    for (int i = 0; i < userFiles_.size(); ++i)
        if (name == userFiles_[i].getFileNameWithoutExtension()) return core::kNumFactoryPresets + i;
    return -1;
}

void ShutterEditor::choosePresetRow(int row) {
    if (row < 0 || row >= numRows()) return;
    if (row < core::kNumFactoryPresets) proc_.applyFactoryPreset(row);
    else proc_.loadUserPreset(userFiles_[row - core::kNumFactoryPresets]);
    syncNow();
    matrix_.repaint();
    repaint();
}

void ShutterEditor::stepPreset(int delta) {
    const int n = numRows();
    if (n <= 0) return;
    int cur = currentRow();
    if (cur < 0) cur = delta > 0 ? -1 : 0;
    const int row = ((cur + delta) % n + n) % n;
    choosePresetRow(row);
    presetList_.scrollToEnsureRowIsOnscreen(row);
}

void ShutterEditor::paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) {
    if (row < 0 || row >= numRows()) return;
    const float s = scale_;
    const bool isUser = row >= core::kNumFactoryPresets;
    const juce::String name = isUser ? userFiles_[row - core::kNumFactoryPresets].getFileNameWithoutExtension()
                                     : juce::String(core::kFactoryPresets[static_cast<std::size_t>(row)].name);
    const bool cur = row == currentRow();
    const auto r = juce::Rectangle<float>(0, 0, static_cast<float>(w), static_cast<float>(h)).reduced(2.0f * s, 1.5f * s);
    g.setColour(cur ? kNeonDim.withAlpha(0.35f) : kPanel2);
    g.fillRoundedRectangle(r, 4.0f * s);
    g.setColour(cur ? kNeon : kEdge);
    g.drawRoundedRectangle(r, 4.0f * s, 1.0f);
    const auto shape = isUser ? core::Shape::Square : core::kFactoryPresets[static_cast<std::size_t>(row)].shape;
    drawShapeIcon(g, juce::Rectangle<float>(r.getX() + 8 * s, r.getY() + r.getHeight() * 0.3f, 16 * s, r.getHeight() * 0.4f), shape,
                  cur ? kNeon : kDim, 1.4f * s);
    g.setColour(cur ? kText : kText.withAlpha(0.8f));
    g.setFont(font(13.0f * s, cur));
    g.drawText(name, r.withTrimmedLeft(32 * s).withTrimmedRight(44 * s), juce::Justification::centredLeft, true);
    g.setColour(kDim);
    g.setFont(font(9.5f * s, true));
    const juce::String tag = isUser ? juce::String("SEU")
                                    : juce::String(core::kModeNames[static_cast<std::size_t>(static_cast<int>(core::kFactoryPresets[static_cast<std::size_t>(row)].mode))]).substring(0, 3).toUpperCase();
    g.drawText(tag, r.withTrimmedRight(6 * s), juce::Justification::centredRight);
}

void ShutterEditor::askSaveName() {
    auto* w = new juce::AlertWindow("Salvar preset", "Nome do preset:", juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel(look_.get());
    w->addTextEditor("name", proc_.presetName() == "Init" ? juce::String("Meu Shutter") : proc_.presetName());
    w->addButton("Salvar", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancelar", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<ShutterEditor> safe(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([safe, w](int result) {
                           if (result != 1 || safe == nullptr) return;
                           const auto name = w->getTextEditorContents("name").trim();
                           if (name.isEmpty()) return;
                           if (safe->proc_.saveUserPreset(name)) {
                               safe->refreshPresetList();
                               safe->repaint();
                           } else {
                               juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Salvar preset",
                                                                      "Nao foi possivel salvar em:\n" +
                                                                          ShutterProcessor::userPresetDirectory().getFullPathName());
                           }
                       }),
                       true);
}

void ShutterEditor::updateLanes() {
    const auto mode = proc_.currentParams().mode;
    for (int i = 0; i < 4; ++i) laneTabs_[static_cast<std::size_t>(i)].setVisible(laneUsed(static_cast<Lane>(i), mode));
    // faixas visiveis ficam lado a lado
    int k = 0;
    for (int i = 0; i < 4; ++i)
        if (laneTabs_[static_cast<std::size_t>(i)].isVisible()) laneTabs_[static_cast<std::size_t>(i)].setBounds(R(36 + (k++) * 82.0f, 112, 76, 24));
    if (!laneUsed(matrix_.lane(), mode)) matrix_.setLane(Lane::Level);
    for (int i = 0; i < 4; ++i) laneTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(matrix_.lane()) == i, juce::dontSendNotification);
}

void ShutterEditor::timerCallback() {
    const auto prm = proc_.currentParams();
    const int bank = proc_.currentBank();
    for (int i = 0; i < 4; ++i) {
        modeTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(prm.mode) == i, juce::dontSendNotification);
        bankBtns_[static_cast<std::size_t>(i)].setToggleState(bank == i, juce::dontSendNotification);
    }
    if (static_cast<int>(prm.mode) != lastMode_) {
        lastMode_ = static_cast<int>(prm.mode);
        updateLanes();
    } else {
        for (int i = 0; i < 4; ++i) laneTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(matrix_.lane()) == i, juce::dontSendNotification);
    }
    if (lengthBox_.getSelectedId() != prm.length) lengthBox_.setSelectedId(prm.length, juce::dontSendNotification);
    sens_.setEnabled(prm.trigger == core::Trigger::Audio);

    const int trig = proc_.triggerCount();
    if (trig != lastTrig_) { lastTrig_ = trig; flash_ = 4; repaint(R(690, 506, 80, 30)); }
    else if (flash_ > 0 && --flash_ == 0) repaint(R(690, 506, 80, 30));

    const int st = proc_.playingStep();
    std::size_t h = static_cast<std::size_t>(prm.rate) * 31u + static_cast<std::size_t>(prm.shape) * 7u + static_cast<std::size_t>(prm.mode) * 1009u +
                    static_cast<std::size_t>(prm.length) * 97u + static_cast<std::size_t>(bank) * 13u + static_cast<std::size_t>(prm.trigger) * 5u +
                    static_cast<std::size_t>(prm.swing * 1000.0f) + static_cast<std::size_t>(matrix_.lane()) * 3u;
    for (int i = 0; i < core::kMaxSteps; ++i) {
        const auto s = proc_.getStep(i);
        h = h * 131u + (s.on ? 7u : 3u) + static_cast<std::size_t>(s.level * 1000.0f) + static_cast<std::size_t>(s.gate * 100.0f) * 17u +
            static_cast<std::size_t>(s.repeat) * 11u + static_cast<std::size_t>(s.chance * 100.0f) * 23u;
    }
    if (st != lastStep_ || h != lastHash_) {
        lastStep_ = st;
        matrix_.repaint();
    }
    if (h != lastHash_) {
        lastHash_ = h;
        repaint();  // icone do SHAPE, rodape, AVANCADO
    }
    const auto name = proc_.presetName();
    if (name != lastName_) {
        lastName_ = name;
        presetName_.setText(name, juce::dontSendNotification);
        if (const int row = currentRow(); row >= 0) presetList_.scrollToEnsureRowIsOnscreen(row);
        presetList_.repaint();
    }
}
