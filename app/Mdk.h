#pragma once
// Nexus MDK1 · base visual: cores, fontes, painéis e controles de toque (sliders, chaves e botões).
// Tudo é desenhado num "palco" de 1671 x 941 (o tamanho da moldura) e escalado para a janela.
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include "AppDefaults.h"
#include "BinaryData.h"

namespace mdk {

constexpr int kW = 1671, kH = 941;

// ---------------------------------------------------------------- cores
inline juce::Colour accent{0xff2fa8ff};                        // cor do LED (a tela acompanha)
inline const juce::Colour text{0xffe8ebee}, muted{0xffa9afb6}, dim{0xff8e959d}, faint{0xff6b7178};
inline const juce::Colour boxTop{0xff15181b}, boxBot{0xff0e1012}, edge{0xff262a2f}, edge2{0xff2c3035};
inline const juce::Colour well{0xff050506}, field{0xff0b0c0e}, mic{0xff2fd6c8}, amber{0xffffb020};
inline const juce::Colour lcd{0xff040a12}, lcdDim{0xff6e8297};
inline juce::Colour glow(float a = 0.5f) { return accent.withAlpha(a); }
inline juce::String u8(const char* s) { return juce::String::fromUTF8(s); }

// ---------------------------------------------------------------- fontes (Rajdhani embutida + sistema)
struct Fonts {
    juce::Typeface::Ptr bold, semi, med;
    Fonts() {
        bold = juce::Typeface::createSystemTypefaceFor(BinaryData::rajbold_ttf, BinaryData::rajbold_ttfSize);
        semi = juce::Typeface::createSystemTypefaceFor(BinaryData::rajsemi_ttf, BinaryData::rajsemi_ttfSize);
        med = juce::Typeface::createSystemTypefaceFor(BinaryData::rajmed_ttf, BinaryData::rajmed_ttfSize);
    }
    static Fonts& get() { static Fonts f; return f; }
};
inline juce::Font raj(float h, int weight = 2) {   // 0 = médio, 1 = semi, 2 = negrito
    auto& f = Fonts::get();
    auto tf = weight >= 2 ? f.bold : (weight == 1 ? f.semi : f.med);
    return tf != nullptr ? juce::Font(juce::FontOptions(tf).withHeight(h)) : juce::Font(juce::FontOptions(h, juce::Font::bold));
}
inline juce::Font body(float h, bool b = false) { return juce::Font(juce::FontOptions(h * 0.98f, b ? juce::Font::bold : juce::Font::plain)); }
inline juce::Font mono(float h) { return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), h * 0.98f, juce::Font::plain)); }

// ---------------------------------------------------------------- imagens
inline juce::Image img(const void* d, int n) { return juce::ImageCache::getFromMemory(d, n); }

// ---------------------------------------------------------------- desenho
inline void box(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour border = edge, float rad = 12.0f) {
    g.setGradientFill(juce::ColourGradient(boxTop, 0, r.getY(), boxBot, 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);
    g.setColour(juce::Colours::white.withAlpha(0.04f)); g.drawHorizontalLine(static_cast<int>(r.getY() + 1), r.getX() + rad, r.getRight() - rad);
    g.setColour(border); g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
}
inline void wellBar(juce::Graphics& g, juce::Rectangle<float> r, float frac, juce::Colour c, float rad = 2.0f) {
    g.setColour(well); g.fillRoundedRectangle(r, rad);
    frac = juce::jlimit(0.0f, 1.0f, frac);
    if (frac > 0.0f) { g.setColour(c); g.fillRoundedRectangle(r.withWidth(r.getWidth() * frac), rad); }
}
inline void led(juce::Graphics& g, juce::Point<float> c, float d, juce::Colour col, bool on) {
    auto r = juce::Rectangle<float>(d, d).withCentre(c);
    if (on) { g.setColour(col.withAlpha(0.35f)); g.fillEllipse(r.expanded(d * 0.6f)); }
    g.setColour(on ? col : juce::Colour(0xff2a2d31)); g.fillEllipse(r);
}
inline void label(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Font f, juce::Colour c,
                  juce::Justification j = juce::Justification::centredLeft) {
    g.setColour(c); g.setFont(f); g.drawText(s, r, j, true);
}
inline void metalCap(juce::Graphics& g, juce::Rectangle<float> r, float rad) {
    g.setColour(juce::Colours::black.withAlpha(0.6f)); g.fillRoundedRectangle(r.translated(0, 3), rad);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffeef1f4), 0, r.getY(), juce::Colour(0xff7b818a), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, rad);
}

// ---------------------------------------------------------------- slider de toque (horizontal ou vertical)
class Slider : public juce::Component {
public:
    std::function<float()> get;
    std::function<void(float)> set;
    std::function<juce::String(float)> fmt;
    std::function<void()> onChange;
    juce::String name;
    float lo = 0, hi = 1, def = 0;
    bool vertical = false, showHeader = true, center = false;   // center: preenche a partir do meio (pan, EQ)
    juce::Colour col = accent;
    bool useAccent = true;

    Slider() { setRepaintsOnMouseActivity(false); }
    void setup(const juce::String& n, float l, float h, float d, std::function<float()> g, std::function<void(float)> s, std::function<juce::String(float)> f = {}) {
        name = n; lo = l; hi = h; def = d; get = std::move(g); set = std::move(s); fmt = std::move(f);
    }
    float frac() const { const float v = get ? get() : lo; return juce::jlimit(0.0f, 1.0f, (v - lo) / (hi - lo)); }
    void paint(juce::Graphics& g) override {
        const auto c = useAccent ? accent : col;
        auto r = getLocalBounds().toFloat();
        if (vertical) {
            const float tx = r.getCentreX() - 6.0f;
            auto track = juce::Rectangle<float>(tx, 15.0f, 12.0f, r.getHeight() - 30.0f);
            g.setColour(well); g.fillRoundedRectangle(track, 6.0f);
            const float f = frac(), y = track.getBottom() - f * track.getHeight();
            g.setGradientFill(juce::ColourGradient(c, 0, track.getBottom(), c.withAlpha(0.0f), 0, track.getY(), false));
            g.fillRoundedRectangle(track.withTop(y), 6.0f);
            auto k = juce::Rectangle<float>(juce::jmin(56.0f, r.getWidth() - 4.0f), 30.0f).withCentre({r.getCentreX(), y});
            metalCap(g, k, 8.0f);
            g.setColour(c); g.fillRoundedRectangle(k.reduced(8.0f, 13.5f), 1.5f);
            return;
        }
        if (showHeader) {
            auto top = getLocalBounds().removeFromTop(16);
            label(g, name, top, raj(13.5f), text);
            label(g, fmt ? fmt(get ? get() : 0.0f) : juce::String(get ? get() : 0.0f, 1), top, mono(12.0f), juce::Colour(0xffc9ced4), juce::Justification::centredRight);
            r.removeFromTop(16);
        }
        auto track = juce::Rectangle<float>(r.getX() + 2, r.getCentreY() - 3, r.getWidth() - 4, 6);
        g.setColour(well); g.fillRoundedRectangle(track, 3.0f);
        const float f = frac(), x = track.getX() + f * track.getWidth();
        g.setColour(c);
        if (center) { const float m = track.getCentreX(); g.fillRoundedRectangle(juce::Rectangle<float>(juce::jmin(m, x), track.getY(), std::abs(x - m), 6.0f), 3.0f); }
        else g.fillRoundedRectangle(track.withRight(x), 3.0f);
        const float kh = juce::jmin(28.0f, r.getHeight() - 2.0f), kw = kh * 0.93f;
        auto k = juce::Rectangle<float>(kw, kh).withCentre({juce::jlimit(track.getX() + kw / 2, track.getRight() - kw / 2, x), r.getCentreY()});
        metalCap(g, k, 7.0f);
        g.setColour(c); g.fillRect(k.withHeight(2.0f).reduced(3.0f, 0));
    }
    void mouseDown(const juce::MouseEvent& e) override { drag(e); }
    void mouseDrag(const juce::MouseEvent& e) override { drag(e); }
    void mouseDoubleClick(const juce::MouseEvent&) override { apply(def); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override {
        apply((get ? get() : lo) + (w.deltaY + w.deltaX) * (hi - lo) * 0.05f);
    }
private:
    void drag(const juce::MouseEvent& e) {
        float f;
        if (vertical) { const float top = 15.0f, h = static_cast<float>(getHeight()) - 30.0f; f = 1.0f - (static_cast<float>(e.y) - top) / h; }
        else { const float x0 = 2.0f, w = static_cast<float>(getWidth()) - 4.0f; f = (static_cast<float>(e.x) - x0) / w; }
        apply(lo + juce::jlimit(0.0f, 1.0f, f) * (hi - lo));
    }
    void apply(float v) {
        v = juce::jlimit(lo, hi, v);
        if (set) set(v);
        if (onChange) onChange();
        repaint();
    }
};

// ---------------------------------------------------------------- chave liga/desliga
class Toggle : public juce::Component {
public:
    std::function<bool()> get;
    std::function<void(bool)> set;
    std::function<void()> onChange;
    juce::Colour onColour;
    bool useAccent = true;
    void paint(juce::Graphics& g) override {
        const bool on = get && get();
        const auto c = useAccent ? accent : onColour;
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        const float h = r.getHeight();
        if (on) { g.setColour(c.withAlpha(0.35f)); g.fillRoundedRectangle(r.expanded(2.0f), h / 2 + 2); }
        g.setColour(on ? c : well); g.fillRoundedRectangle(r, h / 2);
        g.setColour(on ? c : edge2); g.drawRoundedRectangle(r, h / 2, 1.0f);
        auto k = juce::Rectangle<float>(h - 6, h - 6).withY(r.getY() + 3).withX(on ? r.getRight() - h + 3 : r.getX() + 3);
        g.setColour(juce::Colours::black.withAlpha(0.6f)); g.fillEllipse(k.translated(0, 2));
        g.setGradientFill(juce::ColourGradient(juce::Colours::white, k.getX(), k.getY(), juce::Colour(0xff9ca2aa), k.getRight(), k.getBottom(), false));
        g.fillEllipse(k);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!getLocalBounds().contains(e.getPosition())) return;
        if (set) set(!(get && get()));
        if (onChange) onChange();
        repaint();
    }
};

// ---------------------------------------------------------------- chave seletora de 2 posições
class Selector : public juce::Component {
public:
    juce::String a, b;
    std::function<int()> get;
    std::function<void(int)> set;
    std::function<void()> onChange;
    juce::Colour colB = accent;
    void paint(juce::Graphics& g) override {
        const int v = get ? get() : 0;
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        const float h = r.getHeight();
        g.setColour(well); g.fillRoundedRectangle(r, h / 2);
        g.setColour(edge2); g.drawRoundedRectangle(r, h / 2, 1.0f);
        auto half = r.withWidth(r.getWidth() / 2);
        auto k = (v == 0 ? half : half.withX(r.getCentreX())).reduced(2.0f);
        metalCap(g, k, k.getHeight() / 2);
        g.setColour(accent); g.fillRect(k.withTop(k.getBottom() - 2.0f).reduced(k.getHeight() / 2, 0));
        g.setFont(raj(12.0f));
        g.setColour(v == 0 ? juce::Colour(0xff0a0a0a) : faint); g.drawText(a, half.toNearestInt(), juce::Justification::centred);
        g.setColour(v == 1 ? juce::Colour(0xff0a0a0a) : faint); g.drawText(b, half.withX(r.getCentreX()).toNearestInt(), juce::Justification::centred);
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (!getLocalBounds().contains(e.getPosition())) return;
        if (set) set((get && get()) ? 0 : 1);
        if (onChange) onChange();
        repaint();
    }
};

// ---------------------------------------------------------------- botão
class Button : public juce::Button {
public:
    enum Style { Box, Outline, Filled, Flat, Tab };
    Style style = Box;
    bool active = false;
    float fontSize = 15.0f;
    bool rajFont = true;
    juce::Colour tint;     // cor própria (0 = accent)
    explicit Button(const juce::String& t = {}, Style s = Box) : juce::Button(t), style(s) {}
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        auto r = getLocalBounds().toFloat().reduced(0.5f);
        const auto c = tint.isTransparent() ? accent : tint;
        const float rad = style == Tab ? 9.0f : 11.0f;
        juce::Colour fg = mdk::text;
        if (style == Filled || (style == Tab && active)) {
            g.setGradientFill(juce::ColourGradient(c.brighter(0.35f), 0, r.getY(), c, 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, rad); fg = juce::Colour(0xff0a0a0a);
        } else if (style == Outline || active) {
            g.setColour(juce::Colours::black.withAlpha(0.45f)); g.fillRoundedRectangle(r, rad);
            if (active) { g.setColour(c.withAlpha(0.22f)); g.fillRoundedRectangle(r.reduced(1.0f), rad); }
            g.setColour(c); g.drawRoundedRectangle(r, rad, 1.2f); fg = c;
        } else if (style == Flat || style == Tab) {
            if (over) { g.setColour(juce::Colours::white.withAlpha(0.05f)); g.fillRoundedRectangle(r, rad); }
            fg = juce::Colour(0xffc9ced4);
        } else {
            box(g, r, edge2, rad);
        }
        if (down) { g.setColour(juce::Colours::white.withAlpha(0.06f)); g.fillRoundedRectangle(r, rad); }
        g.setColour(isEnabled() ? fg : fg.withAlpha(0.4f));
        g.setFont(rajFont ? raj(fontSize) : body(fontSize));
        g.drawFittedText(getButtonText(), getLocalBounds().reduced(6, 0), juce::Justification::centred, 1);
    }
};

// ---------------------------------------------------------------- medidor de nível (lê um valor a cada quadro)
class Meter : public juce::Component {
public:
    std::function<float()> level;     // 0..1 (pico)
    juce::Colour col = accent;
    bool vertical = false, useAccent = true;
    float shown = 0.0f;
    void tick() { const float v = level ? juce::jlimit(0.0f, 1.0f, level()) : 0.0f; const float n = juce::jmax(v, shown * 0.86f); if (std::abs(n - shown) > 0.002f) { shown = n; repaint(); } }
    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat();
        g.setColour(well); g.fillRoundedRectangle(r, 2.0f);
        const auto c = useAccent ? accent : col;
        if (!vertical) { g.setColour(c); g.fillRoundedRectangle(r.withWidth(r.getWidth() * shown), 2.0f); return; }
        const float h = r.getHeight() * shown;
        auto seg = r.withTop(r.getBottom() - h);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffff4b3e), 0, r.getY(), juce::Colour(0xff2fe36a), 0, r.getBottom(), false));
        g.fillRect(seg);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        for (float y = r.getBottom() - 4; y > r.getY(); y -= 4) g.fillRect(r.getX(), y, r.getWidth(), 1.0f);
    }
};

// nível de entrada em dB -> 0..1 (de -60 dB a 0 dB)
inline float levelToFrac(float lin) { const float db = 20.0f * std::log10(juce::jmax(lin, 1.0e-6f)); return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f); }
inline juce::String dbText(float v, int dec = 1) { return (v > 0.04f ? "+" : (v < -0.04f ? u8("−") : "")) + juce::String(std::abs(v), dec).replaceCharacter('.', ',') + " dB"; }
inline juce::String pct(float v) { return juce::String(juce::roundToInt(v * 100.0f)) + "%"; }

} // namespace mdk
