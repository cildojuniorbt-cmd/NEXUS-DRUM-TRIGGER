#include "MainComponent.h"
#include "Preset.h"
#include "MdkView.h"
#include "AndroidAssets.h"

using namespace juce;

namespace {
// Kits prontos: cada som é procurado pelo nome (os gravados vêm de Sounds/; se faltarem, usa o sintetizado "reserva").
struct FactoryKit { const char* name; const char* kick; const char* snare; const char* hat; const char* tom1; const char* tom2; const char* floor; const char* crash; const char* ride;
                    float eqLow, eqMid, eqHigh, revWet, revRoom, blend; };
const FactoryKit kKits[] = {
    {"Acústico Nexus", "Bumbo Acústico 24\"", "Caixa Acústica 14\"", "Chimbal Acústico Fechado", "Tom Acústico 14\"", "Tom Acústico 15\"", "Surdo Acústico 18\"", "Prato Ataque 17\"", "Prato Condução 22\"", 0.0f, 0.0f, 1.0f, 0.14f, 0.45f, 0.55f},
    {"Rock de Arena",  "Bumbo Acústico 24\"", "Caixa Rimshot", "Chimbal Acústico Fechado", "Tom Acústico 15\"", "Surdo Acústico 18\"", "Surdo Acústico 22\"", "Prato Ataque 17\"", "Prato China 18\"", 2.0f, -1.0f, 2.0f, 0.26f, 0.70f, 0.65f},
    {"Estúdio Seco",   "Bumbo Acústico 24\"", "Caixa Acústica 14\"", "Chimbal Acústico Fechado", "Tom Acústico 14\"", "Tom Acústico 15\"", "Surdo Acústico 18\"", "Prato Ataque 17\"", "Condução Cúpula", 1.0f, 0.0f, 0.5f, 0.04f, 0.30f, 0.50f},
    {"Sala Grande",    "Bumbo Acústico 24\"", "Caixa Acústica 14\"", "Chimbal Acústico Meio-Aberto", "Tom Acústico 15\"", "Surdo Acústico 18\"", "Surdo Acústico 22\"", "Prato Ataque 17\"", "Prato Condução 22\"", 1.0f, 0.0f, 2.0f, 0.38f, 0.85f, 0.45f},
    {"Eletrônico 808", "Bumbo 808", "Caixa 909", "Chimbal Fechado", "Tom Agudo", "Tom Médio", "Tom Grave", "Prato Ataque", "Prato Condução (Ride)", 3.0f, -2.0f, 2.0f, 0.15f, 0.40f, 0.90f},
    {"Funk Seco",      "Bumbo Seco", "Caixa Seca", "Chimbal Fechado", "Tom Médio", "Tom Grave", "Tom Grave", "Prato Ataque", "Prato Condução (Ride)", 1.0f, -1.0f, 1.0f, 0.08f, 0.30f, 0.70f}};
constexpr int kNumBuiltinKits = 6;

// som reserva (sintetizado) quando o gravado não existir
const char* fallbackFor(const std::string& n) {
    if (n.find("Bumbo") == 0) return "Bumbo Rock";
    if (n.find("Caixa") == 0) return "Caixa Rock";
    if (n.find("Chimbal") == 0) return n.find("Aberto") != std::string::npos ? "Chimbal Aberto" : "Chimbal Fechado";
    if (n.find("Tom") == 0) return "Tom Médio";
    if (n.find("Surdo") == 0) return "Tom Grave";
    if (n.find("Condução") != std::string::npos) return "Prato Condução (Ride)";
    return "Prato Ataque";
}

} // namespace

MainComponent::MainComponent() {
    theme::setBackground(0);
    lnf.applyColours();
    LookAndFeel::setDefaultLookAndFeel(&lnf);

    decodeFactorySounds();
    buildKitList();
    engine.prepare(48000.0); // monta o banco de sons para a interface (refeito em prepareToPlay)
    addFactorySounds();
    loadCustomSounds();
    loadPreset(engine.params, dataDir().getChildFile("ultima-sessao.ndtkit"));
    engine.params.bypass = false;   // o app sempre abre com o processamento ligado
    kitLabel = dataDir().getChildFile("kit-atual.txt").loadFileAsString().trim();

    recorder = std::make_unique<mdk::Recorder>(engine);
    host = std::make_unique<mdk::Host>(mdk::Host{engine, deviceManager, updater, dataDir(),
        [this](int d) { stepKit(d); }, [this](Component* c) { showKitMenu(c); },
        [this] { return kitLabel.isNotEmpty() ? kitLabel : String::fromUTF8(u8"Kit atual"); },
        [this] { saveKit(); }, [this] { importSounds(); }, [this] { saveCountdown = 60; },
        [this] {
            if (auto* d = deviceManager.getCurrentAudioDevice()) {
                const double sr = d->getCurrentSampleRate();
                return sr > 0 ? (d->getCurrentBufferSizeSamples() + d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()) * 1000.0 / sr : 0.0;
            }
            return 0.0; }});

    host->rec = recorder.get();

    // primeira vez com os sons gravados: aplica o kit acústico
    {
        const auto flag = dataDir().getChildFile("sons-gravados-v2.flag");
        if (!factory.empty() && !flag.existsAsFile()) { applyKit(0); dataDir().createDirectory(); flag.replaceWithText("1"); }
    }
    view = std::make_unique<mdk::View>(*host);
    addAndMakeVisible(*view);
    theme::setAccent(mdk::accent); lnf.applyColours();
    setSize(1440, 811);

    if (RuntimePermissions::isRequired(RuntimePermissions::recordAudio) && !RuntimePermissions::isGranted(RuntimePermissions::recordAudio))
        RuntimePermissions::request(RuntimePermissions::recordAudio, [this](bool granted) { setAudioChannels(granted ? nexus::kMaxInputs : 0, nexus::kMaxOutputs); });
    else
        setAudioChannels(nexus::kMaxInputs, nexus::kMaxOutputs);

    startTimerHz(30);
}

MainComponent::~MainComponent() {
    stopTimer();
    savePreset(engine.params, dataDir().getChildFile("ultima-sessao.ndtkit"));
    view.reset();
    shutdownAudio();
    LookAndFeel::setDefaultLookAndFeel(nullptr);
}

void MainComponent::refreshAll() { if (view) view->refreshAll(); }

void MainComponent::applyKit(int index) {
    if (index < 0 || index >= static_cast<int>(kits.size())) return;
    currentKit = index;
    const auto& k = kits[static_cast<size_t>(index)];
    auto& p = engine.params;
    const int kick = findSound(k.kick), snare = findSound(k.snare), hat = findSound(k.hat), t1 = findSound(k.tom1), t2 = findSound(k.tom2),
              fl = findSound(k.floor), crash = findSound(k.crash), ride = findSound(k.ride);
    // módulo: bumbo, caixa, tom 1-3, surdo 1-2, chimbal, ataque 1-2, splash 1, stack, splash 2, ataque 3, china, condução
    const int snd[nexus::kNumPads] = {kick, snare, t1, t1, t2, fl, fl, hat, crash, crash, crash, crash, crash, crash, crash, ride};
    for (int i = 0; i < nexus::kNumPads; ++i) p.pad[i].sound = snd[i];
    const int zs[nexus::kNumZones] = {kick, snare, hat, t1, t2, crash};
    for (int z = 0; z < nexus::kNumZones; ++z) p.zone[z].sound = zs[z];
    p.eqLowDb = k.eqLow; p.eqMidDb = k.eqMid; p.eqHighDb = k.eqHigh;
    p.reverbWet = k.revWet; p.reverbRoom = k.revRoom; p.blend = k.blend;
    kitLabel = String::fromUTF8(k.name.c_str());
    dataDir().createDirectory(); dataDir().getChildFile("kit-atual.txt").replaceWithText(kitLabel);
    p.previewSound = kick;
    refreshAll();
}

void MainComponent::showKitMenu(Component* target) {
    PopupMenu m;
    String group = "?";
    for (int i = 0; i < static_cast<int>(kits.size()); ++i) {
        const auto& k = kits[static_cast<size_t>(i)];
        const String g = k.group.empty() ? String::fromUTF8(u8"Kits prontos") : String::fromUTF8(k.group.c_str());
        if (g != group) { m.addSectionHeader(g); group = g; }
        m.addItem(i + 1, String::fromUTF8(k.name.c_str()), true, i == currentKit);
    }
    m.addSeparator();
    m.addItem(100, String::fromUTF8(u8"Abrir kit salvo…"));
    m.addItem(101, String::fromUTF8(u8"Salvar kit…"));
    m.addItem(102, String::fromUTF8(u8"Importar sons (WAV)…"));
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(target), [this](int id) {
        if (id >= 1 && id <= static_cast<int>(kits.size())) applyKit(id - 1);
        else if (id == 100) loadKit();
        else if (id == 101) saveKit();
        else if (id == 102) importSounds();
    });
}

void MainComponent::timerCallback() {
    if (updDelay > 0 && --updDelay == 0) updater.check();   // verifica atualizações alguns segundos depois de abrir
    if (auto* d = deviceManager.getCurrentAudioDevice()) view->setInputs(jmax(1, d->getActiveInputChannels().countNumberOfSetBits()));
    // cor do LED -> tela e menus
    if (theme::accent != mdk::accent) { theme::setAccent(mdk::accent); lnf.applyColours(); }
    view->tick();
    if (saveCountdown > 0 && --saveCountdown == 0) savePreset(engine.params, dataDir().getChildFile("ultima-sessao.ndtkit"));
}

void MainComponent::paint(Graphics& g) { g.fillAll(Colours::black); }

void MainComponent::resized() {
    // o palco 1671 x 941 é escalado para caber na janela (computador, notebook ou tablet)
    const float s = jmin(static_cast<float>(getWidth()) / mdk::kW, static_cast<float>(getHeight()) / mdk::kH);
    const float x = (static_cast<float>(getWidth()) - mdk::kW * s) * 0.5f, y = (static_cast<float>(getHeight()) - mdk::kH * s) * 0.5f;
    view->setBounds(0, 0, mdk::kW, mdk::kH);
    view->setTransform(AffineTransform::scale(s).translated(x, y));
}

File MainComponent::dataDir() const {
    return File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Nexus Drum Trigger");
}

void MainComponent::prepareToPlay(int samplesPerBlockExpected, double sampleRate) {
    const size_t cap = static_cast<size_t>(jmax(256, samplesPerBlockExpected));
    inBuf.assign(nexus::kMaxInputs, std::vector<float>(cap, 0.0f)); outX.assign(nexus::kMaxOutputs - 2, std::vector<float>(cap, 0.0f)); outL.assign(cap, 0.0f); outR.assign(cap, 0.0f);
    currentFs = sampleRate;
    engine.prepare(sampleRate);
    recorder->prepare(sampleRate, static_cast<int>(cap));
    addFactorySounds();
    loadCustomSounds();
    MessageManager::callAsync([this] { refreshAll(); });
}

void MainComponent::getNextAudioBlock(const AudioSourceChannelInfo& info) {
    auto* buf = info.buffer;
    auto* dev = deviceManager.getCurrentAudioDevice();
    if (dev == nullptr || inBuf.empty()) { info.clearActiveBufferRegion(); return; }

    const int nIn = dev->getActiveInputChannels().countNumberOfSetBits();
    const int nCh = buf->getNumChannels();
    const int cap = static_cast<int>(inBuf[0].size());

    for (int off = 0; off < info.numSamples; off += cap) {
        const int n = jmin(cap, info.numSamples - off);
        const int at = info.startSample + off;
        int use = jmin(nIn, nCh, static_cast<int>(nexus::kMaxInputs));
        for (int c = 0; c < nexus::kMaxInputs; ++c) {
            if (c < use) { FloatVectorOperations::copy(inBuf[static_cast<size_t>(c)].data(), buf->getReadPointer(c, at), n); inPtr[c] = inBuf[static_cast<size_t>(c)].data(); }
            else inPtr[c] = nullptr;
        }

        // testar com arquivo: o arquivo entra no lugar das entradas da interface
        if (recorder->testActive()) {
            float* tin[mdk::Recorder::kTestMaxCh] = {};
            for (int c = 0; c < mdk::Recorder::kTestMaxCh && c < nexus::kMaxInputs; ++c) tin[c] = inBuf[static_cast<size_t>(c)].data();
            const int used = recorder->feedTest(tin, n);
            for (int c = 0; c < nexus::kMaxInputs; ++c) {
                if (c < used) inPtr[c] = inBuf[static_cast<size_t>(c)].data();
                else if (inPtr[c] != nullptr) FloatVectorOperations::clear(inBuf[static_cast<size_t>(c)].data(), n);   // a interface fica muda
            }
            use = jmax(use, used);
        }
        float* extra[nexus::kMaxOutputs - 2] = {};
        for (int c = 2; c < nexus::kMaxOutputs; ++c) { if (c < nCh) { auto& v = outX[static_cast<size_t>(c - 2)]; FloatVectorOperations::clear(v.data(), n); extra[c - 2] = v.data(); } }
        recorder->beforeBlock(n);
        engine.processBlock(inPtr, use, outL.data(), outR.data(), n, extra);
        recorder->afterBlock(outL.data(), outR.data(), n);

        for (int ch = 0; ch < nCh; ++ch) {
            if (ch == 0) FloatVectorOperations::copy(buf->getWritePointer(0, at), outL.data(), n);
            else if (ch == 1) FloatVectorOperations::copy(buf->getWritePointer(1, at), outR.data(), n);
            else if (ch < nexus::kMaxOutputs) FloatVectorOperations::copy(buf->getWritePointer(ch, at), outX[static_cast<size_t>(ch - 2)].data(), n);
            else FloatVectorOperations::clear(buf->getWritePointer(ch, at), n);
        }
        if (nCh == 1) {
            auto* o = buf->getWritePointer(0, at);
            for (int i = 0; i < n; ++i) o[i] = 0.5f * (outL[static_cast<size_t>(i)] + outR[static_cast<size_t>(i)]);
        }
    }
}

int MainComponent::loadWavInto(const File& f) {
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd(fm.createReaderFor(f));
    if (rd == nullptr || rd->lengthInSamples < 64 || rd->sampleRate <= 0) return -1;
    const int64 len = jmin<int64>(rd->lengthInSamples, static_cast<int64>(rd->sampleRate * 10.0));
    AudioBuffer<float> buf(static_cast<int>(rd->numChannels), static_cast<int>(len));
    rd->read(&buf, 0, static_cast<int>(len), 0, true, true);
    std::vector<float> mono(static_cast<size_t>(len));
    for (int i = 0; i < len; ++i) { float v = 0.0f; for (int c = 0; c < buf.getNumChannels(); ++c) v += buf.getSample(c, i); mono[static_cast<size_t>(i)] = v / static_cast<float>(jmax(1, buf.getNumChannels())); }
    const double ratio = currentFs / rd->sampleRate;
    std::vector<float> out;
    if (std::abs(ratio - 1.0) < 1e-6) out = std::move(mono);
    else {
        const size_t n = static_cast<size_t>(static_cast<double>(mono.size()) * ratio);
        out.resize(n);
        for (size_t i = 0; i < n; ++i) {
            const double pos = static_cast<double>(i) / ratio; const size_t i0 = static_cast<size_t>(pos);
            const float fr = static_cast<float>(pos - static_cast<double>(i0));
            const float a = mono[jmin(i0, mono.size() - 1)], b = mono[jmin(i0 + 1, mono.size() - 1)];
            out[i] = a + (b - a) * fr;
        }
    }
    String name = f.getFileNameWithoutExtension();
    if (name.length() > 4 && name[3] == '_' && name.substring(0, 3).containsOnly("0123456789")) name = name.substring(4);
    return engine.soundBank().addCustom(name.toStdString(), std::move(out));
}

File MainComponent::factoryDir() {
#if JUCE_ANDROID
    const auto android = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Nexus Drum Trigger").getChildFile("Sounds");
    extractAndroidSounds(android);
    if (android.isDirectory()) return android;
#endif
    const auto exe = File::getSpecialLocation(File::currentExecutableFile);
    const File cands[] = {
        exe.getParentDirectory().getChildFile("Sounds"),                                   // Windows (instalador) / Linux
        exe.getParentDirectory().getParentDirectory().getChildFile("Resources/Sounds"),   // Mac (dentro do .app)
#ifdef NDT_SOURCE_SOUNDS
        File(NDT_SOURCE_SOUNDS),                                                           // rodando da pasta do projeto
#endif
    };
    for (auto& d : cands) if (d.isDirectory()) return d;
    return {};
}

void MainComponent::decodeFactorySounds() {
    factory.clear(); factoryKits.clear();
    const auto root = factoryDir();
    if (!root.isDirectory()) return;
    AudioFormatManager fm; fm.registerBasicFormats();
    auto packs = root.findChildFiles(File::findDirectories, false);
    packs.sort();
    for (auto& pack : packs) {
        const auto js = JSON::parse(pack.getChildFile("sons.json"));
        if (auto* kl = js["kits"].getArray())
            for (auto& k : *kl) {
                auto s = [&k](const char* f) { return k[f].toString().toStdString(); };
                auto fl = [&k](const char* f, double d) { return k.hasProperty(f) ? static_cast<float>(static_cast<double>(k[f])) : static_cast<float>(d); };
                factoryKits.push_back({s("name"), js["kit"].toString().toStdString(), s("kick"), s("snare"), s("hat"), s("tom1"), s("tom2"), s("floor"), s("crash"), s("ride"),
                                       fl("eqLow", 0), fl("eqMid", 0), fl("eqHigh", 0), fl("revWet", 0.12), fl("revRoom", 0.45), fl("blend", 0.6)});
            }
        auto* list = js["sounds"].getArray();
        if (list == nullptr) continue;
        for (auto& item : *list) {
            const auto dir = pack.getChildFile(item["id"].toString());
            const int nl = static_cast<int>(item["layers"]);
            auto layers = std::make_shared<nexus::Sound::Layers>();
            double rate = 44100.0;
            for (int l = 1; l <= nl; ++l) {
                std::vector<nexus::Take> takes;
                for (int rr = 1; rr <= 8; ++rr) {
                    const auto f = dir.getChildFile("v" + String(l).paddedLeft('0', 2) + "_rr" + String(rr) + ".flac");
                    if (!f.existsAsFile()) break;
                    std::unique_ptr<AudioFormatReader> rd(fm.createReaderFor(f));
                    if (rd == nullptr || rd->lengthInSamples < 2) continue;
                    rate = rd->sampleRate;
                    const int n = static_cast<int>(rd->lengthInSamples);
                    AudioBuffer<float> b(static_cast<int>(rd->numChannels), n);
                    rd->read(&b, 0, n, 0, true, true);
                    nexus::Take t;
                    t.L.assign(b.getReadPointer(0), b.getReadPointer(0) + n);
                    if (b.getNumChannels() > 1) t.R.assign(b.getReadPointer(1), b.getReadPointer(1) + n);
                    takes.push_back(std::move(t));
                }
                if (!takes.empty()) layers->push_back(std::move(takes));
            }
            if (layers->empty()) continue;
            FactorySound fsnd;
            fsnd.name = item["name"].toString().toStdString(); fsnd.cat = item["category"].toString().toStdString();
            fsnd.choke = static_cast<int>(item["choke"]); fsnd.layers = std::move(layers); fsnd.rate = rate;
            factory.push_back(std::move(fsnd));
        }
    }
}

void MainComponent::addFactorySounds() {
    for (auto& f : factory) engine.soundBank().addSampled(f.name, f.cat, f.choke, f.layers, f.rate, currentFs);
}

void MainComponent::loadCustomSounds() {
    auto files = dataDir().getChildFile("Sons").findChildFiles(File::findFiles, false, "*.*");
    files.sort();
    for (auto& f : files) loadWavInto(f);
}

void MainComponent::importSounds() {
    const auto dir = dataDir().getChildFile("Sons"); dir.createDirectory();
    chooser = std::make_shared<FileChooser>("Importar sons (WAV, AIFF, FLAC)", File::getSpecialLocation(File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectMultipleItems | FileBrowserComponent::canSelectFiles,
                         [this, dir](const FileChooser& fc) {
                             int last = -1;
                             for (auto& f : fc.getResults()) {
                                 int next = dir.getNumberOfChildFiles(File::findFiles) + 1;
                                 const auto dest = dir.getChildFile(String::formatted("%03d_", next) + f.getFileName());
                                 if (!f.copyFileTo(dest)) continue;
                                 const int idx = loadWavInto(dest);
                                 if (idx >= 0) last = idx;
                             }
                             if (last >= 0) { engine.params.previewSound = last; refreshAll(); }
                         });
}

int MainComponent::findSound(const std::string& name) const {
    auto& bank = engine.soundBank();
    for (int pass = 0; pass < 2; ++pass) {
        const std::string want = pass == 0 ? name : std::string(fallbackFor(name));
        for (int i = 0; i < bank.size(); ++i) if (bank.get(i).name == want) return i;
    }
    return 0;
}

void MainComponent::buildKitList() {
    kits.clear();
    for (int i = 0; i < kNumBuiltinKits; ++i) {
        const auto& b = kKits[i];
        kits.push_back({b.name, "", b.kick, b.snare, b.hat, b.tom1, b.tom2, b.floor, b.crash, b.ride, b.eqLow, b.eqMid, b.eqHigh, b.revWet, b.revRoom, b.blend});
    }
    for (auto& pk : factoryKits) kits.push_back(pk);
}

void MainComponent::stepKit(int delta) {
    const int n = static_cast<int>(kits.size());
    if (n == 0) return;
    const int next = currentKit < 0 ? (delta > 0 ? 0 : n - 1) : (currentKit + delta + n) % n;
    applyKit(next);
}

void MainComponent::saveKit() {
    dataDir().createDirectory();
    chooser = std::make_shared<FileChooser>("Salvar kit", dataDir().getChildFile("meu-kit.ndtkit"), "*.ndtkit");
    chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                         [this](const FileChooser& fc) {
                             const auto f = fc.getResult();
                             if (f != File()) savePreset(engine.params, f.withFileExtension("ndtkit"));
                         });
}

void MainComponent::loadKit() {
    dataDir().createDirectory();
    chooser = std::make_shared<FileChooser>("Abrir kit", dataDir(), "*.ndtkit");
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                         [this](const FileChooser& fc) {
                             const auto f = fc.getResult();
                             if (f.existsAsFile() && loadPreset(engine.params, f)) { currentKit = -1; kitLabel = f.getFileNameWithoutExtension(); dataDir().getChildFile("kit-atual.txt").replaceWithText(kitLabel); refreshAll(); }
                         });
}
