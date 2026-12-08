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
class MainComponent : public juce::AudioAppComponent, private juce::Timer {
public:
    MainComponent();
    ~MainComponent() override;

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override;
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override;
    void releaseResources() override {}

    void paint(juce::Graphics& g) override;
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
    struct FactorySound { std::string name, cat; int choke = 0; std::shared_ptr<const nexus::Sound::Layers> layers; double rate = 44100.0; };
    std::vector<FactorySound> factory;
    struct KitDef { std::string name, group, kick, snare, hat, tom1, tom2, floor, crash, ride; float eqLow, eqMid, eqHigh, revWet, revRoom, blend; };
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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
