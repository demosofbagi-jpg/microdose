#include "PluginEditor.h"
#include "BinaryData.h"

static const char* mimeFor (const juce::String& f)
{
    if (f.endsWithIgnoreCase (".html")) return "text/html";
    if (f.endsWithIgnoreCase (".js")) return "text/javascript";
    if (f.endsWithIgnoreCase (".css")) return "text/css";
    if (f.endsWithIgnoreCase (".ttf")) return "font/ttf";
    return "application/octet-stream";
}

MicrodoseEditor::MicrodoseEditor (MicrodoseProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    using Opts = juce::WebBrowserComponent::Options;
    web = std::make_unique<juce::WebBrowserComponent> (Opts {}
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
        .withEventListener ("md", [this] (juce::var msg)
        {
            if (msg["type"].toString() == "ready") { pageReady = true; sendLoad(); return; }
            proc.handleUiMessage (msg);
        }));
    addAndMakeVisible (*web);
    web->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    setResizable (true, true);
    setResizeLimits (820, 600, 2600, 2200);
    setSize (1260, 960);
    startTimerHz (30);
}

MicrodoseEditor::~MicrodoseEditor() { stopTimer(); }

void MicrodoseEditor::resized() { if (web) web->setBounds (getLocalBounds()); }

std::optional<juce::WebBrowserComponent::Resource> MicrodoseEditor::getResource (const juce::String& url)
{
    const auto file = (url == "/" || url.isEmpty()) ? juce::String ("index.html") : url.fromLastOccurrenceOf ("/", false, false).upToFirstOccurrenceOf ("?", false, false);
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        if (file != BinaryData::originalFilenames[i]) continue;
        int size = 0; const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
        if (data == nullptr) break;
        std::vector<std::byte> bytes ((size_t) size); std::memcpy (bytes.data(), data, (size_t) size);
        return juce::WebBrowserComponent::Resource { std::move (bytes), mimeFor (file) };
    }
    return std::nullopt;
}

void MicrodoseEditor::sendLoad()
{
    if (! web) return;
    auto* o = new juce::DynamicObject();
    o->setProperty ("state", proc.stateForUi());
    web->emitEventIfBrowserIsVisible ("load", juce::var (o));
    sentVersion = proc.stateVersion();
}

void MicrodoseEditor::timerCallback()
{
    if (! web || ! pageReady) return;
    if (proc.stateVersion() != sentVersion) sendLoad();
    auto* o = new juce::DynamicObject();
    o->setProperty ("s", proc.engine.uiStep.load());
    o->setProperty ("run", proc.engine.uiRunning.load());
    o->setProperty ("host", proc.hostPlaying.load());
    o->setProperty ("play", proc.internalPlay.load());
    o->setProperty ("bpm", proc.hostBpm.load());
    web->emitEventIfBrowserIsVisible ("pos", juce::var (o));
    const auto changes = proc.collectAutomationChanges();
    if (! changes.isVoid()) web->emitEventIfBrowserIsVisible ("auto", changes);
}
