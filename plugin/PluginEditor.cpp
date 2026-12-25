#include "PluginEditor.h"

#include <functional>

#include "BinaryData.h"
#include "EpinoxBrand.h"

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

const char* kLaneNames[] = {"NÍVEL", "GATE", "REPEAT", "CHANCE", "FILTRO", "PAN", "PITCH", "REVERSO", "FORMA"};
const char* kLaneTips[] = {"Intensidade de cada passo (arrastar tambem liga o passo).",
                           "SEQUENCER: quanto de cada pulso fica aberto (5% a 100%).",
                           "SEQUENCER: pulsos dentro do passo (1 a 8). STUTTER: repeticoes do comeco do passo (2 a 8).",
                           "Probabilidade de o passo tocar a cada volta (sorteio fixo: o render sai sempre igual).",
                           "Filtro passa-baixa por passo (40 Hz a 20 kHz; no topo = aberto). RESO na pagina BANDA. Bom para linhas de acid.",
                           "Posicao no estereo de cada passo (meio = centro). O som pula de um lado para o outro no ritmo.",
                           "STUTTER: a ultima repeticao desce ate este tom (0 a -24 semitons) - efeito tape stop.",
                           "STUTTER: as repeticoes do passo tocam ao contrario (clique liga/desliga; arrastar pinta varios).",
                           "Forma do volume so deste passo (embaixo = segue o SHAPE geral)."};
const char* kModeTips[] = {"GATE: corta e abre o som no ritmo dos passos.",
                           "STUTTER: os passos ligados repetem o comeco do passo (REPEAT vezes); os desligados deixam o som passar.",
                           "RHYTHM: o volume anda de um passo para o outro, sem cortes secos (SHAPE escolhe a curva).",
                           "SEQUENCER: cada passo com pulsos (REPEAT), tempo aberto (GATE) e chance proprios."};

bool laneUsed(Lane l, core::Mode m) {
    switch (l) {
        case Lane::Level:
        case Lane::Chance:
        case Lane::Filter:
        case Lane::Pan: return true;
        case Lane::Gate: return m == core::Mode::Sequencer;
        case Lane::Repeat: return m == core::Mode::Sequencer || m == core::Mode::Stutter;
        case Lane::Pitch:
        case Lane::Reverse: return m == core::Mode::Stutter;
        case Lane::Shape: return m != core::Mode::Stutter;
    }
    return true;
}

juce::String hzText(double hz) {
    if (hz >= 9950.0) return juce::String(juce::roundToInt(hz / 1000.0)) + "k";
    if (hz >= 1000.0) return juce::String(std::round(hz / 100.0) / 10.0, 1) + "k";
    return juce::String(juce::roundToInt(hz));
}
const char* kPageNames[] = {"SOM", "BANDA", "ECO", "MOVIMENTO"};
const char* kPageTips[] = {"AMOUNT, SMOOTH, RATE, SHAPE e MIX.",
                           "BANDA: o efeito age so nos graves, nos medios ou nos agudos (o resto passa). E o RESO do filtro por passo.",
                           "ECO sincronizado depois do corte: os passos fechados deixam rastro (RATE, FEEDBACK e MIX).",
                           "EVOLVE (o padrao muda aos poucos) e CADEIA (um padrao por compasso, A-D)."};
const juce::String kBandUi[] = {"Tudo", "Graves", juce::String::fromUTF8("Médios"), "Agudos"};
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
        case Lane::Filter: return s.cutoff;
        case Lane::Pan: return (s.pan + 1.0f) * 0.5f;
        case Lane::Pitch: return -s.pitch / static_cast<float>(-core::kMinPitch);
        case Lane::Reverse: return s.reverse ? 1.0f : 0.0f;
        case Lane::Shape: return static_cast<float>(s.shape + 1) / static_cast<float>(core::kNumShapes);
    }
    return s.level;
}

void StepMatrix::paint(juce::Graphics& g) {
    const float s = scale_;
    const auto prm = proc_.currentParams();
    const int playing = proc_.playingStep();
    const bool showingPlayBank = proc_.playingBank() == proc_.currentBank();
    const int nr = rows();
    const int shown = nr * 16;
    for (int i = 0; i < shown; ++i) {
        const auto b = barBounds(i);
        const auto st = proc_.getStep(i);
        const bool active = i < prm.length;
        const bool isPlay = active && i == playing && showingPlayBank;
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
        // forma de onda da ENTRADA (atras): 8 picos por passo, espelhados no meio da celula
        auto wave = [&](bool out, juce::Colour c) {
            if (!active) return;
            juce::Path w;
            const float cy = b.getCentreY(), half = b.getHeight() * 0.46f, bw = b.getWidth() / 8.0f;
            for (int k = 0; k < 8; ++k) {
                const int bin = i * 8 + k;
                const float v = juce::jlimit(0.0f, 1.2f, out ? proc_.scopeOut(bin) : proc_.scopeIn(bin));
                const float hgt = std::max(0.6f * s, half * std::sqrt(v / 1.2f) * 1.1f);
                w.addRectangle(b.getX() + bw * k + 0.6f * s, cy - hgt, std::max(1.0f, bw - 1.2f * s), hgt * 2.0f);
            }
            g.setColour(c);
            g.fillPath(w);
        };
        wave(false, kNeonDim.withAlpha(0.35f));

        // valor da faixa
        const float v = juce::jlimit(0.0f, 1.0f, laneValue(lane_, st, prm.mode));
        const bool lit = st.on && active;
        const auto top = lane_ == Lane::Level ? kNeon
                       : lane_ == Lane::Chance ? juce::Colour(0xff5ce1ff)
                       : (lane_ == Lane::Filter || lane_ == Lane::Pan) ? juce::Colour(0xff2fe0a8)
                       : (lane_ == Lane::Pitch || lane_ == Lane::Reverse) ? juce::Colour(0xffe6ff73)
                                                                          : juce::Colour(0xffb8ff3a);
        auto fillBar = [&](juce::Rectangle<float> bar) {
            if (lit) {
                g.setGradientFill(juce::ColourGradient(top.withAlpha(isPlay ? 1.0f : 0.88f), bar.getX(), bar.getY(), kNeonDim.withAlpha(0.8f), bar.getX(), bar.getBottom(), false));
                g.fillRoundedRectangle(bar, 3.0f * s);
                g.setColour(juce::Colours::white.withAlpha(isPlay ? 0.9f : 0.5f));
                g.fillRect(bar.getX() + 2.0f * s, bar.getY(), bar.getWidth() - 4.0f * s, std::max(1.0f, 1.5f * s));
            } else {
                g.setColour(kDim.withAlpha(0.35f * alpha));
                g.drawRoundedRectangle(bar.reduced(1.0f), 3.0f * s, 1.0f);
            }
        };
        if (lane_ == Lane::Pan) {  // barra a partir do centro
            const float cy = b.getCentreY(), yv = b.getBottom() - b.getHeight() * v;
            g.setColour(kEdgeHi.withMultipliedAlpha(alpha));
            g.fillRect(b.getX() + 2.0f * s, cy - 0.5f, b.getWidth() - 4.0f * s, 1.0f);
            fillBar(juce::Rectangle<float>(b.getX(), std::min(cy, yv), b.getWidth(), std::max(2.0f * s, std::abs(cy - yv))));
        } else if (lane_ == Lane::Shape) {  // icone da forma do passo
            if (st.shape >= 0) {
                const auto box = b.reduced(b.getWidth() * 0.16f, b.getHeight() * 0.3f);
                g.setColour(kPanel2.withAlpha(0.8f));
                g.fillRoundedRectangle(box.expanded(2.0f * s), 3.0f * s);
                drawShapeIcon(g, box, static_cast<core::Shape>(st.shape), lit ? top : kDim, 1.6f * s);
            }
            const float yv = b.getBottom() - b.getHeight() * v;
            g.setColour((lit ? top : kDim).withAlpha(0.8f * alpha));
            g.fillRect(b.getX() + 2.0f * s, yv - 1.0f * s, b.getWidth() - 4.0f * s, 2.0f * s);
        } else if (lane_ == Lane::Pitch) {  // barra de cima para baixo (mais fundo = mais grave)
            const float hh = b.getHeight() * v;
            if (hh > 0.5f) fillBar(b.withHeight(std::max(2.0f * s, hh)));
        } else if (lane_ == Lane::Reverse) {
            if (st.reverse) fillBar(b.reduced(0.0f, b.getHeight() * 0.04f));
        } else {
            const float hh = std::max(2.0f * s, b.getHeight() * (lane_ == Lane::Repeat ? (0.12f + 0.88f * v) : v));
            fillBar(b.withTop(b.getBottom() - hh));
        }
        // forma de onda da SAIDA (na frente, translucida): mostra o que o SHUTTER esta fazendo com o som
        wave(true, juce::Colours::white.withAlpha(0.22f));

        // numero da faixa
        if (lane_ != Lane::Level && active) {
            juce::String t;
            switch (lane_) {
                case Lane::Repeat: t = juce::String(prm.mode == core::Mode::Stutter ? core::stutterRepeats(st.repeat) : st.repeat) + "x"; break;
                case Lane::Chance: t = juce::String(juce::roundToInt(st.chance * 100.0f)); break;
                case Lane::Gate: t = juce::String(juce::roundToInt(st.gate * 100.0f)); break;
                case Lane::Filter: t = st.cutoff >= 1.0f ? juce::String(T("—")) : hzText(core::cutoffHz(st.cutoff)); break;
                case Lane::Pan: t = st.pan == 0.0f ? juce::String("C") : (st.pan < 0.0f ? "L" : "R") + juce::String(juce::roundToInt(std::abs(st.pan) * 100.0f)); break;
                case Lane::Pitch: t = st.pitch == 0.0f ? juce::String("0") : juce::String(juce::roundToInt(st.pitch)); break;
                case Lane::Reverse: t = st.reverse ? "REV" : ""; break;
                case Lane::Shape: t = st.shape < 0 ? juce::String("G") : juce::String(""); break;
                case Lane::Level: break;
            }
            g.setColour(lit && lane_ != Lane::Shape && lane_ != Lane::Pitch && lane_ != Lane::Pan ? kBg : kText.withAlpha(0.85f));
            g.setFont(font((nr == 1 ? 10.5f : 9.0f) * s, true));
            g.drawText(t, b.withHeight(14.0f * s).withY(b.getBottom() - 15.0f * s), juce::Justification::centred);
        }
        g.setColour(isPlay ? kNeon : kEdge.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(b, 3.0f * s, isPlay ? 2.0f * s : 1.0f);
        // LED liga/desliga
        const auto led = ledBounds(i);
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
        } else if (lane_ == Lane::Reverse) {
            drag_ = Drag::Reverse;
            reverseValue_ = !st.reverse;
        } else {
            drag_ = Drag::Value;
        }
        lastToggled_ = -1;
    }
    if (drag_ == Drag::Toggle || drag_ == Drag::Reverse) {
        if (i != lastToggled_) {
            if (drag_ == Drag::Toggle) st.on = toggleValue_;
            else st.reverse = reverseValue_;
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
            case Lane::Filter: st.cutoff = norm >= 0.97f ? 1.0f : std::round(norm * 60.0f) / 60.0f; break;
            case Lane::Pan: {
                float pv = std::round((norm * 2.0f - 1.0f) * 20.0f) / 20.0f;
                if (std::abs(pv) < 0.08f) pv = 0.0f;  // ima no centro
                st.pan = juce::jlimit(-1.0f, 1.0f, pv);
                break;
            }
            case Lane::Pitch: {  // barra de cima para baixo
                const float depth = juce::jlimit(0.0f, 1.0f, (pos.y - b.getY()) / b.getHeight());
                st.pitch = -static_cast<float>(juce::roundToInt(depth * static_cast<float>(-core::kMinPitch)));
                break;
            }
            case Lane::Shape: st.shape = juce::jlimit(-1, core::kNumShapes - 1, static_cast<int>(std::floor(norm * (core::kNumShapes + 1))) - 1); break;
            case Lane::Reverse: break;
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
ShutterEditor::ShutterEditor(ShutterProcessor& p) : AudioProcessorEditor(&p), proc_(p), look_(std::make_unique<Look>()), matrix_(p), midiBtn_(p) {
    setLookAndFeel(look_.get());
    logo_ = juce::ImageCache::getFromMemory(BinaryData::epinoxlogo_png, BinaryData::epinoxlogo_pngSize);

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
        b.setTooltip("Padrao " + b.getButtonText() + " (automatizavel: troque de padrao durante a musica). Clique com Shift copia o padrao atual para este. Ao vivo: nota " +
                     juce::String(juce::StringArray{"C5", "C#5", "D5", "D#5"}[i]) + " (Ableton) troca para este padrao.");
        b.onClick = [this, i] {
            if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc_.copyPattern(proc_.currentBank(), i);
            proc_.setParamPlain(pid::bank, static_cast<float>(i));
            proc_.releaseBankNote();
            syncNow();
        };
        addAndMakeVisible(b);
        auto& pg = pageTabs_[static_cast<std::size_t>(i)];
        pg.setButtonText(kPageNames[i]);
        pg.setTooltip(kPageTips[i]);
        pg.onClick = [this, i] { showPage(static_cast<Page>(i)); };
        addAndMakeVisible(pg);
    }
    for (int i = 0; i < kNumLanes; ++i) {
        auto& l = laneTabs_[static_cast<std::size_t>(i)];
        l.setButtonText(T(kLaneNames[i]));
        l.setTooltip(kLaneTips[i]);
        l.onClick = [this, i] { matrix_.setLane(static_cast<Lane>(i)); syncNow(); };
        addAndMakeVisible(l);
    }
    addAndMakeVisible(midiBtn_);
    midiBtn_.setTooltip("Arraste para o Ableton: o padrao selecionado vira um clipe MIDI (1 volta, nota C3, velocity = nivel). Clique para salvar o .mid.");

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
    knob(xlow_, "GRAVES ATE: frequencia que separa os graves dos medios.");
    knob(xhigh_, "AGUDOS DE: frequencia que separa os medios dos agudos.");
    knob(reso_, "RESO: ressonancia do FILTRO por passo (realca a frequencia do corte, som de acid).");
    knob(echoRate_, "ECO RATE: tempo do eco, sincronizado com o BPM (D = pontuado, T = tercina).");
    knob(echoFb_, "FEEDBACK: quantas vezes o eco se repete (0% = uma vez; ate 95%).");
    knob(echoMix_, "ECO MIX: quanto do eco entra no som (0% = sem eco).");
    knob(evolve_, "EVOLVE: a cada periodo, alguns passos mudam (liga/desliga e nivel) a partir do padrao original. 0% = padrao fixo.");
    bandBox_.setTooltip("BANDA: onde o efeito age. TUDO = o som inteiro; GRAVES, MEDIOS ou AGUDOS = so essa faixa (o resto passa direto).");
    for (int i = 0; i < core::kNumBands; ++i) bandBox_.addItem(kBandUi[i], i + 1);
    addAndMakeVisible(bandBox_);
    evolveBarsBox_.setTooltip("A cada quantos compassos o EVOLVE muda o padrao.");
    for (int i = 0; i < 4; ++i) evolveBarsBox_.addItem(juce::String(core::kEvolveBars[static_cast<std::size_t>(i)]) + " compassos", i + 1);
    addAndMakeVisible(evolveBarsBox_);
    chainBtn_.setTooltip("CADEIA: liga a sequencia de padroes (um por compasso). Desligada = toca o padrao selecionado.");
    chainBtn_.onClick = [this] {
        const bool on = proc_.apvts.getRawParameterValue(pid::chain)->load() > 0.5f;
        proc_.setParamPlain(pid::chain, on ? 0.0f : 1.0f);
        syncNow();
    };
    addAndMakeVisible(chainBtn_);
    for (int i = 0; i < core::kMaxChain; ++i) {
        auto& c = chainSlots_[static_cast<std::size_t>(i)];
        c.setTooltip("Compasso " + juce::String(i + 1) + " da cadeia: clique para trocar o padrao (A, B, C, D).");
        c.onClick = [this, i] {
            std::array<int, core::kMaxChain> slots{};
            for (int k = 0; k < core::kMaxChain; ++k) slots[static_cast<std::size_t>(k)] = proc_.chainSlot(k);
            slots[static_cast<std::size_t>(i)] = (slots[static_cast<std::size_t>(i)] + 1) % 4;
            proc_.setChain(proc_.chainLength(), slots);
            proc_.patternEdited();
            syncNow();
        };
        addAndMakeVisible(c);
    }
    chainLenBox_.setTooltip("Quantos compassos a cadeia tem (depois volta ao comeco).");
    for (int i = 1; i <= core::kMaxChain; ++i) chainLenBox_.addItem(juce::String(i) + (i == 1 ? " compasso" : " compassos"), i);
    chainLenBox_.onChange = [this] {
        const int len = chainLenBox_.getSelectedId();
        if (len < 1 || len == proc_.chainLength()) return;
        std::array<int, core::kMaxChain> slots{};
        for (int k = 0; k < core::kMaxChain; ++k) slots[static_cast<std::size_t>(k)] = proc_.chainSlot(k);
        proc_.setChain(len, slots);
        proc_.patternEdited();
        syncNow();
    };
    addAndMakeVisible(chainLenBox_);
    shapeBox_.setTooltip("SHAPE: forma do volume dentro de cada passo (no RHYTHM: a curva de um passo ao outro).");
    for (int i = 0; i < core::kNumShapes; ++i) shapeBox_.addItem(core::kShapeNames[static_cast<std::size_t>(i)], i + 1);
    addAndMakeVisible(shapeBox_);
    triggerBox_.setTooltip("TRIGGER: SYNC segue a timeline; AUDIO reinicia o padrao a cada ataque (sidechain ou a propria entrada); MIDI reinicia a cada nota. "
                           "Performance ao vivo (qualquer TRIGGER, com MIDI na faixa): C5-D#5 trocam o padrao A-D; segurar C6-F6 = stutter 1/4, 1/8, 1/16, 1/32, 1/8T, 1/16T.");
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
    xlowA_ = std::make_unique<SA>(st, pid::xlow, xlow_);
    xhighA_ = std::make_unique<SA>(st, pid::xhigh, xhigh_);
    resoA_ = std::make_unique<SA>(st, pid::reso, reso_);
    echoRateA_ = std::make_unique<SA>(st, pid::echoRate, echoRate_);
    echoFbA_ = std::make_unique<SA>(st, pid::echoFb, echoFb_);
    echoMixA_ = std::make_unique<SA>(st, pid::echoMix, echoMix_);
    evolveA_ = std::make_unique<SA>(st, pid::evolve, evolve_);
    bandA_ = std::make_unique<CA>(st, pid::band, bandBox_);
    evolveBarsA_ = std::make_unique<CA>(st, pid::evolveBars, evolveBarsBox_);
    for (auto* k : {&reso_, &echoFb_, &echoMix_, &evolve_}) {
        k->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)) + "%"; };
        k->updateText();
    }
    for (auto* k : {&xlow_, &xhigh_}) {
        k->textFromValueFunction = [](double v) { return hzText(v) + " Hz"; };
        k->updateText();
    }
    echoRate_.textFromValueFunction = [](double v) { return juce::String(core::kEchoRateNames[static_cast<std::size_t>(juce::jlimit(0, core::kNumEchoRates - 1, juce::roundToInt(v)))]); };
    echoRate_.updateText();
    bandBox_.onChange = [this] { repaint(); };
    for (auto* s : {&amount_, &smooth_, &mix_, &swing_, &sens_}) {
        s->textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)) + "%"; };
        s->updateText();
    }
    rate_.textFromValueFunction = [](double v) { return juce::String(core::kRateNames[static_cast<std::size_t>(juce::jlimit(0, core::kNumRates - 1, juce::roundToInt(v)))]); };
    rate_.updateText();
    shapeBox_.onChange = [this] { repaint(); };

    refreshPresetList();
    showPage(Page::Sound);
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
    juce::Array<juce::Component*> all{&matrix_, &presetList_, &presetName_, &prevBtn_, &nextBtn_, &saveBtn_, &randomBtn_, &clearBtn_,
                                      &lengthBox_, &amount_, &smooth_, &rate_, &shapeBox_, &mix_, &triggerBox_, &swing_, &sens_, &midiBtn_,
                                      &xlow_, &xhigh_, &reso_, &bandBox_, &echoRate_, &echoFb_, &echoMix_, &evolve_, &evolveBarsBox_,
                                      &chainBtn_, &chainLenBox_};
    for (auto& b : modeTabs_) all.add(&b);
    for (auto& b : bankBtns_) all.add(&b);
    for (auto& b : pageTabs_) all.add(&b);
    for (auto& b : laneTabs_) all.add(&b);
    for (auto& b : chainSlots_) all.add(&b);
    juce::Array<juce::Component*> c;
    for (auto* x : all)
        if (x->isVisible()) c.add(x);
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
    // faixas, MIDI e comprimento (dentro do painel da matriz)
    updateLanes();  // so as faixas do modo, lado a lado
    midiBtn_.setBounds(R(474, 112, 52, 24));
    lengthBox_.setBounds(R(604, 112, 76, 24));
    matrix_.setBounds(R(30, 142, 654, 190));
    presetList_.setBounds(R(712, 140, 220, 190));
    presetList_.setRowHeight(std::max(16, juce::roundToInt(30.0f * scale_)));
    // abas das paginas e 5 paineis de 126 x 122
    for (int i = 0; i < kNumPages; ++i) pageTabs_[static_cast<std::size_t>(i)].setBounds(R(24 + i * 88.0f, 346, 84, 22));
    const float px = 24, pw = 126, gap = 7.5f, py = 374;
    auto panel = [&](int k) { return px + static_cast<float>(k) * (pw + gap); };
    auto knobAt = [&](juce::Slider& k, int slot) { k.setBounds(R(panel(slot) + 15, py + 24, 96, 96)); };
    // SOM
    knobAt(amount_, 0);
    knobAt(smooth_, 1);
    knobAt(rate_, 2);
    shapeBox_.setBounds(R(panel(3) + 13, py + 90, 100, 24));
    knobAt(mix_, 4);
    // BANDA
    bandBox_.setBounds(R(panel(0) + 13, py + 90, 100, 24));
    knobAt(xlow_, 1);
    knobAt(xhigh_, 2);
    knobAt(reso_, 3);
    // ECO
    knobAt(echoRate_, 0);
    knobAt(echoFb_, 1);
    knobAt(echoMix_, 2);
    // MOVIMENTO
    knobAt(evolve_, 0);
    evolveBarsBox_.setBounds(R(panel(1) + 8, py + 58, 110, 24));
    const float cx = panel(2);
    chainBtn_.setBounds(R(cx + 84, py + 6, 52, 22));
    chainLenBox_.setBounds(R(cx + 252, py + 6, 132, 22));
    for (int i = 0; i < core::kMaxChain; ++i) chainSlots_[static_cast<std::size_t>(i)].setBounds(R(cx + 8 + i * 47.5f, py + 40, 42, 40));
    // avancado
    triggerBox_.setBounds(R(812, 352, 116, 24));
    swing_.setBounds(R(716, 398, 100, 94));
    sens_.setBounds(R(824, 398, 100, 94));
    for (auto* k : {&amount_, &smooth_, &rate_, &mix_, &xlow_, &xhigh_, &reso_, &echoRate_, &echoFb_, &echoMix_, &evolve_})
        k->setTextBoxStyle(juce::Slider::TextBoxBelow, false, juce::roundToInt(92 * scale_), juce::roundToInt(22 * scale_));
    for (auto* k : {&swing_, &sens_}) k->setTextBoxStyle(juce::Slider::TextBoxBelow, false, juce::roundToInt(80 * scale_), juce::roundToInt(20 * scale_));
    for (auto* k : {&amount_, &smooth_, &rate_, &mix_, &swing_, &sens_, &xlow_, &xhigh_, &reso_, &echoRate_, &echoFb_, &echoMix_, &evolve_})
        k->lookAndFeelChanged();  // fonte acompanha a escala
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

    // ---- cabecalho: logo EPINOX + nome do plugin (marca compartilhada, EpinoxBrand.h)
    epinox::brand::drawHeader(g, logo_, rf(12, 2, 186, 58), "SHUTTER", "FX", s);
    g.setColour(kPanel2);
    g.fillRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s);
    g.setColour(kEdge);
    g.drawRoundedRectangle(rf(556, 12, 250, 34), 6.0f * s, 1.0f);
    text(T("PADRÃO"), rf(474, 64, 62, 32), 11.5f, kDim, true, juce::Justification::centredRight);
    if (const int pb = proc_.playingBank(); pb != proc_.currentBank()) {  // CADEIA ou nota MIDI tocando outro padrao
        g.setColour(kNeon);
        g.fillRoundedRectangle(rf(544 + pb * 37.0f, 98, 25, 3), 1.5f * s);
    }

    // ---- painel da matriz e painel de presets
    panelBox(rf(24, 104, 666, 234));
    text("PASSOS", rf(530, 112, 70, 24), 11.5f, kDim, true, juce::Justification::centredRight);
    panelBox(rf(704, 104, 232, 234));
    text("PRESETS", rf(718, 110, 120, 28), 13, kText, true, juce::Justification::centredLeft);
    text(juce::String(numRows()), rf(860, 110, 64, 28), 12, kDim, false, juce::Justification::centredRight);

    // ---- paineis da pagina atual
    const float px = 24, pw = 126, gap = 7.5f, py = 374;
    auto slotX = [&](int k) { return px + static_cast<float>(k) * (pw + gap); };
    auto slotPanel = [&](int k, const juce::String& title) {
        panelBox(rf(slotX(k), py, pw, 122));
        text(title, rf(slotX(k), py + 4, pw, 20), 12.5f, kText, true);
    };
    if (page_ == Page::Sound) {
        const char* titles[] = {"AMOUNT", "SMOOTH", "RATE", "SHAPE", "MIX"};
        for (int k = 0; k < 5; ++k) slotPanel(k, titles[k]);
        const auto box = rf(slotX(3) + 33, py + 30, 60, 52);
        g.setColour(kPanel2);
        g.fillEllipse(box.withSizeKeepingCentre(box.getHeight() + 4 * s, box.getHeight() + 4 * s));
        g.setColour(kNeon.withAlpha(0.6f));
        g.drawEllipse(box.withSizeKeepingCentre(box.getHeight() + 4 * s, box.getHeight() + 4 * s), 2.0f * s);
        drawShapeIcon(g, box.reduced(10 * s, 16 * s), prm.shape, kNeon, 2.4f * s);
    } else if (page_ == Page::Band) {
        slotPanel(0, "BANDA");
        slotPanel(1, T("GRAVES ATÉ"));
        slotPanel(2, "AGUDOS DE");
        slotPanel(3, "RESO");
        // mini espectro: 3 faixas, a escolhida acesa
        const auto sp = rf(slotX(0) + 13, py + 30, 100, 50);
        const float w3 = sp.getWidth() / 3.0f;
        const char* lbl[] = {"G", "M", "A"};
        for (int k = 0; k < 3; ++k) {
            const auto cell = juce::Rectangle<float>(sp.getX() + w3 * k + 1.5f * s, sp.getY(), w3 - 3.0f * s, sp.getHeight());
            const bool sel = prm.band == core::Band::Full || static_cast<int>(prm.band) == k + 1;
            g.setColour(sel ? kNeon.withAlpha(0.85f) : kPanel2);
            g.fillRoundedRectangle(cell, 3.0f * s);
            g.setColour(sel ? kNeon : kEdge);
            g.drawRoundedRectangle(cell, 3.0f * s, 1.0f);
            text(lbl[k], cell, 13, sel ? kBg : kDim, true);
        }
        g.setColour(kDim);
        g.setFont(font(10.5f * s));
        g.drawFittedText(T("o corte de cada passo fica na faixa FILTRO, lá em cima"), rf(slotX(4) + 4, py + 30, pw - 8, 60).toNearestInt(), juce::Justification::centred, 3);
    } else if (page_ == Page::Echo) {
        slotPanel(0, "ECO RATE");
        slotPanel(1, "FEEDBACK");
        slotPanel(2, "ECO MIX");
        text(prm.echoMix > 0.0f ? T("eco depois do corte: os passos fechados ficam com rastro") : juce::String("ECO MIX em 0%: sem eco"),
             rf(slotX(3), py + 34, pw * 2 + gap, 50), 11, prm.echoMix > 0.0f ? kNeon.withAlpha(0.8f) : kDim, false, juce::Justification::centred);
    } else {
        slotPanel(0, "EVOLVE");
        slotPanel(1, "A CADA");
        text(prm.evolve > 0.0f ? juce::String("muda aos poucos") : T("padrão fixo"), rf(slotX(1), py + 90, pw, 18), 11,
             prm.evolve > 0.0f ? kNeon.withAlpha(0.8f) : kDim, false);
        const float cx = slotX(2), cw = pw * 3 + gap * 2;
        panelBox(rf(cx, py, cw, 122));
        text("CADEIA", rf(cx + 12, py + 6, 70, 22), 12.5f, kText, true, juce::Justification::centredLeft);
        text("TAMANHO", rf(cx + 160, py + 6, 88, 22), 11, kDim, true, juce::Justification::centredRight);
        const bool on = proc_.apvts.getRawParameterValue(pid::chain)->load() > 0.5f;
        juce::String info = on ? T("um padrão por compasso  -  tocando: ") + juce::String::charToString(static_cast<juce::juce_wchar>('A' + proc_.playingBank()))
                               : T("desligada: toca o padrão selecionado");
        text(info, rf(cx + 8, py + 88, cw - 16, 22), 11, on ? kNeon.withAlpha(0.85f) : kDim, false);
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
    if (prm.band != core::Band::Full) status << "  -  banda: " << kBandUi[static_cast<int>(prm.band)];
    if (prm.echoMix > 0.0f) status << "  -  eco " << core::kEchoRateNames[static_cast<std::size_t>(prm.echoRate)];
    if (const int hn = proc_.holdNote(); hn >= 0)
        status = juce::String("STUTTER AO VIVO ") + core::kRateNames[static_cast<std::size_t>(core::kHoldRates[static_cast<std::size_t>(hn)])] + "  -  " + status;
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
    int count = 0;
    for (int i = 0; i < kNumLanes; ++i) {
        const bool used = laneUsed(static_cast<Lane>(i), mode);
        laneTabs_[static_cast<std::size_t>(i)].setVisible(used);
        count += used;
    }
    // faixas visiveis ficam lado a lado, no espaco ate o botao MIDI
    const float avail = 466.0f - 36.0f, step = std::min(82.0f, avail / static_cast<float>(std::max(1, count)));
    int k = 0;
    for (int i = 0; i < kNumLanes; ++i)
        if (laneTabs_[static_cast<std::size_t>(i)].isVisible()) laneTabs_[static_cast<std::size_t>(i)].setBounds(R(36 + (k++) * step, 112, step - 4.0f, 24));
    if (!laneUsed(matrix_.lane(), mode)) matrix_.setLane(Lane::Level);
    for (int i = 0; i < kNumLanes; ++i) laneTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(matrix_.lane()) == i, juce::dontSendNotification);
}

void ShutterEditor::showPage(Page pg) {
    page_ = pg;
    for (int i = 0; i < kNumPages; ++i) pageTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(pg) == i, juce::dontSendNotification);
    const bool sound = pg == Page::Sound, band = pg == Page::Band, echo = pg == Page::Echo, motion = pg == Page::Motion;
    for (auto* c : std::initializer_list<juce::Component*>{&amount_, &smooth_, &rate_, &shapeBox_, &mix_}) c->setVisible(sound);
    for (auto* c : std::initializer_list<juce::Component*>{&bandBox_, &xlow_, &xhigh_, &reso_}) c->setVisible(band);
    for (auto* c : std::initializer_list<juce::Component*>{&echoRate_, &echoFb_, &echoMix_}) c->setVisible(echo);
    for (auto* c : std::initializer_list<juce::Component*>{&evolve_, &evolveBarsBox_, &chainBtn_, &chainLenBox_}) c->setVisible(motion);
    for (auto& c : chainSlots_) c.setVisible(motion);
    repaint();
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
        for (int i = 0; i < kNumLanes; ++i) laneTabs_[static_cast<std::size_t>(i)].setToggleState(static_cast<int>(matrix_.lane()) == i, juce::dontSendNotification);
    }
    // CADEIA
    const bool chainOn = proc_.apvts.getRawParameterValue(pid::chain)->load() > 0.5f;
    chainBtn_.setToggleState(chainOn, juce::dontSendNotification);
    chainBtn_.setButtonText(chainOn ? "ON" : "OFF");
    const int clen = proc_.chainLength(), pbank = proc_.playingBank();
    if (chainLenBox_.getSelectedId() != clen) chainLenBox_.setSelectedId(clen, juce::dontSendNotification);
    for (int i = 0; i < core::kMaxChain; ++i) {
        auto& c = chainSlots_[static_cast<std::size_t>(i)];
        const auto txt = juce::String::charToString(static_cast<juce::juce_wchar>('A' + proc_.chainSlot(i)));
        if (c.getButtonText() != txt) c.setButtonText(txt);
        c.setEnabled(i < clen);
        c.setAlpha(i < clen ? 1.0f : 0.35f);
    }
    if (pbank != lastPlayingBank_ || proc_.holdNote() != lastHold_) {
        lastPlayingBank_ = pbank;
        lastHold_ = proc_.holdNote();
        repaint();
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
            static_cast<std::size_t>(s.repeat) * 11u + static_cast<std::size_t>(s.chance * 100.0f) * 23u + static_cast<std::size_t>(s.cutoff * 1000.0f) * 29u +
            static_cast<std::size_t>((s.pan + 1.0f) * 100.0f) * 37u + static_cast<std::size_t>(-s.pitch) * 41u + (s.reverse ? 43u : 0u) +
            static_cast<std::size_t>(s.shape + 1) * 47u;
    }
    h = h * 31u + static_cast<std::size_t>(prm.band) * 53u + static_cast<std::size_t>(prm.echoMix * 100.0f) * 59u + static_cast<std::size_t>(prm.evolve * 100.0f) * 61u +
        static_cast<std::size_t>(prm.echoRate) * 67u + (chainOn ? 71u : 0u) + static_cast<std::size_t>(clen) * 73u;
    lastStep_ = st;
    matrix_.repaint();  // forma de onda ao vivo (30 quadros por segundo)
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

// ================================================================= MIDI do padrao (arrastar / salvar)
juce::File MidiDragButton::makeFile() const {
    const int bank = proc_.currentBank();
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("EPINOX SHUTTER FX");
    dir.createDirectory();
    const auto f = dir.getChildFile("EPINOX-SHUTTER-padrao-" + juce::String::charToString(static_cast<juce::juce_wchar>('A' + bank)) + ".mid");
    return proc_.writePatternMidi(bank, f);
}

void MidiDragButton::mouseDrag(const juce::MouseEvent& e) {
    if (dragging_ || e.getDistanceFromDragStart() < 6) return;
    dragging_ = true;
    const auto f = makeFile();
    if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles({f.getFullPathName()}, false, this);
}

void MidiDragButton::mouseUp(const juce::MouseEvent& e) {
    const bool wasDrag = dragging_;
    dragging_ = false;
    juce::TextButton::mouseUp(e);
    if (wasDrag || !getLocalBounds().contains(e.getPosition())) return;
    const auto f = makeFile();
    if (!f.existsAsFile()) return;
    chooser_ = std::make_unique<juce::FileChooser>("Salvar o padrao como MIDI", juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(f.getFileName()), "*.mid");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [f](const juce::FileChooser& fc) {
                              const auto dst = fc.getResult();
                              if (dst != juce::File{}) f.copyFileTo(dst.withFileExtension("mid"));
                          });
}
