#pragma once
// Nexus MDK1 · tela completa: moldura com fita de LED, menu lateral, Modo HX, Módulo (bateria eletrônica),
// Mixer, Setup, faixa de volumes e coluna direita (Master). Tudo em coordenadas do palco 1671 x 941.
#include "Mdk.h"
#include "Updater.h"
#include "Recorder.h"
#include "core/Engine.h"
#include "core/MixPresets.h"

namespace mdk {

// ============================================================================ ligação com o app
struct Host {
    nexus::Engine& engine;
    juce::AudioDeviceManager& dm;
    UpdateChecker& upd;
    juce::File dataDir;
    std::function<void(int)> stepKit;
    std::function<void(juce::Component*)> kitMenu;
    std::function<juce::String()> kitName;
    std::function<void()> saveKit, importSounds, changed;
    std::function<double()> latencyMs;
    Recorder* rec = nullptr;
    // entradas que o app está recebendo: as da interface, ou as faixas do arquivo de teste (GRAVAR › TESTAR ARQUIVO)
    int numInputs() const {
        if (rec != nullptr && rec->testActive()) return juce::jlimit(1, nexus::kMaxInputs, rec->testChannels());
        if (auto* dev = dm.getCurrentAudioDevice()) return juce::jlimit(1, nexus::kMaxInputs, dev->getActiveInputChannels().countNumberOfSetBits());
        return 2;
    }
};

inline const char* kZoneNames[nexus::kNumZones] = {"BUMBO", "CAIXA", "CHIMBAL", "TOM 1", "TOM 2", "PRATO"};
inline const char* kPadNames[nexus::kNumPads] = {"BUMBO", "CAIXA", "TOM 1", "TOM 2", "TOM 3", "SURDO 1", "SURDO 2", "CHIMBAL",
                                                 "ATAQUE 1", "ATAQUE 2", "SPLASH 1", "STACK", "SPLASH 2", "ATAQUE 3", "CHINA", "CONDUÇÃO"};

inline juce::String padName(int i) { return u8(kPadNames[juce::jlimit(0, nexus::kNumPads - 1, i)]); }
inline juce::String zoneName(int i) { return u8(kZoneNames[juce::jlimit(0, nexus::kNumZones - 1, i)]); }

inline bool isHx(nexus::Engine& e) { return e.params.mode.load() == static_cast<int>(nexus::Mode::Hybrid); }

// sons parecidos (mesma categoria) para trocar com ‹ ›
inline std::vector<int> soundsLike(const nexus::SoundBank& bank, int cur) {
    std::vector<int> v;
    const int n = bank.size();
    if (n <= 0) return v;
    const auto cat = bank.get(cur).category;
    for (int i = 0; i < n; ++i) if (cat.empty() || bank.get(i).category == cat) v.push_back(i);
    if (v.empty()) for (int i = 0; i < n; ++i) v.push_back(i);
    return v;
}
inline int stepSound(const nexus::SoundBank& bank, int cur, int d) {
    auto v = soundsLike(bank, cur);
    if (v.empty()) return cur;
    int pos = 0;
    for (size_t i = 0; i < v.size(); ++i) if (v[i] == cur) pos = static_cast<int>(i);
    pos = (pos + d + static_cast<int>(v.size())) % static_cast<int>(v.size());
    return v[static_cast<size_t>(pos)];
}
inline juce::String soundName(const nexus::SoundBank& bank, int i) { return bank.size() > 0 ? juce::String::fromUTF8(bank.get(i).name.c_str()) : u8("—"); }

// mixagens prontas (cenas): menu usado no Mixer e no Modo HX
inline void showMixPresetMenu(nexus::EngineParams& P, juce::Component* target, std::function<void()> done) {
    juce::PopupMenu m;
    m.addSectionHeader(u8("MIXAGENS PRONTAS"));
    for (int i = 0; i < nexus::kNumMixPresets; ++i)
        m.addItem(i + 1, u8(nexus::kMixPresets[i].name) + u8("  ·  ") + u8(nexus::kMixPresets[i].desc), true, P.mixPreset.load() == i);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [&P, done](int r) { if (r <= 0) return; nexus::applyMixPreset(P, r - 1); if (done) done(); });
}
inline juce::String mixPresetName(const nexus::EngineParams& P) {
    const int mp = P.mixPreset.load();
    return mp >= 0 && mp < nexus::kNumMixPresets ? u8(nexus::kMixPresets[mp].name) : u8("Personalizada");
}

// lista para trocar o som de uma peça (igual a uma biblioteca de bateria virtual): mesma família primeiro, por kit,
// e "Outras peças" para usar qualquer som em qualquer lugar
inline void showSoundMenu(const nexus::SoundBank& bank, juce::Component* target, int cur, std::function<void(int)> pick) {
    const int n = bank.size();
    if (n <= 0) return;
    const std::string cat = bank.get(cur).category;
    auto groupsOf = [&](const std::string& c) {
        std::vector<std::string> gs;
        for (int i = 0; i < n; ++i) { const auto& s = bank.get(i); if (s.category == c && std::find(gs.begin(), gs.end(), s.group) == gs.end()) gs.push_back(s.group); }
        return gs;
    };
    auto fill = [&](juce::PopupMenu& m, const std::string& c, const std::string& g) {
        for (int i = 0; i < n; ++i) { const auto& s = bank.get(i); if (s.category == c && s.group == g) m.addItem(i + 1, juce::String::fromUTF8(s.name.c_str()), true, i == cur); }
    };
    auto gname = [](const std::string& g) { return g.empty() ? juce::String::fromUTF8(u8"Outros") : juce::String::fromUTF8(g.c_str()); };
    juce::PopupMenu m;
    m.addSectionHeader(juce::String::fromUTF8(cat.c_str()));
    for (auto& g : groupsOf(cat)) { juce::PopupMenu sub; fill(sub, cat, g); m.addSubMenu(gname(g), sub, true, nullptr, bank.get(cur).group == g); }
    m.addSeparator();
    juce::PopupMenu other;
    std::vector<std::string> cats;
    for (int i = 0; i < n; ++i) { const auto& c = bank.get(i).category; if (c != cat && std::find(cats.begin(), cats.end(), c) == cats.end()) cats.push_back(c); }
    for (auto& c : cats) {
        juce::PopupMenu cm;
        for (auto& g : groupsOf(c)) { juce::PopupMenu sub; fill(sub, c, g); cm.addSubMenu(gname(g), sub); }
        other.addSubMenu(juce::String::fromUTF8(c.c_str()), cm);
    }
    m.addSubMenu(u8("Outras peças"), other);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target).withMaximumNumColumns(1), [pick](int r) { if (r > 0) pick(r - 1); });
}

// forma de onda real do som (miniatura)
inline void drawWave(juce::Graphics& g, juce::Rectangle<float> r, const nexus::SoundBank& bank, int idx) {
    if (bank.size() <= 0) return;
    const auto& s = bank.get(idx);
    const float* d = s.data.data(); const size_t n = s.data.size();
    if (n < 2) return;
    const size_t len = juce::jmin(n, static_cast<size_t>(48000));
    const int cols = juce::jmax(2, static_cast<int>(r.getWidth()));
    float mx = 1e-6f;
    for (size_t i = 0; i < len; ++i) mx = juce::jmax(mx, std::abs(d[i]));
    juce::Path p;
    for (int c = 0; c < cols; ++c) {
        const size_t a = len * static_cast<size_t>(c) / static_cast<size_t>(cols), b = juce::jmax(a + 1, len * static_cast<size_t>(c + 1) / static_cast<size_t>(cols));
        float pk = 0; for (size_t i = a; i < b && i < len; ++i) pk = juce::jmax(pk, std::abs(d[i]));
        const float h = pk / mx * r.getHeight() * 0.5f, x = r.getX() + static_cast<float>(c);
        p.addRectangle(x, r.getCentreY() - h, 1.0f, juce::jmax(1.0f, 2.0f * h));
    }
    g.setColour(accent); g.fillPath(p);
}

// ============================================================================ base das telas
struct Screen : public juce::Component {
    explicit Screen(Host& h) : host(h), e(h.engine) {}
    virtual void refresh() { repaint(); }
    virtual void tick() {}
    Host& host;
    nexus::Engine& e;
};

// ============================================================================ barra superior (kit)
class TopBar : public juce::Component {
public:
    explicit TopBar(Host& h) : host(h) {
        for (auto* b : {&prev, &next, &kit, &presets, &save}) addAndMakeVisible(b);
        prev.onClick = [this] { host.stepKit(-1); refresh(); };
        next.onClick = [this] { host.stepKit(+1); refresh(); };
        kit.onClick = [this] { host.kitMenu(&kit); };
        presets.onClick = [this] { host.kitMenu(&presets); };
        save.onClick = [this] { host.saveKit(); };
        prev.fontSize = next.fontSize = 22.0f; kit.rajFont = false; kit.style = Button::Flat;
    }
    std::function<juce::String()> status;
    void refresh() { kit.setButtonText(""); repaint(); }
    void paint(juce::Graphics& g) override {
        auto kb = kit.getBounds().toFloat();
        box(g, kb, edge2);
        label(g, "Kit", kb.toNearestInt().reduced(46, 0).withTrimmedTop(6).withHeight(14), body(11.0f), dim);
        label(g, host.kitName(), kb.toNearestInt().reduced(46, 0).withTrimmedTop(19).withHeight(20), body(16.0f, true), text);
        label(g, u8("▾"), kb.toNearestInt().reduced(14, 0), body(12.0f), dim, juce::Justification::centredRight);
        { // ícone de pasta
            juce::Path p; auto r = juce::Rectangle<float>(kb.getX() + 14, kb.getCentreY() - 8, 20, 16);
            p.startNewSubPath(r.getX(), r.getY()); p.lineTo(r.getX() + 7, r.getY()); p.lineTo(r.getX() + 9, r.getY() + 3); p.lineTo(r.getRight(), r.getY() + 3);
            p.lineTo(r.getRight(), r.getBottom()); p.lineTo(r.getX(), r.getBottom()); p.closeSubPath();
            g.setColour(juce::Colour(0xffc9ced4)); g.strokePath(p, juce::PathStrokeType(1.6f));
        }
        auto st = statusRect.toFloat();
        box(g, st, edge2);
        led(g, {st.getX() + 16, st.getCentreY()}, 8.0f, accent, true);
        label(g, status ? status() : juce::String(), statusRect.withTrimmedLeft(28), mono(12.5f), juce::Colour(0xffc9ced4));
    }
    void resized() override {
        auto r = getLocalBounds();
        prev.setBounds(r.removeFromLeft(48)); r.removeFromLeft(10);
        kit.setBounds(r.removeFromLeft(380)); r.removeFromLeft(10);
        next.setBounds(r.removeFromLeft(48)); r.removeFromLeft(10);
        save.setBounds(r.removeFromRight(48)); r.removeFromRight(10);
        presets.setBounds(r.removeFromRight(120)); r.removeFromRight(10);
        statusRect = r.removeFromLeft(juce::jmin(360, r.getWidth()));
    }
private:
    Host& host;
    Button prev{u8("‹")}, next{u8("›")}, kit{""}, presets{u8("☆ KITS")}, save{u8("SALVAR")};
    juce::Rectangle<int> statusRect;
};

// ============================================================================ faixa de volumes (8 canais)
class VolBar : public Screen {
public:
    struct Cell { juce::String name; std::function<float()> get; std::function<void(float)> set; std::function<float()> meter;
                  std::function<bool()> mute, solo; std::function<void(bool)> setMute, setSolo; float hi = 1.5f; };
    explicit VolBar(Host& h) : Screen(h) {
        for (int i = 0; i < 8; ++i) {
            auto& u = ui[i];
            addAndMakeVisible(u.slider); addAndMakeVisible(u.meter); addAndMakeVisible(u.m); addAndMakeVisible(u.s);
            u.slider.showHeader = false;
            u.m.fontSize = u.s.fontSize = 12.0f;
            u.m.onClick = [this, i] { if (cells[static_cast<size_t>(i)].setMute) cells[static_cast<size_t>(i)].setMute(!cells[static_cast<size_t>(i)].mute()); host.changed(); refresh(); };
            u.s.onClick = [this, i] { if (cells[static_cast<size_t>(i)].setSolo) cells[static_cast<size_t>(i)].setSolo(!cells[static_cast<size_t>(i)].solo()); host.changed(); refresh(); };
        }
    }
    int selected = -1;
    void setCells(std::vector<Cell> c) {
        cells = std::move(c);
        for (int i = 0; i < 8; ++i) {
            auto& u = ui[i];
            const bool has = i < static_cast<int>(cells.size());
            u.slider.setVisible(has); u.meter.setVisible(has);
            if (!has) { u.m.setVisible(false); u.s.setVisible(false); continue; }
            auto& cl = cells[static_cast<size_t>(i)];
            u.slider.setup(cl.name, 0.0f, cl.hi, 1.0f, cl.get, cl.set);
            u.slider.onChange = [this] { host.changed(); repaint(); };
            u.meter.level = cl.meter;
            u.m.setVisible(static_cast<bool>(cl.setMute)); u.s.setVisible(static_cast<bool>(cl.setSolo));
        }
        refresh();
    }
    void refresh() override {
        for (int i = 0; i < static_cast<int>(cells.size()) && i < 8; ++i) {
            auto& cl = cells[static_cast<size_t>(i)];
            ui[i].m.active = cl.mute && cl.mute(); ui[i].s.active = cl.solo && cl.solo();
            ui[i].m.tint = amber;
            ui[i].m.repaint(); ui[i].s.repaint(); ui[i].slider.repaint();
        }
        repaint();
    }
    void tick() override { for (auto& u : ui) if (u.meter.isVisible()) u.meter.tick(); }
    void paint(juce::Graphics& g) override {
        g.setColour(juce::Colour(0xff0c0d0f)); g.fillRoundedRectangle(getLocalBounds().toFloat(), 14.0f);
        for (int i = 0; i < static_cast<int>(cells.size()) && i < 8; ++i) {
            auto r = cellRect(i).toFloat();
            const bool sel = i == selected;
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1d2024), 0, r.getY(), juce::Colour(0xff121416), 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 10.0f);
            g.setColour(sel ? accent : juce::Colour(0xff2a2e33)); g.drawRoundedRectangle(r.reduced(0.5f), 10.0f, 1.0f);
            auto top = r.toNearestInt().reduced(10, 8).removeFromTop(18);
            const auto& cl = cells[static_cast<size_t>(i)];
            label(g, cl.name, top, raj(14.5f), sel ? accent : text);
            const float v = cl.get ? cl.get() : 0.0f;
            label(g, v <= 0.0001f ? u8("−∞") : dbText(20.0f * std::log10(v), 1), top, mono(11.0f), muted, juce::Justification::centredRight);
        }
    }
    void resized() override {
        for (int i = 0; i < 8; ++i) {
            auto r = cellRect(i).reduced(10, 8);
            r.removeFromTop(22);
            ui[i].slider.setBounds(r.removeFromTop(30));
            r.removeFromTop(6);
            auto bot = r.removeFromTop(24);
            ui[i].s.setBounds(bot.removeFromRight(28)); bot.removeFromRight(4);
            ui[i].m.setBounds(bot.removeFromRight(28)); bot.removeFromRight(8);
            ui[i].meter.setBounds(bot.withSizeKeepingCentre(bot.getWidth(), 6));
        }
    }
private:
    juce::Rectangle<int> cellRect(int i) const {
        auto r = getLocalBounds().reduced(8);
        const int w = (r.getWidth() - 7 * 8) / 8;
        return {r.getX() + i * (w + 8), r.getY(), w, r.getHeight()};
    }
    struct UI { Slider slider; Meter meter; Button m{"M"}, s{"S"}; };
    UI ui[8];
    std::vector<Cell> cells;
};

// ============================================================================ MODO HX (trigger no bumbo + microfone)
class HxScreen : public Screen {
public:
    explicit HxScreen(Host& h) : Screen(h) {
        kitImg = img(BinaryData::bateriahx_png, BinaryData::bateriahx_pngSize);
        for (int z = 0; z < nexus::kNumZones; ++z) {
            chips[z].setButtonText(zoneName(z)); chips[z].style = Button::Tab; chips[z].fontSize = 12.5f;
            chips[z].onClick = [this, z] { select(z); e.params.manualZone[z] = 850; };   // tocar no nome = ouvir a peça
            addAndMakeVisible(chips[z]);
        }
        for (auto* c : std::initializer_list<juce::Component*>{&sPrev, &sNext, &sens, &thr, &ret, &learn, &calib, &test, &micDet,
                                                             &rev, &room, &antiFb, &compOn, &micSel, &stereo, &bypass, &auxBtn}) addAndMakeVisible(c);
        sPrev.fontSize = sNext.fontSize = 20.0f;
        sPrev.onClick = [this] { auto& z = e.params.zone[sel]; z.sound = stepSound(e.soundBank(), z.sound.load(), -1); e.params.manualZone[sel] = 850; host.changed(); repaint(); };
        sNext.onClick = [this] { auto& z = e.params.zone[sel]; z.sound = stepSound(e.soundBank(), z.sound.load(), +1); e.params.manualZone[sel] = 850; host.changed(); repaint(); };
        sPick.style = Button::Flat; addAndMakeVisible(sPick);
        sPick.onClick = [this] { pickSound(&sPick); };
        swap.style = Button::Filled; swap.fontSize = 12.0f; addAndMakeVisible(swap);
        swap.onClick = [this] { pickSound(&swap); };
        tune.setup(u8("AFINAÇÃO"), -12, 12, 0, [this] { return e.params.zone[sel].pitchSemis.load(); }, [this](float v) { e.params.zone[sel].pitchSemis = v; },
                   [](float v) { return (v > 0.04f ? "+" : "") + juce::String(v, 1).replaceCharacter('.', ',') + " st"; });
        tune.center = true; tune.onChange = [this] { host.changed(); }; addAndMakeVisible(tune);
        scene.style = Button::Outline; scene.fontSize = 11.5f; addAndMakeVisible(scene);
        scene.onClick = [this] { showMixPresetMenu(e.params, &scene, [this] { host.changed(); refresh(); }); };
        sens.setup("SENSIBILIDADE", -12, 24, 0, [this] { return e.params.zone[sel].inputGainDb.load(); }, [this](float v) { e.params.zone[sel].inputGainDb = v; }, [](float v) { return dbText(v); });
        thr.setup("LIMIAR", -60, 0, -30, [this] { return e.params.zone[sel].thresholdDb.load(); }, [this](float v) { e.params.zone[sel].thresholdDb = v; }, [](float v) { return dbText(v, 0); });
        ret.setup("RETRIGGER", 10, 200, 70, [this] { return e.params.zone[sel].retriggerMs.load(); }, [this](float v) { e.params.zone[sel].retriggerMs = v; }, [](float v) { return juce::String(juce::roundToInt(v)) + " ms"; });
        xtalk.setup("CROSSTALK", 0, 0.8f, 0.25f, [this] { return e.params.trigXtalk.load(); }, [this](float v) { e.params.trigXtalk = v; },
                    [](float v) { return v < 0.01f ? juce::String(u8("desligado")) : juce::String(juce::roundToInt(v * 100)) + "%"; });
        addChildComponent(xtalk);
        for (auto* s : {&sens, &thr, &ret, &xtalk}) s->onChange = [this] { host.changed(); };
        learn.onClick = [this] { e.status.learnedZone = -1; e.params.learn = !e.params.learn.load(); learnTicks = 300; };
        calib.onClick = [this] { e.params.calibZone = e.params.calibZone.load() >= 0 ? -1 : sel; e.status.calibDone = -1; };
        test.style = Button::Outline; test.onClick = [this] { e.params.manualZone[sel] = 900; };
        micDet.get = [this] { return e.params.eadMicDetect.load(); }; micDet.set = [this](bool v) { e.params.eadMicDetect = v; }; micDet.onChange = [this] { host.changed(); repaint(); };
        rev.setup(u8("AMBIÊNCIA"), 0, 1, 0, [this] { return e.params.reverbWet.load(); }, [this](float v) { e.params.reverbWet = v; }, pct);
        room.setup("SALA", 0, 1, 0.5f, [this] { return e.params.reverbRoom.load(); }, [this](float v) { e.params.reverbRoom = v; }, pct);
        for (auto* s : {&rev, &room}) s->onChange = [this] { host.changed(); };
        antiFb.get = [this] { return e.params.antiFeedback.load(); }; antiFb.set = [this](bool v) { e.params.antiFeedback = v; }; antiFb.onChange = [this] { host.changed(); };
        compOn.get = [this] { return e.params.compOn.load(); }; compOn.set = [this](bool v) { e.params.compOn = v; }; compOn.onChange = [this] { host.changed(); };
        micSel.a = "COND"; micSel.b = "DIN"; micSel.get = [this] { return e.params.micType.load(); }; micSel.set = [this](int v) { e.params.micType = v; }; micSel.onChange = [this] { host.changed(); };
        stereo.get = [this] { return e.params.virtualStereo.load(); }; stereo.set = [this](bool v) { e.params.virtualStereo = v; }; stereo.onChange = [this] { host.changed(); };
        bypass.useAccent = false; bypass.onColour = amber;
        bypass.get = [this] { return e.params.bypass.load(); }; bypass.set = [this](bool v) { e.params.bypass = v; }; bypass.onChange = [this] { repaint(); };
        auxBtn.style = Button::Outline; auxBtn.fontSize = 12.0f;
        select(0);
    }
    std::function<void()> openSetupAudio;

    void mouseDown(const juce::MouseEvent& ev) override {
        // tocar na peça da imagem = ouvir (perto do centro sai forte, na borda sai fraco)
        auto kb = kitRect.toFloat();
        auto ir = juce::Rectangle<float>(kb.getX(), kb.getBottom() - 44 - 293, 520, 293);
        if (!kb.contains(ev.position)) return;
        static const float px[6] = {270, 155, 65, 205, 420, 120}, py[6] = {222, 190, 120, 95, 185, 35}, pr[6] = {82, 62, 58, 46, 70, 70};
        static const float ex[3] = {430, 360, 470}, ey[3] = {40, 95, 150}; static const int ez[3] = {5, 4, 4};   // prato da direita e tons da direita
        int best = -1; float bd = 1e9f, br = 1;
        for (int z = 0; z < nexus::kNumZones; ++z) { const float d = ev.position.getDistanceFrom({ir.getX() + px[z], ir.getY() + py[z]}); if (d < pr[z] * 1.15f && d / pr[z] < bd / br) { bd = d; best = z; br = pr[z]; } }
        for (int k = 0; k < 3; ++k) { const float d = ev.position.getDistanceFrom({ir.getX() + ex[k], ir.getY() + ey[k]}); if (d < 60.0f && d / 60.0f < bd / br) { bd = d; best = ez[k]; br = 60.0f; } }
        if (best < 0) return;
        select(best);
        e.params.manualZone[best] = juce::jlimit(150, 1000, juce::roundToInt(1000.0f - 700.0f * juce::jmin(1.0f, bd / br)));
    }
    void select(int z) {
        sel = z;
        placeSwap(); tune.repaint();
        for (int i = 0; i < nexus::kNumZones; ++i) chips[i].active = i == z;
        micDet.setVisible(z != 0);
        for (auto& c : chips) c.repaint();
        resized(); repaint();
    }
    void refresh() override {
        auxBtn.onClick = [this] { auxMenu(); };
        scene.setButtonText(u8("CENA: ") + mixPresetName(e.params) + u8(" ▾"));
        placeSwap(); repaint(); for (auto* c : getChildren()) c->repaint(); }
    void pickSound(juce::Component* from) {
        showSoundMenu(e.soundBank(), from, e.params.zone[sel].sound.load(), [this](int i) { e.params.zone[sel].sound = i; e.params.manualZone[sel] = 850; host.changed(); repaint(); });
    }
    // triggers extras (como as entradas 3 a 6 do EAD10): caixa, tom 1 e tom 2 em entradas próprias
    void auxMenu() {
        juce::PopupMenu m;
        m.addSectionHeader(u8("TRIGGERS EXTRAS (como no EAD10)"));
        const char* nm[3] = {"Trigger da caixa", "Trigger do tom 1", "Trigger do tom 2"};
        const int ti = e.params.eadTrigInput.load(), mi = e.params.eadMicInput.load(), m2 = e.params.eadMic2Input.load();
        for (int k = 0; k < 3; ++k) {
            juce::PopupMenu sub;
            const int cur = e.params.eadExtraIn[k].load();
            sub.addItem(1000 + k * 100, u8("Nenhum (som só pelo microfone)"), true, cur < 0);
            for (int in = 0; in < 8; ++in) {
                if (in == ti || in == mi || in == m2) continue;
                sub.addItem(1000 + k * 100 + in + 1, "Entrada " + juce::String(in + 1), true, cur == in);
            }
            m.addSubMenu(u8(nm[k]) + (cur >= 0 ? u8("  ·  entrada ") + juce::String(cur + 1) : juce::String()), sub);
        }
        m.addSeparator();
        m.addItem(1, u8("Configurar entradas no Setup…"));
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&auxBtn), [this](int r) {
            if (r == 1) { if (openSetupAudio) openSetupAudio(); return; }
            if (r < 1000) return;
            const int k = (r - 1000) / 100, in = (r - 1000) % 100 - 1;
            if (k >= 0 && k < 3) { e.params.eadExtraIn[k] = in; host.changed(); resized(); repaint(); }
        });
    }
    void placeSwap() {   // botão "trocar som" logo abaixo da peça escolhida na imagem
        auto kb = kitRect.toFloat();
        auto ir = juce::Rectangle<float>(kb.getX(), kb.getBottom() - 44 - 293, 520, 293);
        static const float px[6] = {270, 155, 65, 205, 420, 120}, py[6] = {222, 190, 120, 95, 185, 35}, pr[6] = {82, 62, 58, 46, 70, 70};
        const int z = juce::jlimit(0, nexus::kNumZones - 1, sel);
        auto b = juce::Rectangle<float>(124, 26).withCentre({ir.getX() + px[z], ir.getY() + py[z] + pr[z] * 0.55f});
        b = b.constrainedWithin(kb.reduced(6));
        swap.setBounds(b.toNearestInt());
    }
    void tick() override {
        bool any = false;
        for (int z = 0; z < nexus::kNumZones; ++z) {
            const unsigned hc = e.status.hitCount[z].load();
            if (hc != lastHit[z]) { lastHit[z] = hc; flash[z] = 1.0f; any = true; }
            else if (flash[z] > 0.02f) { flash[z] *= 0.82f; any = true; }
        }
        if (e.params.learn.load()) { if (--learnTicks <= 0) e.params.learn = false; }
        const int lz = e.status.learnedZone.exchange(-1);
        if (lz >= 0) select(lz);
        learn.setButtonText(e.params.learn.load() ? u8("TOQUE…") : "APRENDER");
        const int cz = e.params.calibZone.load();
        calib.setButtonText(cz >= 0 ? "TOQUE " + juce::String(e.status.calibCount.load()) + "/8" : (e.status.calibDone.load() == sel ? u8("✓ CALIBRADO") : "CALIBRAR"));
        const float gr = e.status.gainReductionDb.load();
        if (any || std::abs(gr - lastGr) > 0.1f) { lastGr = gr; repaint(); }
        const float tl = e.status.inputLevel[juce::jlimit(0, nexus::kMaxInputs - 1, e.params.eadTrigInput.load())].load();
        const float ml = e.status.inputLevel[juce::jlimit(0, nexus::kMaxInputs - 1, e.params.eadMicInput.load())].load();
        if (std::abs(tl - lastT) > 0.002f || std::abs(ml - lastM) > 0.002f) { lastT = tl; lastM = ml; repaint(inRect); }
    }

    void paint(juce::Graphics& g) override {
        auto& bank = e.soundBank();
        // --- bateria
        auto kb = kitRect.toFloat();
        g.setColour(juce::Colour(0xff060709)); g.fillRoundedRectangle(kb, 12.0f);
        g.setGradientFill(juce::ColourGradient(glow(0.2f), kb.getCentreX(), kb.getY() + kb.getHeight() * 0.62f, juce::Colours::transparentBlack, kb.getCentreX() + 300, kb.getY() + kb.getHeight() * 0.62f, true));
        g.fillRoundedRectangle(kb, 12.0f);
        auto ir = juce::Rectangle<float>(kb.getX(), kb.getBottom() - 44 - 293, 520, 293);
        // cone de captação do microfone
        { juce::Path cone; const float ax = ir.getX() + 262, ay = ir.getY() + 51;
          cone.startNewSubPath(ax, ay); cone.lineTo(ax + 112, ay + 210); cone.lineTo(ax - 112, ay + 210); cone.closeSubPath();
          g.setGradientFill(juce::ColourGradient(glow(0.22f), ax, ay, juce::Colours::transparentBlack, ax, ay + 200, false)); g.fillPath(cone); }
        g.drawImage(kitImg, ir, juce::RectanglePlacement::centred);
        // brilho das peças nas batidas
        static const float px[6] = {270, 155, 65, 205, 420, 120}, py[6] = {222, 190, 120, 95, 185, 35}, pr[6] = {82, 62, 58, 46, 70, 70};
        for (int z = 0; z < nexus::kNumZones; ++z) {
            const float f = flash[z] + (z == sel ? 0.35f : 0.0f);
            if (f < 0.03f) continue;
            auto c = juce::Rectangle<float>(pr[z] * 2, pr[z] * 2).withCentre({ir.getX() + px[z], ir.getY() + py[z]});
            g.setColour(accent.withAlpha(juce::jmin(1.0f, f) * 0.9f)); g.drawEllipse(c, z == sel ? 3.0f : 2.0f);
            g.setColour(accent.withAlpha(juce::jmin(1.0f, f) * 0.18f)); g.fillEllipse(c);
        }
        // trigger no aro do bumbo + microfone acima
        { auto t = juce::Rectangle<float>(258, 218 - 87 + 0, 30, 18).translated(ir.getX(), ir.getY() + 0);
          t.setY(ir.getY() + 131); g.setColour(accent.withAlpha(0.6f)); g.fillRoundedRectangle(t.expanded(3), 6);
          g.setGradientFill(juce::ColourGradient(juce::Colour(0xff34383e), 0, t.getY(), juce::Colour(0xff121417), 0, t.getBottom(), false)); g.fillRoundedRectangle(t, 5);
          led(g, {t.getRight() - 7, t.getCentreY()}, 6, accent, true);
          tag(g, "TRIGGER", {t.getRight() + 6, t.getY() - 4}); }
        { const float mx = ir.getX() + 262, my = ir.getY() + 5;
          juce::Path boom; boom.startNewSubPath(mx, my + 3); boom.lineTo(mx + 138, my - 92);
          g.setColour(juce::Colour(0xffb0b5bb)); g.strokePath(boom, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
          auto m = juce::Rectangle<float>(20, 46).withCentre({mx, my + 23});
          g.setGradientFill(juce::ColourGradient(juce::Colour(0xff5f646b), m.getX(), 0, juce::Colour(0xffe3e6ea), m.getCentreX(), 0, true)); g.fillRoundedRectangle(m, 8);
          g.setColour(juce::Colour(0xff2a2d31)); for (float y = m.getBottom() - 16; y < m.getBottom() - 2; y += 3) g.fillRect(m.getX() + 3, y, m.getWidth() - 6, 1.5f);
          tag(g, "MIC", {mx + 20, my + 4}); }
        // etiqueta de força
        const unsigned v = static_cast<unsigned>(juce::roundToInt(e.status.lastVelocity[0].load() * 127.0f));
        { auto t = juce::Rectangle<float>(kb.getX() + 10, kb.getY() + 10, 200, 22);
          g.setColour(accent); g.fillRoundedRectangle(t, 6); label(g, u8("BUMBO · TRIGGER · VEL ") + juce::String(v), t.toNearestInt(), mono(11.5f), juce::Colour(0xff0a0a0a), juce::Justification::centred); }
        label(g, u8("VISÃO DO BATERISTA"), kitRect.withTrimmedTop(12).withHeight(14).withTrimmedRight(12), raj(11.5f, 1), dim, juce::Justification::centredRight);
        label(g, u8("Trigger preso no aro do bumbo · Mic a ~1 m acima do kit, entre os tons, apontado para a caixa"),
              kitRect.withTrimmedLeft(12).withTrimmedBottom(10).removeFromBottom(16), body(11.5f), muted);

        // --- som da peça
        box(g, soundRect.toFloat());
        auto sr = soundRect.reduced(14, 10); sr.removeFromTop(36);
        auto line = sr.removeFromTop(34);
        auto nameR = line.reduced(42, 0).withTrimmedRight(70);
        const int xk = sel == 1 ? 0 : (sel == 3 ? 1 : (sel == 4 ? 2 : -1));
        const int xin = xk >= 0 ? e.params.eadExtraIn[xk].load() : -1;
        const juce::String origin = sel == 0 ? u8("Som do bumbo · vem do trigger")
                                  : xin >= 0 ? u8("Som da peça · trigger extra na entrada ") + juce::String(xin + 1)
                                  : e.params.eadMicDetect.load() ? u8("Som da peça · reconhecida pelo microfone (teste)")
                                  : u8("Sem trigger: a peça soa só pelo microfone (+ AUX para ligar um trigger)");
        label(g, origin, nameR.removeFromTop(14), body(11.0f), dim);
        label(g, soundName(bank, e.params.zone[sel].sound.load()), nameR, body(14.5f, true), text);
        { auto bdg = juce::Rectangle<int>(line.getRight() - 42 - 66, line.getY() + 8, 62, 18).toFloat();
          const bool trg = sel == 0 || xin >= 0; const auto c = trg ? accent : mic; g.setColour(c); g.drawRoundedRectangle(bdg, 5, 1); label(g, trg ? "TRIGGER" : "MIC", bdg.toNearestInt(), mono(10.5f), c, juce::Justification::centred); }

        // --- detecção
        box(g, detRect.toFloat());
        auto dr = detRect.reduced(16, 12);
        label(g, sel == 0 ? u8("⌖ TRIGGER (BUMBO)") : u8("⌖ DETECÇÃO (") + zoneName(sel) + ")", dr.removeFromTop(20), raj(15.0f), text);
        if (sel != 0) label(g, u8("PELO MIC (TESTE)"), micDet.getBounds().translated(-112, 0).withWidth(106), raj(11.5f), e.params.eadMicDetect.load() ? amber : dim, juce::Justification::centredRight);
        else { led(g, {static_cast<float>(detRect.getRight()) - 96, static_cast<float>(detRect.getY()) + 22}, 9, accent, true);
               label(g, "Entrada " + juce::String(e.params.eadTrigInput.load() + 1), {detRect.getRight() - 84, detRect.getY() + 14, 70, 16}, body(12.0f), muted); }

        // --- EQ / COMP / FX
        box(g, eqRect.toFloat());
        label(g, "EQ", eqRect.reduced(12, 8).removeFromTop(16), raj(14.0f), text);
        drawEqCurve(g, eqRect.reduced(12, 8).withTrimmedTop(20).toFloat());
        box(g, compRect.toFloat());
        { auto cr = compRect.reduced(12, 8); auto t = cr.removeFromTop(18);
          label(g, "COMP", t, raj(14.0f), text);
          const float gr = e.status.gainReductionDb.load();
          label(g, dbText(-std::abs(gr)), t.withTrimmedRight(52), mono(11.0f), muted, juce::Justification::centredRight);
          cr.removeFromTop(8); auto bars = cr.removeFromTop(14);
          const int on = juce::jlimit(0, 12, juce::roundToInt(std::abs(gr) / 1.0f));
          const float w = (static_cast<float>(bars.getWidth()) - 33.0f) / 12.0f;
          for (int i = 0; i < 12; ++i) { g.setColour(i < on ? accent : juce::Colour(0xff24272b)); g.fillRoundedRectangle(static_cast<float>(bars.getX()) + static_cast<float>(i) * (w + 3.0f), static_cast<float>(bars.getY()), w, 14.0f, 2.0f); } }
        box(g, fxRect.toFloat());
        { auto fr = fxRect.reduced(12, 8);
          label(g, "FX", fr.removeFromTop(18), raj(14.0f), text);
          label(g, "ANTI-RETORNO", antiFb.getBounds().withX(fxRect.getX() + 12).withWidth(110), raj(12.0f, 1), muted); }

        // --- entradas
        box(g, inRect.toFloat());
        { auto r = inRect.reduced(16, 10);
          const int w = r.getWidth() / 3;
          const int ti = e.params.eadTrigInput.load(), mi = e.params.eadMicInput.load(), m2 = e.params.eadMic2Input.load();
          auto col = [&](juce::Rectangle<int> c, const juce::String& n, const juce::String& role, float lvl, juce::Colour cc) {
              auto t = c.removeFromTop(16); label(g, n, t, mono(11.5f), cc); label(g, role, t, body(11.5f), dim, juce::Justification::centredRight);
              c.removeFromTop(6); wellBar(g, c.removeFromTop(10).toFloat(), lvl, cc);
          };
          col(r.removeFromLeft(w - 12), u8("TRIG · ENTRADA ") + juce::String(ti + 1), "Bumbo", levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, ti)].load()), accent); r.removeFromLeft(12);
          col(r.removeFromLeft(w - 12), u8("MIC · ENTRADA ") + juce::String(mi + 1), u8("Som acústico"), levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, mi)].load()), mic); r.removeFromLeft(12);
          if (m2 >= 0) col(r, u8("MIC 2 · ENTRADA ") + juce::String(m2 + 1), u8("Estéreo real"), levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, m2)].load()), mic);
          else {
              juce::String ex; const char* sh[3] = {"caixa", "tom 1", "tom 2"};
              for (int k = 0; k < 3; ++k) if (e.params.eadExtraIn[k].load() >= 0) ex += (ex.isEmpty() ? "" : ", ") + juce::String("IN") + juce::String(e.params.eadExtraIn[k].load() + 1) + " " + sh[k];
              col(r, ex.isEmpty() ? juce::String("AUX") : u8("TRIGGERS EXTRAS"), ex.isEmpty() ? juce::String("Desativados") : ex, 0.0f, ex.isEmpty() ? faint : accent);
          } }
        box(g, swRect.toFloat());
        label(g, "MIC", micSel.getBounds().translated(-40, 0).withWidth(34), raj(12.5f), juce::Colour(0xffc9ced4));
        label(g, u8("ESTÉREO"), stereo.getBounds().translated(-64, 0).withWidth(58), raj(12.5f), juce::Colour(0xffc9ced4));
        const bool bp = e.params.bypass.load();
        label(g, "BYPASS", bypass.getBounds().translated(-58, 0).withWidth(54), raj(12.5f), bp ? amber : juce::Colour(0xffc9ced4));
        label(g, bp ? u8("SÓ ACÚSTICO") : "OFF", bypass.getBounds().translated(52, 0).withWidth(90), mono(10.5f), bp ? amber : dim);
    }

    void resized() override {
        auto r = getLocalBounds();
        auto row = r.removeFromTop(414); r.removeFromTop(10);
        kitRect = row.removeFromLeft(520); row.removeFromLeft(10);
        auto right = row.removeFromRight(210); row.removeFromRight(10);
        soundRect = row.removeFromTop(140); row.removeFromTop(10); detRect = row;
        eqRect = right.removeFromTop(76); right.removeFromTop(10);
        compRect = right.removeFromTop(66); right.removeFromTop(10); fxRect = right;
        swRect = r.removeFromRight(340); r.removeFromRight(10); inRect = r;

        { auto s = soundRect.reduced(14, 10);
          auto chipsR = s.removeFromTop(28); const int w = (chipsR.getWidth() - 5 * 4) / 6;
          for (int i = 0; i < 6; ++i) chips[i].setBounds(chipsR.getX() + i * (w + 4), chipsR.getY(), w, 28);
          s.removeFromTop(8); auto line = s.removeFromTop(34);
          sPrev.setBounds(line.removeFromLeft(32).withSizeKeepingCentre(32, 32)); sNext.setBounds(line.removeFromRight(32).withSizeKeepingCentre(32, 32));
          sPick.setBounds(sPrev.getRight() + 4, soundRect.getY() + 26, sNext.getX() - sPrev.getRight() - 8, 40);
          tune.setBounds(s.getX() + 4, soundRect.getY() + 84, s.getWidth() - 8, 44); }
        placeSwap();
        { auto d = detRect.reduced(16, 12); auto t = d.removeFromTop(22);
          micDet.setBounds(t.removeFromRight(44).withSizeKeepingCentre(44, 22));
          d.removeFromTop(8);
          for (auto* s : {&sens, &thr}) { s->setBounds(d.removeFromTop(46)); d.removeFromTop(8); }
          {   // peça com trigger: RETRIGGER e CROSSTALK lado a lado (como no EAD10)
              auto row = d.removeFromTop(46); d.removeFromTop(8);
              const bool trg = hasTrigger(sel);
              xtalk.setVisible(trg);
              if (trg) { ret.setBounds(row.removeFromLeft(row.getWidth() / 2 - 8)); row.removeFromLeft(16); xtalk.setBounds(row); }
              else ret.setBounds(row);
          }
          auto b = d.removeFromBottom(42); const int w = (b.getWidth() - 16) / 3;
          learn.setBounds(b.removeFromLeft(w)); b.removeFromLeft(8); calib.setBounds(b.removeFromLeft(w)); b.removeFromLeft(8); test.setBounds(b); }
        { auto c = compRect.reduced(12, 8); compOn.setBounds(c.removeFromTop(20).removeFromRight(40)); }
        scene.setBounds(fxRect.getRight() - 12 - 148, fxRect.getY() + 6, 148, 24);
        { auto f = fxRect.reduced(12, 8); f.removeFromTop(26);
          rev.setBounds(f.removeFromTop(46)); f.removeFromTop(10); room.setBounds(f.removeFromTop(46)); f.removeFromTop(14);
          antiFb.setBounds(f.removeFromTop(24).removeFromRight(44)); }
        { auto s = swRect.reduced(14, 5); auto r1 = s.removeFromTop(26); s.removeFromTop(4); auto r2 = s.removeFromTop(26);
          r1.removeFromLeft(40); micSel.setBounds(r1.removeFromLeft(104).withSizeKeepingCentre(104, 24));
          stereo.setBounds(r1.removeFromRight(44).withSizeKeepingCentre(44, 24));
          r2.removeFromLeft(62); bypass.setBounds(r2.removeFromLeft(44).withSizeKeepingCentre(44, 24));
          auxBtn.setBounds(r2.removeFromRight(70).withSizeKeepingCentre(70, 24)); }
    }

private:
    void tag(juce::Graphics& g, const juce::String& t, juce::Point<float> p) {
        auto r = juce::Rectangle<float>(p.x, p.y, static_cast<float>(raj(13.0f).getStringWidth(t)) + 18, 24);
        g.setColour(juce::Colours::black.withAlpha(0.78f)); g.fillRoundedRectangle(r, 6);
        g.setColour(accent); g.drawRoundedRectangle(r, 6, 1);
        label(g, t, r.toNearestInt(), raj(13.0f), accent, juce::Justification::centred);
    }
    void drawEqCurve(juce::Graphics& g, juce::Rectangle<float> r) {
        nexus::Biquad lo, mid, hi; const double fs = 48000.0;
        lo.setLowShelf(fs, 120.0, e.params.eqLowDb.load()); mid.setPeaking(fs, 1200.0, 0.9, e.params.eqMidDb.load()); hi.setHighShelf(fs, 7000.0, e.params.eqHighDb.load());
        juce::Path p;
        for (int i = 0; i < 80; ++i) {
            const double t = i / 79.0, f = 20.0 * std::pow(1000.0, t);
            const double db = lo.magnitudeDb(fs, f) + mid.magnitudeDb(fs, f) + hi.magnitudeDb(fs, f);
            const float y = r.getCentreY() - static_cast<float>(juce::jlimit(-14.0, 14.0, db)) / 14.0f * r.getHeight() * 0.5f;
            const float x = r.getX() + static_cast<float>(t) * r.getWidth();
            if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
        }
        g.setColour(accent); g.strokePath(p, juce::PathStrokeType(2.0f));
    }

    juce::Image kitImg;
    int sel = 0, learnTicks = 0;
    unsigned lastHit[nexus::kNumZones] = {};
    float flash[nexus::kNumZones] = {}, lastGr = 0, lastT = 0, lastM = 0;
    juce::Rectangle<int> kitRect, soundRect, detRect, eqRect, compRect, fxRect, inRect, swRect;
    Button sPick{"", Button::Flat}, swap{u8("♪ TROCAR SOM ▾")}, scene{u8("CENA ▾")};
    Slider tune;
    Button chips[nexus::kNumZones], sPrev{u8("‹")}, sNext{u8("›")}, learn{"APRENDER"}, calib{"CALIBRAR"}, test{u8("▶ TESTAR")}, auxBtn{"+ AUX"};
    Slider sens, thr, ret, rev, room, xtalk;
    bool hasTrigger(int z) const {
        if (z == 0) return e.params.eadKickTrigger.load();
        for (int k = 0; k < 3; ++k) if (z == (k == 0 ? 1 : k + 2) && e.params.eadExtraIn[k].load() >= 0) return true;
        return false;
    }
    Toggle micDet, antiFb, compOn, stereo, bypass;
    Selector micSel;
};

// ============================================================================ MÓDULO (bateria eletrônica, 16 canais)
class ModScreen : public Screen {
public:
    explicit ModScreen(Host& h) : Screen(h) {
        kitImg = img(BinaryData::bateriamodulo_jpg, BinaryData::bateriamodulo_jpgSize);
        for (auto* c : std::initializer_list<juce::Component*>{&ohSel, &viewSel, &inPrev, &inNext, &sens, &thr, &sPrev, &sNext, &test, &list}) addAndMakeVisible(c);
        ohSel.a = "PADS"; ohSel.b = "OVERHEAD";
        ohSel.get = [this] { return e.params.ohEnabled.load() ? 1 : 0; }; ohSel.set = [this](int v) { e.params.ohEnabled = v == 1; };
        ohSel.onChange = [this] { host.changed(); if (onLayoutChanged) onLayoutChanged(); placeSwap(); repaint(); };
        viewSel.a = "KIT"; viewSel.b = "CANAIS";
        viewSel.get = [this] { return canais ? 1 : 0; }; viewSel.set = [this](int v) { canais = v == 1; };
        viewSel.onChange = [this] { updateVisibility(); repaint(); };
        inPrev.fontSize = inNext.fontSize = sPrev.fontSize = sNext.fontSize = 20.0f;
        inPrev.onClick = [this] { stepInput(-1); };
        inNext.onClick = [this] { stepInput(+1); };
        inPick.style = Button::Flat; inPick.fontSize = 13.5f; addAndMakeVisible(inPick);
        inPick.onClick = [this] { inputMenu(); };
        sens.setup("SENSIBILIDADE", -12, 24, 0, [this] { return e.params.pad[sel].inputGainDb.load(); }, [this](float v) { e.params.pad[sel].inputGainDb = v; }, [](float v) { return dbText(v); });
        thr.setup("LIMIAR", -60, 0, -36, [this] { return e.params.pad[sel].thresholdDb.load(); }, [this](float v) { e.params.pad[sel].thresholdDb = v; }, [](float v) { return dbText(v, 0); });
        xtalkM.setup("CROSSTALK", 0, 1, 0.3f, [this] { return e.params.bleedReject.load(); }, [this](float v) { e.params.bleedReject = v; },
                     [](float v) { return v < 0.01f ? juce::String(u8("desligado")) : juce::String(juce::roundToInt(v * 100)) + "%"; });
        xtalkM.onChange = [this] { host.changed(); };
        addAndMakeVisible(xtalkM);
        for (auto* s : {&sens, &thr}) s->onChange = [this] { host.changed(); repaint(); };
        sPrev.onClick = [this] { auto& p = e.params.pad[sel]; p.sound = stepSound(e.soundBank(), p.sound.load(), -1); e.params.manualHit[sel] = 850; host.changed(); repaint(); };
        sNext.onClick = [this] { auto& p = e.params.pad[sel]; p.sound = stepSound(e.soundBank(), p.sound.load(), +1); e.params.manualHit[sel] = 850; host.changed(); repaint(); };
        sPick.style = Button::Flat; addAndMakeVisible(sPick);
        sPick.onClick = [this] { pickSound(&sPick); };
        swap.style = Button::Filled; swap.fontSize = 12.0f; addAndMakeVisible(swap);
        swap.onClick = [this] { pickSound(&swap); };
        tune.setup(u8("AFINAÇÃO"), -12, 12, 0, [this] { return e.params.pad[sel].pitchSemis.load(); }, [this](float v) { e.params.pad[sel].pitchSemis = v; },
                   [](float v) { return (v > 0.04f ? "+" : "") + juce::String(v, 1).replaceCharacter('.', ',') + " st"; });
        tune.center = true; tune.onChange = [this] { host.changed(); }; addAndMakeVisible(tune);
        test.style = Button::Outline; test.onClick = [this] { e.params.manualHit[sel] = 900; };
        list.onPick = [this](int i) { select(i); canais = false; updateVisibility(); };
        list.owner = this;
        updateVisibility();
    }
    std::function<void()> onLayoutChanged;
    std::function<void()> openSetupAudio;
    int sel = 1;

    void select(int i) { sel = juce::jlimit(0, nexus::kNumPads - 1, i); learnPad = -1; updateVisibility(); updateInText(); tune.repaint(); repaint(); }
    bool isOh(int p) const { return e.params.ohEnabled.load() && p >= 7; }
    void refresh() override { repaint(); list.repaint(); }
    void tick() override {
        if (learnPad >= 0) {   // DETECTAR: a entrada que mais sobe quando o baterista toca a peça
            const int nIn = numIns();
            int best = -1; float bv = 0.0f, second = 0.0f;
            float now[nexus::kMaxInputs] = {};
            for (int c = 0; c < nIn; ++c) {
                now[c] = e.status.inputHold[c].exchange(0.0f);
                const float v = now[c] - 3.0f * base[c];
                if (v > bv) { second = bv; bv = v; best = c; } else if (v > second) second = v;
            }
            if (best >= 0 && now[best] > 0.05f && bv > 0.0f && bv > second * 1.6f) {
                e.params.pad[learnPad].inputChannel = best;
                learnMsg = padName(learnPad) + u8(" agora está na entrada ") + juce::String(best + 1) + u8(" ✓");
                learnPad = -1; learnMsgT = 120; host.changed(); repaint();
            } else if (--learnT <= 0) { learnPad = -1; learnMsg = u8("Nenhuma batida detectada: confira o cabo e o ganho da interface"); learnMsgT = 150; repaint(); }
            else for (int c = 0; c < nIn; ++c) base[c] = base[c] * 0.9f + juce::jmin(now[c], 0.05f) * 0.1f;
        }
        if (learnMsgT > 0 && --learnMsgT == 0) { learnMsg = {}; repaint(sideRect); }
        updateInText();
        bool any = false;
        for (int p = 0; p < nexus::kNumPads; ++p) {
            const unsigned hc = e.status.hitCount[p].load();
            if (hc != lastHit[p]) { lastHit[p] = hc; flash[p] = 1.0f; any = true; }
            else if (flash[p] > 0.02f) { flash[p] *= 0.82f; any = true; }
        }
        if (any) { repaint(); if (canais) list.repaint(); }
        else repaint(sideRect);
    }

    void paint(juce::Graphics& g) override {
        auto top = getLocalBounds().removeFromTop(34);
        label(g, u8("BATERIA ELETRÔNICA"), top.withWidth(200), raj(18.0f), text);
        label(g, e.params.ohEnabled.load() ? u8("Tambores: trigger 1–7 · chimbal e pratos: overheads")
                                           : u8("16 canais · toque numa peça para trocar o som dela"),
              top.withTrimmedLeft(206).withWidth(420), body(12.5f), dim);
        label(g, "CHIMBAL E PRATOS", ohSel.getBounds().translated(-128, 0).withWidth(122), mono(11.0f), dim, juce::Justification::centredRight);
        if (canais) return;
        // --- kit
        auto kr = kitRect.toFloat();
        g.setColour(juce::Colours::black); g.fillRoundedRectangle(kr, 12.0f);
        g.drawImage(kitImg, kr.withHeight(kr.getWidth() * 941.0f / 1671.0f), juce::RectanglePlacement::fillDestination);
        for (int p = 0; p < nexus::kNumPads; ++p) {
            auto c = spot(p); const bool s = p == sel, oh = isOh(p);
            const float f = flash[p];
            const auto col = oh ? mic : accent;
            const float d = s ? kSpot[p][2] + 22.0f : (oh ? 16.0f : 18.0f);
            auto rr = juce::Rectangle<float>(d, d).withCentre(c);
            if (f > 0.03f) { g.setColour(col.withAlpha(0.35f * f)); g.fillEllipse(rr.expanded(10 * f)); }
            g.setColour(s ? col.withAlpha(0.16f) : (oh ? col.withAlpha(0.18f) : col.withAlpha(0.35f))); g.fillEllipse(rr);
            g.setColour(col);
            if (oh) { juce::Path pth; pth.addEllipse(rr); juce::Path dash; const float dl[2] = {4.0f, 3.0f};
                      juce::PathStrokeType(s ? 3.0f : 1.5f).createDashedStroke(dash, pth, dl, 2); g.fillPath(dash); }
            else g.drawEllipse(rr, s ? 3.0f : 2.0f);
            const juce::String t = s ? juce::String(padName(p)) + (oh ? u8(" · OVERHEAD") : u8(" · CH ") + juce::String(p + 1)) : (oh ? juce::String("OH") : juce::String(p + 1));
            const auto f13 = raj(12.5f);
            auto tr = juce::Rectangle<float>(static_cast<float>(f13.getStringWidth(t)) + 16, 20).withCentre({c.x, c.y - d / 2 - 14});
            g.setColour(s ? col : juce::Colours::black.withAlpha(0.72f)); g.fillRoundedRectangle(tr, 6);
            g.setColour(col.withAlpha(0.7f)); g.drawRoundedRectangle(tr, 6, 1);
            label(g, t, tr.toNearestInt(), f13, s ? juce::Colour(0xff0a0a0a) : (oh ? mic : text), juce::Justification::centred);
        }
        // --- painel da peça
        box(g, sideRect.toFloat());
        auto r = sideRect.reduced(16, 14);
        auto head = r.removeFromTop(26);
        const bool oh = isOh(sel);
        const juce::String ch = oh ? "OVERHEAD" : "CH " + juce::String(sel + 1);
        auto bd = head.removeFromLeft(static_cast<int>(mono(11.5f).getStringWidth(ch)) + 16).withSizeKeepingCentre(static_cast<int>(mono(11.5f).getStringWidth(ch)) + 16, 20);
        g.setColour((oh ? mic : accent).withAlpha(0.18f)); g.fillRoundedRectangle(bd.toFloat(), 4); label(g, ch, bd, mono(11.5f), oh ? mic : accent, juce::Justification::centred);
        label(g, padName(sel), head.withTrimmedLeft(10), raj(20.0f), text);
        led(g, {static_cast<float>(head.getRight()) - 6, static_cast<float>(head.getCentreY())}, 10, oh ? mic : accent, flash[sel] > 0.1f);
        r.removeFromTop(10);
        if (oh) {
            auto n = r.removeFromTop(110).toFloat();
            g.setColour(mic.withAlpha(0.08f)); g.fillRoundedRectangle(n, 10); g.setColour(mic.withAlpha(0.5f)); g.drawRoundedRectangle(n, 10, 1);
            g.setColour(juce::Colour(0xffc9e9e6)); g.setFont(body(13.0f));
            g.drawFittedText(u8("Pelos overheads: esta peça não usa pad. O som real vem dos microfones OVER E/D (entradas ")
                             + juce::String(e.params.ohInputL.load() + 1) + " e " + juce::String(e.params.ohInputR.load() + 1)
                             + u8("), então chimbal aberto, fechado e meio-aberto soam naturais."), n.reduced(12).toNearestInt(), juce::Justification::topLeft, 6);
            return;
        }
        r.removeFromTop(40);
        r.removeFromTop(8);
        { auto m = r.removeFromTop(10).toFloat();
          if (learnMsg.isNotEmpty() || e.params.pad[sel].inputChannel.load() >= numIns()) {   // no lugar do medidor: aviso ou resultado do DETECTAR
              const bool warn = learnMsg.isEmpty();
              label(g, warn ? u8("A entrada ") + juce::String(e.params.pad[sel].inputChannel.load() + 1) + u8(" não existe: sua interface tem ") + juce::String(numIns()) + u8(" entradas ativas")
                            : learnMsg, m.toNearestInt().expanded(0, 4), body(11.5f, true), warn ? amber : accent, juce::Justification::centred);
          } else {
              const int ic = juce::jlimit(0, nexus::kMaxInputs - 1, e.params.pad[sel].inputChannel.load());
              wellBar(g, m, levelToFrac(e.status.inputLevel[ic].load()), accent);
              const float tf = juce::jlimit(0.0f, 1.0f, (e.params.pad[sel].thresholdDb.load() + 60.0f) / 60.0f);
              g.setColour(juce::Colours::white); g.fillRect(m.getX() + tf * m.getWidth() - 1, m.getY() - 3, 2.0f, 16.0f);
          } }
        r.removeFromTop(118);
        label(g, "SOM", r.removeFromTop(20), raj(13.5f), text);
        auto sr = r.removeFromTop(48);
        label(g, soundName(e.soundBank(), e.params.pad[sel].sound.load()), sr.reduced(44, 0).withTrimmedTop(4).withHeight(20), body(14.0f, true), accent, juce::Justification::centred);
        drawWave(g, sr.reduced(44, 0).withTrimmedTop(26).toFloat(), e.soundBank(), e.params.pad[sel].sound.load());
    }

    void resized() override {
        auto r = getLocalBounds();
        auto top = r.removeFromTop(34); r.removeFromTop(10);
        viewSel.setBounds(top.removeFromRight(150).withSizeKeepingCentre(150, 26)); top.removeFromRight(14);
        ohSel.setBounds(top.removeFromRight(170).withSizeKeepingCentre(170, 26));
        kitRect = r.withWidth(784).withHeight(juce::jmin(r.getHeight(), 441));
        sideRect = r.withTrimmedLeft(794);
        list.setBounds(r);
        auto s = sideRect.reduced(16, 14); s.removeFromTop(36);
        auto inl = s.removeFromTop(40); inPrev.setBounds(inl.removeFromLeft(40)); inNext.setBounds(inl.removeFromRight(40)); inPick.setBounds(inl.reduced(6, 0));
        s.removeFromTop(18 + 10);
        sens.setBounds(s.removeFromTop(46)); s.removeFromTop(8);
        { auto row = s.removeFromTop(46); thr.setBounds(row.removeFromLeft(row.getWidth() / 2 - 8)); row.removeFromLeft(16); xtalkM.setBounds(row); }   // CROSSTALK vale para todas as peças
        s.removeFromTop(16);
        s.removeFromTop(20); auto sr = s.removeFromTop(48);
        sPrev.setBounds(sr.removeFromLeft(36).withSizeKeepingCentre(36, 36)); sNext.setBounds(sr.removeFromRight(36).withSizeKeepingCentre(36, 36));
        sPick.setBounds(sPrev.getRight() + 4, sr.getY() - 26, sNext.getX() - sPrev.getRight() - 8, sr.getHeight() + 26);
        s.removeFromTop(12); test.setBounds(s.removeFromTop(44));
        s.removeFromTop(10); tune.setBounds(s.removeFromTop(46));
        placeSwap();
    }
    void pickSound(juce::Component* from) {
        showSoundMenu(e.soundBank(), from, e.params.pad[sel].sound.load(), [this](int i) { e.params.pad[sel].sound = i; e.params.manualHit[sel] = 850; host.changed(); repaint(); });
    }
    void placeSwap() {   // botão "trocar som" logo abaixo da peça escolhida na imagem
        if (canais || isOh(sel)) { swap.setVisible(false); return; }
        swap.setVisible(true);
        const auto c = spot(sel);
        const float d = kSpot[sel][2] + 22.0f;
        auto b = juce::Rectangle<float>(124, 26).withCentre({c.x, c.y + d / 2 + 18});
        swap.setBounds(b.constrainedWithin(kitRect.toFloat().reduced(6)).toNearestInt());
    }
    void mouseDown(const juce::MouseEvent& ev) override {
        if (canais || !kitRect.contains(ev.getPosition())) return;
        int best = -1; float bd = 1e9f;
        for (int p = 0; p < nexus::kNumPads; ++p) { const float d = spot(p).getDistanceFrom(ev.position); if (d < bd) { bd = d; best = p; } }
        if (best >= 0 && bd < 70.0f) {
            select(best);
            // toque na peça = ouve o som dela (perto do centro sai forte, na borda sai fraco)
            if (!isOh(best)) e.params.manualHit[best] = juce::jlimit(150, 1000, juce::roundToInt(1000.0f - bd * 11.0f));
        }
    }

    // lista de canais
    struct ChannelList : public juce::Component {
        ModScreen* owner = nullptr;
        std::function<void(int)> onPick;
        void paint(juce::Graphics& g) override {
            auto& e = owner->e;
            for (int i = 0; i < nexus::kNumPads; ++i) {
                auto r = rowRect(i);
                const bool oh = owner->isOh(i), s = i == owner->sel;
                g.setColour(juce::Colour(0xff0d0f11)); g.fillRoundedRectangle(r.toFloat(), 9);
                g.setColour(s ? accent : (oh ? mic.withAlpha(0.45f) : juce::Colour(0xff22262a))); g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 9, 1);
                auto c = r.reduced(10, 0);
                auto b = c.removeFromLeft(48).withSizeKeepingCentre(48, 20);
                g.setColour((oh ? mic : accent).withAlpha(0.18f)); g.fillRoundedRectangle(b.toFloat(), 4);
                label(g, oh ? "OH" : "CH " + juce::String(i + 1), b, mono(11.0f), oh ? mic : accent, juce::Justification::centred);
                c.removeFromLeft(10);
                label(g, padName(i), c.removeFromLeft(100), raj(14.5f), text);
                label(g, oh ? juce::String("OVER") : "IN " + juce::String(e.params.pad[i].inputChannel.load() + 1), c.removeFromLeft(50), mono(11.0f), dim);
                const int ic = juce::jlimit(0, nexus::kMaxInputs - 1, e.params.pad[i].inputChannel.load());
                wellBar(g, c.removeFromLeft(70).withSizeKeepingCentre(70, 8).toFloat(), oh ? 0.0f : levelToFrac(e.status.inputLevel[ic].load()), accent);
                c.removeFromLeft(12);
                label(g, oh ? u8("Som real · overheads") : soundName(e.soundBank(), e.params.pad[i].sound.load()), c.withTrimmedRight(16), body(12.5f), juce::Colour(0xffc9ced4));
                label(g, u8("›"), c, body(14.0f), dim, juce::Justification::centredRight);
            }
        }
        void mouseDown(const juce::MouseEvent& ev) override {
            for (int i = 0; i < nexus::kNumPads; ++i) if (rowRect(i).contains(ev.getPosition())) { if (onPick) onPick(i); return; }
        }
        juce::Rectangle<int> rowRect(int i) const {
            const int col = i / 8, row = i % 8, w = (getWidth() - 10) / 2, h = (getHeight() - 7 * 6) / 8;
            return {col * (w + 10), row * (h + 6), w, h};
        }
    };

private:
    void updateVisibility() {
        list.setVisible(canais);
        for (auto* c : std::initializer_list<juce::Component*>{&inPrev, &inNext, &sens, &thr, &xtalkM, &sPrev, &sNext, &test, &sPick, &tune}) c->setVisible(!canais);
        inPick.setVisible(!canais && !isOh(sel));
        placeSwap();
        repaint();
    }
    juce::Point<float> spot(int p) const {
        const float sx = static_cast<float>(kitRect.getWidth()) / 1671.0f;
        return {static_cast<float>(kitRect.getX()) + kSpot[p][0] * sx, static_cast<float>(kitRect.getY()) + kSpot[p][1] * sx};
    }
    static constexpr float kSpot[nexus::kNumPads][3] = {
        {810, 640, 54}, {490, 578, 46}, {540, 372, 40}, {775, 352, 40}, {1010, 368, 40}, {1150, 560, 44}, {1410, 650, 46}, {230, 430, 40},
        {345, 75, 34}, {170, 190, 34}, {595, 155, 26}, {812, 160, 28}, {1025, 155, 26}, {1265, 95, 34}, {1500, 185, 32}, {1355, 362, 36}};
    juce::Image kitImg;
    bool canais = false;
    unsigned lastHit[nexus::kNumPads] = {};
    float flash[nexus::kNumPads] = {};
    juce::Rectangle<int> kitRect, sideRect;
    Selector ohSel, viewSel;
    Button inPrev{u8("‹")}, inNext{u8("›")}, sPrev{u8("‹")}, sNext{u8("›")}, test{u8("▶ TESTAR")};
    Button sPick{"", Button::Flat}, swap{u8("♪ TROCAR SOM ▾")}, inPick{"", Button::Flat};
    int learnPad = -1, learnT = 0, learnMsgT = 0;
    float base[nexus::kMaxInputs] = {};
    juce::String learnMsg;
    int numIns() const {
        return host.numInputs();
    }
    void updateInText() {
        const juce::String t = learnPad >= 0 ? u8("◎ TOQUE A PEÇA AGORA…")
                                             : u8("ENTRADA ") + juce::String(e.params.pad[sel].inputChannel.load() + 1) + u8(" DA INTERFACE  ▾");
        if (inPick.getButtonText() != t) { inPick.setButtonText(t); inPick.active = learnPad >= 0; inPick.repaint(); }
    }
    void stepInput(int d) {
        auto& p = e.params.pad[sel];
        const int n = numIns();
        p.inputChannel = ((juce::jlimit(0, n - 1, p.inputChannel.load()) + d) % n + n) % n;
        learnMsg = {}; host.changed(); updateInText(); repaint();
    }
    void startLearn() {
        learnPad = sel; learnT = 30 * 10; learnMsg = {};
        for (int c = 0; c < nexus::kMaxInputs; ++c) { e.status.inputHold[c] = 0.0f; base[c] = juce::jmin(e.status.inputLevel[c].load(), 0.05f); }
        updateInText(); repaint();
    }
    void inputMenu() {
        const int n = numIns();
        juce::PopupMenu m;
        m.addSectionHeader(padName(sel) + u8(" · qual entrada da interface?"));
        m.addItem(1000, u8("◎ DETECTAR: escolha isto e toque a peça"));
        m.addSeparator();
        for (int c = 0; c < n; ++c) {
            juce::String usado;
            for (int q = 0; q < nexus::kNumPads; ++q) if (q != sel && !isOh(q) && e.params.pad[q].inputChannel.load() == c) usado += (usado.isEmpty() ? "" : ", ") + padName(q);
            m.addItem(1 + c, u8("Entrada ") + juce::String(c + 1) + (usado.isEmpty() ? juce::String() : u8("   · também em: ") + usado), true, e.params.pad[sel].inputChannel.load() == c);
        }
        m.addSeparator();
        m.addItem(998, u8("Sua interface tem ") + juce::String(n) + u8(" entradas ativas"), false);
        m.addItem(999, u8("Mais entradas: Setup › Áudio (ative os canais de entrada da interface)"));
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&inPick), [this](int r) {
            if (r == 1000) startLearn();
            else if (r == 999) { if (openSetupAudio) openSetupAudio(); }
            else if (r >= 1 && r <= nexus::kMaxInputs) { e.params.pad[sel].inputChannel = r - 1; learnMsg = {}; host.changed(); updateInText(); repaint(); }
        });
    }
    Slider tune;
    Slider sens, thr, xtalkM;
    ChannelList list;
};

// ============================================================================ MIXER (mesa analógica + display do canal)
class MixerScreen : public Screen {
public:
    explicit MixerScreen(Host& h) : Screen(h) {
        for (auto* c : std::initializer_list<juce::Component*>{&eqLo, &eqMid, &eqHi, &cThr, &cRatio, &cAtt, &cRel, &cGain, &revSend, &dlySend, &pitch, &eqOn, &compOn, &pg1, &pg2}) addAndMakeVisible(c);
        pg1.style = pg2.style = Button::Tab; pg1.fontSize = pg2.fontSize = 12.5f;
        pg1.onClick = [this] { page = 0; build(); }; pg2.onClick = [this] { page = 1; build(); };
        for (int i = 0; i < 8; ++i) {
            auto& s = strips[i];
            addAndMakeVisible(s.fader); addAndMakeVisible(s.pan); addAndMakeVisible(s.m); addAndMakeVisible(s.s); addAndMakeVisible(s.meter);
            s.fader.vertical = true; s.pan.showHeader = false; s.pan.center = true;
            s.m.fontSize = s.s.fontSize = 12.0f; s.m.tint = amber;
            s.meter.vertical = true;
        }
        eqOn.get = [this] { auto* p = selPad(); return p == nullptr ? e.params.mEqOn.load() : true; };
        eqOn.set = [this](bool v) { if (selPad() == nullptr) e.params.mEqOn = v; };
        // vista MASTER e mixagens prontas
        for (auto* b : {&bCanal, &bMaster}) { b->style = Button::Tab; b->fontSize = 12.5f; addAndMakeVisible(b); }
        bCanal.onClick = [this] { masterView = false; build(); };
        bMaster.onClick = [this] { masterView = true; build(); };
        bPresets.style = Button::Outline; bPresets.fontSize = 12.5f; addAndMakeVisible(bPresets);
        bPresets.onClick = [this] { presetMenu(); };
        const char* tn[nexus::Reverb::kTypes] = {"ESTÚDIO", "SALA", "SALÃO", "IGREJA", "PLATE"};
        for (int i = 0; i < nexus::Reverb::kTypes; ++i) {
            rvType[i].setButtonText(u8(tn[i])); rvType[i].style = Button::Tab; rvType[i].fontSize = 11.5f;
            rvType[i].onClick = [this, i] { e.params.reverbType = i; custom(); build(); };
            addChildComponent(rvType[i]);
        }
        for (auto* c : std::initializer_list<juce::Component*>{&mRev, &mSize, &mBright, &mAtt, &mSus, &mPar, &mSat, &mCeil, &mSatMix, &mEcho, &limOn}) addChildComponent(c);
        limOn.get = [this] { return e.params.limiterOn.load(); }; limOn.set = [this](bool v) { e.params.limiterOn = v; };
        limOn.onChange = [this] { custom(); };
    }
    void custom() { e.params.mixPreset = -1; host.changed(); repaint(); }
    void presetMenu() { showMixPresetMenu(e.params, &bPresets, [this] { host.changed(); build(); }); }
    void bindMaster() {
        auto& P = e.params;
        const auto pctF = [](float v) { return pct(v); };
        const auto signedPct = [](float v) { return (v > 0.005f ? "+" : "") + juce::String(juce::roundToInt(v * 100.0f)) + "%"; };
        mRev.setup("REVERB", 0, 0.6f, 0.15f, [&P] { return P.reverbWet.load(); }, [&P](float v) { P.reverbWet = v; }, [](float v) { return pct(v / 0.6f); });
        mSize.setup("TAMANHO", 0, 1, 0.5f, [&P] { return P.reverbRoom.load(); }, [&P](float v) { P.reverbRoom = v; }, pctF);
        mBright.setup("BRILHO", 0, 1, 0.5f, [&P] { return 1.0f - P.reverbDamp.load(); }, [&P](float v) { P.reverbDamp = 1.0f - v; }, pctF);
        if (hx) {
            mAtt.setup(u8("ATAQUE · MIC"), -1, 1, 0, [&P] { return P.acTransAttack.load(); }, [&P](float v) { P.acTransAttack = v; }, signedPct);
            mSus.setup(u8("SUSTENTAÇÃO · MIC"), -1, 1, 0, [&P] { return P.acTransSustain.load(); }, [&P](float v) { P.acTransSustain = v; }, signedPct);
            mPar.setup(u8("COMPRESSÃO PARALELA"), 0, 1, 1, [&P] { return P.compMix.load(); }, [&P](float v) { P.compMix = v; }, pctF);
            mSat.setup(u8("SATURAÇÃO · MIC"), 0, 12, 0, [&P] { return P.acSatDb.load(); }, [&P](float v) { P.acSatDb = v; }, [](float v) { return dbText(v); });
        } else {
            mAtt.setup(u8("ATAQUE · KIT"), -1, 1, 0, [&P] { return P.kitTransAttack.load(); }, [&P](float v) { P.kitTransAttack = v; }, signedPct);
            mSus.setup(u8("SUSTENTAÇÃO · KIT"), -1, 1, 0, [&P] { return P.kitTransSustain.load(); }, [&P](float v) { P.kitTransSustain = v; }, signedPct);
            mPar.setup(u8("COMPRESSÃO PARALELA"), 0, 1, 1, [&P] { return P.mCompMix.load(); }, [&P](float v) { P.mCompMix = v; P.mCompOn = true; }, pctF);
            mSat.setup(u8("SATURAÇÃO · KIT"), 0, 12, 0, [&P] { return P.masterSatDb.load(); }, [&P](float v) { P.masterSatDb = v; }, [](float v) { return dbText(v); });
        }
        mCeil.setup("TETO DO LIMITADOR", -6, 0, -0.3f, [&P] { return P.limiterCeilDb.load(); }, [&P](float v) { P.limiterCeilDb = v; }, [](float v) { return dbText(v); });
        mSatMix.setup(u8("SATURAÇÃO DO MIX"), 0, 12, 0, [&P] { return P.masterSatDb.load(); }, [&P](float v) { P.masterSatDb = v; }, [](float v) { return dbText(v); });
        mEcho.setup("ECO", 0, 0.6f, 0, [&P] { return P.delayMix.load(); }, [&P](float v) { P.delayMix = v; }, [](float v) { return pct(v / 0.6f); });
        for (auto* s2 : {&mAtt, &mSus}) s2->center = true;
        for (auto* s2 : {&mRev, &mSize, &mBright, &mAtt, &mSus, &mPar, &mSat, &mCeil, &mSatMix, &mEcho}) { s2->onChange = [this] { custom(); }; s2->repaint(); }
        for (int i = 0; i < nexus::Reverb::kTypes; ++i) { rvType[i].active = e.params.reverbType.load() == i; rvType[i].repaint(); }
        limOn.repaint();
    }
    void refresh() override { build(); }
    void build() {
        hx = isHx(e);
        pg1.setVisible(!hx); pg2.setVisible(!hx);
        pg1.active = page == 0; pg2.active = page == 1; pg1.repaint(); pg2.repaint();
        names.clear(); pads.clear();
        if (hx) {
            names = {"MIC", "BUMBO", "CAIXA", "CHIMBAL", "TOM 1", "TOM 2", "PRATO", "KIT"};
            pads = {nullptr, &e.params.zone[0], &e.params.zone[1], &e.params.zone[2], &e.params.zone[3], &e.params.zone[4], &e.params.zone[5], nullptr};
        } else {
            for (int i = 0; i < 8; ++i) { const int p = page * 8 + i; names.push_back(padName(p)); pads.push_back(&e.params.pad[p]); }
        }
        sel = juce::jlimit(0, 7, sel);
        for (int i = 0; i < 8; ++i) {
            auto& s = strips[i];
            auto* pp = pads[static_cast<size_t>(i)];
            const int idx = hx ? i - 1 : page * 8 + i;
            if (pp != nullptr) {
                s.fader.setup("", 0, 1.5f, 1, [pp] { return pp->level.load(); }, [pp](float v) { pp->level = v; });
                s.pan.setup("", -1, 1, 0, [pp] { return pp->pan.load(); }, [pp](float v) { pp->pan = v; });
                s.m.onClick = [this, pp] { pp->mute = !pp->mute.load(); host.changed(); build(); };
                s.s.onClick = [this, pp] { pp->solo = !pp->solo.load(); host.changed(); build(); };
                s.m.active = pp->mute.load(); s.s.active = pp->solo.load();
                s.m.setVisible(true); s.s.setVisible(true); s.pan.setVisible(true);
                s.meter.level = [this, idx] { const int k = juce::jlimit(0, nexus::kNumPads - 1, idx); return flashOf(k); };
            } else if (i == 0) {
                s.fader.setup("", 0, 1.5f, 0.8f, [this] { return e.params.acousticLevel.load(); }, [this](float v) { e.params.acousticLevel = v; });
                s.m.setVisible(false); s.s.setVisible(false); s.pan.setVisible(false);
                s.meter.level = [this] { return levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, e.params.eadMicInput.load())].load()); };
            } else {
                s.fader.setup("", 0, 1.5f, 1, [this] { return e.params.electronicLevel.load(); }, [this](float v) { e.params.electronicLevel = v; });
                s.m.setVisible(false); s.s.setVisible(false); s.pan.setVisible(false);
                s.meter.level = [this] { return levelToFrac(e.status.outputLevel.load()); };
            }
            s.fader.onChange = s.pan.onChange = [this] { host.changed(); repaint(); };
        }
        bindDisplay();
        bindMaster();
        bCanal.active = !masterView; bMaster.active = masterView; bCanal.repaint(); bMaster.repaint();
        for (auto* c : std::initializer_list<juce::Component*>{&eqLo, &eqMid, &eqHi, &cThr, &cRatio, &cAtt, &cRel, &cGain, &revSend, &dlySend, &eqOn, &compOn}) c->setVisible(!masterView);
        pitch.setVisible(!masterView && pitch.isVisible());
        for (auto* c : std::initializer_list<juce::Component*>{&mRev, &mSize, &mBright, &mAtt, &mSus, &mPar, &mSat, &mCeil, &mSatMix, &mEcho, &limOn}) c->setVisible(masterView);
        for (auto& b : rvType) b.setVisible(masterView);
        mSatMix.setVisible(masterView && hx);
        resized(); repaint();
    }
    void tick() override {
        for (int k = 0; k < 22; ++k) {
            const unsigned hc = k < nexus::kNumPads ? e.status.hitCount[k].load() : 0u;
            if (k < nexus::kNumPads && hc != lastHit[k]) { lastHit[k] = hc; fl[k] = e.status.lastVelocity[k].load(); } else fl[k] *= 0.88f;
        }
        for (auto& s : strips) s.meter.tick();
        const float gr = e.status.gainReductionDb.load();
        if (std::abs(gr - lastGr) > 0.1f) { lastGr = gr; repaint(dispRect); }
    }
    void paint(juce::Graphics& g) override {
        // display
        auto d = dispRect.toFloat();
        g.setColour(lcd); g.fillRoundedRectangle(d, 12);
        g.setGradientFill(juce::ColourGradient(glow(0.12f), d.getX() + d.getWidth() * 0.3f, d.getY(), juce::Colours::transparentBlack, d.getX() + d.getWidth() * 0.3f + 500, d.getY() + 120, true));
        g.fillRoundedRectangle(d, 12);
        g.setColour(juce::Colours::white.withAlpha(0.018f)); for (float y = d.getY(); y < d.getBottom(); y += 3) g.fillRect(d.getX(), y, d.getWidth(), 1.0f);
        g.setColour(juce::Colour(0xff1c2633)); g.drawRoundedRectangle(d.reduced(1), 12, 2);
        auto hd = dispRect.reduced(16, 12).removeFromTop(24);
        const juce::String mode = hx ? "MODO HX" : u8("BATERIA ELETRÔNICA");
        auto chip = hd.removeFromLeft(static_cast<int>(mono(11.0f).getStringWidth(mode)) + 16).withSizeKeepingCentre(static_cast<int>(mono(11.0f).getStringWidth(mode)) + 16, 20);
        g.setColour(accent); g.fillRoundedRectangle(chip.toFloat(), 4); label(g, mode, chip, mono(11.0f), juce::Colour(0xff0a0a0a), juce::Justification::centred);
        hd.removeFromLeft(14);
        hd.setRight(hdTextRight);
        const int mp = e.params.mixPreset.load();
        const juce::String mixName = u8("MIXAGEM: ") + (mp >= 0 && mp < nexus::kNumMixPresets ? u8(nexus::kMixPresets[mp].name) : u8("personalizada"));
        auto sec = [&](juce::Rectangle<int> r, const juce::String& t) { label(g, t, r.removeFromTop(18), raj(14.0f), juce::Colour(0xffc9d6e4)); };
        if (masterView) {
            label(g, u8("MASTER · SALA, DINÂMICA E SAÍDA"), hd.removeFromLeft(juce::jmin(330, hd.getWidth())), raj(20.0f), accent);
            label(g, mixName, hd, mono(11.5f), lcdDim);
            sec(colEq, u8("SALA (REVERB)")); sec(colComp, hx ? u8("DINÂMICA · MICROFONE") : u8("DINÂMICA · KIT")); sec(colFx, u8("SAÍDA"));
            label(g, "LIMITADOR", limOn.getBounds().translated(-96, 0).withWidth(90), mono(11.0f), lcdDim, juce::Justification::centredRight);
            const float lr = e.status.limiterDb.load();
            label(g, lr < -0.1f ? dbText(lr) : juce::String(), limOn.getBounds().translated(-200, 0).withWidth(100), mono(11.0f), accent, juce::Justification::centredRight);
        } else {
        label(g, selTitle(), hd.removeFromLeft(juce::jmin(300, hd.getWidth())), raj(20.0f), accent);
        label(g, mixName, hd, mono(11.5f), lcdDim);
        sec(colEq, "EQUALIZADOR"); sec(colComp, "COMPRESSOR" + (selPad() == nullptr && sel == 0 ? u8(" · MIC") : u8(" · GERAL"))); sec(colFx, "EFEITOS");
        label(g, "ON", eqOn.getBounds().translated(-28, 0).withWidth(24), mono(11.0f), lcdDim, juce::Justification::centredRight);
        label(g, "ON", compOn.getBounds().translated(-28, 0).withWidth(24), mono(11.0f), lcdDim, juce::Justification::centredRight);
        { const float gr = std::abs(e.status.gainReductionDb.load());
          auto b = juce::Rectangle<int>(colComp.getX() + 120, colComp.getY() + 4, colComp.getWidth() - 220, 10);
          const int on = juce::jlimit(0, 12, juce::roundToInt(gr)); const float w = (static_cast<float>(b.getWidth()) - 22.0f) / 12.0f;
          for (int i = 0; i < 12; ++i) { g.setColour(i < on ? accent : juce::Colour(0xff1a2330)); g.fillRoundedRectangle(static_cast<float>(b.getX()) + static_cast<float>(i) * (w + 2), static_cast<float>(b.getY()), w, 10, 1); } }
        }
        // mesa
        auto c = consoleRect.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff23272c), 0, c.getY(), juce::Colour(0xff15181b), 0, c.getBottom(), false)); g.fillRoundedRectangle(c, 12);
        g.setColour(juce::Colour(0xff30353b)); g.drawRoundedRectangle(c.reduced(0.5f), 12, 1);
        for (int i = 0; i < 8; ++i) {
            auto r = stripRect(i);
            if (i == sel) { g.setColour(accent.withAlpha(0.12f)); g.fillRoundedRectangle(r.toFloat(), 8); }
            g.setColour(juce::Colours::black.withAlpha(0.55f)); g.drawVerticalLine(r.getX(), static_cast<float>(r.getY()) + 6, static_cast<float>(r.getBottom()) - 6);
            auto tape = r.reduced(8, 6).removeFromTop(22).toFloat();
            if (i == sel) { g.setColour(accent); g.fillRoundedRectangle(tape.expanded(2), 4); }
            g.setColour(juce::Colour(0xffe7e3d6)); g.fillRoundedRectangle(tape, 3);
            label(g, i < static_cast<int>(names.size()) ? names[static_cast<size_t>(i)] : juce::String(), tape.toNearestInt(), raj(13.5f), juce::Colour(0xff1a1a1a), juce::Justification::centred);
            const auto& s = strips[i];
            if (s.pan.isVisible()) label(g, "E          PAN          D", s.pan.getBounds().translated(0, -12).withHeight(12), mono(9.5f), dim, juce::Justification::centred);
            const float v = s.fader.get ? s.fader.get() : 0.0f;
            label(g, v <= 0.0001f ? u8("−∞") : dbText(20.0f * std::log10(v)), s.m.getBounds().translated(0, -24).withX(r.getX()).withWidth(r.getWidth()), mono(11.0f), juce::Colour(0xffc9ced4), juce::Justification::centred);
            // régua do fader
            auto fr = s.fader.getBounds();
            g.setColour(juce::Colour(0xff6a7078).withAlpha(0.8f));
            for (int y = fr.getY() + 15; y < fr.getBottom() - 15; y += 14) g.fillRect(fr.getX() - 4, y, 8, 1);
        }
    }
    void resized() override {
        auto r = getLocalBounds();
        dispRect = r.removeFromTop(292); r.removeFromTop(10); consoleRect = r;
        auto d = dispRect.reduced(16, 12);
        auto hd = d.removeFromTop(24); d.removeFromTop(10);
        if (pg1.isVisible()) { pg2.setBounds(hd.removeFromRight(84).withSizeKeepingCentre(84, 26)); hd.removeFromRight(4); pg1.setBounds(hd.removeFromRight(84).withSizeKeepingCentre(84, 26)); hd.removeFromRight(12); }
        bPresets.setBounds(hd.removeFromRight(196).withSizeKeepingCentre(196, 28)); hd.removeFromRight(10);
        bMaster.setBounds(hd.removeFromRight(86).withSizeKeepingCentre(86, 26)); hd.removeFromRight(4);
        bCanal.setBounds(hd.removeFromRight(80).withSizeKeepingCentre(80, 26)); hd.removeFromRight(12);
        hdTextRight = hd.getRight();
        const int w = (d.getWidth() - 36) / 3;
        colEq = d.removeFromLeft(w); d.removeFromLeft(18); colComp = d.removeFromLeft(w); d.removeFromLeft(18); colFx = d;
        auto place = [](juce::Rectangle<int> col, std::initializer_list<Slider*> ss) {
            col.removeFromTop(26);
            for (auto* s : ss) { s->setBounds(col.removeFromTop(44)); col.removeFromTop(6); }
        };
        place(colEq, {&eqLo, &eqMid, &eqHi});
        { auto c = colComp; c.removeFromTop(26); cThr.setBounds(c.removeFromTop(44)); c.removeFromTop(6); cRatio.setBounds(c.removeFromTop(44)); c.removeFromTop(6);
          auto two = c.removeFromTop(44); cAtt.setBounds(two.removeFromLeft(two.getWidth() / 2 - 6)); two.removeFromLeft(12); cRel.setBounds(two); c.removeFromTop(6);
          cGain.setBounds(c.removeFromTop(44)); }
        place(colFx, {&revSend, &dlySend, &pitch});
        eqOn.setBounds(colEq.getRight() - 44, colEq.getY(), 40, 20);
        compOn.setBounds(colComp.getRight() - 44, colComp.getY(), 40, 20);
        { // vista MASTER
          auto c1 = colEq; c1.removeFromTop(24);
          auto tr = c1.removeFromTop(28); const int tw = (tr.getWidth() - 4 * 4) / nexus::Reverb::kTypes;
          for (int i = 0; i < nexus::Reverb::kTypes; ++i) { rvType[i].setBounds(tr.removeFromLeft(tw)); tr.removeFromLeft(4); }
          c1.removeFromTop(8);
          for (auto* s2 : {&mRev, &mSize, &mBright}) { s2->setBounds(c1.removeFromTop(44)); c1.removeFromTop(4); }
          auto c2 = colComp; c2.removeFromTop(26);
          for (auto* s2 : {&mAtt, &mSus, &mPar, &mSat}) { s2->setBounds(c2.removeFromTop(44)); c2.removeFromTop(6); }
          auto c3 = colFx; c3.removeFromTop(26);
          limOn.setBounds(colFx.getRight() - 44, colFx.getY(), 40, 20);
          for (auto* s2 : {&mCeil, &mSatMix, &mEcho}) { if (s2 == &mSatMix && !hx) continue; s2->setBounds(c3.removeFromTop(44)); c3.removeFromTop(6); } }
        for (int i = 0; i < 8; ++i) {
            auto s = stripRect(i).reduced(8, 6);
            s.removeFromTop(22 + 18);
            strips[i].pan.setBounds(s.removeFromTop(22)); s.removeFromTop(6);
            auto bot = s.removeFromBottom(26); s.removeFromBottom(30);
            const int bw = 28; auto msr = bot.withSizeKeepingCentre(bw * 2 + 4, 26);
            strips[i].m.setBounds(msr.removeFromLeft(bw)); msr.removeFromLeft(4); strips[i].s.setBounds(msr);
            auto fz = s.withSizeKeepingCentre(80, s.getHeight());
            strips[i].meter.setBounds(fz.removeFromRight(8).reduced(0, 15));
            strips[i].fader.setBounds(fz.withSizeKeepingCentre(60, fz.getHeight()));
        }
    }
    void mouseDown(const juce::MouseEvent& ev) override {
        for (int i = 0; i < 8; ++i) if (stripRect(i).withHeight(36).contains(ev.getPosition())) { sel = i; bindDisplay(); repaint(); }
    }
private:
    nexus::PadParams* selPad() const { return sel < static_cast<int>(pads.size()) ? pads[static_cast<size_t>(sel)] : nullptr; }
    float flashOf(int k) const { return fl[juce::jlimit(0, 21, k)]; }
    juce::String selTitle() const { return (hx ? juce::String() : "CANAL " + juce::String(page * 8 + sel + 1) + u8(" · ")) + (sel < static_cast<int>(names.size()) ? names[static_cast<size_t>(sel)] : juce::String()); }
    juce::String selSub() const {
        if (hx) return sel == 0 ? u8("Som acústico do microfone") : (sel == 7 ? u8("Todos os sons do kit") : (sel == 1 ? u8("Trigger · sample do bumbo") : u8("Pelo MIC · somada ao acústico")));
        auto* p = selPad(); return p ? soundName(e.soundBank(), p->sound.load()) + u8(" · entrada ") + juce::String(p->inputChannel.load() + 1) : juce::String();
    }
    void bindDisplay() {
        auto* p = selPad();
        auto& P = e.params;
        const bool micCh = hx && sel == 0;
        if (p != nullptr) {
            eqLo.setup("GRAVE", -12, 12, 0, [p] { return p->chEqLowDb.load(); }, [p](float v) { p->chEqLowDb = v; }, [](float v) { return dbText(v); });
            eqMid.setup(u8("MÉDIO"), -12, 12, 0, [p] { return p->chEqMidDb.load(); }, [p](float v) { p->chEqMidDb = v; }, [](float v) { return dbText(v); });
            eqHi.setup("AGUDO", -12, 12, 0, [p] { return p->chEqHighDb.load(); }, [p](float v) { p->chEqHighDb = v; }, [](float v) { return dbText(v); });
            revSend.setup("ENVIO REVERB", 0, 2, 1, [p] { return p->revSend.load(); }, [p](float v) { p->revSend = v; }, pct);
            dlySend.setup("ENVIO ECO", 0, 2, 1, [p] { return p->dlySend.load(); }, [p](float v) { p->dlySend = v; }, pct);
            pitch.setup(u8("AFINAÇÃO"), -12, 12, 0, [p] { return p->pitchSemis.load(); }, [p](float v) { p->pitchSemis = v; }, [](float v) { return juce::String(v, 1).replaceCharacter('.', ',') + " st"; });
            pitch.setVisible(false);   // a afinação fica na tela da peça
        } else if (micCh) {
            eqLo.setup("GRAVE", -12, 12, 0, [&P] { return P.eqLowDb.load(); }, [&P](float v) { P.eqLowDb = v; }, [](float v) { return dbText(v); });
            eqMid.setup(u8("MÉDIO"), -12, 12, 0, [&P] { return P.eqMidDb.load(); }, [&P](float v) { P.eqMidDb = v; }, [](float v) { return dbText(v); });
            eqHi.setup("AGUDO", -12, 12, 0, [&P] { return P.eqHighDb.load(); }, [&P](float v) { P.eqHighDb = v; }, [](float v) { return dbText(v); });
            revSend.setup("ENVIO REVERB", 0, 2, 1, [&P] { return P.acRevSend.load(); }, [&P](float v) { P.acRevSend = v; }, pct);
            dlySend.setup("ENVIO ECO", 0, 2, 1, [&P] { return P.acDlySend.load(); }, [&P](float v) { P.acDlySend = v; }, pct);
            pitch.setVisible(false);
        } else { // KIT / geral: EQ do mix
            eqLo.setup("GRAVE", -12, 12, 0, [&P] { return P.mEqLowDb.load(); }, [&P](float v) { P.mEqLowDb = v; P.mEqOn = true; }, [](float v) { return dbText(v); });
            eqMid.setup(u8("MÉDIO"), -12, 12, 0, [&P] { return P.mEqMidDb.load(); }, [&P](float v) { P.mEqMidDb = v; P.mEqOn = true; }, [](float v) { return dbText(v); });
            eqHi.setup("AGUDO", -12, 12, 0, [&P] { return P.mEqHighDb.load(); }, [&P](float v) { P.mEqHighDb = v; P.mEqOn = true; }, [](float v) { return dbText(v); });
            revSend.setup("REVERB", 0, 1, 0, [&P] { return P.reverbWet.load(); }, [&P](float v) { P.reverbWet = v; }, pct);
            dlySend.setup("ECO", 0, 1, 0, [&P] { return P.delayMix.load(); }, [&P](float v) { P.delayMix = v; }, pct);
            pitch.setVisible(false);
        }
        if (micCh) {
            cThr.setup("LIMIAR", -48, 0, -18, [&P] { return P.compThresholdDb.load(); }, [&P](float v) { P.compThresholdDb = v; }, [](float v) { return dbText(v, 0); });
            cRatio.setup("TAXA", 1, 20, 3, [&P] { return P.compRatio.load(); }, [&P](float v) { P.compRatio = v; }, [](float v) { return juce::String(v, 1).replaceCharacter('.', ',') + ":1"; });
            cAtt.setup("ATAQUE", 1, 100, 8, [&P] { return P.compAttackMs.load(); }, [&P](float v) { P.compAttackMs = v; }, [](float v) { return juce::String(juce::roundToInt(v)) + " ms"; });
            cRel.setup(u8("LIBERAÇÃO"), 20, 800, 120, [&P] { return P.compReleaseMs.load(); }, [&P](float v) { P.compReleaseMs = v; }, [](float v) { return juce::String(juce::roundToInt(v)) + " ms"; });
            cGain.setup("GANHO", 0, 18, 0, [&P] { return P.compMakeupDb.load(); }, [&P](float v) { P.compMakeupDb = v; }, [](float v) { return dbText(v); });
            compOn.get = [&P] { return P.compOn.load(); }; compOn.set = [&P](bool v) { P.compOn = v; };
        } else {
            cThr.setup("LIMIAR", -48, 0, -12, [&P] { return P.mCompThresholdDb.load(); }, [&P](float v) { P.mCompThresholdDb = v; }, [](float v) { return dbText(v, 0); });
            cRatio.setup("TAXA", 1, 20, 2, [&P] { return P.mCompRatio.load(); }, [&P](float v) { P.mCompRatio = v; }, [](float v) { return juce::String(v, 1).replaceCharacter('.', ',') + ":1"; });
            cAtt.setup("ATAQUE", 1, 100, 10, [&P] { return P.mCompAttackMs.load(); }, [&P](float v) { P.mCompAttackMs = v; }, [](float v) { return juce::String(juce::roundToInt(v)) + " ms"; });
            cRel.setup(u8("LIBERAÇÃO"), 20, 800, 150, [&P] { return P.mCompReleaseMs.load(); }, [&P](float v) { P.mCompReleaseMs = v; }, [](float v) { return juce::String(juce::roundToInt(v)) + " ms"; });
            cGain.setup("GANHO", 0, 18, 0, [&P] { return P.mCompMakeupDb.load(); }, [&P](float v) { P.mCompMakeupDb = v; }, [](float v) { return dbText(v); });
            compOn.get = [&P] { return P.mCompOn.load(); }; compOn.set = [&P](bool v) { P.mCompOn = v; };
        }
        for (auto* s : {&eqLo, &eqMid, &eqHi, &cThr, &cRatio, &cAtt, &cRel, &cGain, &revSend, &dlySend, &pitch}) { s->center = (s == &eqLo || s == &eqMid || s == &eqHi || s == &pitch); s->onChange = [this] { custom(); }; s->repaint(); }
        eqOn.onChange = compOn.onChange = [this] { custom(); };
        eqOn.repaint(); compOn.repaint();
        repaint();
    }
    juce::Rectangle<int> stripRect(int i) const { auto c = consoleRect.reduced(8); const int w = c.getWidth() / 8; return {c.getX() + i * w, c.getY(), w, c.getHeight()}; }
    struct Strip { Slider fader, pan; Button m{"M"}, s{"S"}; Meter meter; };
    Strip strips[8];
    std::vector<juce::String> names;
    std::vector<nexus::PadParams*> pads;
    bool hx = true;
    int sel = 2, page = 0;
    unsigned lastHit[22] = {};
    float fl[22] = {}, lastGr = 0;
    juce::Rectangle<int> dispRect, consoleRect, colEq, colComp, colFx;
    Slider eqLo, eqMid, eqHi, cThr, cRatio, cAtt, cRel, cGain, revSend, dlySend, pitch;
    Toggle eqOn, compOn;
    bool masterView = false;
    int hdTextRight = 0;
    Button bCanal{"CANAL"}, bMaster{"MASTER"}, bPresets{u8("MIXAGENS PRONTAS ▾")};
    Button rvType[nexus::Reverb::kTypes];
    Slider mRev, mSize, mBright, mAtt, mSus, mPar, mSat, mCeil, mSatMix, mEcho;
    Toggle limOn;
    Button pg1{u8("CH 1–8")}, pg2{u8("CH 9–16")};
};

// ============================================================================ SETUP (áudio, MIDI, LED e cores, sistema)
struct LedSettings {
    juce::Colour colour{0xffffb020};
    int effect = 0;            // 0 fixo, 1 respirar, 2 batida, 3 arco-íris
    float brightness = 0.9f, speed = 0.5f;
    juce::File file;
    void load(const juce::File& f) {
        file = f;
        if (auto x = juce::XmlDocument::parse(f)) {
            colour = juce::Colour::fromString(x->getStringAttribute("cor", "ff2fa8ff"));
            effect = x->getIntAttribute("efeito", 0); brightness = static_cast<float>(x->getDoubleAttribute("brilho", 0.9)); speed = static_cast<float>(x->getDoubleAttribute("velocidade", 0.5));
        }
    }
    void save() const {
        juce::XmlElement x("LED"); x.setAttribute("cor", colour.toString()); x.setAttribute("efeito", effect);
        x.setAttribute("brilho", brightness); x.setAttribute("velocidade", speed);
        file.getParentDirectory().createDirectory(); x.writeTo(file);
    }
};

class SetupScreen : public Screen, private juce::MidiInputCallback, private juce::Thread {
public:
    SetupScreen(Host& h, LedSettings& l) : Screen(h), juce::Thread("MIDI out"), leds(l),
        selector(h.dm, 0, nexus::kMaxInputs, 0, nexus::kMaxOutputs, false, false, false, false) {
        const juce::String names[4] = {u8("ÁUDIO"), u8("MAP · MIDI"), "LED E CORES", "SISTEMA"};
        for (int i = 0; i < 4; ++i) { tabs[i].setButtonText(names[i]); tabs[i].style = Button::Tab; tabs[i].fontSize = 15.0f; tabs[i].onClick = [this, i] { show(i); }; addAndMakeVisible(tabs[i]); }
        // --- áudio
        addChildComponent(selector);
        for (int k = 0; k < 3; ++k) {
            for (auto* b : {&chPrev[k], &chNext[k]}) { b->fontSize = 18.0f; addChildComponent(b); }
            chPrev[k].onClick = [this, k] { stepIn(k, -1); }; chNext[k].onClick = [this, k] { stepIn(k, +1); };
        }
        for (int k = 0; k < 2; ++k) { for (auto* b : {&ohPrev[k], &ohNext[k]}) { b->fontSize = 18.0f; addChildComponent(b); }
            ohPrev[k].onClick = [this, k] { auto& a = k == 0 ? e.params.ohInputL : e.params.ohInputR; a = (a.load() + nexus::kMaxInputs - 1) % nexus::kMaxInputs; host.changed(); repaint(); };
            ohNext[k].onClick = [this, k] { auto& a = k == 0 ? e.params.ohInputL : e.params.ohInputR; a = (a.load() + 1) % nexus::kMaxInputs; host.changed(); repaint(); }; }
        // alinhamento microfone x trigger
        alignSl.setup("", -15, 15, 0, [this] { return e.params.alignMs.load(); }, [this](float v) { e.params.alignMs = v; },
                      [](float v) { return (v > 0.05f ? "+" : "") + juce::String(v, 1).replaceCharacter('.', ',') + " ms"; });
        alignSl.showHeader = false; alignSl.center = true; alignSl.onChange = [this] { host.changed(); repaint(); };
        alignAuto.style = Button::Outline; alignAuto.fontSize = 13.0f;
        alignAuto.onClick = [this] { e.params.autoAlign = !e.params.autoAlign.load(); repaint(); };
        phaseT.get = [this] { return e.params.micInvert.load(); }; phaseT.set = [this](bool v) { e.params.micInvert = v; };
        phaseT.onChange = [this] { host.changed(); repaint(); };
        for (auto* c : std::initializer_list<juce::Component*>{&alignSl, &alignAuto, &phaseT}) addChildComponent(c);
        // Módulo: mapa de vazamento entre os triggers
        xtOn.get = [this] { return e.params.xtSmart.load(); }; xtOn.set = [this](bool v) { e.params.xtSmart = v; if (!v) e.params.xtLearn = false; };
        xtOn.onChange = [this] { host.changed(); repaint(); };
        xtLearnB.style = Button::Outline; xtLearnB.fontSize = 13.0f;
        xtLearnB.onClick = [this] {
            const bool on = !e.params.xtLearn.load();
            if (on && e.params.mode.load() != static_cast<int>(nexus::Mode::Module)) { xtHintT = 30 * 4; repaint(); return; }   // só faz sentido no Módulo
            if (on) { e.params.xtSmart = true; xtLearnT = 30 * 90; }
            e.params.xtLearn = on; host.changed(); repaint();
        };
        xtClearB.style = Button::Flat; xtClearB.fontSize = 12.5f;
        xtClearB.onClick = [this] { e.params.xtLearn = false; for (auto& n : e.params.xtCount) n = 0; host.changed(); repaint(); };
        for (auto* c : std::initializer_list<juce::Component*>{&xtOn, &xtLearnB, &xtClearB}) addChildComponent(c);
        // --- MIDI
        for (auto* c : std::initializer_list<juce::Component*>{&midiIn, &midiOut, &midiOn, &midiCh, &midiRescan, &mapView}) addChildComponent(c);
        midiOn.get = [this] { return e.params.midiOutOn.load(); }; midiOn.set = [this](bool v) { e.params.midiOutOn = v; }; midiOn.onChange = [this] { host.changed(); };
        for (int c = 1; c <= 16; ++c) midiCh.addItem("Canal " + juce::String(c), c);
        midiCh.onChange = [this] { e.params.midiOutChannel = midiCh.getSelectedId(); host.changed(); };
        midiIn.onChange = [this] { openInput(); saveMidi(); }; midiOut.onChange = [this] { openOutput(); saveMidi(); };
        midiRescan.onClick = [this] { fillDevices(); };
        mapView.setViewedComponent(&map, false); mapView.setScrollBarsShown(true, false);
        map.owner = this;
        // --- LED
        static const juce::uint32 cores[8] = {0xff2fa8ff, 0xff22e6f0, 0xff8dff3a, 0xffffb020, 0xffff3b4e, 0xffff4fc3, 0xff9b5cff, 0xfff2f5ff};
        for (int i = 0; i < 8; ++i) { sw[i].colour = juce::Colour(cores[i]); sw[i].owner = this; addChildComponent(sw[i]); }
        const juce::String ef[4] = {"FIXO", "RESPIRAR", "BATIDA", u8("ARCO-ÍRIS")};
        for (int i = 0; i < 4; ++i) { fx[i].setButtonText(ef[i]); fx[i].style = Button::Tab; fx[i].onClick = [this, i] { leds.effect = i; leds.save(); refresh(); }; addChildComponent(fx[i]); }
        bright.setup("BRILHO", 0.1f, 1, 0.9f, [this] { return leds.brightness; }, [this](float v) { leds.brightness = v; }, pct);
        speed.setup("VELOCIDADE", 0, 1, 0.5f, [this] { return leds.speed; }, [this](float v) { leds.speed = v; }, [](float v) { return v < 0.34f ? juce::String("Lenta") : (v < 0.67f ? u8("Média") : u8("Rápida")); });
        bright.onChange = speed.onChange = [this] { leds.save(); };
        addChildComponent(bright); addChildComponent(speed);
        // --- sistema
        for (auto* b : {&updBtn, &importBtn, &folderBtn}) addChildComponent(b);
        updBtn.style = Button::Outline;
        updBtn.onClick = [this] { if (host.upd.getState() == UpdateChecker::Available) juce::URL(host.upd.downloadPage()).launchInDefaultBrowser(); else host.upd.check(); };
        importBtn.onClick = [this] { host.importSounds(); };
        folderBtn.onClick = [this] { auto d = host.dataDir.getChildFile("Sons"); d.createDirectory(); d.startAsProcess(); };

        loadMidi(); fillDevices(); startThread();
        show(0);
    }
    ~SetupScreen() override {
        signalThreadShouldExit(); stopThread(500);
        if (input) { input->stop(); input.reset(); }
        output.reset();
    }
    std::function<void()> onLedChanged;
    void show(int t) {
        tab = t;
        for (int i = 0; i < 4; ++i) { tabs[i].active = i == t; tabs[i].repaint(); }
        selector.setVisible(t == 0);
        for (int k = 0; k < 3; ++k) { chPrev[k].setVisible(t == 0); chNext[k].setVisible(t == 0); }
        for (int k = 0; k < 2; ++k) { ohPrev[k].setVisible(t == 0); ohNext[k].setVisible(t == 0); }
        for (auto* c : std::initializer_list<juce::Component*>{&alignSl, &alignAuto, &phaseT, &xtOn, &xtLearnB, &xtClearB}) c->setVisible(t == 0);
        if (t != 0) e.params.xtLearn = false;
        for (auto* c : std::initializer_list<juce::Component*>{&midiIn, &midiOut, &midiOn, &midiCh, &midiRescan, &mapView}) c->setVisible(t == 1);
        for (auto& s : sw) s.setVisible(t == 2);
        for (auto& f : fx) f.setVisible(t == 2);
        bright.setVisible(t == 2); speed.setVisible(t == 2);
        for (auto* b : {&updBtn, &importBtn, &folderBtn}) b->setVisible(t == 3);
        if (!UpdateChecker::enabled()) updBtn.setEnabled(false);   // lojas: a atualização vem pela loja
       #if JUCE_IOS || JUCE_ANDROID
        folderBtn.setEnabled(false);                               // celular/tablet não abre pasta (use Importar)
       #endif
        refresh();
    }
    void refresh() override {
        for (int i = 0; i < 4; ++i) { fx[i].active = leds.effect == i; fx[i].repaint(); }
        for (auto& s : sw) s.repaint();
        midiCh.setSelectedId(juce::jlimit(1, 16, e.params.midiOutChannel.load()), juce::dontSendNotification);
        map.refresh();
        if (onLedChanged) onLedChanged();
        repaint();
    }
    void tick() override {
        if (learnedFlag) { learnedFlag = false; map.refresh(); host.changed(); }
        const int st = static_cast<int>(host.upd.getState());
        if (st != lastUpd) { lastUpd = st; updBtn.setButtonText(updText()); repaint(); }
        if (tab == 0) repaint(chRect);
        { const bool aa = e.params.autoAlign.load(); alignAuto.setButtonText(aa ? "CANCELAR" : "AUTO"); alignAuto.active = aa;
          const unsigned ad = e.status.alignDone.load(); if (ad != lastAlignDone) { lastAlignDone = ad; host.changed(); alignSl.repaint(); } }
        if (tab == 2) repaint(previewRect);
        {   // APRENDER VAZAMENTO: para sozinho depois de 90 s; salva quando mede uma batida nova
            const bool ln = e.params.xtLearn.load();
            if (ln && --xtLearnT <= 0) { e.params.xtLearn = false; host.changed(); }
            const unsigned h = e.status.xtLearnHits.load();
            if (h != lastXtHits) { lastXtHits = h; host.changed(); }
            const juce::String bt = ln ? u8("CONCLUIR") : u8("APRENDER");
            if (xtLearnB.getButtonText() != bt) { xtLearnB.setButtonText(bt); xtLearnB.active = ln; xtLearnB.repaint(); }
            if (xtHintT > 0) --xtHintT;
            if (tab == 0) repaint(xtRect);
        }
    }
    void paint(juce::Graphics& g) override {
        auto c = contentRect;
        if (tab == 0) {
            box(g, devRect.toFloat());
            label(g, u8("INTERFACE DE ÁUDIO"), devRect.reduced(18, 12).removeFromTop(22), raj(18.0f), text);
            const double lat = host.latencyMs();
            label(g, u8("LATÊNCIA ") + juce::String(lat, 1).replaceCharacter('.', ',') + " ms", devRect.reduced(18, 12).removeFromTop(22), mono(12.0f), lat > 12.0 ? amber : accent, juce::Justification::centredRight);
            if (lat > 12.0) {   // acima de ~12 ms o baterista sente o atraso
                g.setColour(amber); g.setFont(body(12.0f));
                g.drawFittedText(u8("Latência alta para tocar ao vivo. No Windows, escolha ASIO em \"Audio device type\" (o driver da sua interface) e buffer de 64 a 128. Sem driver ASIO: \"Windows Audio (Low Latency Mode)\"."),
                                 devRect.reduced(18, 14).removeFromBottom(40), juce::Justification::centredLeft, 2);
            }
            {   // Módulo: vazamento entre os triggers
                auto x = xtRect;
                g.setColour(dim.withAlpha(0.35f)); g.fillRect(x.getX(), x.getY() - 8, x.getWidth(), 1);
                auto top = x.removeFromTop(20);
                int n = 0; for (auto& c : e.params.xtCount) if (c.load() > 0) ++n;
                const bool ln = e.params.xtLearn.load(), on = e.params.xtSmart.load();
                label(g, u8("MÓDULO · VAZAMENTO ENTRE TRIGGERS"), top, raj(14.0f), accent);
                if (xtHintT > 0) label(g, u8("troque para o MÓDULO para aprender"), top, mono(12.0f), amber, juce::Justification::centredRight);
                else label(g, !on ? juce::String(u8("desligado")) : (ln ? u8("ouvindo… ") : juce::String()) + juce::String(n) + (n == 1 ? u8(" peça aprendida") : u8(" peças aprendidas")),
                      top, mono(12.0f), !on ? dim : (ln ? amber : accent), juce::Justification::centredRight);
                label(g, u8("FILTRO INTELIGENTE"), xtOn.getBounds().translated(60, 0).withWidth(170), raj(13.0f), on ? text : dim);
                g.setColour(ln ? amber : dim); g.setFont(body(12.0f));
                g.drawFittedText(ln ? u8("Toque cada peça SOZINHA, 3 vezes, uma de cada vez (inclusive pratos com trigger). Depois aperte CONCLUIR.")
                                    : u8("APRENDER mede quanto cada peça vibra os outros triggers. Desligado: vale só o controle CROSSTALK da tela do Módulo."),
                                 x.removeFromBottom(32), juce::Justification::centredLeft, 2);
            }
            box(g, chRect.toFloat());
            auto r = chRect.reduced(18, 12);
            label(g, "CANAIS DO MODO HX", r.removeFromTop(22), raj(18.0f), text);
            const juce::String ttl[3] = {u8("TRIGGER · BUMBO"), "MICROFONE", u8("MIC 2 · ESTÉREO (OPCIONAL)")};
            const juce::Colour cc[3] = {accent, mic, juce::Colour(0xff8fb8d8)};
            for (int k = 0; k < 3; ++k) {
                auto row = chRow(k);
                label(g, ttl[k], row.removeFromTop(18), raj(14.0f), cc[k]);
                row.removeFromTop(6);
                auto f = row.removeFromTop(40).reduced(48, 0);
                g.setColour(field); g.fillRoundedRectangle(f.toFloat(), 10); g.setColour(cc[k]); g.drawRoundedRectangle(f.toFloat().reduced(0.5f), 10, 1);
                const int in = inputOf(k);
                label(g, in < 0 ? u8("NENHUM (MONO + ESTÉREO VIRTUAL)") : "ENTRADA " + juce::String(in + 1), f.reduced(12, 0), mono(13.0f), cc[k]);
                if (in >= 0) wellBar(g, f.reduced(12, 0).removeFromRight(90).withSizeKeepingCentre(90, 8).toFloat(), levelToFrac(e.status.inputLevel[in].load()), cc[k]);
            }
            auto oh = chRow(3);
            label(g, u8("MÓDULO · OVERHEADS (CHIMBAL E PRATOS)"), oh.removeFromTop(18), raj(14.0f), mic);
            oh.removeFromTop(6);
            for (int k = 0; k < 2; ++k) {
                auto f = oh.removeFromLeft(oh.getWidth() / (2 - k)).reduced(k == 0 ? 0 : 6, 0).withHeight(40).reduced(44, 0);
                g.setColour(field); g.fillRoundedRectangle(f.toFloat(), 10); g.setColour(mic.withAlpha(0.6f)); g.drawRoundedRectangle(f.toFloat().reduced(0.5f), 10, 1);
                label(g, (k == 0 ? u8("E · ") : u8("D · ")) + "IN " + juce::String((k == 0 ? e.params.ohInputL : e.params.ohInputR).load() + 1), f, mono(12.5f), mic, juce::Justification::centred);
            }
            { auto al = chRow(4);
              label(g, u8("ALINHAMENTO MIC ↔ TRIGGER"), al.removeFromTop(18), raj(14.0f), accent);
              const float am = e.params.alignMs.load();
              const juce::String st = e.params.autoAlign.load() ? u8("Toque o bumbo… ") + juce::String(e.status.alignHits.load()) + "/6"
                                                                 : (am > 0.05f ? "mic +" : (am < -0.05f ? "kit +" : "")) + juce::String(std::abs(am), 1).replaceCharacter('.', ',') + " ms";
              label(g, st, alignSl.getBounds().translated(0, -22).withHeight(18).withTrimmedLeft(alignSl.getWidth() - 200), mono(12.0f), e.params.autoAlign.load() ? amber : accent, juce::Justification::centredRight);
              label(g, "FASE", phaseT.getBounds().translated(-46, 0).withWidth(42), raj(12.5f), dim, juce::Justification::centredRight); }
            label(g, u8("No Módulo: toque numa peça e use ENTRADA ▾ (ou DETECTAR) para ligar ela a qualquer entrada."), chRect.reduced(18, 12).removeFromBottom(18), body(12.0f), dim);
        } else if (tab == 1) {
            box(g, c.toFloat());
            auto r = c.reduced(18, 12);
            label(g, "MIDI", r.removeFromTop(22), raj(18.0f), text);
            label(g, "ENTRADA", midiIn.getBounds().translated(0, -18).withHeight(16), raj(13.0f), muted);
            label(g, u8("SAÍDA"), midiOut.getBounds().translated(0, -18).withHeight(16), raj(13.0f), muted);
            label(g, "ENVIAR BATIDAS", midiOn.getBounds().translated(-130, 0).withWidth(124), raj(13.0f), muted, juce::Justification::centredRight);
            label(g, u8("MAP · NOTA DE CADA PEÇA"), mapView.getBounds().translated(0, -22).withHeight(18), raj(14.0f), text);
        } else if (tab == 2) {
            box(g, ledRect.toFloat());
            auto r = ledRect.reduced(20, 14);
            label(g, "FITA DE LED", r.removeFromTop(22), raj(18.0f), text);
            label(g, "Luzes da moldura e cor da tela", r.removeFromTop(22).withTrimmedTop(0), body(12.0f), dim);
            label(g, "EFEITO", fx[0].getBounds().translated(0, -20).withHeight(16), raj(13.5f), text);
            g.setColour(leds.colour.withAlpha(leds.brightness)); g.fillRoundedRectangle(previewRect.toFloat(), 7);
            box(g, infoRect.toFloat());
            auto ir = infoRect.reduced(20, 14);
            label(g, "CORES DA TELA", ir.removeFromTop(22), raj(18.0f), text); ir.removeFromTop(10);
            g.setColour(muted); g.setFont(body(13.0f));
            g.drawFittedText(u8("A tela acompanha a cor da fita de LED: botões, medidores e destaques mudam juntos.\n\nNo efeito Batida, a fita pisca a cada toque (bumbo, caixa…)."), ir, juce::Justification::topLeft, 8);
        } else {
            box(g, c.toFloat());
            auto r = c.reduced(20, 14);
            label(g, "SISTEMA", r.removeFromTop(22), raj(18.0f), text); r.removeFromTop(14);
            auto row = [&](const juce::String& a, const juce::String& b, juce::Colour bc) {
                auto rr = r.removeFromTop(40).withWidth(juce::jmin(560, r.getWidth()));
                g.setColour(field); g.fillRoundedRectangle(rr.toFloat(), 9); g.setColour(juce::Colour(0xff22262a)); g.drawRoundedRectangle(rr.toFloat(), 9, 1);
                label(g, a, rr.reduced(12, 0), body(13.0f), muted); label(g, b, rr.reduced(12, 0), mono(12.5f), bc, juce::Justification::centredRight);
                r.removeFromTop(8);
            };
            row(u8("Versão"), u8("Nexus MDK1 · ") + JUCE_APPLICATION_VERSION_STRING, text);
            row(u8("Atualizações"), updText(), host.upd.getState() == UpdateChecker::Available ? accent : text);
            row("Sons instalados", juce::String(e.soundBank().size()), text);
           #if JUCE_ASIO
            row("ASIO", u8("tecnologia e marca da Steinberg Media Technologies GmbH"), muted);
           #endif
        }
    }
    void resized() override {
        auto r = getLocalBounds();
        auto t = r.removeFromTop(46); r.removeFromTop(10);
        const int w = (t.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i) tabs[i].setBounds(t.getX() + i * (w + 6), t.getY(), w, 46);
        contentRect = r;
        // áudio
        devRect = r.withWidth(r.getWidth() * 55 / 100); chRect = r.withTrimmedLeft(devRect.getWidth() + 10);
        selector.setBounds(devRect.reduced(14, 10).withTrimmedTop(32));
        for (int k = 0; k < 3; ++k) { auto row = chRow(k); row.removeFromTop(24); auto f = row.removeFromTop(40); chPrev[k].setBounds(f.removeFromLeft(40)); chNext[k].setBounds(f.removeFromRight(40)); }
        { auto oh = chRow(3); oh.removeFromTop(24); oh = oh.removeFromTop(40);
          for (int k = 0; k < 2; ++k) { auto f = oh.removeFromLeft(oh.getWidth() / (2 - k)).reduced(k == 0 ? 0 : 6, 0); ohPrev[k].setBounds(f.removeFromLeft(40)); ohNext[k].setBounds(f.removeFromRight(40)); } }
        { xtRect = devRect.reduced(18, 14); xtRect.removeFromBottom(46); xtRect = xtRect.removeFromBottom(100);
          auto row = xtRect.withTrimmedTop(24).removeFromTop(38);
          xtOn.setBounds(row.removeFromLeft(52).withSizeKeepingCentre(52, 26)); row.removeFromLeft(180);
          xtClearB.setBounds(row.removeFromRight(86).withSizeKeepingCentre(86, 32)); row.removeFromRight(8);
          xtLearnB.setBounds(row.removeFromRight(juce::jmin(210, row.getWidth())).withSizeKeepingCentre(juce::jmin(210, row.getWidth()), 34)); }
        { auto al = chRow(4); al.removeFromTop(24); al = al.removeFromTop(40);
          phaseT.setBounds(al.removeFromRight(52).withSizeKeepingCentre(52, 26)); al.removeFromRight(56);
          alignAuto.setBounds(al.removeFromRight(110).withSizeKeepingCentre(110, 34)); al.removeFromRight(12);
          alignSl.setBounds(al.withSizeKeepingCentre(al.getWidth(), 34)); }
        // MIDI
        { auto m = r.reduced(18, 12); m.removeFromTop(48);
          auto row = m.removeFromTop(36);
          midiIn.setBounds(row.removeFromLeft(320)); row.removeFromLeft(16); midiOut.setBounds(row.removeFromLeft(320)); row.removeFromLeft(16);
          midiCh.setBounds(row.removeFromLeft(130)); row.removeFromLeft(150); midiOn.setBounds(row.removeFromLeft(48).withSizeKeepingCentre(48, 26)); row.removeFromLeft(16);
          midiRescan.setBounds(row.removeFromLeft(130));
          m.removeFromTop(34); mapView.setBounds(m);
          map.setSize(m.getWidth() - 14, map.heightFor()); }
        // LED
        ledRect = r.withWidth(r.getWidth() * 58 / 100); infoRect = r.withTrimmedLeft(ledRect.getWidth() + 10);
        { auto l = ledRect.reduced(20, 14); l.removeFromTop(52);
          auto sw1 = l.removeFromTop(54), sw2 = (l.removeFromTop(10), l.removeFromTop(54));
          const int sw8 = (sw1.getWidth() - 30) / 4;
          for (int i = 0; i < 8; ++i) sw[i].setBounds((i < 4 ? sw1 : sw2).getX() + (i % 4) * (sw8 + 10), (i < 4 ? sw1 : sw2).getY(), sw8, 54);
          l.removeFromTop(36); auto fr = l.removeFromTop(46); const int fw = (fr.getWidth() - 24) / 4;
          for (int i = 0; i < 4; ++i) fx[i].setBounds(fr.getX() + i * (fw + 8), fr.getY(), fw, 46);
          l.removeFromTop(14); bright.setBounds(l.removeFromTop(46)); l.removeFromTop(10); speed.setBounds(l.removeFromTop(46)); l.removeFromTop(14);
          previewRect = l.removeFromTop(14); }
        // sistema
       #if JUCE_ASIO
        constexpr int sysRows = 4;
       #else
        constexpr int sysRows = 3;
       #endif
        { auto s = r.reduced(20, 14); s.removeFromTop(36 + sysRows * 48 + 10);
          auto b = s.removeFromTop(46).withWidth(juce::jmin(560, s.getWidth()));
          updBtn.setBounds(b); s.removeFromTop(10);
          auto b2 = s.removeFromTop(46).withWidth(juce::jmin(560, s.getWidth()));
          importBtn.setBounds(b2.removeFromLeft(b2.getWidth() / 2 - 5)); b2.removeFromLeft(10); folderBtn.setBounds(b2); }
    }
    void pickColour(juce::Colour c) { leds.colour = c; leds.save(); refresh(); }
    LedSettings& leds;

private:
    juce::Rectangle<int> chRow(int k) const { auto r = chRect.reduced(18, 12); r.removeFromTop(34); return r.withTrimmedTop(k * 92).withHeight(86); }
    int inputOf(int k) const { return k == 0 ? e.params.eadTrigInput.load() : (k == 1 ? e.params.eadMicInput.load() : e.params.eadMic2Input.load()); }
    void stepIn(int k, int d) {   // troca a entrada; se outra função já usa a nova, as duas trocam de lugar (ex.: trigger 2 ↔ mic 1)
        const int nIn = host.numInputs();
        const int lo = k == 2 ? -1 : 0;
        const int old = inputOf(k);
        int v = old + d;
        if (v >= nIn) v = lo;
        if (v < lo) v = nIn - 1;
        auto ref = [this](int q) -> std::atomic<int>& { return q == 0 ? e.params.eadTrigInput : (q == 1 ? e.params.eadMicInput : e.params.eadMic2Input); };
        if (k == 2) {   // mic 2 (opcional): pula as entradas do trigger e do mic principal
            for (int i = 0; i < nIn + 1 && v >= 0 && (v == inputOf(0) || v == inputOf(1)); ++i) { v += d; if (v >= nIn) v = -1; if (v < -1) v = nIn - 1; }
        } else {
            const int other = k == 0 ? 1 : 0;
            if (inputOf(other) == v) ref(other) = old;   // trigger e microfone trocam de lugar
            if (inputOf(2) == v) ref(2) = -1;
        }
        ref(k) = v;
        host.changed(); repaint();
    }
    juce::String updText() const {
        if (!UpdateChecker::enabled()) {
           #if JUCE_IOS
            return u8("Pela App Store");
           #else
            return u8("Pela Google Play");
           #endif
        }
        switch (host.upd.getState()) {
            case UpdateChecker::Checking: return u8("Verificando…");
            case UpdateChecker::UpToDate: return u8("✓ Em dia");
            case UpdateChecker::Available: return u8("⬇ Nova versão ") + host.upd.latestVersion();
            case UpdateChecker::Failed: return u8("↻ Verificar atualizações");
            default: return u8("↻ Verificar atualizações");
        }
    }
    // ---- MIDI (entrada toca as peças, saída envia as batidas)
    struct MapList : public juce::Component {
        SetupScreen* owner = nullptr;
        struct Row { juce::String name; bool zone; int idx; Button minus{"-"}, plus{"+"}, learn{"APRENDER"}; };
        std::vector<std::unique_ptr<Row>> rows;
        MapList() {
            for (int i = 0; i < nexus::kNumPads + nexus::kNumZones; ++i) {
                auto r = std::make_unique<Row>(); const bool z = i >= nexus::kNumPads; r->zone = z; r->idx = z ? i - nexus::kNumPads : i;
                r->name = (z ? u8("HX · ") : u8("MÓDULO · ")) + (z ? zoneName(r->idx) : padName(r->idx));
                for (auto* b : {&r->minus, &r->plus, &r->learn}) { b->fontSize = 13.0f; addAndMakeVisible(b); }
                auto* rp = r.get();
                r->minus.onClick = [this, rp] { note(rp) = juce::jlimit(0, 127, note(rp).load() - 1); owner->host.changed(); repaint(); };
                r->plus.onClick = [this, rp] { note(rp) = juce::jlimit(0, 127, note(rp).load() + 1); owner->host.changed(); repaint(); };
                r->learn.onClick = [this, rp] { owner->learnRow = owner->learnRow.load() == rp ? nullptr : rp; refresh(); };
                rows.push_back(std::move(r));
            }
        }
        std::atomic<int>& note(Row* r) { return r->zone ? owner->e.params.midiZoneNote[r->idx] : owner->e.params.midiNote[r->idx]; }
        int heightFor() const { return ((static_cast<int>(rows.size()) + 1) / 2) * 44; }
        void refresh() { for (auto& r : rows) { r->learn.active = owner && owner->learnRow.load() == r.get(); r->learn.setButtonText(r->learn.active ? u8("TOQUE…") : "APRENDER"); r->learn.repaint(); } repaint(); }
        juce::Rectangle<int> cell(int i) const { const int half = (static_cast<int>(rows.size()) + 1) / 2, col = i / half, row = i % half, w = (getWidth() - 12) / 2; return {col * (w + 12), row * 44, w, 38}; }
        void resized() override {
            for (size_t i = 0; i < rows.size(); ++i) {
                auto c = cell(static_cast<int>(i)).reduced(6, 4);
                rows[i]->learn.setBounds(c.removeFromRight(96)); c.removeFromRight(8);
                rows[i]->plus.setBounds(c.removeFromRight(30)); c.removeFromRight(70); rows[i]->minus.setBounds(c.removeFromRight(30));
            }
        }
        void paint(juce::Graphics& g) override {
            static const char* nm[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            for (size_t i = 0; i < rows.size(); ++i) {
                auto c = cell(static_cast<int>(i));
                g.setColour(field); g.fillRoundedRectangle(c.toFloat(), 8); g.setColour(juce::Colour(0xff22262a)); g.drawRoundedRectangle(c.toFloat(), 8, 1);
                label(g, rows[i]->name, c.reduced(12, 0), raj(14.0f), rows[i]->zone ? mic : text);
                const int n = note(rows[i].get()).load();
                auto nb = rows[i]->minus.getBounds().withX(rows[i]->minus.getRight()).withWidth(70);
                label(g, juce::String(nm[n % 12]) + juce::String(n / 12 - 2) + " (" + juce::String(n) + ")", nb, mono(12.0f), accent, juce::Justification::centred);
            }
        }
    };
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
        if (!m.isNoteOn()) return;
        const int note = m.getNoteNumber();
        if (auto* lr = learnRow.load()) { map.note(lr) = note; learnRow = nullptr; learnedFlag = true; return; }
        const int vel = juce::jmax(1, static_cast<int>(m.getFloatVelocity() * 1000.0f));
        if (isHx(e)) { for (int z = 0; z < nexus::kNumZones; ++z) if (e.params.midiZoneNote[z].load() == note) e.params.manualZone[z] = vel; }
        else for (int p = 0; p < nexus::kNumPads; ++p) if (e.params.midiNote[p].load() == note) e.params.manualHit[p] = vel;
    }
    void run() override {
        struct Off { double at; int ch, note; };
        std::vector<Off> offs;
        while (!threadShouldExit()) {
            nexus::EngineStatus::HitEvent ev;
            const bool on = e.params.midiOutOn.load();
            while (e.status.popHit(ev)) {
                if (!on) continue;
                const int note = ev.zone ? e.params.midiZoneNote[ev.idx].load() : e.params.midiNote[ev.idx].load();
                const int ch = juce::jlimit(1, 16, e.params.midiOutChannel.load());
                const int vel = juce::jlimit(1, 127, static_cast<int>(ev.vel * 127.0f + 0.5f));
                const juce::ScopedLock sl(outLock);
                if (output) { output->sendMessageNow(juce::MidiMessage::noteOn(ch, note, static_cast<juce::uint8>(vel))); offs.push_back({juce::Time::getMillisecondCounterHiRes() + 60.0, ch, note}); }
            }
            const double now = juce::Time::getMillisecondCounterHiRes();
            for (size_t i = 0; i < offs.size();) {
                if (offs[i].at <= now) { const juce::ScopedLock sl(outLock); if (output) output->sendMessageNow(juce::MidiMessage::noteOff(offs[i].ch, offs[i].note)); offs.erase(offs.begin() + static_cast<long>(i)); }
                else ++i;
            }
            wait(1);
        }
    }
    void fillDevices() {
        inDevs = juce::MidiInput::getAvailableDevices(); outDevs = juce::MidiOutput::getAvailableDevices();
        midiIn.clear(juce::dontSendNotification); midiOut.clear(juce::dontSendNotification);
        midiIn.addItem("(nenhuma)", 1); midiOut.addItem("(nenhuma)", 1);
        for (int i = 0; i < inDevs.size(); ++i) midiIn.addItem(inDevs[i].name, i + 2);
        for (int i = 0; i < outDevs.size(); ++i) midiOut.addItem(outDevs[i].name, i + 2);
        int si = 1, so = 1;
        for (int i = 0; i < inDevs.size(); ++i) if (inDevs[i].identifier == savedIn) si = i + 2;
        for (int i = 0; i < outDevs.size(); ++i) if (outDevs[i].identifier == savedOut) so = i + 2;
        midiIn.setSelectedId(si, juce::dontSendNotification); midiOut.setSelectedId(so, juce::dontSendNotification);
        openInput(); openOutput();
    }
    void openInput() {
        if (input) { input->stop(); input.reset(); }
        const int id = midiIn.getSelectedId();
        if (id >= 2 && id - 2 < inDevs.size()) { input = juce::MidiInput::openDevice(inDevs[id - 2].identifier, this); if (input) input->start(); }
    }
    void openOutput() {
        const juce::ScopedLock sl(outLock); output.reset();
        const int id = midiOut.getSelectedId();
        if (id >= 2 && id - 2 < outDevs.size()) output = juce::MidiOutput::openDevice(outDevs[id - 2].identifier);
    }
    void saveMidi() {
        juce::XmlElement x("MidiSettings");
        const int i = midiIn.getSelectedId(), o = midiOut.getSelectedId();
        x.setAttribute("in", i >= 2 && i - 2 < inDevs.size() ? inDevs[i - 2].identifier : juce::String());
        x.setAttribute("out", o >= 2 && o - 2 < outDevs.size() ? outDevs[o - 2].identifier : juce::String());
        host.dataDir.createDirectory(); x.writeTo(host.dataDir.getChildFile("midi.xml"));
    }
    void loadMidi() { if (auto x = juce::XmlDocument::parse(host.dataDir.getChildFile("midi.xml"))) { savedIn = x->getStringAttribute("in"); savedOut = x->getStringAttribute("out"); } }

    struct Swatch : public juce::Component {
        juce::Colour colour; SetupScreen* owner = nullptr;
        void paint(juce::Graphics& g) override {
            auto r = getLocalBounds().toFloat().reduced(1);
            const bool s = owner && owner->leds.colour == colour;
            g.setColour(field); g.fillRoundedRectangle(r, 12);
            if (s) { g.setColour(colour.withAlpha(0.4f)); g.fillRoundedRectangle(r.expanded(1), 12); }
            g.setColour(s ? juce::Colours::white : edge2); g.drawRoundedRectangle(r, 12, s ? 2.0f : 1.0f);
            g.setColour(colour); g.fillRoundedRectangle(r.reduced(6), 7);
        }
        void mouseUp(const juce::MouseEvent&) override { if (owner) owner->pickColour(colour); }
    };

    int tab = 0, lastUpd = -1;
    Button tabs[4];
    juce::Rectangle<int> contentRect, devRect, chRect, ledRect, infoRect, previewRect;
    juce::AudioDeviceSelectorComponent selector;
    Button chPrev[3]{Button{u8("‹")}, Button{u8("‹")}, Button{u8("‹")}}, chNext[3]{Button{u8("›")}, Button{u8("›")}, Button{u8("›")}};
    Button ohPrev[2]{Button{u8("‹")}, Button{u8("‹")}}, ohNext[2]{Button{u8("›")}, Button{u8("›")}};
    Slider alignSl;
    Button alignAuto{"AUTO"};
    Toggle phaseT, xtOn;
    Button xtLearnB{u8("APRENDER")}, xtClearB{u8("APAGAR")};
    juce::Rectangle<int> xtRect;
    int xtLearnT = 0, xtHintT = 0; unsigned lastXtHits = 0;
    unsigned lastAlignDone = 0;
    juce::ComboBox midiIn, midiOut, midiCh;
    Toggle midiOn;
    Button midiRescan{"PROCURAR"};
    juce::Viewport mapView;
    MapList map;
    std::atomic<MapList::Row*> learnRow{nullptr};
    std::atomic<bool> learnedFlag{false};
    juce::Array<juce::MidiDeviceInfo> inDevs, outDevs;
    juce::String savedIn, savedOut;
    std::unique_ptr<juce::MidiInput> input;
    std::unique_ptr<juce::MidiOutput> output;
    juce::CriticalSection outLock;
    Swatch sw[8];
    Button fx[4];
    Slider bright, speed;
    Button updBtn{u8("↻ VERIFICAR ATUALIZAÇÕES")}, importBtn{"IMPORTAR SONS (WAV)"}, folderBtn{"ABRIR PASTA DE SONS"};
};

// ============================================================================ a tela inteira
// ============================================================================ GRAVAR (mini DAW: grava o som pronto, as faixas e o MIDI)
class RecScreen : public Screen, private juce::Timer {
public:
    explicit RecScreen(Host& h) : Screen(h), rec(*h.rec) {
        for (auto* b : std::initializer_list<juce::Component*>{&bStart, &bPlay, &bStop, &bRec, &bDn, &bUp, &bShare, &bExport, &bPgUp, &bPgDn, &f0, &f1, &f2})
            addAndMakeVisible(b);
        for (auto* c : std::initializer_list<juce::Component*>{&tClick, &tCount, &tLoop, &som, &lanes}) addAndMakeVisible(c);
        bStart.onClick = [this] { if (rec.testActive()) rec.seekTest(0); rec.toStart(); repaint(); };
        bPlay.onClick = [this] {
            if (rec.testActive()) { if (rec.testPlaying()) rec.stopTest(); else rec.playTest(false); }
            else rec.togglePlay();
            repaint(); };
        bFile.style = Button::Outline; bFile.fontSize = 12.5f; addAndMakeVisible(bFile);
        bFile.onClick = [this] { if (rec.testActive()) { rec.clearTestFile(); status.clear(); refresh(); } else chooseTestFile(); };
        bStop.onClick = [this] { stopAll(); };
        bPlay.lit = [this] { return rec.getState() == Recorder::Playing || rec.testPlaying(); };
        bRec.onClick = [this] {
            const int st = rec.getState();
            if (st == Recorder::Recording || st == Recorder::CountIn) { stopAll(); return; }
            if (host.dm.getCurrentAudioDevice() == nullptr) { status = u8("Ligue a interface de áudio em Setup › Áudio"); repaint(); return; }
            rec.resetPeak();
            if (rec.testActive()) {   // gravando o teste: começa junto com o arquivo, sem contagem
                const bool cnt = rec.countOn.load(); rec.countOn = false;
                rec.stopTest(); rec.record(); rec.countOn = cnt; rec.playTest(true);
            } else rec.record();
            status.clear(); refresh();
        };
        bStart.kind = 0; bPlay.kind = 1; bStop.kind = 2;
        bDn.onClick = [this] { rec.bpm = juce::jmax(40, rec.bpm.load() - 1); repaint(); };
        bUp.onClick = [this] { rec.bpm = juce::jmin(240, rec.bpm.load() + 1); repaint(); };
        bDn.fontSize = bUp.fontSize = 20.0f;
        tClick.get = [this] { return rec.clickOn.load(); }; tClick.set = [this](bool v) { rec.clickOn = v; };
        tCount.get = [this] { return rec.countOn.load(); }; tCount.set = [this](bool v) { rec.countOn = v; };
        tLoop.get = [this] { return rec.loopOn.load(); };   tLoop.set = [this](bool v) { rec.loopOn = v; };
        for (auto* t : {&tClick, &tCount, &tLoop}) t->onChange = [this] { repaint(); };
        som.a = "PRONTO"; som.b = "SECO";
        som.get = [this] { return rec.dryOn.load() ? 1 : 0; }; som.set = [this](int v) { rec.dryOn = v == 1; };
        som.onChange = [this] { repaint(); };
        f0.setButtonText("WAV 24 bits"); f1.setButtonText("WAV 16 bits"); f2.setButtonText("OGG");
        int fi = 0;
        for (auto* b : {&f0, &f1, &f2}) { b->style = Button::Tab; b->fontSize = 13.0f; b->rajFont = false; b->onClick = [this, fi] { format = fi; layoutFormat(); }; ++fi; }
        bExport.style = Button::Filled; bExport.fontSize = 15.0f;
        bExport.onClick = [this] { doExport(); };
       #if JUCE_ANDROID || JUCE_IOS
        bShare.setButtonText("COMPARTILHAR");
       #else
        bShare.setButtonText("ABRIR PASTA");
       #endif
        bShare.onClick = [this] { share(); };
        bPgUp.onClick = [this] { takePage = juce::jmax(0, takePage - 1); repaint(); };
        bPgDn.onClick = [this] { if ((takePage + 1) * 3 < static_cast<int>(rec.takes.size())) ++takePage; repaint(); };
        bPgUp.fontSize = bPgDn.fontSize = 15.0f;
        lanes.owner = this;
        layoutFormat();
    }
    ~RecScreen() override { stopTimer(); }

    void refresh() override {
        bFile.setButtonText(rec.testActive() ? "USAR INTERFACE" : "TESTAR ARQUIVO"); bFile.active = rec.testActive();
        if (rec.takesHx.load() != (isHx(e) ? 1 : 0)) status.clear();
        rec.syncMode();
        tracks = rec.tracksFor(isHx(e));
        lanes.build();
        if (rec.curTake < 0 && !rec.takes.empty() && rec.getState() == Recorder::Idle) rec.select(0);
        takePage = juce::jlimit(0, juce::jmax(0, (static_cast<int>(rec.takes.size()) - 1) / 3), takePage);
        resized(); repaint(); lanes.repaint();
    }
    void visibilityChanged() override { if (isVisible()) startTimerHz(30); else stopTimer(); }

    void paint(juce::Graphics& g) override {
        const int st = rec.getState();
        const bool recOn = st == Recorder::Recording || st == Recorder::CountIn;
        box(g, transRect.toFloat(), edge2);
        box(g, ctrlRect.toFloat(), edge2);
        // botão REC (vermelho)
        { auto r = bRec.getBounds().toFloat();
          g.setColour(recOn ? red.withAlpha(0.22f) : juce::Colour(0xff1a1c20)); g.fillRoundedRectangle(r, 12);
          if (recOn) { g.setColour(red.withAlpha(0.35f)); g.drawRoundedRectangle(r.expanded(2), 13, 3); }
          g.setColour(recOn ? red : juce::Colour(0xff4a2026)); g.drawRoundedRectangle(r.reduced(1), 12, 2);
          auto d = juce::Rectangle<float>(22, 22).withCentre({r.getX() + 26, r.getCentreY()});
          if (st != Recorder::CountIn || (juce::Time::getMillisecondCounter() / 250) % 2) { g.setColour(red.withAlpha(0.45f)); g.fillEllipse(d.expanded(4)); }
          g.setColour(red); g.fillEllipse(d);
          label(g, "REC", r.toNearestInt().withTrimmedLeft(46), raj(17.0f), recOn ? juce::Colour(0xffffd5d9) : text); }
        // display (tempo)
        { auto d = lcdRect.toFloat();
          g.setColour(lcd); g.fillRoundedRectangle(d, 12);
          g.setColour(juce::Colours::white.withAlpha(0.018f)); for (float y = d.getY(); y < d.getBottom(); y += 3) g.fillRect(d.getX(), y, d.getWidth(), 1.0f);
          g.setColour(juce::Colour(0xff1c2633)); g.drawRoundedRectangle(d.reduced(1), 12, 2);
          juce::String tag = "PARADO"; juce::Colour tc = lcdDim;
          const bool test = rec.testActive();
          if (test && st != Recorder::Recording) { tag = rec.testPlaying() ? u8("▶ ARQUIVO") : "ARQUIVO"; tc = amber; }
          else if (st == Recorder::CountIn) { tag = "CONTAGEM"; tc = amber; }
          else if (st == Recorder::Recording) { tag = u8("● GRAVANDO"); tc = red; }
          else if (st == Recorder::Playing) { tag = u8("▶ TOCANDO"); tc = juce::Colour(0xff2fe36a); }
          auto tg = juce::Rectangle<float>(d.getX() + 14, d.getY() + 10, static_cast<float>(mono(11.0f).getStringWidth(tag)) + 14, 18);
          g.setColour(tc); g.fillRoundedRectangle(tg, 4);
          label(g, tag, tg.toNearestInt(), mono(11.0f), juce::Colour(0xff0a0a0a), juce::Justification::centred);
          const juce::String sub = test ? rec.testFileName() + u8(" · ") + juce::String(rec.testChannels()) + (rec.testChannels() == 1 ? " canal" : " canais")
                                   : (isHx(e) ? juce::String("Modo HX") : u8("Bateria eletrônica")) + u8(" · ") + (recOn ? u8("novo take") : (rec.curTake >= 0 ? rec.curName : u8("sem take")));
          label(g, sub, juce::Rectangle<int>(static_cast<int>(tg.getRight()) + 8, static_cast<int>(tg.getY()), lcdRect.getRight() - static_cast<int>(tg.getRight()) - 20, 18), mono(11.0f), lcdDim);
          const double s = (test && st != Recorder::Recording && st != Recorder::CountIn) ? rec.testPosition() : rec.seconds();
          const auto c = recOn ? juce::Colour(0xffff6b78) : (test ? amber : accent);
          g.setColour(c.withAlpha(0.35f)); g.setFont(mono(30.0f));
          label(g, timeText(s), juce::Rectangle<int>(lcdRect.getX() + 14, lcdRect.getY() + 32, 190, 36), mono(30.0f), c);
          const double beat = s * rec.bpm.load() / 60.0;
          const juce::String bb = beat < 0 ? juce::String(juce::jmin(4, static_cast<int>(std::ceil(-beat)))) + "..." : "COMP " + juce::String(static_cast<int>(beat / 4) + 1) + u8(" · ") + juce::String(static_cast<int>(beat) % 4 + 1);
          label(g, bb, juce::Rectangle<int>(lcdRect.getX() + 196, lcdRect.getY() + 40, lcdRect.getWidth() - 206, 26), mono(13.0f), lcdDim); }
        // BPM e chaves
        label(g, "BPM", juce::Rectangle<int>(bDn.getX(), ctrlRect.getY() + 8, bUp.getRight() - bDn.getX(), 14), raj(12.0f), dim, juce::Justification::centred);
        label(g, juce::String(rec.bpm.load()), juce::Rectangle<int>(bDn.getRight(), bDn.getY(), bUp.getX() - bDn.getRight(), bDn.getHeight()), mono(20.0f), accent, juce::Justification::centred);
        auto tl = [&](juce::Component& t, const char* n, bool on) {
            label(g, u8(n), juce::Rectangle<int>(t.getX() - 20, ctrlRect.getY() + 8, t.getWidth() + 40, 14), raj(12.0f), on ? accent : dim, juce::Justification::centred); };
        tl(tClick, "CLICK", rec.clickOn.load()); tl(tCount, "CONTAGEM", rec.countOn.load()); tl(tLoop, "LOOP", rec.loopOn.load());
        label(g, "SOM GRAVADO", juce::Rectangle<int>(som.getX(), ctrlRect.getY() + 8, som.getWidth(), 14), raj(12.0f), dim, juce::Justification::centred);
        // takes
        box(g, takesRect.toFloat(), edge2);
        label(g, "TAKES", takesRect.reduced(12, 0).withTrimmedTop(8).withHeight(20), raj(14.5f), text);
        const int nT = static_cast<int>(rec.takes.size());
        label(g, "(" + juce::String(nT) + ")", juce::Rectangle<int>(takesRect.getX() + 70, takesRect.getY() + 8, 40, 20), mono(11.0f), dim);
        for (int r = 0; r < 3; ++r) {
            const int i = takePage * 3 + r;
            auto rr = takeRow(r).toFloat();
            if (i >= nT) { if (nT == 0 && r == 0) label(g, u8("Toque em REC para gravar o primeiro take"), rr.toNearestInt().reduced(10, 0), body(12.5f), dim); continue; }
            const auto& t = rec.takes[static_cast<size_t>(i)];
            const bool sel = i == rec.curTake;
            g.setColour(sel ? juce::Colours::black.withAlpha(0.55f) : field); g.fillRoundedRectangle(rr, 8);
            g.setColour(sel ? accent : juce::Colour(0xff22262a)); g.drawRoundedRectangle(rr.reduced(0.5f), 8, 1);
            led(g, {rr.getX() + 14, rr.getCentreY()}, 8, accent, sel);
            label(g, t.name, rr.toNearestInt().withTrimmedLeft(28).withTrimmedRight(96), raj(14.5f), text);
            label(g, timeText(t.seconds).upToLastOccurrenceOf(".", false, false), rr.toNearestInt().withTrimmedRight(30), mono(11.5f), muted, juce::Justification::centredRight);
            label(g, u8("★"), rr.toNearestInt().withTrimmedRight(10), body(14.0f), t.fav ? amber : juce::Colour(0xff3a3f45), juce::Justification::centredRight);
        }
        // exportar
        box(g, expRect.toFloat(), edge2);
        label(g, "EXPORTAR", expRect.reduced(14, 0).withTrimmedTop(8).withHeight(20), raj(14.5f), text);
        label(g, status.isNotEmpty() ? status : exportHint(), juce::Rectangle<int>(expRect.getX() + 104, expRect.getY() + 8, expRect.getWidth() - 118, 20),
              mono(11.0f), status.isNotEmpty() ? statusCol : dim);
        const char* en[3] = {"MIX ESTÉREO", "FAIXAS SEPARADAS", "MIDI (.mid)"};
        const juce::String es[3] = {u8("Um arquivo, som pronto"), isHx(e) ? u8("Mic, kit e trigger") : u8("Um arquivo por grupo"), u8("Para usar na sua DAW")};
        for (int k = 0; k < 3; ++k) {
            auto r = optRect(k).toFloat();
            const bool on = opt[k];
            g.setColour(on ? juce::Colours::black.withAlpha(0.55f) : field); g.fillRoundedRectangle(r, 8);
            g.setColour(on ? accent : edge2); g.drawRoundedRectangle(r.reduced(0.5f), 8, 1);
            auto cb = juce::Rectangle<float>(18, 18).withCentre({r.getX() + 19, r.getCentreY()});
            g.setColour(on ? accent : juce::Colours::transparentBlack); g.fillRoundedRectangle(cb, 4);
            g.setColour(on ? accent : edge2); g.drawRoundedRectangle(cb, 4, 2);
            if (on) label(g, u8("✓"), cb.toNearestInt(), body(13.0f, true), juce::Colour(0xff0a0a0a), juce::Justification::centred);
            label(g, u8(en[k]), r.toNearestInt().withTrimmedLeft(36).withTrimmedTop(4).withHeight(20), raj(13.5f), text);
            label(g, es[k], r.toNearestInt().withTrimmedLeft(36).withTrimmedTop(22).withHeight(14), body(10.5f), dim);
        }
        { auto fr = juce::Rectangle<float>(static_cast<float>(f0.getX() - 3), static_cast<float>(f0.getY() - 3), static_cast<float>(f2.getRight() - f0.getX() + 6), static_cast<float>(f0.getHeight() + 6));
          g.setColour(well); g.fillRoundedRectangle(fr, 9); }
        // nível
        box(g, lvlRect.toFloat(), edge2);
        label(g, u8("NÍVEL DE GRAVAÇÃO"), lvlRect.reduced(12, 0).withTrimmedTop(8).withHeight(20), raj(14.0f), text);
        for (int k = 0; k < 2; ++k) {
            auto r = juce::Rectangle<float>(static_cast<float>(lvlRect.getX() + 28), static_cast<float>(lvlRect.getY() + 38 + k * 18), static_cast<float>(lvlRect.getWidth() - 40), 9);
            label(g, k == 0 ? "E" : "D", juce::Rectangle<int>(lvlRect.getX() + 12, static_cast<int>(r.getY()) - 3, 14, 14), mono(11.0f), dim);
            g.setColour(well); g.fillRoundedRectangle(r, 2);
            const float f = levelToFrac(meter[k]);
            auto fill = r.withWidth(r.getWidth() * f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2fe36a), r.getX(), 0, juce::Colour(0xffff4b3e), r.getRight(), 0, false));
            g.fillRect(fill);
            g.setColour(juce::Colours::black.withAlpha(0.55f)); for (float x = r.getX() + 4; x < fill.getRight(); x += 4) g.fillRect(x, r.getY(), 1.0f, r.getHeight());
        }
        const float pk = rec.peakDb();
        const bool clip = pk > -0.3f;
        label(g, (pk < -90 ? u8("Pico —") : "Pico " + dbText(pk)) + (clip ? u8(" · CLIPOU") : u8(" · sem clipar")), juce::Rectangle<int>(lvlRect.getX() + 12, lvlRect.getY() + 78, lvlRect.getWidth() - 20, 16), mono(11.0f), clip ? red : muted);
        label(g, u8("WAV 24 bits · ") + juce::String(rec.sampleRate() / 1000.0, 1).replace(".0", "").replaceCharacter('.', ',') + " kHz", juce::Rectangle<int>(lvlRect.getX() + 12, lvlRect.getY() + 98, lvlRect.getWidth() - 20, 16), mono(11.0f), muted);
        label(g, freeText, juce::Rectangle<int>(lvlRect.getX() + 12, lvlRect.getY() + 118, lvlRect.getWidth() - 20, 16), mono(11.0f), muted);
    }

    void resized() override {
        auto r = getLocalBounds();
        auto top = r.removeFromTop(74); r.removeFromTop(10);
        auto bot = r.removeFromBottom(152); r.removeFromBottom(10);
        lanes.setBounds(r);
        transRect = top.removeFromLeft(312); top.removeFromLeft(10);
        { auto t = transRect.reduced(12, 11);
          bStart.setBounds(t.removeFromLeft(54)); t.removeFromLeft(8);
          bPlay.setBounds(t.removeFromLeft(64)); t.removeFromLeft(8);
          bStop.setBounds(t.removeFromLeft(54)); t.removeFromLeft(8);
          bRec.setBounds(t.removeFromLeft(92)); }
        lcdRect = top.removeFromLeft(300); top.removeFromLeft(10);
        ctrlRect = top;
        { auto c = ctrlRect.reduced(14, 0);
          auto bpm = c.removeFromLeft(120);
          bDn.setBounds(bpm.getX(), ctrlRect.getY() + 28, 34, 34); bUp.setBounds(bpm.getRight() - 34, ctrlRect.getY() + 28, 34, 34);
          c.removeFromLeft(18);
          for (auto* t : {&tClick, &tCount, &tLoop}) { auto s = c.removeFromLeft(80); t->setBounds(s.getCentreX() - 26, ctrlRect.getY() + 32, 52, 28); }
          som.setBounds(c.getRight() - 170, ctrlRect.getY() + 28, 170, 36); }
        takesRect = bot.removeFromLeft(330); bot.removeFromLeft(10);
        lvlRect = bot.removeFromRight(210); bot.removeFromRight(10);
        expRect = bot;
        bPgDn.setBounds(takesRect.getRight() - 40, takesRect.getY() + 6, 28, 24);
        bPgUp.setBounds(takesRect.getRight() - 72, takesRect.getY() + 6, 28, 24);
        bFile.setBounds(takesRect.getRight() - 214, takesRect.getY() + 5, 136, 26);
        { auto e2 = expRect.reduced(14, 0);
          auto row = juce::Rectangle<int>(e2.getX(), expRect.getBottom() - 54, e2.getWidth(), 42);
          bExport.setBounds(row.removeFromRight(130)); row.removeFromRight(10);
          bShare.setBounds(row.removeFromRight(150)); row.removeFromRight(10);
          auto f = row.removeFromLeft(330).reduced(3, 4);
          const int w = f.getWidth() / 3;
          f0.setBounds(f.removeFromLeft(w)); f1.setBounds(f.removeFromLeft(w)); f2.setBounds(f); }
        updateFree();
    }

    void mouseUp(const juce::MouseEvent& ev) override {
        const auto p = ev.getPosition();
        for (int k = 0; k < 3; ++k) if (optRect(k).contains(p)) { opt[k] = !opt[k]; status.clear(); repaint(); return; }
        for (int r = 0; r < 3; ++r) {
            const int i = takePage * 3 + r;
            if (!takeRow(r).contains(p) || i >= static_cast<int>(rec.takes.size())) continue;
            if (i == rec.curTake || p.x > takeRow(r).getRight() - 28) takeMenu(i);
            else { rec.select(i); status.clear(); }
            lanes.repaint(); repaint(); return;
        }
    }

private:
    friend struct Lanes;
    struct Lanes : public juce::Component {
        RecScreen* owner = nullptr;
        struct Row { Button r{"R"}, m{"M"}, s{"S"}; };
        std::vector<std::unique_ptr<Row>> rows;
        static constexpr int kHead = 268, kRuler = 26;
        void build() {
            auto& rc = owner->rec;
            const int mi = isHx(owner->e) ? 0 : 1;
            rows.clear();
            for (size_t i = 0; i < owner->tracks.size(); ++i) {
                auto row = std::make_unique<Row>();
                const int k = Recorder::key(owner->tracks[i]);
                for (auto* b : {&row->r, &row->m, &row->s}) { b->fontSize = 12.0f; addAndMakeVisible(b); }
                row->r.tint = red; row->m.tint = amber;
                row->r.onClick = [this, mi, k] { auto& a = owner->rec.arm[mi][k]; if (owner->rec.getState() == Recorder::Recording) return; a = !a.load(); sync(); };
                row->m.onClick = [this, mi, k] { auto& a = owner->rec.mute[mi][k]; a = !a.load(); sync(); };
                row->s.onClick = [this, mi, k] { auto& a = owner->rec.solo[mi][k]; a = !a.load(); sync(); };
                if (owner->tracks[i].midi) { row->m.setVisible(false); row->s.setVisible(false); }
                rows.push_back(std::move(row));
            }
            juce::ignoreUnused(rc);
            sync(); resized();
        }
        void sync() {
            const int mi = isHx(owner->e) ? 0 : 1;
            for (size_t i = 0; i < rows.size(); ++i) {
                const int k = Recorder::key(owner->tracks[i]);
                rows[i]->r.active = owner->rec.arm[mi][k].load(); rows[i]->m.active = owner->rec.mute[mi][k].load(); rows[i]->s.active = owner->rec.solo[mi][k].load();
                rows[i]->r.repaint(); rows[i]->m.repaint(); rows[i]->s.repaint();
            }
            repaint();
        }
        juce::Rectangle<int> rowRect(size_t i) const {
            const int n = juce::jmax(1, static_cast<int>(rows.size()));
            const int h = (getHeight() - kRuler) / n;
            return {0, kRuler + static_cast<int>(i) * h, getWidth(), h};
        }
        void resized() override {
            for (size_t i = 0; i < rows.size(); ++i) {
                auto r = rowRect(i);
                const int y = r.getCentreY() - 13;
                rows[i]->s.setBounds(kHead - 40, y, 30, 26);
                rows[i]->m.setBounds(kHead - 74, y, 30, 26);
                rows[i]->r.setBounds(kHead - 108, y, 30, 26);
            }
        }
        double viewSeconds() const {
            const double bar = 4 * 60.0 / juce::jmax(30, owner->rec.bpm.load());
            return juce::jmax(16 * bar, owner->rec.length() * 1.06, owner->rec.seconds() * 1.06);
        }
        void paint(juce::Graphics& g) override {
            auto& rc = owner->rec;
            const auto r = getLocalBounds().toFloat();
            g.setColour(juce::Colour(0xff07090c)); g.fillRoundedRectangle(r, 12);
            g.setColour(edge); g.drawRoundedRectangle(r.reduced(0.5f), 12, 1);
            const float x0 = kHead, w = r.getWidth() - kHead - 1;
            const double vs = viewSeconds();
            const double bar = 4 * 60.0 / juce::jmax(30, rc.bpm.load());
            const int nBars = static_cast<int>(std::ceil(vs / bar));
            const int every = nBars > 48 ? 8 : (nBars > 24 ? 4 : (nBars > 16 ? 2 : 1));
            // régua
            g.setColour(juce::Colour(0xff0d0f12)); g.fillRect(juce::Rectangle<float>(1, 1, r.getWidth() - 2, kRuler - 1));
            g.setColour(juce::Colour(0xff1d2126)); g.drawHorizontalLine(kRuler, 0, r.getWidth()); g.drawVerticalLine(kHead, 0, r.getHeight());
            const bool hx = isHx(owner->e);
            label(g, hx ? u8("SESSÃO · MODO HX") : u8("SESSÃO · MÓDULO"), juce::Rectangle<int>(12, 0, kHead - 20, kRuler), raj(12.5f), accent);
            if (rc.loopOn.load() && rc.length() > 0) { g.setColour(glow(0.14f)); g.fillRect(x0, 1.0f, static_cast<float>(rc.length() / vs) * w, static_cast<float>(kRuler) - 1); g.setColour(accent); g.fillRect(x0, kRuler - 2.0f, static_cast<float>(rc.length() / vs) * w, 2.0f); }
            for (int b = 0; b < nBars; b += every) {
                const float x = x0 + static_cast<float>(b * bar / vs) * w;
                g.setColour(juce::Colour(0xff3a4048)); g.drawVerticalLine(static_cast<int>(x), 4, kRuler - 2.0f);
                g.setColour(juce::Colour(0xff14181d)); g.drawVerticalLine(static_cast<int>(x), kRuler + 1.0f, r.getHeight() - 2);
                label(g, juce::String(b + 1), juce::Rectangle<int>(static_cast<int>(x) + 4, 5, 40, 14), mono(10.5f), dim);
            }
            const int st = rc.getState();
            const bool recOn = st == Recorder::Recording;
            const int mi = hx ? 0 : 1;
            const int np = rc.numPeaks(), mask = rc.peaksAvailable();
            for (size_t i = 0; i < owner->tracks.size(); ++i) {
                const auto& t = owner->tracks[i];
                auto rr = rowRect(i).toFloat();
                const int k = Recorder::key(t);
                const bool armed = rc.arm[mi][k].load();
                const bool live = recOn && armed;
                auto c = t.midi ? juce::Colour(0xff9b5cff) : ((hx && t.slot == 1) || (!hx && t.name == "OVERHEADS") ? mic : (hx && t.slot == 3 ? dim : accent));
                if (live) { g.setColour(red.withAlpha(0.07f)); g.fillRect(rr.withLeft(x0)); }
                g.setGradientFill(juce::ColourGradient(juce::Colour(0xff16191d), 0, rr.getY(), juce::Colour(0xff101215), 0, rr.getBottom(), false));
                g.fillRect(rr.withRight(x0).withTrimmedLeft(1));
                g.setColour(juce::Colour(0xff15181c)); g.drawHorizontalLine(static_cast<int>(rr.getBottom()) - 1, 1, r.getWidth() - 1);
                g.setColour(c); g.fillRoundedRectangle(juce::Rectangle<float>(10, rr.getY() + 6, 4, rr.getHeight() - 12), 2);
                label(g, t.name, juce::Rectangle<int>(22, static_cast<int>(rr.getCentreY()) - 17, kHead - 134, 18), raj(13.5f), text);
                label(g, t.sub, juce::Rectangle<int>(22, static_cast<int>(rr.getCentreY()) + 1, kHead - 134, 14), body(10.5f), dim);
                // forma de onda / notas
                const auto wc = live ? red : c;
                if (!t.midi && (mask & (1 << t.slot)) && np > 0) {
                    const float* pk = rc.peaksOf(t.slot);
                    const double secPerPx = vs / w;
                    const float mid = rr.getCentreY(), hh = rr.getHeight() * 0.42f;
                    juce::Path p;
                    for (int x = 0; x < static_cast<int>(w); ++x) {
                        const int a = static_cast<int>(x * secPerPx * Recorder::kPeakRate), b = juce::jmax(a + 1, static_cast<int>((x + 1) * secPerPx * Recorder::kPeakRate));
                        if (a >= np) break;
                        float m = 0; for (int q = a; q < b && q < np; ++q) m = juce::jmax(m, pk[q]);
                        const float hgt = juce::jmax(0.5f, juce::jmin(1.0f, std::sqrt(m)) * hh);
                        p.addRectangle(x0 + static_cast<float>(x), mid - hgt, 1.0f, 2 * hgt);
                    }
                    g.setColour(wc.withAlpha(0.9f)); g.fillPath(p);
                } else if (t.midi && (mask & (1 << Recorder::kMidi))) {
                    const int ne = rc.numEvents();
                    const float lh = (rr.getHeight() - 12) / 4.0f;
                    for (int q = 0; q < ne; ++q) {
                        const auto& ev = rc.event(q);
                        const float x = x0 + static_cast<float>(ev.pos / rc.sampleRate() / vs) * w;
                        const float y = rr.getY() + 6 + (3 - Recorder::lane(ev.note)) * lh;
                        g.setColour(wc.withAlpha(0.45f + 0.55f * ev.vel)); g.fillRect(x, y, 4.0f, juce::jmax(2.0f, lh - 2));
                    }
                }
            }
            // cursor
            const double pos = rc.seconds();
            if (pos >= 0) {
                const float x = x0 + static_cast<float>(pos / vs) * w;
                const auto hc = recOn ? red : juce::Colour(0xfff2f5ff);
                g.setColour(hc.withAlpha(0.3f)); g.fillRect(x - 3, static_cast<float>(kRuler), 6.0f, r.getHeight() - kRuler);
                g.setColour(hc); g.fillRect(x - 1, 2.0f, 2.0f, r.getHeight() - 4);
            }
        }
        void mouseDown(const juce::MouseEvent& ev) override {
            if (ev.x <= kHead || owner->rec.getState() == Recorder::Recording || owner->rec.getState() == Recorder::CountIn) return;
            seekTo(ev.x);
        }
        void mouseDrag(const juce::MouseEvent& ev) override { if (ev.x > kHead && owner->rec.getState() != Recorder::Recording && owner->rec.getState() != Recorder::CountIn) seekTo(ev.x); }
        void seekTo(int x) {
            const double s = (x - kHead) / static_cast<double>(getWidth() - kHead - 1) * viewSeconds();
            owner->rec.seek(juce::jlimit(0.0, owner->rec.length(), s));
            repaint(); owner->repaint(owner->lcdRect);
        }
    };

    juce::Rectangle<int> takeRow(int r) const { return {takesRect.getX() + 12, takesRect.getY() + 36 + r * 38, takesRect.getWidth() - 24, 32}; }
    juce::Rectangle<int> optRect(int k) const {
        const int w = (expRect.getWidth() - 28 - 16) / 3;
        return {expRect.getX() + 14 + k * (w + 8), expRect.getY() + 36, w, 42};
    }
    void layoutFormat() { f0.active = format == 0; f1.active = format == 1; f2.active = format == 2; for (auto* b : {&f0, &f1, &f2}) b->repaint(); }
    juce::String exportHint() const {
       #if JUCE_ANDROID || JUCE_IOS
        return rec.curTake >= 0 ? u8("Toque em EXPORTAR e depois em COMPARTILHAR") : u8("Grave um take para exportar");
       #else
        return u8("Documentos › Nexus MDK1 › Exportados");
       #endif
    }
    static juce::String timeText(double s) {
        if (s < 0) s = 0;
        const int ms = static_cast<int>(std::fmod(s, 1.0) * 1000.0), sec = static_cast<int>(s) % 60, mn = static_cast<int>(s) / 60;
        return juce::String(mn).paddedLeft('0', 2) + ":" + juce::String(sec).paddedLeft('0', 2) + "." + juce::String(ms).paddedLeft('0', 3);
    }
    void stopAll() { rec.stopTest(); rec.stop(); refresh(); }
    void chooseTestFile() {
        chooser = std::make_shared<juce::FileChooser>(u8("Escolha uma gravação para testar (trigger + microfone)"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            const auto url = fc.getURLResult();
            if (url.isEmpty()) return;
            juce::File f = url.isLocalFile() ? url.getLocalFile() : juce::File();
            if (!f.existsAsFile()) {   // Android: copia o arquivo escolhido para a pasta do app
                auto in = url.createInputStream(juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress));
                if (in == nullptr) { status = u8("Não consegui abrir o arquivo"); statusCol = red; repaint(); return; }
                auto name = url.getFileName(); if (name.isEmpty()) name = "teste.wav";
                f = host.dataDir.getChildFile("teste").getChildFile(juce::File::createLegalFileName(name));
                f.getParentDirectory().createDirectory(); f.deleteFile();
                juce::FileOutputStream os(f); if (os.openedOk()) os.writeFromInputStream(*in, -1);
            }
            if (rec.loadTestFile(f)) {
                status = u8("Arquivo pronto · ▶ ouvir · REC gravar o resultado");
                statusCol = amber;
            } else { status = u8("Formato não suportado (use WAV, AIFF, FLAC, OGG ou MP3)"); statusCol = red; }
            refresh();
        });
    }
    void timerCallback() override {
        meter[0] = juce::jmax(rec.takeMeter(true), meter[0] * 0.85f);
        meter[1] = juce::jmax(rec.takeMeter(false), meter[1] * 0.85f);
        if (rec.testFinished()) {   // o arquivo acabou: para a gravação do teste
            if (rec.getState() == Recorder::Recording) { rec.stop(); status = u8("Teste gravado ✓ · exporte ou toque o take"); statusCol = juce::Colour(0xff2fe36a); }
            refresh();
        }
        const int st = rec.getState();
        if (rec.testActive() && rec.testPlaying()) repaint(transRect.getUnion(lcdRect));
        if (st != lastState) {   // a gravação/reprodução terminou sozinha
            if ((lastState == Recorder::Recording || lastState == Recorder::CountIn) && st == Recorder::Idle) { rec.stop(); refresh(); }
            lastState = st;
        }
        if (st != Recorder::Idle || ++slow % 15 == 0) { lanes.repaint(); repaint(transRect.getUnion(lcdRect)); }
        repaint(lvlRect);
        if (++freeTick % 300 == 0) updateFree();
    }
    void updateFree() {
        auto d = Recorder::baseDir(); d.createDirectory();
        const double bytes = static_cast<double>(d.getBytesFreeOnVolume());
        const double perHour = rec.sampleRate() * 3.0 * 2.0 * 3.0 * 3600.0;   // mix + 2 faixas estéreo em 24 bits
        freeText = bytes > 0 ? u8("Espaço livre: ") + juce::String(juce::roundToInt(bytes / perHour)) + " h" : juce::String();
    }
    void takeMenu(int i) {
        juce::PopupMenu m;
        const auto& t = rec.takes[static_cast<size_t>(i)];
        m.addItem(1, t.fav ? u8("Tirar dos favoritos") : u8("★ Favoritar"));
        m.addItem(2, u8("Renomear…"));
        m.addSeparator();
        m.addItem(3, u8("Apagar take"));
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(takesRect)), [this, i](int r) {
            if (i >= static_cast<int>(rec.takes.size())) return;
            if (r == 1) rec.setFav(i, !rec.takes[static_cast<size_t>(i)].fav);
            else if (r == 2) {
                auto* aw = new juce::AlertWindow(u8("Renomear take"), {}, juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor("n", rec.takes[static_cast<size_t>(i)].name);
                aw->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey)); aw->addButton("Cancelar", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw, i](int res) {
                    const auto n = aw->getTextEditorContents("n").trim();
                    if (res == 1 && n.isNotEmpty()) rec.rename(i, n);
                    refresh(); }), true);
            } else if (r == 3) {
                juce::AlertWindow::showOkCancelBox(juce::MessageBoxIconType::WarningIcon, u8("Apagar take"), u8("Apagar ") + rec.takes[static_cast<size_t>(i)].name + u8(" e as faixas dele?"),
                    "Apagar", "Cancelar", this, juce::ModalCallbackFunction::create([this, i](int res) { if (res == 1) { rec.remove(i); refresh(); } }));
            }
            refresh();
        });
    }
    void doExport() {
        if (rec.curTake < 0) { status = u8("Grave ou escolha um take primeiro"); statusCol = amber; repaint(); return; }
        if (!opt[0] && !opt[1] && !opt[2]) { status = u8("Marque o que exportar"); statusCol = amber; repaint(); return; }
        status = u8("Exportando…"); statusCol = accent; bExport.setEnabled(false); repaint();
        juce::Component::SafePointer<RecScreen> self(this);
        rec.exportTake(rec.curTake, opt[0], opt[1], opt[2], format, [self](bool ok, juce::File dir, juce::Array<juce::File> files) {
            if (self == nullptr) return;
            self->bExport.setEnabled(true);
            self->lastExport = files; self->lastDir = dir;
            self->status = ok ? u8("Exportado: ") + juce::String(files.size()) + (files.size() == 1 ? " arquivo" : " arquivos") + u8(" ✓") : u8("Não foi possível exportar");
            self->statusCol = ok ? juce::Colour(0xff2fe36a) : red;
            self->repaint();
           #if JUCE_ANDROID || JUCE_IOS
            if (ok) self->share();
           #endif
        });
    }
    void share() {
       #if JUCE_ANDROID || JUCE_IOS
        if (lastExport.isEmpty()) { status = u8("Exporte primeiro, depois compartilhe"); statusCol = amber; repaint(); return; }
        juce::Array<juce::URL> urls; for (auto& f : lastExport) urls.add(juce::URL(f));
        shareBox = juce::ContentSharer::shareFilesScoped(urls, [](bool, const juce::String&) {});
       #else
        auto d = lastDir.isDirectory() ? lastDir : Recorder::exportDir();
        d.createDirectory();
        if (!lastExport.isEmpty()) lastExport.getFirst().revealToUser(); else d.startAsProcess();
       #endif
    }

    Recorder& rec;
    std::vector<Recorder::Track> tracks;
    Lanes lanes;
    struct IconBtn : public Button {
        int kind = 0; std::function<bool()> lit;
        IconBtn() : Button("") {}
        void paintButton(juce::Graphics& g, bool over, bool down) override {
            Button::paintButton(g, over, down);
            const bool on = lit && lit();
            auto c = getLocalBounds().toFloat().getCentre();
            g.setColour(on ? juce::Colour(0xff2fe36a) : mdk::text);
            juce::Path p;
            if (kind == 0) { p.addRectangle(c.x - 9, c.y - 9, 3, 18); p.addTriangle(c.x + 9, c.y - 9, c.x + 9, c.y + 9, c.x - 5, c.y); }
            else if (kind == 1) p.addTriangle(c.x - 7, c.y - 10, c.x - 7, c.y + 10, c.x + 10, c.y);
            else p.addRectangle(c.x - 8, c.y - 8, 16, 16);
            g.fillPath(p);
            if (on) { g.setColour(juce::Colour(0xff2fe36a)); g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 11, 1.4f); }
        }
    };
    IconBtn bStart, bPlay, bStop;
    Button bRec{"", Button::Flat}, bDn{u8("‹")}, bUp{u8("›")}, bShare{"COMPARTILHAR"}, bExport{"EXPORTAR"},
           bPgUp{u8("‹")}, bPgDn{u8("›")}, f0, f1, f2;
    Toggle tClick, tCount, tLoop;
    Selector som;
    juce::Rectangle<int> transRect, lcdRect, ctrlRect, takesRect, expRect, lvlRect;
    bool opt[3] = {true, false, false};
    int format = 0, takePage = 0, lastState = Recorder::Idle, slow = 0, freeTick = 0;
    float meter[2] = {};
    juce::String status, freeText;
    juce::Colour statusCol = accent;
    juce::Array<juce::File> lastExport;
    juce::File lastDir;
    std::shared_ptr<juce::FileChooser> chooser;
    Button bFile{"TESTAR ARQUIVO"};
   #if JUCE_ANDROID || JUCE_IOS
    juce::ScopedMessageBox shareBox;
   #endif
    static inline const juce::Colour red{0xffff3b4e};
};

class View : public juce::Component {
public:
    enum Page { PHx = 0, PMod, PKits, PMixer, PRec, PSetup, kNav };
    View(Host& h) : host(h), e(h.engine), top(h), vol(h), hx(h), mod(h), mixer(h), recs(h), setup(h, leds) {
        frame = img(BinaryData::moldura_jpg, BinaryData::moldura_jpgSize);
        ledMask = img(BinaryData::ledmask_png, BinaryData::ledmask_pngSize);
        leds.load(h.dataDir.getChildFile("led.xml"));
        accent = leds.colour;
        setup.onLedChanged = [this] { accent = leds.colour; repaint(); };
        const juce::String nn[kNav] = {"MODO HX", u8("MÓDULO"), "KITS", "MIXER", "GRAVAR", "SETUP"};
        for (int i = 0; i < kNav; ++i) { nav[i].setButtonText(nn[i]); nav[i].idx = i; nav[i].owner = this; nav[i].onClick = [this, i] { go(i); }; addAndMakeVisible(nav[i]); }
        for (auto* c : std::initializer_list<juce::Component*>{&top, &vol, &hx, &mod, &mixer, &recs, &setup, &master, &blend, &mics}) addChildComponent(c);
        top.setVisible(true); master.setVisible(true); blend.setVisible(true); mics.setVisible(true);
        top.status = [this] {
            if (isHx(e)) return "TRIGGER IN " + juce::String(e.params.eadTrigInput.load() + 1) + u8(" · MIC IN ") + juce::String(e.params.eadMicInput.load() + 1)
                              + (e.params.eadMic2Input.load() >= 0 ? " + " + juce::String(e.params.eadMic2Input.load() + 1) : juce::String());
            return juce::String(e.params.ohEnabled.load() ? u8("TRIGGERS 1–7 · OVERHEADS") : "16 CANAIS") + u8(" · ") + juce::String(inputs) + " ENTRADAS";
        };
        master.vertical = true;
        master.setup("MASTER", 0, 1.2f, 0.9f, [this] { return e.params.master.load(); }, [this](float v) { e.params.master = v; });
        blend.setup("", 0, 1, 0.5f, [this] { return e.params.blend.load(); }, [this](float v) { e.params.blend = v; });
        mics.setup("", 0, 1.5f, 0.8f, [this] { return e.params.acousticLevel.load(); }, [this](float v) { e.params.acousticLevel = v; });
        blend.showHeader = mics.showHeader = false;
        for (auto* s : {&master, &blend, &mics}) s->onChange = [this] { host.changed(); repaint(rightRect); };
        hx.openSetupAudio = mod.openSetupAudio = [this] { go(PSetup); setup.show(0); };
        mod.onLayoutChanged = [this] { buildVol(); };
        mode = isHx(e) ? PHx : PMod;
        go(mode);
    }

    void go(int p) {
        if (p == PKits) { host.kitMenu(&nav[PKits]); return; }
        if (p == PHx || p == PMod) {
            mode = p;
            if (p == PHx) { e.params.mode = static_cast<int>(nexus::Mode::Hybrid); e.params.eadKickTrigger = true; }
            else { e.params.mode = static_cast<int>(nexus::Mode::Module); e.params.activePads = nexus::kNumPads; }
            host.changed();   // guarda o modo para abrir nele da próxima vez
        }
        page = p;
        hx.setVisible(p == PHx); mod.setVisible(p == PMod); mixer.setVisible(p == PMixer); recs.setVisible(p == PRec); setup.setVisible(p == PSetup);
        vol.setVisible(p == PHx || p == PMod);
        buildVol();
        refreshAll();
        resized();
        for (auto& n : nav) n.repaint();
        repaint();
    }
    void refreshAll() {
        top.refresh(); vol.refresh();
        if (hx.isVisible()) hx.refresh();
        if (mod.isVisible()) mod.refresh();
        if (mixer.isVisible()) mixer.refresh();
        if (recs.isVisible()) recs.refresh();
        if (setup.isVisible()) setup.refresh();
        repaint();
    }
    void setInputs(int n) { if (n != inputs) { inputs = n; top.repaint(); } }

    void tick() {
        // LEDs (efeitos)
        unsigned hits = 0; for (int i = 0; i < nexus::kNumPads; ++i) hits += e.status.hitCount[i].load();
        if (hits != lastHits) { lastHits = hits; beat = 1.0f; }
        phase += 0.02f + leds.speed * 0.08f;
        const float old = ledAlpha; const auto oldC = ledColour;
        float a = leds.brightness; auto c = leds.colour;
        if (leds.effect == 1) a *= 0.3f + 0.7f * (0.5f + 0.5f * std::sin(phase));
        else if (leds.effect == 2) { a *= 0.25f + 0.75f * beat; beat *= 0.9f; }
        else if (leds.effect == 3) c = juce::Colour::fromHSV(std::fmod(phase * 0.05f, 1.0f), 0.85f, 1.0f, 1.0f);
        ledAlpha = a; ledColour = c;
        if (std::abs(a - old) > 0.01f || c != oldC) repaintLeds();
        if (vol.isVisible()) vol.tick();
        if (hx.isVisible()) hx.tick();
        if (mod.isVisible()) mod.tick();
        if (mixer.isVisible()) mixer.tick();
        if (setup.isVisible()) setup.tick();
        const bool usb = host.dm.getCurrentAudioDevice() != nullptr;
        if (usb != lastUsb) { lastUsb = usb; repaint(rightRect); }
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black);
        g.drawImageAt(frame, 0, 0);
        g.setColour(ledColour.withAlpha(juce::jlimit(0.0f, 1.0f, ledAlpha)));
        g.drawImageAt(ledMask, 0, 0, true);
        // logo
        { juce::Path w; const float x0 = 236, y0 = 38;
          const float hs[7] = {8, 20, 32, 16, 28, 12, 4};
          for (int i = 0; i < 7; ++i) { const float x = x0 + 4 + static_cast<float>(i) * 8, h = hs[i]; w.addRoundedRectangle(x - 1.5f, y0 + 20 - h / 2, 3, h, 1.5f); }
          g.setColour(accent); g.fillPath(w);
          g.setColour(text); g.setFont(raj(34.0f)); g.drawText("NEXUS", 308, 30, 120, 34, juce::Justification::centredLeft);
          const int nx = 308 + juce::roundToInt(raj(34.0f).getStringWidthFloat("NEXUS ")) + 4;
          g.setColour(accent); g.drawText("MDK1", nx, 30, 120, 34, juce::Justification::centredLeft);
          g.setColour(muted); g.setFont(raj(12.5f, 1)); g.drawText("H Y B R I D   D R U M   M O D U L E", 308, 63, 300, 14, juce::Justification::centredLeft);
          const juce::String m = mode == PHx ? u8("MODO HX · ACÚSTICO + TRIGGER") : u8("MÓDULO · BATERIA ELETRÔNICA");
          auto pill = juce::Rectangle<float>(560, 40, static_cast<float>(mono(12.5f).getStringWidth(m)) + 40, 28);
          g.setColour(juce::Colours::black.withAlpha(0.6f)); g.fillRoundedRectangle(pill, 8); g.setColour(accent); g.drawRoundedRectangle(pill, 8, 1);
          led(g, {pill.getX() + 16, pill.getCentreY()}, 8, accent, true);
          label(g, m, pill.toNearestInt().withTrimmedLeft(28), mono(12.5f), accent); }
        label(g, "MODO", {62, 112, 132, 14}, raj(11.0f, 1), dim, juce::Justification::centred);
        // coluna direita
        label(g, "MASTER", {1490, 126, 128, 20}, raj(17.0f), text, juce::Justification::centred);
        label(g, dbText(20.0f * std::log10(juce::jmax(0.0001f, e.params.master.load()))), {1490, 400, 128, 16}, mono(12.0f), juce::Colour(0xffc9ced4), juce::Justification::centred);
        label(g, u8("ACÚST."), {1490, 426, 64, 14}, raj(12.0f), text); label(g, "KIT", {1554, 426, 64, 14}, raj(12.0f), text, juce::Justification::centredRight);
        label(g, "MICS", {1490, 478, 64, 14}, raj(12.0f), text); label(g, pct(e.params.acousticLevel.load()), {1554, 478, 64, 14}, mono(10.5f), muted, juce::Justification::centredRight);
        { auto r = juce::Rectangle<float>(1490, 542, 128, 96);
          g.setColour(juce::Colours::black.withAlpha(0.55f)); g.fillRoundedRectangle(r, 10);
          auto* dev = host.dm.getCurrentAudioDevice();
          const juce::String sr = dev ? juce::String(juce::roundToInt(dev->getCurrentSampleRate() / 1000.0)) + "k" : "OFF";
          const bool midiOn = e.params.midiOutOn.load();
          auto rowL = [&](int i, const juce::String& n, bool on, juce::Colour c, const juce::String& v) {
              const float y = r.getY() + 18 + static_cast<float>(i) * 28;
              led(g, {r.getX() + 16, y}, 11, c, on);
              label(g, n, juce::Rectangle<float>(r.getX() + 28, y - 8, 60, 16).toNearestInt(), raj(13.5f), on ? text : dim);
              label(g, v, juce::Rectangle<float>(r.getX() + 60, y - 8, 58, 16).toNearestInt(), mono(10.5f), on ? c : faint, juce::Justification::centredRight); };
          rowL(0, "USB", dev != nullptr, accent, dev ? "ON" : "OFF");
          rowL(1, u8("ÁUDIO"), dev != nullptr, juce::Colour(0xff2fe36a), sr);
          rowL(2, "MIDI", midiOn, accent, midiOn ? "ON" : "OFF"); }
    }
    void resized() override {
        for (int i = 0; i < kNav; ++i) nav[i].setBounds(62, 132 + i * 57 + (i >= 2 ? 22 : 0), 132, 48);
        screen = {234, 132, 1204, 672};
        auto s = screen;
        top.setBounds(s.removeFromTop(48)); s.removeFromTop(10);
        if (vol.isVisible()) { vol.setBounds(s.removeFromBottom(118)); s.removeFromBottom(10); }
        for (auto* c : std::initializer_list<juce::Component*>{&hx, &mod, &mixer, &recs, &setup}) c->setBounds(s);
        rightRect = {1486, 120, 136, 530};
        master.setBounds(1522, 150, 64, 250);
        blend.setBounds(1490, 440, 128, 30);
        mics.setBounds(1490, 492, 128, 30);
    }
    int currentMode() const { return mode; }

private:
    struct NavBtn : public juce::Button {
        int idx = 0; View* owner = nullptr;
        NavBtn() : juce::Button("") {}
        void paintButton(juce::Graphics& g, bool over, bool) override {
            const bool active = owner->page == idx, modeOn = (idx == PHx || idx == PMod) && owner->mode == idx;
            auto r = getLocalBounds().toFloat().reduced(0.5f);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff25282d), 0, r.getY(), juce::Colour(0xff16181b), 0, r.getBottom(), false));
            g.fillRoundedRectangle(r, 10);
            if (active) { g.setColour(accent.withAlpha(0.22f)); g.fillRoundedRectangle(r, 10); }
            else if (over) { g.setColour(juce::Colours::white.withAlpha(0.04f)); g.fillRoundedRectangle(r, 10); }
            g.setColour(active ? accent : (modeOn ? accent.withAlpha(0.5f) : edge2)); g.drawRoundedRectangle(r, 10, active ? 1.6f : 1.0f);
            label(g, getButtonText(), getLocalBounds().reduced(14, 0), raj(15.0f), active || modeOn ? accent : mdk::text);
            if (idx < 2) led(g, {r.getRight() - 14, r.getCentreY()}, 8, accent, modeOn);
        }
    };
    void buildVol() {
        std::vector<VolBar::Cell> c;
        auto& P = e.params;
        auto zoneCell = [&](const char* n, int z) {
            auto* p = &P.zone[z];
            c.push_back({n, [p] { return p->level.load(); }, [p](float v) { p->level = v; }, [this, z] { return hitFlash(z); },
                         [p] { return p->mute.load(); }, [p] { return p->solo.load(); }, [p](bool v) { p->mute = v; }, [p](bool v) { p->solo = v; }, 1.5f});
        };
        auto groupCell = [&](const char* n, std::vector<int> pads) {
            c.push_back({n, [&P, pads] { return P.pad[pads[0]].level.load(); }, [&P, pads](float v) { for (int p : pads) P.pad[p].level = v; },
                         [this, pads] { float m = 0; for (int p : pads) m = juce::jmax(m, hitFlash(p)); return m; },
                         [&P, pads] { return P.pad[pads[0]].mute.load(); }, [&P, pads] { return P.pad[pads[0]].solo.load(); },
                         [&P, pads](bool v) { for (int p : pads) P.pad[p].mute = v; }, [&P, pads](bool v) { for (int p : pads) P.pad[p].solo = v; }, 1.5f});
        };
        if (mode == PHx) {
            zoneCell("BUMBO", 0); zoneCell("CAIXA", 1); zoneCell("TOM 1", 3); zoneCell("TOM 2", 4); zoneCell("CHIMBAL", 2); zoneCell("PRATO", 5);
            c.push_back({u8("ACÚSTICO"), [&P] { return P.acousticLevel.load(); }, [&P](float v) { P.acousticLevel = v; },
                         [this] { return levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, e.params.eadMicInput.load())].load()); }, {}, {}, {}, {}, 1.5f});
            c.push_back({"KIT", [&P] { return P.electronicLevel.load(); }, [&P](float v) { P.electronicLevel = v; }, [this] { return levelToFrac(e.status.outputLevel.load()); }, {}, {}, {}, {}, 1.5f});
        } else {
            groupCell("BUMBO", {0}); groupCell("CAIXA", {1}); groupCell("TONS", {2, 3, 4}); groupCell("SURDOS", {5, 6});
            if (P.ohEnabled.load()) {
                c.push_back({"OVERHEAD", [&P] { return P.ohLevel.load(); }, [&P](float v) { P.ohLevel = v; },
                             [this] { return levelToFrac(e.status.inputLevel[juce::jlimit(0, 15, e.params.ohInputL.load())].load()); }, {}, {}, {}, {}, 1.5f});
            } else { groupCell("CHIMBAL", {7}); groupCell("PRATOS", {8, 9, 10, 11, 12, 13, 14, 15}); }
            c.push_back({"KIT", [&P] { return P.electronicLevel.load(); }, [&P](float v) { P.electronicLevel = v; }, [this] { return levelToFrac(e.status.outputLevel.load()); }, {}, {}, {}, {}, 1.5f});
            c.push_back({"GERAL", [&P] { return P.master.load(); }, [&P](float v) { P.master = v; }, [this] { return levelToFrac(e.status.outputLevel.load()); }, {}, {}, {}, {}, 1.2f});
        }
        vol.setCells(std::move(c));
    }
    float hitFlash(int k) {
        k = juce::jlimit(0, nexus::kNumPads - 1, k);
        const unsigned hc = e.status.hitCount[k].load();
        if (hc != volHit[k]) { volHit[k] = hc; volFl[k] = e.status.lastVelocity[k].load(); }
        else volFl[k] *= 0.9f;
        return volFl[k];
    }
    void repaintLeds() {
        repaint(0, 0, kW, 112); repaint(0, 822, kW, kH - 822);
        repaint(0, 112, 62, 710); repaint(1600, 112, kW - 1600, 710);
    }

    Host& host;
    nexus::Engine& e;
    LedSettings leds;
    juce::Image frame, ledMask;
    NavBtn nav[kNav];
    TopBar top;
    VolBar vol;
    HxScreen hx;
    ModScreen mod;
    MixerScreen mixer;
    RecScreen recs;
    SetupScreen setup;
    Slider master, blend, mics;
    juce::Rectangle<int> screen, rightRect;
    int page = PHx, mode = PHx, inputs = 2;
    unsigned lastHits = 0, volHit[nexus::kNumPads] = {};
    float volFl[nexus::kNumPads] = {}, phase = 0, beat = 0, ledAlpha = 0.9f;
    juce::Colour ledColour{0xffffb020};
    bool lastUsb = false;
};

} // namespace mdk
