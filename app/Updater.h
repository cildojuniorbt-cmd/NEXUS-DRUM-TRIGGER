#pragma once
// Verificador de atualizações: consulta a última versão publicada no GitHub (Releases)
// e compara com a versão deste app. Roda numa thread própria para não travar a tela.
#include <juce_core/juce_core.h>
#include <atomic>
#include "AppDefaults.h"

class UpdateChecker : private juce::Thread {
public:
    enum State { Idle = 0, Checking, UpToDate, Available, Failed };

    UpdateChecker() : juce::Thread("Atualizacoes") {}
    ~UpdateChecker() override { stopThread(4000); }

    // nas lojas (App Store / Google Play) quem atualiza é a própria loja
    static constexpr bool enabled() {
       #if defined(NEXUS_STORE_BUILD) && NEXUS_STORE_BUILD
        return false;
       #else
        return true;
       #endif
    }

    void check() {
        if (!enabled() || isThreadRunning()) return;
        state = Checking;
        startThread();
    }

    State getState() const { return static_cast<State>(state.load()); }
    juce::String latestVersion() const { const juce::ScopedLock l(lock); return latest; }
    juce::String downloadPage() const { const juce::ScopedLock l(lock); return page; }

    // "0.4.10" > "0.4.9": compara número por número
    static bool isNewer(const juce::String& remote, const juce::String& local) {
        juce::StringArray a, b;
        a.addTokens(remote, ".", ""); b.addTokens(local, ".", "");
        for (int i = 0; i < juce::jmax(a.size(), b.size()); ++i) {
            const int x = i < a.size() ? a[i].getIntValue() : 0, y = i < b.size() ? b[i].getIntValue() : 0;
            if (x != y) return x > y;
        }
        return false;
    }

    // pega "0.4.5" de um texto como "Nexus Drum Trigger v0.4.5"
    static juce::String extractVersion(const juce::String& text) {
        juce::StringArray words;
        words.addTokens(text, " ", "");
        for (int i = words.size(); --i >= 0;) {
            auto w = words[i].trim();
            if (w.startsWithIgnoreCase("v")) w = w.substring(1);
            if (w.containsOnly("0123456789.") && w.containsChar('.')) return w;
        }
        return {};
    }

private:
    void run() override {
        const juce::URL url("https://api.github.com/repos/cildojuniorbt-cmd/NEXUS-DRUM-TRIGGER/releases/latest");
        auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                        .withConnectionTimeoutMs(8000)
                        .withExtraHeaders("User-Agent: NexusDrumTrigger\r\nAccept: application/vnd.github+json");
        std::unique_ptr<juce::InputStream> in(url.createInputStream(opts));
        if (in == nullptr || threadShouldExit()) { state = Failed; return; }
        const auto json = juce::JSON::parse(in->readEntireStreamAsString());
        const auto version = extractVersion(json.getProperty("name", "").toString());
        const auto html = json.getProperty("html_url", "").toString();
        if (version.isEmpty()) { state = Failed; return; }
        {
            const juce::ScopedLock l(lock);
            latest = version;
            page = html.isNotEmpty() ? html : juce::String("https://github.com/cildojuniorbt-cmd/NEXUS-DRUM-TRIGGER/releases/latest");
        }
        state = isNewer(version, JUCE_APPLICATION_VERSION_STRING) ? Available : UpToDate;
    }

    std::atomic<int> state{Idle};
    juce::CriticalSection lock;
    juce::String latest, page;
};
