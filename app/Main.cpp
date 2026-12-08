#include <juce_gui_basics/juce_gui_basics.h>
#include "MainComponent.h"
#include "AppDefaults.h"

class NexusDrumTriggerApp : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override { mainWindow = std::make_unique<MainWindow>(getApplicationName()); }
    void shutdown() override { mainWindow.reset(); }
    void systemRequestedQuit() override { quit(); }

    class MainWindow : public juce::DocumentWindow {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name, juce::Colours::black, DocumentWindow::allButtons) {
            setUsingNativeTitleBar(true);
            setContentOwned(new MainComponent(), true);
           #if JUCE_ANDROID || JUCE_IOS
            setFullScreen(true);   // tablet: tela inteira (o palco se ajusta ao tamanho)
           #else
            setResizable(true, true);
            setResizeLimits(800, 450, 3840, 2160);
            centreWithSize(1440, 811);
           #endif
            setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(NexusDrumTriggerApp)
