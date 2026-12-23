// M∞ Mateo Infinity Pro - the Standalone program: its own window (Polish, native title bar, no
// English "Options" bar). The audio interface is set up on MASZYNA POMIAROWA -> USTAWIENIA.
#if JucePlugin_Build_Standalone && JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{

class MateoStandaloneWindow : public juce::DocumentWindow
{
public:
    explicit MateoStandaloneWindow (std::unique_ptr<juce::StandalonePluginHolder> h)
        : juce::DocumentWindow (juce::String::fromUTF8 ("M∞ Mateo Infinity Pro"), juce::Colour (0xff101114), juce::DocumentWindow::allButtons),
          holder (std::move (h))
    {
        setUsingNativeTitleBar (true);
        if (auto* p = holder->processor.get())
            if (auto* ed = p->createEditorIfNeeded())
            {
                setContentOwned (ed, true);
                const double aspect = static_cast<double> (ed->getWidth()) / juce::jmax (1, ed->getHeight());
                setResizable (true, false);
                setResizeLimits (ed->getWidth() * 3 / 4, ed->getHeight() * 3 / 4, ed->getWidth() * 2, ed->getHeight() * 2);
                if (auto* c = getConstrainer()) c->setFixedAspectRatio (aspect);
            }
        const auto x = holder->settings != nullptr ? holder->settings->getIntValue ("windowX", -1) : -1;
        const auto y = holder->settings != nullptr ? holder->settings->getIntValue ("windowY", -1) : -1;
        if (x >= 0 && y >= 0) setTopLeftPosition (x, y); else centreWithSize (getWidth(), getHeight());
    }

    ~MateoStandaloneWindow() override
    {
        if (holder->settings != nullptr)
        {
            holder->settings->setValue ("windowX", getX());
            holder->settings->setValue ("windowY", getY());
        }
        clearContentComponent();      // the editor goes before the processor
    }

    void closeButtonPressed() override
    {
        holder->savePluginState();
        juce::JUCEApplicationBase::quit();
    }

    std::unique_ptr<juce::StandalonePluginHolder> holder;
};

class MateoStandaloneApp : public juce::JUCEApplication
{
public:
    MateoStandaloneApp()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Mateo Infinity Pro Standalone";
        o.filenameSuffix = ".settings";
        o.folderName = "Mateo";
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters (o);
    }

    const juce::String getApplicationName() override { return juce::String::fromUTF8 ("M∞ Mateo Infinity Pro"); }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void anotherInstanceStarted (const juce::String&) override {}

    void initialise (const juce::String&) override
    {
        auto holder = std::make_unique<juce::StandalonePluginHolder> (props.getUserSettings(), false, juce::String(), nullptr,
                                                                      juce::Array<juce::StandalonePluginHolder::PluginInOuts>(), false);
        window = std::make_unique<MateoStandaloneWindow> (std::move (holder));
        window->setVisible (true);
    }

    void shutdown() override
    {
        window = nullptr;
        props.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr) window->holder->savePluginState();
        quit();
    }

private:
    juce::ApplicationProperties props;
    std::unique_ptr<MateoStandaloneWindow> window;
};

} // namespace

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new MateoStandaloneApp(); }

#endif
