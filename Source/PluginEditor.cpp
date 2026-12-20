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
    // read the saved window size first: setResizeLimits below resizes the editor and would overwrite it
    const double savedScale = juce::jlimit (0.42, 1.4, proc.editorScale.load());
    using Opts = juce::WebBrowserComponent::Options;
    web = std::make_unique<juce::WebBrowserComponent> (Opts {}
        .withNativeIntegrationEnabled()
        .withKeepPageLoadedWhenBrowserIsHidden()
        .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
        .withEventListener ("md", [this] (juce::var msg)
        {
            if (msg["type"].toString() == "ready") { pageReady = true; sendLoad(); return; }
            if (msg["type"].toString() == "size")
            {
                // resize the plugin window itself (the host follows), after the web callback returns
                const double z = juce::jlimit (0.42, 1.4, (double) msg["z"]);
                juce::Component::SafePointer<MicrodoseEditor> self (this);
                juce::MessageManager::callAsync ([self, z]
                {
                    if (self == nullptr) return;
                    self->setSize ((int) std::lround (kPanelW * z), (int) std::lround (kPanelH * z));
                    self->proc.editorScale = z;
                });
                return;
            }
            proc.handleUiMessage (msg);
        }));
    addAndMakeVisible (*web);
    web->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    // the panel has a fixed shape: lock the window to it so there is never empty space around it
    setResizable (true, true);
    setResizeLimits ((int) (kPanelW * 0.42), (int) (kPanelH * 0.42), (int) (kPanelW * 1.4), (int) (kPanelH * 1.4));
    if (auto* cons = getConstrainer()) cons->setFixedAspectRatio ((double) kPanelW / (double) kPanelH);
    setSize ((int) std::lround (kPanelW * savedScale), (int) std::lround (kPanelH * savedScale));
    proc.editorScale = savedScale;
    sizeReady = true;
    startTimerHz (60);
}

MicrodoseEditor::~MicrodoseEditor() { stopTimer(); }

void MicrodoseEditor::resized()
{
    if (web) web->setBounds (getLocalBounds());
    if (sizeReady && getWidth() > 0) proc.editorScale = juce::jlimit (0.42, 1.4, (double) getWidth() / (double) kPanelW);
}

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
    lastStep = -2;   // re-send the playhead after a (re)load
}

void MicrodoseEditor::timerCallback()
{
    if (! web || ! pageReady) return;
    if (proc.stateVersion() != sentVersion) sendLoad();
    // show each step when its first sample reaches the output: block wall clock + (offset in block + one block of buffering)
    {
        auto& E = proc.engine; const int w = E.evW.load (std::memory_order_acquire); if (w - evR > 64) evR = w - 64;
        const double now = juce::Time::getMillisecondCounterHiRes(), t0 = proc.blkT0.load(), sr = proc.blkSr.load(); const long long ba = proc.blkAbs.load(); const int bn = proc.blkN.load();
        while (evR < w)
        {
            const long long a = E.evAbs[(size_t) (evR & 63)]; const double heard = t0 + (double) (a - ba + bn) * 1000.0 / sr;
            if (heard > now + 4) break;
            shownStep = E.evStep[(size_t) (evR & 63)]; ++evR;
        }
    }
    const int st = shownStep; const bool run = proc.engine.uiRunning.load(), host = proc.hostPlaying.load(), play = proc.internalPlay.load();
    const int bpmI = (int) std::lround (proc.hostBpm.load() * 10.0); const bool scIn = proc.hasSidechain.load();
    if (st != lastStep || run != lastRun || host != lastHost || play != lastPlay || bpmI != lastBpm || scIn != lastSc)
    {
    lastStep = st; lastRun = run; lastHost = host; lastPlay = play; lastBpm = bpmI; lastSc = scIn;
    auto* o = new juce::DynamicObject();
    o->setProperty ("s", st);
    o->setProperty ("run", run);
    o->setProperty ("host", host);
    o->setProperty ("play", play);
    o->setProperty ("bpm", proc.hostBpm.load());
    o->setProperty ("sc", scIn);
    web->emitEventIfBrowserIsVisible ("pos", juce::var (o));
    }
    const int nc = proc.uiNoteCount.load();
    if (nc != lastNoteCount)
    {
        lastNoteCount = nc;
        auto* o = new juce::DynamicObject();
        o->setProperty ("d", proc.uiNoteDeg.load());
        o->setProperty ("a", proc.uiNoteAcc.load());
        web->emitEventIfBrowserIsVisible ("note", juce::var (o));
    }
    // LFO dot and compressor meter: only when they move (an idle panel sends nothing, each event is a call into the web view)
    {
        const float lp = proc.engine.uiLfo.load(), gr = proc.engine.uiGR.load();
        if (std::abs (lp - lastLfoP) > 1.0e-4f || std::abs (gr - lastGR) > .01f)
        { lastLfoP = lp; lastGR = gr; auto* o = new juce::DynamicObject(); o->setProperty ("p", (double) lp); o->setProperty ("gr", (double) gr); web->emitEventIfBrowserIsVisible ("lfo", juce::var (o)); }
    }
    // output level meter: peaks since the last tick; silence is sent once, then nothing until sound returns
    {
        const float l = proc.uiPkL.exchange (0.0f), r = proc.uiPkR.exchange (0.0f); const bool idle = l < 1.0e-5f && r < 1.0e-5f;
        if (! (idle && meterIdle)) { meterIdle = idle; auto* o = new juce::DynamicObject(); o->setProperty ("l", (double) l); o->setProperty ("r", (double) r); web->emitEventIfBrowserIsVisible ("meter", juce::var (o)); }
    }
    const auto changes = proc.collectAutomationChanges();
    if (! changes.isVoid()) web->emitEventIfBrowserIsVisible ("auto", changes);
}
