#include <juce_gui_basics/juce_gui_basics.h>

#include "MainComponent.h"
#include "Theme.h"

class RigBenchApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "RigBench"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        // The RigBench look (README section 54), used by every tab and dialog.
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        window = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        window = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, theme::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    theme::LookAndFeel lookAndFeel;   // declared before the window, so it outlives it
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (RigBenchApplication)
