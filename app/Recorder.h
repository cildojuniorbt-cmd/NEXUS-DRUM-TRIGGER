#pragma once
// Nexus MDK1 · GRAVAR (mini DAW): grava o mix pronto, as faixas separadas e o MIDI de cada take,
// toca os takes de volta, faz o click e a contagem, e exporta em WAV ou OGG.
// O áudio é escrito em segundo plano (ThreadedWriter): a thread de áudio nunca espera pelo disco.
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include "core/Engine.h"

namespace mdk {

class Recorder {
public:
    enum State { Idle = 0, CountIn, Recording, Playing };
    static constexpr int kSlots = nexus::kRecTracks;   // faixas de áudio (0 = mix)
    static constexpr int kMidi = kSlots;               // índice da faixa MIDI na lista
    static constexpr int kPeakRate = 100;              // picos por segundo (forma de onda)
    static constexpr int kMaxPeaks = kPeakRate * 60 * 30;  // até 30 minutos por take
    static constexpr int kMaxEvents = 20000;

    struct Track { juce::String name, sub, file; int slot = 0; int channels = 2; bool midi = false; };
    struct TakeInfo { juce::File dir; juce::String name; double seconds = 0; bool fav = false; int bpm = 120; juce::Time time; };
    struct Event { int64_t pos = 0; int note = 36; float vel = 0; };

    // ajustes da tela (lidos pela thread de áudio)
    std::atomic<bool> clickOn{true}, countOn{true}, loopOn{false}, dryOn{false};
    std::atomic<int> bpm{120};
    std::atomic<bool> arm[2][kSlots + 1], mute[2][kSlots + 1], solo[2][kSlots + 1];   // [0] = Modo HX, [1] = Módulo

    explicit Recorder(nexus::Engine& eng) : e(eng) {
        for (int m = 0; m < 2; ++m)
            for (int t = 0; t <= kSlots; ++t) { arm[m][t] = (t == 0 || t == kMidi); mute[m][t] = (t != 0 && t != kMidi); solo[m][t] = false; }
        for (auto& p : peaks) p.assign(static_cast<size_t>(kMaxPeaks), 0.0f);
        events.resize(kMaxEvents);
        io.startThread();
        fm.registerBasicFormats();
        rescan();
    }
    ~Recorder() {
        clearTestFile();
        stop();
        { const juce::SpinLock::ScopedLockType sl(playLock); play.reset(); }
        io.stopThread(2000);
    }

    // ------------------------------------------------------------------ pastas
    static juce::File baseDir() {
       #if JUCE_ANDROID || JUCE_IOS
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Nexus MDK1");
       #else
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Nexus MDK1");
       #endif
    }
    static juce::File takesDir(bool hx) { return baseDir().getChildFile(juce::String::fromUTF8(u8"Gravações")).getChildFile(hx ? "Modo HX" : juce::String::fromUTF8(u8"Bateria eletrônica")); }
    static juce::File exportDir() { return baseDir().getChildFile("Exportados"); }

    // faixas de cada modo
    std::vector<Track> tracksFor(bool hx) const {
        auto u = [](const char* s) { return juce::String::fromUTF8(s); };
        if (hx) {
            const bool st = e.params.eadMic2Input.load() >= 0;
            return {{u("MIX PRONTO"), u("Estéreo · acústico + kit"), "Mix.wav", 0, 2},
                    {u("ACÚSTICO"), u("Microfone · som real"), u("Acustico.wav"), 1, st ? 2 : 1},
                    {u("KIT NEXUS"), u("Som somado às peças"), "Kit.wav", 2, 2},
                    {u("TRIGGER"), u("Bumbo · sinal cru"), "Trigger.wav", 3, 1},
                    {u("MIDI"), u("Notas detectadas"), "Notas.mid", 0, 0, true}};
        }
        const bool oh = e.params.ohEnabled.load();
        return {{u("MIX PRONTO"), u("Estéreo · saída master"), "Mix.wav", 0, 2},
                {u("BUMBO"), u("Canal 1"), "Bumbo.wav", 1, 2},
                {u("CAIXA"), u("Canal 2"), "Caixa.wav", 2, 2},
                {u("TONS"), u("Tons e surdos · canais 3–7"), "Tons.wav", 3, 2},
                {oh ? u("OVERHEADS") : u("PRATOS"), oh ? u("Microfones · som real") : u("Chimbal e pratos · 8–16"), oh ? "Overheads.wav" : "Pratos.wav", 4, 2},
                {u("MIDI"), u("Notas dos 16 pads"), "Notas.mid", 0, 0, true}};
    }
    // índice da faixa na lista -> chave de arm/mute/solo (o MIDI é sempre kMidi)
    static int key(const Track& t) { return t.midi ? kMidi : t.slot; }

    // ------------------------------------------------------------------ thread de áudio
    void prepare(double fs, int maxBlock) {
        sr = fs > 0 ? fs : 48000.0;
        for (int t = 0; t < kSlots; ++t) { bufL[t].assign(static_cast<size_t>(maxBlock), 0.0f); bufR[t].assign(static_cast<size_t>(maxBlock), 0.0f); }
        pbL.assign(static_cast<size_t>(maxBlock), 0.0f); pbR.assign(static_cast<size_t>(maxBlock), 0.0f);
        peakStep = juce::jmax(1, static_cast<int>(sr / kPeakRate));
        auto mk = [&](std::vector<float>& v, float f) {
            v.resize(static_cast<size_t>(sr * 0.035));
            for (size_t i = 0; i < v.size(); ++i) { const float t = static_cast<float>(i / sr); v[i] = std::sin(6.2831853f * f * t) * std::exp(-t * 90.0f) * 0.55f; }
        };
        mk(clickHi, 1760.0f); mk(clickLo, 1175.0f);
        testBuf.setSize(kTestMaxCh, juce::jmax(16, maxBlock));
        testTransport.prepareToPlay(juce::jmax(16, maxBlock), sr);
    }

    // ------------------------------------------------------------------ testar com arquivo (entrada virtual)
    static constexpr int kTestMaxCh = 8;
    bool loadTestFile(const juce::File& f) {
        stopTest();
        std::unique_ptr<juce::AudioFormatReader> rd(fm.createReaderFor(f));
        if (rd == nullptr || rd->lengthInSamples <= 0) return false;
        testCh = juce::jlimit(1, kTestMaxCh, static_cast<int>(rd->numChannels));
        testLen = static_cast<double>(rd->lengthInSamples) / rd->sampleRate;
        const double fileRate = rd->sampleRate;
        auto src = std::make_unique<juce::AudioFormatReaderSource>(rd.release(), true);
        testTransport.setSource(src.get(), static_cast<int>(sr), &io, fileRate, testCh);
        testSrc = std::move(src);
        testName = f.getFileName();
        testOn = true; testEnded = false;
        return true;
    }
    void clearTestFile() { stopTest(); testOn = false; testTransport.setSource(nullptr); testSrc.reset(); testName.clear(); }
    bool testActive() const { return testOn.load(); }
    bool testPlaying() const { return testTransport.isPlaying(); }
    void playTest(bool fromStart) { if (!testOn.load()) return; if (fromStart || testTransport.hasStreamFinished()) testTransport.setPosition(0); testEnded = false; testTransport.start(); }
    void stopTest() { testTransport.stop(); }
    double testPosition() const { return testTransport.getCurrentPosition(); }
    double testLength() const { return testLen; }
    int testChannels() const { return testCh; }
    juce::String testFileName() const { return testName; }
    bool testFinished() { return testEnded.exchange(false); }
    void seekTest(double s) { testTransport.setPosition(juce::jmax(0.0, s)); }
    // thread de áudio, antes do motor: o arquivo entra no lugar das entradas (devolve quantos canais usou)
    int feedTest(float* const* in, int n) {
        if (!testOn.load()) return 0;
        juce::AudioSourceChannelInfo info(&testBuf, 0, n);
        testBuf.clear(0, n);
        const bool was = testTransport.isPlaying();
        if (was) testTransport.getNextAudioBlock(info);
        for (int c = 0; c < testCh; ++c) if (in[c]) juce::FloatVectorOperations::copy(in[c], testBuf.getReadPointer(c), n);
        if (was && testTransport.hasStreamFinished()) { testTransport.stop(); testEnded = true; }
        return testCh;
    }
    // antes do motor: aponta as faixas para os buffers do gravador
    void beforeBlock(int n) {
        juce::ignoreUnused(n);
        for (int t = 0; t < kSlots; ++t) { tap.L[t] = bufL[t].data(); tap.R[t] = bufR[t].data(); }
        tap.dryMix = dryOn.load(std::memory_order_relaxed);
        e.tap = bufL[0].empty() ? nullptr : &tap;
    }
    // depois do motor: grava, toca o take, soma o click
    void afterBlock(float* outL, float* outR, int n) {
        e.tap = nullptr;
        if (bufL[0].empty()) return;
        { // medidor da gravação (mix)
            float a = 0, b = 0;
            for (int i = 0; i < n; ++i) { a = juce::jmax(a, std::abs(bufL[0][static_cast<size_t>(i)])); b = juce::jmax(b, std::abs(bufR[0][static_cast<size_t>(i)])); }
            if (a > meterL.load()) meterL = a;
            if (b > meterR.load()) meterR = b;
            if (juce::jmax(a, b) > peakHold.load()) peakHold = juce::jmax(a, b);
        }
        const int st = state.load();
        if (st == Idle) return;
        int64_t pos = tpos.load();
        const double beatLen = sr * 60.0 / juce::jlimit(30, 300, bpm.load());
        int from = 0;
        if (st == CountIn) {
            const int64_t left = -pos;
            const int k = static_cast<int>(juce::jmin<int64_t>(left, n));
            runClick(outL, outR, 0, k, pos, beatLen, true);
            pos += k; from = k;
            if (pos >= 0) state = Recording;
            else { tpos = pos; return; }
        }
        const int m = n - from;
        if (state.load() == Recording) {
            writeBlock(from, m, pos);
            if (clickOn.load()) runClick(outL, outR, from, n, pos, beatLen, false);
            tpos = pos + m;
            return;
        }
        if (st == Playing) {
            playBlock(outL, outR, n, pos);
            if (clickOn.load()) runClick(outL, outR, 0, n, pos, beatLen, false);
        }
    }

    // ------------------------------------------------------------------ transporte (tela)
    int getState() const { return state.load(); }
    double seconds() const { return static_cast<double>(tpos.load()) / sr; }
    double length() const { return state.load() == Recording ? seconds() : curLen; }
    double sampleRate() const { return sr; }
    bool recordingHx() const { return recHx; }

    bool record() {
        if (state.load() == Recording || state.load() == CountIn) return false;
        stopPlay();
        const bool hx = isHxMode();
        recHx = hx; recTracks = tracksFor(hx);
        auto dir = takesDir(hx);
        dir.createDirectory();
        const int num = nextNumber(dir);
        recName = "Take " + juce::String(num);
        recDir = dir.getChildFile(recName);
        recDir.createDirectory();
        const int mi = hx ? 0 : 1;
        { const juce::ScopedLock sl(writerLock);
          for (int s = 0; s < kSlots; ++s) writer[s].reset();
          recMask = 0;
          for (auto& t : recTracks) {
              if (!arm[mi][key(t)].load()) continue;
              if (t.midi) { recMask |= 1 << kMidi; continue; }
              auto f = recDir.getChildFile(t.file);
              std::unique_ptr<juce::OutputStream> os(f.createOutputStream());
              if (os == nullptr) continue;
              juce::WavAudioFormat wav;
              if (auto* w = wav.createWriterFor(os.get(), sr, static_cast<unsigned>(t.channels), 24, {}, 0)) {
                  os.release();
                  writer[t.slot] = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(w, io, static_cast<int>(sr * 4));
                  recCh[t.slot] = t.channels;
                  recMask |= 1 << t.slot;
              }
          } }
        nPeaks = 0; nEvents = 0; peakCnt = 0; for (auto& a : peakAcc) a = 0;
        curTake = -1; peaksMask = recMask; curLen = 0;
        { const juce::SpinLock::ScopedLockType sl(playLock); play.reset(); }
        const double beatLen = sr * 60.0 / juce::jlimit(30, 300, bpm.load());
        tpos = countOn.load() ? -static_cast<int64_t>(beatLen * 4) : 0;
        recActive = true;
        state = countOn.load() ? CountIn : Recording;
        return true;
    }
    void stop() {
        const int st = state.load();
        if (recActive) {
            recActive = false;
            state = Idle;
            const double len = juce::jmax<int64_t>(0, tpos.load()) / sr;
            { const juce::ScopedLock sl(writerLock); for (auto& w : writer) w.reset(); }
            if (st == CountIn || len < 0.2) { recDir.deleteRecursively(); tpos = 0; rescan(); return; }
            finishTake(len);
            rescan();
            for (int i = 0; i < static_cast<int>(takes.size()); ++i) if (takes[static_cast<size_t>(i)].dir == recDir) select(i);
            tpos = 0;
            return;
        }
        stopPlay();
    }
    void togglePlay() {
        if (state.load() == Playing) { stopPlay(); return; }
        if (state.load() != Idle || curTake < 0) return;
        if (tpos.load() >= static_cast<int64_t>(curLen * sr) - 1) tpos = 0;
        state = Playing;
    }
    void seek(double s) { if (state.load() != Recording && state.load() != CountIn) tpos = static_cast<int64_t>(juce::jmax(0.0, s) * sr); }
    void toStart() { if (state.load() != Recording && state.load() != CountIn) tpos = 0; }
    void stopPlay() { if (state.load() == Playing) state = Idle; }

    // ------------------------------------------------------------------ takes
    std::vector<TakeInfo> takes;   // do modo atual, o mais novo primeiro
    int curTake = -1;
    std::atomic<int> takesHx{-1};
    std::vector<Track> curTracks;
    juce::String curName;

    void rescan() {
        const bool hx = isHxMode();
        takesHx = hx ? 1 : 0;
        takes.clear();
        for (auto& d : takesDir(hx).findChildFiles(juce::File::findDirectories, false, "Take *")) {
            auto x = juce::parseXML(d.getChildFile("take.xml"));
            if (x == nullptr) continue;
            TakeInfo t; t.dir = d; t.name = x->getStringAttribute("name", d.getFileName()); t.seconds = x->getDoubleAttribute("seconds");
            t.fav = x->getBoolAttribute("fav"); t.bpm = x->getIntAttribute("bpm", 120); t.time = d.getCreationTime();
            takes.push_back(t);
        }
        std::sort(takes.begin(), takes.end(), [](const TakeInfo& a, const TakeInfo& b) { return a.dir.getFileName().fromFirstOccurrenceOf("Take ", false, false).getIntValue()
                                                                                              > b.dir.getFileName().fromFirstOccurrenceOf("Take ", false, false).getIntValue(); });
        if (curTake >= static_cast<int>(takes.size())) curTake = -1;
    }
    void syncMode() {   // trocou de modo: mostra os takes do outro modo
        const bool hx = isHxMode();
        if (takesHx.load() == (hx ? 1 : 0) || state.load() == Recording || state.load() == CountIn) return;
        stopPlay(); curTake = -1; curLen = 0; tpos = 0; nPeaks = 0; nEvents = 0; peaksMask = 0;
        { const juce::SpinLock::ScopedLockType sl(playLock); play.reset(); }
        rescan();
        if (!takes.empty()) select(0);
    }
    bool select(int i) {
        if (i < 0 || i >= static_cast<int>(takes.size()) || state.load() == Recording || state.load() == CountIn) return false;
        stopPlay();
        const auto& t = takes[static_cast<size_t>(i)];
        auto x = juce::parseXML(t.dir.getChildFile("take.xml"));
        if (x == nullptr) return false;
        curTake = i; curName = t.name; curLen = t.seconds; tpos = 0;
        bpm = t.bpm;
        curTracks.clear();
        auto ps = std::make_unique<PlaySet>();
        for (auto* tr : x->getChildWithTagNameIterator("track")) {
            Track k; k.name = tr->getStringAttribute("name"); k.sub = tr->getStringAttribute("sub"); k.file = tr->getStringAttribute("file");
            k.slot = tr->getIntAttribute("slot"); k.channels = tr->getIntAttribute("channels", 2); k.midi = tr->getBoolAttribute("midi");
            curTracks.push_back(k);
            if (k.midi || k.slot < 0 || k.slot >= kSlots) continue;
            auto f = t.dir.getChildFile(k.file);
            if (auto* rd = fm.createReaderFor(f)) {
                auto* br = new juce::BufferingAudioReader(rd, io, static_cast<int>(sr * 3));
                br->setReadTimeout(0);
                ps->reader[k.slot].reset(br);
                ps->ch[k.slot] = static_cast<int>(rd->numChannels);
            }
        }
        ps->len = static_cast<int64_t>(curLen * sr);
        { const juce::SpinLock::ScopedLockType sl(playLock); play = std::move(ps); }
        loadPeaks(t.dir);
        loadMidi(t.dir.getChildFile("Notas.mid"));
        return true;
    }
    void setFav(int i, bool f) { if (auto x = xmlOf(i)) { x->setAttribute("fav", f); x->writeTo(takes[static_cast<size_t>(i)].dir.getChildFile("take.xml")); takes[static_cast<size_t>(i)].fav = f; } }
    void rename(int i, const juce::String& n) { if (auto x = xmlOf(i)) { x->setAttribute("name", n); x->writeTo(takes[static_cast<size_t>(i)].dir.getChildFile("take.xml")); takes[static_cast<size_t>(i)].name = n; if (i == curTake) curName = n; } }
    void remove(int i) {
        if (i < 0 || i >= static_cast<int>(takes.size())) return;
        if (i == curTake) { stopPlay(); { const juce::SpinLock::ScopedLockType sl(playLock); play.reset(); } curTake = -1; curLen = 0; nPeaks = 0; nEvents = 0; peaksMask = 0; }
        takes[static_cast<size_t>(i)].dir.deleteRecursively();
        rescan();
        if (curTake < 0 && !takes.empty()) select(0);
    }

    // ------------------------------------------------------------------ desenho (forma de onda e notas)
    int numPeaks() const { return nPeaks.load(); }
    int peaksAvailable() const { return peaksMask.load(); }
    const float* peaksOf(int slot) const { return peaks[static_cast<size_t>(slot)].data(); }
    int numEvents() const { return nEvents.load(); }
    const Event& event(int i) const { return events[static_cast<size_t>(i)]; }
    float takeMeter(bool left) { auto& m = left ? meterL : meterR; const float v = m.load(); m = v * 0.0f; return v; }
    float peakDb() { return 20.0f * std::log10(juce::jmax(1.0e-6f, peakHold.load())); }
    void resetPeak() { peakHold = 0; }

    // ------------------------------------------------------------------ exportar
    enum Format { Wav24 = 0, Wav16, Ogg };
    // exporta em segundo plano; done(ok, pasta)
    void exportTake(int i, bool mix, bool stems, bool midi, int format, std::function<void(bool, juce::File, juce::Array<juce::File>)> done) {
        if (i < 0 || i >= static_cast<int>(takes.size())) { done(false, {}, {}); return; }
        auto t = takes[static_cast<size_t>(i)];
        auto x = juce::parseXML(t.dir.getChildFile("take.xml"));
        if (x == nullptr) { done(false, {}, {}); return; }
        std::vector<Track> tr;
        for (auto* e2 : x->getChildWithTagNameIterator("track"))
            tr.push_back({e2->getStringAttribute("name"), {}, e2->getStringAttribute("file"), e2->getIntAttribute("slot"), e2->getIntAttribute("channels", 2), e2->getBoolAttribute("midi")});
        const juce::String mode = x->getBoolAttribute("hx") ? "HX" : juce::String::fromUTF8(u8"Módulo");
        auto out = exportDir().getChildFile(juce::File::createLegalFileName(t.name + " - " + mode));
        juce::Thread::launch([tr, t, out, mix, stems, midi, format, done] {
            out.createDirectory();
            juce::AudioFormatManager afm; afm.registerBasicFormats();
            juce::Array<juce::File> made; bool ok = true;
            for (auto& k : tr) {
                const bool isMix = !k.midi && k.slot == 0;
                if (k.midi) {
                    if (!midi) continue;
                    auto src = t.dir.getChildFile(k.file);
                    auto dst = out.getChildFile(juce::File::createLegalFileName(t.name + " - MIDI.mid"));
                    if (src.existsAsFile() && src.copyFileTo(dst)) made.add(dst);
                    continue;
                }
                if ((isMix && !mix) || (!isMix && !stems)) continue;
                auto src = t.dir.getChildFile(k.file);
                if (!src.existsAsFile()) continue;
                std::unique_ptr<juce::AudioFormatReader> rd(afm.createReaderFor(src));
                if (rd == nullptr) { ok = false; continue; }
                const juce::String ext = format == Ogg ? ".ogg" : ".wav";
                auto dst = out.getChildFile(juce::File::createLegalFileName(t.name + " - " + niceName(k.name) + ext));
                dst.deleteFile();
                std::unique_ptr<juce::OutputStream> os(dst.createOutputStream());
                if (os == nullptr) { ok = false; continue; }
                std::unique_ptr<juce::AudioFormatWriter> w;
                if (format == Ogg) {
                    juce::OggVorbisAudioFormat ogg;
                    const int q = juce::jmax(0, ogg.getQualityOptions().size() - 2);
                    w.reset(ogg.createWriterFor(os.get(), rd->sampleRate, rd->numChannels, 16, {}, q));
                } else {
                    juce::WavAudioFormat wav;
                    w.reset(wav.createWriterFor(os.get(), rd->sampleRate, rd->numChannels, format == Wav16 ? 16 : 24, {}, 0));
                }
                if (w == nullptr) { ok = false; continue; }
                os.release();
                ok = w->writeFromAudioReader(*rd, 0, rd->lengthInSamples) && ok;
                w.reset();
                made.add(dst);
            }
            juce::MessageManager::callAsync([done, ok, out, made] { done(ok && !made.isEmpty(), out, made); });
        });
    }
    static juce::String niceName(const juce::String& n) {
        if (n == "MIX PRONTO") return "Mix";
        return n.substring(0, 1) + n.substring(1).toLowerCase();
    }

private:
    struct PlaySet {
        std::unique_ptr<juce::AudioFormatReader> reader[kSlots];
        int ch[kSlots] = {};
        int64_t len = 0;
    };

    bool isHxMode() const { return e.params.mode.load() == static_cast<int>(nexus::Mode::Hybrid); }
    static int nextNumber(const juce::File& dir) {
        int num = 1;
        for (auto& d : dir.findChildFiles(juce::File::findDirectories, false, "Take *"))
            num = juce::jmax(num, d.getFileName().fromFirstOccurrenceOf("Take ", false, false).getIntValue() + 1);
        return num;
    }
    std::unique_ptr<juce::XmlElement> xmlOf(int i) {
        if (i < 0 || i >= static_cast<int>(takes.size())) return {};
        return juce::parseXML(takes[static_cast<size_t>(i)].dir.getChildFile("take.xml"));
    }

    void runClick(float* L, float* R, int from, int to, int64_t pos, double beatLen, bool counting) {
        if (!counting && !clickOn.load()) return;
        for (int i = from; i < to; ++i) {
            const int64_t p = pos + (i - from);
            const double b1 = std::floor(static_cast<double>(p) / beatLen), b0 = std::floor(static_cast<double>(p - 1) / beatLen);
            if (b1 != b0) { clickIdx = 0; clickAcc = (static_cast<int64_t>(b1) % 4 + 4) % 4 == 0; }
            if (clickIdx >= 0) {
                const auto& cb = clickAcc ? clickHi : clickLo;
                if (clickIdx < static_cast<int>(cb.size())) { const float v = cb[static_cast<size_t>(clickIdx++)]; L[i] += v; R[i] += v; }
                else clickIdx = -1;
            }
        }
    }

    void writeBlock(int from, int m, int64_t pos) {
        if (m <= 0) return;
        const int mask = recMask;
        {
            const juce::ScopedTryLock sl(writerLock);
            if (sl.isLocked())
                for (int s = 0; s < kSlots; ++s) {
                    if (!(mask & (1 << s)) || writer[s] == nullptr) continue;
                    const float* ch[2] = {bufL[s].data() + from, bufR[s].data() + from};
                    writer[s]->write(ch, m);
                }
        }
        // picos para a forma de onda
        int np = nPeaks.load();
        for (int i = 0; i < m; ++i) {
            for (int s = 0; s < kSlots; ++s) {
                if (!(mask & (1 << s))) continue;
                const size_t k = static_cast<size_t>(from + i);
                peakAcc[s] = juce::jmax(peakAcc[s], std::abs(bufL[s][k]), recCh[s] > 1 ? std::abs(bufR[s][k]) : 0.0f);
            }
            if (++peakCnt >= peakStep) {
                peakCnt = 0;
                if (np < kMaxPeaks) { for (int s = 0; s < kSlots; ++s) { peaks[static_cast<size_t>(s)][static_cast<size_t>(np)] = peakAcc[s]; peakAcc[s] = 0; } ++np; }
            }
        }
        nPeaks.store(np);
        // MIDI
        if (mask & (1 << kMidi)) {
            int ne = nEvents.load();
            for (int h = 0; h < tap.numHits && ne < kMaxEvents; ++h) {
                const auto& hh = tap.hits[h];
                if (hh.offset < from) continue;
                const int note = hh.zone ? e.params.midiZoneNote[juce::jlimit(0, 5, hh.idx)].load() : e.params.midiNote[juce::jlimit(0, nexus::kNumPads - 1, hh.idx)].load();
                events[static_cast<size_t>(ne++)] = {pos + (hh.offset - from), note, hh.vel};
            }
            nEvents.store(ne);
        }
        if (np >= kMaxPeaks) state = Idle;   // limite de 30 minutos
    }

    void playBlock(float* L, float* R, int n, int64_t pos) {
        const juce::SpinLock::ScopedTryLockType sl(playLock);
        if (!sl.isLocked() || play == nullptr) return;
        const int mi = recHxShown();
        bool anySolo = false;
        for (int s = 0; s < kSlots; ++s) if (solo[mi][s].load()) anySolo = true;
        int64_t p = pos;
        int done = 0;
        while (done < n) {
            const int m = static_cast<int>(juce::jmin<int64_t>(n - done, play->len - p));
            if (m <= 0) {
                if (loopOn.load() && play->len > 0) { p = 0; continue; }
                state = Idle; p = 0; break;
            }
            for (int s = 0; s < kSlots; ++s) {
                auto* rd = play->reader[s].get();
                if (rd == nullptr) continue;
                const bool on = anySolo ? solo[mi][s].load() : !mute[mi][s].load();
                if (!on) continue;
                float* ch[2] = {pbL.data(), pbR.data()};
                juce::FloatVectorOperations::clear(pbL.data(), m); juce::FloatVectorOperations::clear(pbR.data(), m);
                rd->read(ch, play->ch[s] > 1 ? 2 : 1, p, m);
                const float* r = play->ch[s] > 1 ? pbR.data() : pbL.data();
                juce::FloatVectorOperations::add(L + done, pbL.data(), m);
                juce::FloatVectorOperations::add(R + done, r, m);
            }
            done += m; p += m;
        }
        tpos = p;
    }
    int recHxShown() const { return takesHx.load() == 1 ? 0 : 1; }

    void finishTake(double len) {
        curLen = len;
        juce::XmlElement x("take");
        x.setAttribute("name", recName); x.setAttribute("seconds", len); x.setAttribute("bpm", bpm.load());
        x.setAttribute("hx", recHx); x.setAttribute("samplerate", sr); x.setAttribute("fav", false);
        x.setAttribute("dry", dryOn.load());
        for (auto& t : recTracks) {
            const int k = key(t);
            if (!(recMask & (1 << k))) continue;
            auto* el = x.createNewChildElement("track");
            el->setAttribute("name", t.name); el->setAttribute("sub", t.sub); el->setAttribute("file", t.file);
            el->setAttribute("slot", t.slot); el->setAttribute("channels", t.channels); el->setAttribute("midi", t.midi);
        }
        x.writeTo(recDir.getChildFile("take.xml"));
        // picos
        { juce::FileOutputStream os(recDir.getChildFile("picos.bin"));
          if (os.openedOk()) {
              os.setPosition(0); os.truncate();
              const int np = nPeaks.load(); os.writeInt(np); os.writeInt(recMask);
              for (int s = 0; s < kSlots; ++s) if (recMask & (1 << s)) os.write(peaks[static_cast<size_t>(s)].data(), static_cast<size_t>(np) * sizeof(float));
          } }
        // MIDI (canal 10, nota de cada peça)
        if (recMask & (1 << kMidi)) {
            juce::MidiMessageSequence seq;
            const double tpq = 960.0, spb = sr * 60.0 / bpm.load();
            seq.addEvent(juce::MidiMessage::tempoMetaEvent(static_cast<int>(60000000.0 / bpm.load())), 0);
            const int ch = juce::jlimit(1, 16, e.params.midiOutChannel.load());
            for (int i = 0; i < nEvents.load(); ++i) {
                const auto& ev = events[static_cast<size_t>(i)];
                const int note = ev.note;
                const double tk = static_cast<double>(ev.pos) / spb * tpq;
                const auto vel = static_cast<juce::uint8>(juce::jlimit(1, 127, juce::roundToInt(ev.vel * 127.0f)));
                seq.addEvent(juce::MidiMessage::noteOn(ch, note, vel), tk);
                seq.addEvent(juce::MidiMessage::noteOff(ch, note), tk + tpq / 8);
            }
            seq.updateMatchedPairs();
            juce::MidiFile mf; mf.setTicksPerQuarterNote(static_cast<int>(tpq)); mf.addTrack(seq);
            juce::FileOutputStream os(recDir.getChildFile("Notas.mid"));
            if (os.openedOk()) { os.setPosition(0); os.truncate(); mf.writeTo(os); }
        }
    }
    void loadPeaks(const juce::File& dir) {
        nPeaks = 0; peaksMask = 0;
        juce::FileInputStream is(dir.getChildFile("picos.bin"));
        if (!is.openedOk()) return;
        const int np = juce::jlimit(0, kMaxPeaks, is.readInt()); const int mask = is.readInt();
        for (int s = 0; s < kSlots; ++s) if (mask & (1 << s)) is.read(peaks[static_cast<size_t>(s)].data(), static_cast<int>(static_cast<size_t>(np) * sizeof(float)));
        nPeaks = np; peaksMask = mask;
    }
    void loadMidi(const juce::File& f) {
        nEvents = 0;
        juce::FileInputStream is(f);
        if (!is.openedOk()) return;
        juce::MidiFile mf;
        if (!mf.readFrom(is) || mf.getNumTracks() == 0) return;
        mf.convertTimestampTicksToSeconds();
        int ne = 0;
        for (int tr = 0; tr < mf.getNumTracks(); ++tr)
            for (auto* m : *mf.getTrack(tr))
                if (m->message.isNoteOn() && ne < kMaxEvents) {
                    const int note = m->message.getNoteNumber();
                    events[static_cast<size_t>(ne++)] = {static_cast<int64_t>(m->message.getTimeStamp() * sr), note, m->message.getFloatVelocity()};
                }
        nEvents = ne;
        peaksMask = peaksMask.load() | (1 << kMidi);
    }
public:
    static int lane(int note) {   // nota -> linha do desenho (0 = bumbo ... 3 = pratos)
        if (note == 35 || note == 36) return 0;
        if (note == 37 || note == 38 || note == 40) return 1;
        if (note == 42 || note == 44 || note == 46) return 3;
        if (note >= 41 && note <= 50 && note != 46 && note != 49) return 2;
        return 3;
    }

private:
    nexus::Engine& e;
    nexus::RecTap tap;
    double sr = 48000.0;
    std::vector<float> bufL[kSlots], bufR[kSlots], pbL, pbR, clickHi, clickLo;
    int clickIdx = -1; bool clickAcc = false;
    std::atomic<int> state{Idle};
    std::atomic<int64_t> tpos{0};
    std::atomic<float> meterL{0}, meterR{0}, peakHold{0};
    double curLen = 0;

    juce::TimeSliceThread io{"Nexus gravador"};
    juce::AudioFormatManager fm;
    juce::CriticalSection writerLock;
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer[kSlots];
    int recCh[kSlots] = {2, 2, 2, 2, 2};
    int recMask = 0;
    bool recHx = true, recActive = false;
    std::vector<Track> recTracks;
    juce::File recDir;
    juce::String recName;

    juce::SpinLock playLock;
    juce::AudioTransportSource testTransport;
    std::unique_ptr<juce::AudioFormatReaderSource> testSrc;
    juce::AudioBuffer<float> testBuf;
    std::atomic<bool> testOn{false}, testEnded{false};
    int testCh = 0; double testLen = 0; juce::String testName;
    std::unique_ptr<PlaySet> play;

    std::array<std::vector<float>, kSlots> peaks;
    float peakAcc[kSlots] = {};
    int peakCnt = 0, peakStep = 480;
    std::atomic<int> nPeaks{0}, peaksMask{0}, nEvents{0};
    std::vector<Event> events;
};

} // namespace mdk
