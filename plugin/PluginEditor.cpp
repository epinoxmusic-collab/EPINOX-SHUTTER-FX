#include "PluginEditor.h"

#include <functional>

namespace core = epinox::shutter::core;

namespace {
const juce::Colour kBg{0xff06080a}, kPanel{0xff0d1114}, kPanel2{0xff11171b}, kEdge{0xff1f2a2c}, kEdgeHi{0xff2c3d3a};
const juce::Colour kNeon{0xff39ff6a}, kNeonDim{0xff1d7a3d}, kText{0xffe8efe9}, kDim{0xff7f8c86}, kCellOff{0xff121a1c};

juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }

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
        setColour(juce::TextButton::textColourOffId, kText);
        setColour(juce::TextButton::textColourOnId, kNeon);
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

    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        const auto b = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)).reduced(4.0f * scale);
        const float rad = std::min(b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        const float th = std::max(2.0f, 4.0f * scale);
        juce::Path track, val;
        track.addCentredArc(c.x, c.y, rad - th, rad - th, 0.0f, a0, a1, true);
        val.addCentredArc(c.x, c.y, rad - th, rad - th, 0.0f, a0, ang, true);
        g.setColour(kEdge);
        g.strokePath(track, juce::PathStrokeType(th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(kNeon.withAlpha(0.25f));
        g.strokePath(val, juce::PathStrokeType(th * 2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(kNeon);
        g.strokePath(val, juce::PathStrokeType(th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float inner = rad - th * 3.2f;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff222a2c), c.x, c.y - inner, juce::Colour(0xff0a0e10), c.x, c.y + inner, false));
        g.fillEllipse(c.x - inner, c.y - inner, inner * 2.0f, inner * 2.0f);
        g.setColour(kEdgeHi);
        g.drawEllipse(c.x - inner, c.y - inner, inner * 2.0f, inner * 2.0f, 1.0f);
        const auto tip = c.getPointOnCircumference(inner * 0.78f, ang);
        const auto base = c.getPointOnCircumference(inner * 0.30f, ang);
        g.setColour(kText);
        g.drawLine(base.x, base.y, tip.x, tip.y, std::max(1.5f, 2.2f * scale));
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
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
        const float ax = static_cast<float>(w) - 14.0f * scale, ay = static_cast<float>(h) * 0.5f, s = 3.5f * scale;
        arrow.addTriangle(ax - s, ay - s * 0.6f, ax + s, ay - s * 0.6f, ax, ay + s * 0.7f);
        g.setColour(kNeon);
        g.fillPath(arrow);
    }
    juce::Font getComboBoxFont(juce::ComboBox& b) override { return font(std::min(14.0f * scale, b.getHeight() * 0.55f)); }
    void positionComboBoxText(juce::ComboBox& b, juce::Label& l) override {
        l.setBounds(4, 1, b.getWidth() - static_cast<int>(26 * scale), b.getHeight() - 2);
        l.setFont(getComboBoxFont(b));
        l.setJustificationType(juce::Justification::centred);
    }
    juce::Font getPopupMenuFont() override { return font(14.0f * scale); }
    juce::Font getSliderPopupFont(juce::Slider&) override { return font(13.0f * scale); }
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(font(15.0f * scale, true));
        l->setJustificationType(juce::Justification::centred);
        return l;
    }
};

// ================================================================= matriz de passos
juce::Rectangle<float> StepMatrix::barBounds(int i) const {
    const float s = scale_, gap = 4.0f * s, top = 22.0f * s, ledH = 20.0f * s;
    const float w = (static_cast<float>(getWidth()) - gap * (core::kSteps + 1)) / core::kSteps;
    const float x = gap + static_cast<float>(i) * (w + gap);
    return {x, top, w, static_cast<float>(getHeight()) - top - ledH - gap * 2.0f};
}

juce::Rectangle<float> StepMatrix::ledBounds(int i) const {
    const auto b = barBounds(i);
    const float s = scale_, gap = 4.0f * s;
    return {b.getX(), b.getBottom() + gap, b.getWidth(), 20.0f * s - gap * 0.5f};
}

int StepMatrix::columnAt(float x) const {
    for (int i = 0; i < core::kSteps; ++i) {
        const auto b = barBounds(i);
        if (x < b.getRight() + 2.0f * scale_) return i;
    }
    return core::kSteps - 1;
}

void StepMatrix::paint(juce::Graphics& g) {
    const float s = scale_;
    const int playing = proc_.playingStep();
    for (int i = 0; i < core::kSteps; ++i) {
        const auto b = barBounds(i);
        const auto st = proc_.getStep(i);
        const bool isPlay = i == playing;
        // numero do passo (tempo forte a cada 4)
        g.setColour(isPlay ? kNeon : (i % 4 == 0 ? kText : kDim));
        g.setFont(font(13.0f * s, i % 4 == 0));
        g.drawText(juce::String(i + 1), juce::Rectangle<float>(b.getX(), 0.0f, b.getWidth(), 20.0f * s), juce::Justification::centred);
        // fundo segmentado
        g.setColour(kCellOff);
        g.fillRoundedRectangle(b, 3.0f * s);
        const int seg = 8;
        g.setColour(kBg.withAlpha(0.55f));
        for (int k = 1; k < seg; ++k) {
            const float y = b.getY() + b.getHeight() * static_cast<float>(k) / seg;
            g.fillRect(b.getX(), y, b.getWidth(), std::max(1.0f, 1.2f * s));
        }
        // barra de intensidade
        if (st.on) {
            const float hh = b.getHeight() * juce::jlimit(0.0f, 1.0f, st.level);
            auto bar = b.withTop(b.getBottom() - hh);
            g.setGradientFill(juce::ColourGradient(kNeon.withAlpha(isPlay ? 1.0f : 0.92f), bar.getX(), bar.getY(),
                                                   kNeonDim.withAlpha(0.85f), bar.getX(), bar.getBottom(), false));
            g.fillRoundedRectangle(bar, 3.0f * s);
            g.setColour(juce::Colours::white.withAlpha(isPlay ? 0.9f : 0.55f));
            g.fillRect(bar.getX() + 2.0f * s, bar.getY(), bar.getWidth() - 4.0f * s, std::max(1.0f, 1.5f * s));
        } else {
            g.setColour(kDim.withAlpha(0.35f));
            const float hh = b.getHeight() * juce::jlimit(0.0f, 1.0f, st.level);
            g.drawRoundedRectangle(b.withTop(b.getBottom() - hh).reduced(1.0f), 3.0f * s, 1.0f);
        }
        g.setColour(isPlay ? kNeon : kEdge);
        g.drawRoundedRectangle(b, 3.0f * s, isPlay ? 2.0f * s : 1.0f);
        // LED liga/desliga
        const auto led = ledBounds(i);
        g.setColour(st.on ? kNeon.withAlpha(isPlay ? 1.0f : 0.8f) : kPanel2);
        g.fillRoundedRectangle(led, 3.0f * s);
        g.setColour(st.on ? kNeon : kEdge);
        g.drawRoundedRectangle(led, 3.0f * s, 1.0f);
    }
}

void StepMatrix::edit(const juce::MouseEvent& e, bool first) {
    const auto pos = e.position;
    const int i = columnAt(pos.x);
    const auto st = proc_.getStep(i);
    if (first) {
        const bool inLed = pos.y >= ledBounds(0).getY() - 2.0f * scale_;
        if (inLed || e.mods.isRightButtonDown()) {
            drag_ = Drag::Toggle;
            toggleValue_ = !st.on;
        } else {
            drag_ = Drag::Level;
        }
        lastToggled_ = -1;
    }
    if (drag_ == Drag::Toggle) {
        if (i != lastToggled_) {
            proc_.setStep(i, toggleValue_, st.level);
            lastToggled_ = i;
            edited_ = true;
        }
    } else if (drag_ == Drag::Level) {
        const auto b = barBounds(i);
        const float lv = juce::jlimit(0.05f, 1.0f, (b.getBottom() - pos.y) / b.getHeight());
        proc_.setStep(i, true, lv);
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
    matrix_.setTooltip("Arraste na barra para mudar a intensidade do passo. Clique no LED (ou botao direito na barra) para ligar/desligar.");

    presetList_.setModel(this);
    presetList_.setRowHeight(28);
    presetList_.setOutlineThickness(0);
    addAndMakeVisible(presetList_);

    presetName_.setJustificationType(juce::Justification::centred);
    presetName_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(presetName_);
    for (auto* b : {&prevBtn_, &nextBtn_, &saveBtn_}) addAndMakeVisible(*b);
    prevBtn_.onClick = [this] { stepPreset(-1); };
    nextBtn_.onClick = [this] { stepPreset(+1); };
    saveBtn_.onClick = [this] { askSaveName(); };
    prevBtn_.setTooltip("Preset anterior");
    nextBtn_.setTooltip("Proximo preset");
    saveBtn_.setTooltip("Salvar o som atual como preset seu");

    auto knob = [this](juce::Slider& s, const char* tip) {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 90, 22);
        s.setTooltip(tip);
        addAndMakeVisible(s);
    };
    knob(amount_, "AMOUNT: profundidade do corte (0% = sem efeito).");
    knob(smooth_, "SMOOTH: suaviza as aberturas e fechamentos (evita cliques).");
    knob(rate_, "RATE: duracao de cada passo, sincronizada com o BPM do projeto (T = tercina).");
    knob(mix_, "MIX: mistura entre o som original e o processado.");
    shapeBox_.setTooltip("SHAPE: forma do volume dentro de cada passo ligado.");
    for (int i = 0; i < core::kNumShapes; ++i) shapeBox_.addItem(core::kShapeNames[static_cast<std::size_t>(i)], i + 1);
    addAndMakeVisible(shapeBox_);

    auto& st = proc_.apvts;
    amountA_ = std::make_unique<SA>(st, pid::amount, amount_);
    smoothA_ = std::make_unique<SA>(st, pid::smooth, smooth_);
    rateA_ = std::make_unique<SA>(st, pid::rate, rate_);
    mixA_ = std::make_unique<SA>(st, pid::mix, mix_);
    shapeA_ = std::make_unique<CA>(st, pid::shape, shapeBox_);
    for (auto* s : {&amount_, &smooth_, &mix_}) {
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
    return {&matrix_, &presetList_, &presetName_, &prevBtn_, &nextBtn_, &saveBtn_, &amount_, &smooth_, &rate_, &shapeBox_, &mix_};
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
    // matriz e lista de presets
    matrix_.setBounds(R(30, 110, 654, 222));
    presetList_.setBounds(R(712, 140, 220, 186));
    presetList_.setRowHeight(std::max(16, juce::roundToInt(30.0f * scale_)));
    // controles (5 paineis de 126 x 150)
    const float px = 24, pw = 126, gap = 7.5f, py = 346;
    auto panel = [&](int k) { return px + static_cast<float>(k) * (pw + gap); };
    amount_.setBounds(R(panel(0) + 13, py + 28, 100, 112));
    smooth_.setBounds(R(panel(1) + 13, py + 28, 100, 112));
    rate_.setBounds(R(panel(2) + 13, py + 28, 100, 112));
    shapeBox_.setBounds(R(panel(3) + 13, py + 110, 100, 26));
    mix_.setBounds(R(panel(4) + 13, py + 28, 100, 112));
    for (auto* s : {&amount_, &smooth_, &rate_, &mix_}) s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, juce::roundToInt(90 * scale_), juce::roundToInt(24 * scale_));
    // a fonte do texto dos knobs depende da escala
    for (auto* s : {&amount_, &smooth_, &rate_, &mix_}) s->lookAndFeelChanged();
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
    auto panelBox = [&](juce::Rectangle<float> r, bool glow = false) {
        g.setColour(kPanel.withAlpha(0.92f));
        g.fillRoundedRectangle(r, 9.0f * s);
        g.setColour(glow ? kNeonDim : kEdge);
        g.drawRoundedRectangle(r, 9.0f * s, 1.0f);
    };
    auto text = [&](const juce::String& t, juce::Rectangle<float> r, float h, juce::Colour c, bool bold = false,
                    juce::Justification j = juce::Justification::centred) {
        g.setColour(c);
        g.setFont(font(h * s, bold));
        g.drawText(t, r, j, false);
    };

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
    // caixa do preset atual
    g.setColour(kPanel2);
    g.fillRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s);
    g.setColour(kEdge);
    g.drawRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s, 1.0f);

    // ---- linha do modo: aba GATE (unico modo da Fase 1) e informacao de sincronia
    {
        const auto tab = rf(30, 66, 112, 34);
        g.setColour(kNeon.withAlpha(0.18f));
        g.fillRoundedRectangle(tab.expanded(3 * s), 8 * s);
        g.setColour(kNeon);
        g.fillRoundedRectangle(tab, 6.0f * s);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                g.setColour(kBg);
                g.fillRect(rf(44 + c * 6.0f, 76 + r * 6.0f, 4, 4));
            }
        text("GATE", rf(66, 66, 70, 34), 15, kBg, true);
        const auto playing = proc_.playingStep() >= 0;
        juce::ignoreUnused(playing);
        text("SYNC  " + juce::String(core::kRateNames[static_cast<std::size_t>(proc_.currentParams().rate)]) + "  -  segue o BPM do projeto",
             rf(420, 66, 264, 34), 13, kDim, false, juce::Justification::centredRight);
    }

    // ---- painel da matriz e painel de presets
    panelBox(rf(24, 106, 666, 232));
    panelBox(rf(704, 106, 232, 232));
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
    // icone do SHAPE
    {
        const float x = px + 3.0f * (pw + gap);
        const auto box = rf(x + 23, py + 36, 80, 62);
        g.setColour(kPanel2);
        g.fillEllipse(box.withSizeKeepingCentre(box.getHeight() + 8 * s, box.getHeight() + 8 * s));
        g.setColour(kNeon.withAlpha(0.6f));
        g.drawEllipse(box.withSizeKeepingCentre(box.getHeight() + 8 * s, box.getHeight() + 8 * s), 2.0f * s);
        drawShapeIcon(g, box.reduced(12 * s, 18 * s), proc_.currentParams().shape, kNeon, 2.4f * s);
    }

    // ---- painel de modo (a direita dos controles)
    {
        const auto r = rf(704, 346, 232, 150);
        panelBox(r);
        text("MODO", rf(718, 352, 100, 22), 13, kText, true, juce::Justification::centredLeft);
        g.setColour(kPanel2);
        g.fillRoundedRectangle(rf(718, 378, 204, 30), 5 * s);
        g.setColour(kEdge);
        g.drawRoundedRectangle(rf(718, 378, 204, 30), 5 * s, 1.0f);
        text("Gate", rf(730, 378, 100, 30), 14, kText, false, juce::Justification::centredLeft);
        text("Fase 1", rf(820, 378, 94, 30), 12, kDim, false, juce::Justification::centredRight);
        g.setColour(kDim);
        g.setFont(font(12.0f * s));
        g.drawFittedText("Corte ritmico sincronizado com o projeto. Os modos Stutter, Rhythm e Sequencer chegam nas proximas versoes.",
                         rf(718, 416, 204, 72).toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
    }

    // ---- rodape
    g.setColour(kEdge);
    g.fillRect(rf(24, 506, 912, 1));
    g.setColour(kNeon);
    g.fillEllipse(rf(30, 517, 9, 9));
    text("ACTIVE", rf(46, 510, 120, 22), 12, kNeon, true, juce::Justification::centredLeft);
    text("EPINOX  -  SHUTTER FX  -  RHYTHMIC CONTROL", rf(300, 510, 360, 22), 11.5f, kDim);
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
    matrix_.repaint();
    repaint();
}

void ShutterEditor::stepPreset(int delta) {
    const int n = numRows();
    if (n <= 0) return;
    int cur = currentRow();
    if (cur < 0) cur = delta > 0 ? -1 : 0;
    choosePresetRow(((cur + delta) % n + n) % n);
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
    g.drawText(name, r.withTrimmedLeft(32 * s).withTrimmedRight(30 * s), juce::Justification::centredLeft, true);
    if (isUser) {
        g.setColour(kDim);
        g.setFont(font(10.5f * s));
        g.drawText("SEU", r.withTrimmedRight(6 * s), juce::Justification::centredRight);
    }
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

void ShutterEditor::timerCallback() {
    const int st = proc_.playingStep();
    std::size_t h = static_cast<std::size_t>(proc_.currentParams().rate) * 31u + static_cast<std::size_t>(proc_.currentParams().shape);
    for (int i = 0; i < core::kSteps; ++i) {
        const auto s = proc_.getStep(i);
        h = h * 131u + (s.on ? 7u : 3u) + static_cast<std::size_t>(s.level * 1000.0f);
    }
    if (st != lastStep_ || h != lastPatternHash_) {
        lastStep_ = st;
        matrix_.repaint();
    }
    if (h != lastPatternHash_) {
        lastPatternHash_ = h;
        repaint(R(400, 60, 290, 46));   // texto do SYNC
        repaint(R(424, 346, 128, 150)); // icone do SHAPE
    }
    const auto name = proc_.presetName();
    if (name != lastName_) {
        lastName_ = name;
        presetName_.setText(name, juce::dontSendNotification);
        presetList_.repaint();
    }
}
