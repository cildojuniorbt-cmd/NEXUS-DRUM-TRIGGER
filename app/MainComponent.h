#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <memory>
#include <vector>
#include "core/Engine.h"
#include "Theme.h"
#include "Updater.h"
#include "Recorder.h"

namespace mdk { class View; struct Host; }

// Janela principal: áudio, kits e sons; a interface é o Nexus MDK1 (mdk::View), escalada para a janela.
class MainComponent : public juce::AudioAppComponent, private juce::Timer, private juce::ChangeListener {
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override;
    void releaseResources() override {}

    void paint(juce::Graphics& g) override;
    void saveSession();
    void openAudio(bool withInputs);
    void saveAudioSetup();
    void changeListenerCallback(juce::ChangeBroadcaster*) override { saveAudioSetup(); }
    bool audioOpened = false;
    void resized() override;

private:
    void timerCallback() override;
    void refreshAll();
    void applyKit(int index);
    int findSound(const std::string& name) const;
    void stepKit(int delta);
    void showKitMenu(juce::Component* target);
    void saveKit();
    void loadKit();
    juce::File dataDir() const;
    void loadCustomSounds();
    // biblioteca de sons gravados: o áudio só é carregado quando alguma peça usa (e sai da memória quando ninguém usa)
    struct LibSound { juce::File dir; int nl = 0; std::string name, cat, group; int choke = 0; int idx = -1;
                      std::shared_ptr<const nexus::Sound::Layers> data; double rate = 44100.0; bool queued = false; double lastUsed = 0; };
    std::vector<LibSound> factory;
    std::vector<int> libOf;                     // índice no banco -> índice na biblioteca (-1 = não é da biblioteca)
    int libGen = 0;
    std::vector<std::pair<double, std::shared_ptr<const nexus::Sound::Layers>>> graveyard;
    int replayWant = -1; double replayAt = 0;
    void libTick(bool force = false);
    void queueLoad(int li);
    void loadNow(int li);
    static std::shared_ptr<const nexus::Sound::Layers> decodeLayers(const juce::File& dir, int nl, double& rate);
    juce::File bankDir() const;
    // banco de sons online (kits baixados do GitHub, sob demanda)
    struct OnlinePack { juce::String id, name, desc; int mb = 0; };
    std::vector<OnlinePack> onlinePacks();
    void downloadPack(const OnlinePack& pk);
    int installPack(const juce::File& dir);
    std::unique_ptr<juce::URL::DownloadTask> download;
    juce::String downloadName; std::atomic<int> downloadPct{-1};
    std::unique_ptr<juce::URL::DownloadTaskListener> downloadListener;
    int dlTick = 0;
    struct KitDef { std::string name, group, kick, snare, hat, tom1, tom2, floor, crash, ride; float eqLow, eqMid, eqHigh, revWet, revRoom, blend; std::vector<std::string> pads; };
    std::vector<KitDef> factoryKits, kits;
    void buildKitList();
    void decodeFactorySounds();
    void addFactorySounds();
    static juce::File factoryDir();
    void importSounds();
    int loadWavInto(const juce::File& f);
    double currentFs = 48000.0;
    int saveCountdown = 0;

    NexusLnF lnf;
    nexus::Engine engine;
    std::vector<std::vector<float>> inBuf;
    const float* inPtr[nexus::kMaxInputs] = {};
    std::vector<float> outL, outR;
    std::vector<std::vector<float>> outX;
    int currentKit = -1;
    juce::String kitLabel;
    std::shared_ptr<juce::FileChooser> chooser;
    UpdateChecker updater;
    int updDelay = 90;
    std::unique_ptr<mdk::Recorder> recorder;
    std::unique_ptr<mdk::Host> host;
    std::unique_ptr<mdk::View> view;
    juce::ThreadPool loader{1};               // carrega os sons em segundo plano (fica por último: é destruído primeiro)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
