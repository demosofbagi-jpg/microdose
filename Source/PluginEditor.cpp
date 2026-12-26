#include "PluginEditor.h"
#include "BinaryData.h"

#if MICRODOSE_NATIVE_ZOOM
bool microdoseSetPageZoom (juce::Component&, double);
#endif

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
            if (msg["type"].toString() == "ready") { pageReady = true; sendLoad(); nativeZoom = -1.0; nativeZoomOk = false; sentZoomOk = -1; zoomTries = 0; applyNativeZoom(); return; }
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
            if (msg["type"].toString() == "savePattern" || msg["type"].toString() == "openPattern")
            {
                const bool saving = msg["type"].toString() == "savePattern";
                const juce::String name = juce::File::createLegalFileName (msg["name"].toString()), data = msg["data"].toString();
                juce::Component::SafePointer<MicrodoseEditor> self (this);
                juce::MessageManager::callAsync ([self, saving, name, data] { if (self != nullptr) self->patternFile (saving, name, data); });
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
    applyNativeZoom();
}

// the page is always laid out at kPanelW x kPanelH and scaled as a whole, so nothing inside moves or resizes with the zoom
void MicrodoseEditor::applyNativeZoom()
{
    if (getWidth() <= 0) return;
    const double z = juce::jmin ((double) getWidth() / (double) kPanelW, (double) getHeight() / (double) kPanelH);
    const bool changed = std::abs (z - nativeZoom) > 1.0e-4;
   #if MICRODOSE_NATIVE_ZOOM
    if (changed || ! nativeZoomOk) { if (! nativeZoomOk && ! changed && ++zoomTries > 120) return; nativeZoomOk = microdoseSetPageZoom (*this, z); }
   #endif
    if (! changed && sentZoomOk == (nativeZoomOk ? 1 : 0)) return;
    nativeZoom = z;
    if (web && pageReady)
    {
        sentZoomOk = nativeZoomOk ? 1 : 0;
        auto* o = new juce::DynamicObject(); o->setProperty ("z", z); o->setProperty ("native", nativeZoomOk);
        web->emitEventIfBrowserIsVisible ("uiz", juce::var (o));
    }
}

// shared patterns: a native Save / Open dialog for the pattern file (the web view cannot download or pick files itself)
void MicrodoseEditor::patternFile (bool saving, const juce::String& name, const juce::String& data)
{
    const auto desk = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    juce::Component::SafePointer<MicrodoseEditor> self (this);
    if (saving)
    {
        chooser = std::make_unique<juce::FileChooser> ("Save pattern file", desk.getChildFile (name.isNotEmpty() ? name : juce::String ("MICRODOSE pattern.json")), "*.json");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [self, data] (const juce::FileChooser& fc)
            {
                if (self == nullptr || self->web == nullptr) return;
                auto f = fc.getResult(); auto* o = new juce::DynamicObject();
                if (f == juce::File()) o->setProperty ("cancel", true);
                else { if (! f.hasFileExtension ("json")) f = f.withFileExtension ("json"); o->setProperty ("ok", f.replaceWithText (data)); o->setProperty ("name", f.getFileName()); }
                self->web->emitEventIfBrowserIsVisible ("patsaved", juce::var (o));
            });
    }
    else
    {
        chooser = std::make_unique<juce::FileChooser> ("Open pattern file", desk, "*.json;*.txt;*.mdpat");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [self] (const juce::FileChooser& fc)
            {
                if (self == nullptr || self->web == nullptr) return;
                const auto f = fc.getResult(); if (f == juce::File()) return;
                auto* o = new juce::DynamicObject();
                if (f.getSize() > 65536) o->setProperty ("err", "That file is too big to be a pattern.");
                else o->setProperty ("text", f.loadFileAsString());
                self->web->emitEventIfBrowserIsVisible ("patfile", juce::var (o));
            });
    }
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
   #if MICRODOSE_NATIVE_ZOOM
    if (! nativeZoomOk && zoomTries <= 120) applyNativeZoom();   // the web view only exists in a window once the editor is on screen
   #endif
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
