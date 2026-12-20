#include "PluginProcessor.h"
#include "PluginEditor.h"

static size_t indexOf (const juce::String& id)
{
    const auto& defs = md::paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) if (defs[i].id == id) return i;
    jassertfalse; return 0;
}

// Plug-in builds get a sidechain input (disabled main input + "Sidechain" aux bus) so Live can feed a kick in.
// The standalone app gets none, so it never asks for the microphone.
juce::AudioProcessor::BusesProperties MicrodoseProcessor::makeBuses()
{
    auto b = BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    if (juce::PluginHostType::getPluginLoadedAs() != juce::AudioProcessor::wrapperType_Standalone)
        b = b.withInput ("Input", juce::AudioChannelSet::stereo(), false).withInput ("Sidechain", juce::AudioChannelSet::stereo(), true);
    return b;
}

MicrodoseProcessor::MicrodoseProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "PARAMS", md::createLayout())
{
    for (const auto& p : md::paramDefs())
    {
        raw.push_back (apvts.getRawParameterValue (p.id));
        uiKnown.push_back (p.def);
    }
    link = { indexOf ("pattern"), indexOf ("steps"), indexOf ("meter"), indexOf ("transpose"),
             indexOf ("scale"), indexOf ("karar"), indexOf ("kararoct"), indexOf ("bpmlock") };
    for (int l = 0; l < LNum; ++l) lastSeen[(size_t) l] = raw[link[(size_t) l]]->load();
    iMidiMode = indexOf ("midimode"); iPattern = link[LPattern];
    startTimerHz (30);
}

bool MicrodoseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    // Hosts (Live's VST3 and AU hosts included) ask for stereo on every input bus, even inactive ones:
    // accept disabled, mono or stereo on both inputs. The main input is ignored; only the sidechain is read.
    for (int b = 0; b < layouts.inputBuses.size(); ++b)
    {
        const auto in = layouts.getChannelSet (true, b);
        if (! in.isDisabled() && in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void MicrodoseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    monoR.assign ((size_t) std::max (samplesPerBlock, 8192), 0.f);
    scMono.assign ((size_t) std::max (samplesPerBlock, 8192), 0.f);
    modelDirty = true; audioSlot = -1;
}

void MicrodoseProcessor::pushNote (int d, bool a, bool on)
{
    int s1, n1, s2, n2; noteFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) noteBuf[(size_t) s1] = { d, a, on }; else if (n2 > 0) noteBuf[(size_t) s2] = { d, a, on };
    noteFifo.finishedWrite (n1 + n2);
}

void MicrodoseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    blkAbs.store (engine.absDone.load()); blkN.store (n); blkSr.store (getSampleRate() > 0 ? getSampleRate() : 44100.0); blkT0.store (juce::Time::getMillisecondCounterHiRes());

    // pattern slot: switches on the next block when the Pattern parameter moves, even with the window closed
    bool force = false;
    if (modelDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (modelLock);
        if (lock.isLocked()) { audioSlots = slots; engine.setLfo (lfoModel); modelDirty = false; force = true; }
    }
    const int slot = juce::jlimit (0, 7, (int) std::lround (raw[iPattern]->load()));
    if (force || slot != audioSlot) { audioSlot = slot; engine.setModel (audioSlots[(size_t) slot]); }

    // parameters -> engine
    const auto& defs = md::paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) engine.P.*(defs[i].field) = (double) raw[i]->load();

    // transport: Live's clock when it is playing, the panel's Play button (or a held key in sequence mode) otherwise
    bool hp = false, looping = false; double ppq = 0, bpm = engine.P.bpm, lA = 0, lB = 0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hp = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            looping = pos->getIsLooping();
            if (auto lp = pos->getLoopPoints()) { lA = lp->ppqStart; lB = lp->ppqEnd; } else looping = false;
        }
    hostPlaying = hp; hostBpm = bpm;
    if (hp) internalPlay = false;

    const bool seq = raw[iMidiMode]->load() > .5f;
    if (seq != seqWas)                                   // mode switched: drop held keys, back to the written pitch
    {
        seqWas = seq; nKeys = 0; engine.keyTonic = -1; engine.allNotesOff();
        if (! hp && ! internalPlay.load() && engine.isPlaying()) engine.stop();
    }
    auto updateGate = [&] { engine.seqGate = ! seq || nKeys > 0 || (internalPlay.load() && ! hp); };
    updateGate();

    engine.setHost (hp, ppq, bpm, looping, lA, lB);
    if (! hp)
    {
        const bool want = internalPlay.load() || (seq && nKeys > 0);
        if (want && ! engine.isPlaying()) engine.playInternal();
        else if (! want && engine.isPlaying()) engine.stop();
    }

    // notes from the panel keys (always play the note)
    {
        int s1, n1, s2, n2; noteFifo.prepareToRead (noteFifo.getNumReady(), s1, n1, s2, n2);
        for (int k = 0; k < n1; ++k) { const auto& m = noteBuf[(size_t) (s1 + k)]; m.on ? engine.noteOn (m.d, m.accent) : engine.noteOff (m.d); }
        for (int k = 0; k < n2; ++k) { const auto& m = noteBuf[(size_t) (s2 + k)]; m.on ? engine.noteOn (m.d, m.accent) : engine.noteOff (m.d); }
        noteFifo.finishedRead (n1 + n2);
    }

    // sidechain input: read it before rendering, because it shares channels with the output
    bool haveSc = false;
    if (getBusCount (true) > 1 && (int) scMono.size() >= n)
        if (auto* scb = getBus (true, 1); scb != nullptr && scb->isEnabled())
        {
            auto in = getBusBuffer (buffer, true, 1);
            if (in.getNumChannels() > 0)
            {
                haveSc = true;
                for (int i = 0; i < n; ++i) { float v = 0; for (int c = 0; c < in.getNumChannels(); ++c) v = std::max (v, std::abs (in.getSample (c, i))); scMono[(size_t) i] = v; }
            }
        }
    hasSidechain = haveSc;
    auto setSc = [&] (int at) { engine.scIn = haveSc ? scMono.data() + at : nullptr; };

    // render, splitting the block at MIDI events so notes land sample-accurately
    float* L = buffer.getWritePointer (0);
    const int outCh = juce::jmin (buffer.getNumChannels(), getTotalNumOutputChannels());
    if (outCh < 1) { midi.clear(); return; }
    float* R = outCh > 1 ? buffer.getWritePointer (1) : nullptr;
    if (! R) { if ((int) monoR.size() < n) return; R = monoR.data(); }
    int done = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > done) { setSc (done); engine.process (L + done, R + done, at - done); done = at; }
        const auto m = meta.getMessage();
        if (seq)
        {
            // sequence mode: a key plays the pattern with that key as its karar (C3 key = karar C2), whatever the root dial says; the last held key wins
            if (m.isNoteOn())
            {
                const int key = m.getNoteNumber();
                int k = 0; for (int i = 0; i < nKeys; ++i) if (keys[i] != key) keys[k++] = keys[i];
                const bool first = k == 0; nKeys = k; if (nKeys < 16) keys[nKeys++] = key;
                engine.keyTonic = juce::jlimit (0, 127, key - 12);
                uiNoteDeg.store (key - 48); uiNoteAcc.store (m.getVelocity() > 100); uiNoteCount.fetch_add (1);
                if (first && ! hp && ! internalPlay.load()) { engine.stop(); engine.playInternal(); }   // restart from step 1
            }
            else if (m.isNoteOff())
            {
                const int key = m.getNoteNumber();
                int k = 0; for (int i = 0; i < nKeys; ++i) if (keys[i] != key) keys[k++] = keys[i];
                nKeys = k;
                if (nKeys > 0) engine.keyTonic = juce::jlimit (0, 127, keys[nKeys - 1] - 12);
                else { engine.keyTonic = -1; if (! hp && ! internalPlay.load()) engine.stop(); else engine.allNotesOff(); }
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { nKeys = 0; engine.keyTonic = -1; engine.allNotesOff(); if (! hp && ! internalPlay.load()) engine.stop(); }
            updateGate();
        }
        else
        {
            if (m.isNoteOn()) { engine.noteOn (m.getNoteNumber() - 48, m.getVelocity() > 100, 36);   // C3 = karar on C2, each key = next scale degree; the root dial does not move MIDI notes
                                uiNoteDeg.store (m.getNoteNumber() - 48); uiNoteAcc.store (m.getVelocity() > 100); uiNoteCount.fetch_add (1); }
            else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber() - 48);
            else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
        }
    }
    if (n > done) { setSc (done); engine.process (L + done, R + done, n - done); }
    engine.scIn = nullptr;
    if (outCh == 1) for (int i = 0; i < n; ++i) L[i] = .5f * (L[i] + R[i]);
    {   // output peaks for the panel's level meter: the largest since the panel last read them
        float pl = 0, pr = 0; const float* rr = outCh > 1 ? R : L;
        for (int i = 0; i < n; ++i) { pl = std::max (pl, std::abs (L[i])); pr = std::max (pr, std::abs (rr[i])); }
        float o = uiPkL.load(); while (pl > o && ! uiPkL.compare_exchange_weak (o, pl)) {}
        o = uiPkR.load(); while (pr > o && ! uiPkR.compare_exchange_weak (o, pr)) {}
    }
    for (int c = outCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    midi.clear();
}

//============================================================================== panel state <-> engine models
// a custom meter as the panel stores it: "N/D" or "N/D (a+b+c)", D = 2, 4, 8 or 16 -> group sizes in 16th steps (same rules as parseTs in the panel:
// no grouping given -> beats for /2 and /4, 3+3.. when N is a multiple of 6, otherwise aksak 2+2..+3)
std::vector<int> MicrodoseProcessor::parseMeter (const juce::String& txt)
{
    const auto t = txt.removeCharacters (" ");
    const int slash = t.indexOfChar ('/'); if (slash <= 0) return {};
    const auto head = t.substring (0, slash), rest = t.substring (slash + 1);
    const int D = rest.upToFirstOccurrenceOf ("(", false, false).getIntValue();
    if (D != 2 && D != 4 && D != 8 && D != 16) return {};
    const int u = 16 / D;
    std::vector<int> g;
    auto groupsOf = [] (const juce::String& s) { std::vector<int> v; juce::StringArray a; a.addTokens (s, "+", ""); for (auto& x : a) if (x.trim().isNotEmpty()) v.push_back (x.getIntValue()); return v; };
    if (head.containsChar ('+')) g = groupsOf (head);
    else if (rest.containsChar ('(')) g = groupsOf (rest.fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false));
    int N = 0; for (int x : g) { if (x < 1) return {}; N += x; }
    if (g.empty())
    {
        N = head.getIntValue(); if (N < 1 || N > 32) return {};
        if (D <= 4) g.assign ((size_t) N, 1);
        else if (N % 6 == 0) g.assign ((size_t) (N / 3), 3);
        else if (N <= 3) g = { N };
        else { g.assign ((size_t) (N / 2), 2); if (N % 2) g.back() = 3; }
    }
    if (N < 1 || N > 32) return {};
    int total = 0; for (auto& x : g) { x *= u; total += x; }
    if (total > 64) return {};
    return g;
}
juce::var MicrodoseProcessor::curPat()
{
    if (auto* pats = uiState["pats"].getArray())
    {
        const int c = juce::jlimit (0, pats->size() - 1, (int) uiState["cur"]);
        if (c >= 0) return (*pats)[c];
    }
    return {};
}

void MicrodoseProcessor::rebuildModels()
{
    if (! uiState.isObject()) return;
    // tuning
    std::array<double, md::MAXDEG> sc {}; int ns = 1; sc[0] = 0;
    const auto sys = uiState["sys"].toString(), mk = uiState["mk"].toString();
    if (sys == "cu")
    {
        // same rules as the panel: numbers in 0..1200, 0 added, sorted, unique
        std::vector<double> v { 0.0 };
        juce::String txt = uiState["custom"].toString(), num;
        auto flush = [&] { if (num.containsAnyOf ("0123456789")) { const double x = num.getDoubleValue(); if (x >= 0 && x < 1200) v.push_back (x); } num.clear(); };
        for (auto cp = txt.getCharPointer(); ! cp.isEmpty();)
        {
            const juce::juce_wchar ch = cp.getAndAdvance();
            if (juce::CharacterFunctions::isDigit (ch) || ch == '.' || (ch == '-' && num.isEmpty())) num << juce::String::charToString (ch); else flush();
        }
        flush();
        std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end());
        ns = juce::jlimit (1, md::MAXDEG, (int) v.size()); for (int i = 0; i < ns; ++i) sc[(size_t) i] = v[(size_t) i];
    }
    else
    {
        int idx = -1, first = -1;
        for (int i = 0; i < md::NSCALES; ++i)
            if (sys == md::SCALES[i].sys) { if (first < 0) first = i; if (mk == juce::String::fromUTF8 (md::SCALES[i].mk)) { idx = i; break; } }
        if (idx < 0) idx = first >= 0 ? first : md::defaultScaleIndex();
        ns = md::SCALES[idx].n; for (int i = 0; i < ns; ++i) sc[(size_t) i] = md::SCALES[idx].c[i];
    }
    const int tonic = 12 * ((int) uiState["to"] + 1) + (int) uiState["tn"] + juce::jlimit (-12, 24, (int) uiState["rx"]);   // + main-screen root dial (semitones, -1 / +2 octaves)

    std::array<md::Model, 8> out {};
    auto* pats = uiState["pats"].getArray();
    for (int p = 0; p < 8; ++p)
    {
        auto& m = out[(size_t) p];
        m.scale = sc; m.nscale = ns; m.tonic = tonic;
        if (pats == nullptr || p >= pats->size()) continue;
        const auto& pv = (*pats)[p];
        if (auto* st = pv["s"].getArray())
            for (int i = 0; i < juce::jmin (md::MAXSTEPS, st->size()); ++i)
            {
                const auto& s = (*st)[i]; md::Step x;
                const auto mm = s["m"].toString();
                x.m = mm == "n" ? 1 : mm == "t" ? 2 : 0;
                x.d = (int) s["d"]; x.o = (int) s["o"]; x.a = (int) s["a"] != 0; x.s = (int) s["s"] != 0;
                m.pat[(size_t) i] = x;
            }
        m.len = juce::jlimit (1, md::MAXSTEPS, pv.hasProperty ("len") ? (int) pv["len"] : 16);
        m.oct = juce::jlimit (-2, 2, (int) pv["oct"]);
        const auto ts = pv["ts"].toString();
        int mi = -1; for (int i = 0; i < md::NMETERS; ++i) if (ts == juce::String::fromUTF8 (md::METERS[i].key)) { mi = i; break; }
        if (mi >= 0) { m.ngroups = md::METERS[mi].n; for (int i = 0; i < m.ngroups; ++i) m.groups[(size_t) i] = md::METERS[mi].g[i]; }
        else { std::vector<int> g = parseMeter (ts); if (g.empty()) g = { 4, 4, 4, 4 };
               m.ngroups = juce::jmin (16, (int) g.size()); for (int i = 0; i < m.ngroups; ++i) m.groups[(size_t) i] = g[(size_t) i]; }
    }
    // LFO: the panel stores the drawn shape as 256 numbers plus the routing
    md::Lfo lf;
    const auto lv = uiState["lfo"];
    if (lv.isObject())
    {
        if (auto* tb = lv["tab"].getArray()) for (int i = 0; i < juce::jmin (256, tb->size()); ++i) lf.tab[(size_t) i] = juce::jlimit (0.0, 1.0, (double) (*tb)[i]);
        lf.sync = (int) lv["sync"] != 0; lf.beats = juce::jmax (1.0 / 64, (double) lv["beats"]); lf.hz = juce::jlimit (.01, 50.0, (double) lv["hz"]);
        lf.mode = juce::jlimit (0, 2, lv.hasProperty ("mode") ? (int) lv["mode"] : 1); lf.ph0 = juce::jlimit (0.0, 1.0, (double) lv["ph"]); lf.bi = (int) lv["bi"] != 0;
        const auto& defs = md::paramDefs();
        const bool lfoOn = ! lv.hasProperty ("pw") || (int) lv["pw"] != 0;   // the panel's LFO On/Off switch
        if (auto* ds = lfoOn ? lv["dst"].getArray() : nullptr)
            for (const auto& q : *ds)
            {
                if (lf.nd >= 8) break;
                const auto k = q["k"].toString();
                for (const auto& df : defs)
                    if (df.id == k && df.kind == md::PKind::Float)
                    {
                        lf.f[(size_t) lf.nd] = df.field; lf.d[(size_t) lf.nd] = juce::jlimit (-1.0, 1.0, (double) q["d"]);
                        lf.mn[(size_t) lf.nd] = df.min; lf.mx[(size_t) lf.nd] = df.max; ++lf.nd; break;
                    }
            }
        lf.on = lf.nd > 0;
    }
    { const juce::SpinLock::ScopedLockType lock (modelLock); slots = out; lfoModel = lf; }
    modelDirty = true;
}

// write a linked parameter value into S
void MicrodoseProcessor::applyLinked (int l, float v)
{
    auto* o = uiState.getDynamicObject(); if (o == nullptr) return;
    const int iv = (int) std::lround (v);
    auto pat = curPat(); auto* po = pat.getDynamicObject();
    switch (l)
    {
        case LPattern: o->setProperty ("cur", juce::jlimit (0, 7, iv)); break;
        case LSteps:   if (po) po->setProperty ("len", juce::jlimit (1, md::MAXSTEPS, iv)); break;
        case LMeter:   if (po) po->setProperty ("ts", juce::String::fromUTF8 (md::METERS[juce::jlimit (0, md::NMETERS - 1, iv)].key)); break;
        case LOct:     if (po) po->setProperty ("oct", juce::jlimit (-2, 2, iv)); break;
        case LScale:
        {
            const auto& sd = md::SCALES[juce::jlimit (0, md::NSCALES - 1, iv)];
            o->setProperty ("sys", juce::String (sd.sys)); o->setProperty ("mk", juce::String::fromUTF8 (sd.mk)); break;
        }
        case LKarar:   o->setProperty ("tn", juce::jlimit (0, 11, iv)); break;
        case LKarOct:  o->setProperty ("to", juce::jlimit (1, 3, iv)); break;
        case LBpmLock: o->setProperty ("bpmLock", iv != 0); break;
        default: break;
    }
}

// S -> parameters, so the host sees (and can record) what the panel did
void MicrodoseProcessor::stateToParams()
{
    if (! uiState.isObject()) return;
    const auto pat = curPat();
    std::array<float, LNum> v {};
    v[LPattern] = (float) juce::jlimit (0, 7, (int) uiState["cur"]);
    v[LSteps] = (float) juce::jlimit (1, md::MAXSTEPS, pat.hasProperty ("len") ? (int) pat["len"] : 16);
    { const auto ts = pat["ts"].toString(); int mi = -1; for (int i = 0; i < md::NMETERS; ++i) if (ts == juce::String::fromUTF8 (md::METERS[i].key)) { mi = i; break; }
      v[LMeter] = mi >= 0 ? (float) mi : raw[link[LMeter]]->load(); }   // a custom meter leaves the Meter parameter where it is
    v[LOct] = (float) juce::jlimit (-2, 2, (int) pat["oct"]);
    {
        const auto sys = uiState["sys"].toString(), mk = uiState["mk"].toString(); int si = (int) lastSeen[LScale];
        for (int i = 0; i < md::NSCALES; ++i) if (sys == md::SCALES[i].sys && (sys == "cu" || mk == juce::String::fromUTF8 (md::SCALES[i].mk))) { si = i; break; }
        v[LScale] = (float) si;
    }
    v[LKarar] = (float) juce::jlimit (0, 11, (int) uiState["tn"]);
    v[LKarOct] = (float) juce::jlimit (1, 3, uiState.hasProperty ("to") ? (int) uiState["to"] : 1);
    v[LBpmLock] = (bool) uiState["bpmLock"] ? 1.f : 0.f;
    for (int l = 0; l < LNum; ++l)
    {
        lastSeen[(size_t) l] = v[(size_t) l];
        if (std::abs (raw[link[(size_t) l]]->load() - v[(size_t) l]) > 1e-4f) setParamFromUi (link[(size_t) l], v[(size_t) l]);
    }
}

// parameters -> S (a loaded set: the saved parameter values are the truth)
void MicrodoseProcessor::paramsToState()
{
    for (int l = 0; l < LNum; ++l) { const float v = raw[link[(size_t) l]]->load(); lastSeen[(size_t) l] = v; applyLinked (l, v); }
}

// host automation of the pattern / tuning / sequencer parameters, with or without the window open
void MicrodoseProcessor::timerCallback()
{
    if (! uiState.isObject()) { for (int l = 0; l < LNum; ++l) lastSeen[(size_t) l] = raw[link[(size_t) l]]->load(); return; }
    bool changed = false, slotChanged = false;
    for (int l = 0; l < LNum; ++l)
    {
        const float v = raw[link[(size_t) l]]->load();
        if (std::abs (v - lastSeen[(size_t) l]) < 1e-4f) continue;
        lastSeen[(size_t) l] = v; changed = true;
        if (l == LPattern) slotChanged = true;
        applyLinked (l, v);
    }
    if (! changed) return;
    if (slotChanged) stateToParams();   // Steps, Meter and Pattern Octave follow the new slot
    rebuildModels();
    ++stateVer;                         // the panel reloads to show it
}

//============================================================================== UI bridge
void MicrodoseProcessor::setParamFromUi (size_t index, float value)
{
    const auto& def = md::paramDefs()[index];
    if (auto* prm = apvts.getParameter (def.id))
    {
        const float clamped = juce::jlimit (def.min, def.max, value);
        uiKnown[index] = clamped;
        prm->setValueNotifyingHost (prm->convertTo0to1 (clamped));
    }
}

void MicrodoseProcessor::handleUiMessage (const juce::var& msg)
{
    const auto type = msg["type"].toString();
    if (type == "state")
    {
        uiState = msg["S"];
        rebuildModels();
        stateToParams();
    }
    else if (type == "p")
    {
        const auto k = msg["k"].toString(); const float v = (float) (double) msg["v"];
        const auto& defs = md::paramDefs();
        for (size_t i = 0; i < defs.size(); ++i)
            if (defs[i].id == k)
            {
                setParamFromUi (i, v);
                // linked controls: the panel's 'state' message that follows carries the change into S
                for (int l = 0; l < LNum; ++l) if (link[(size_t) l] == i) lastSeen[(size_t) l] = raw[i]->load();
                break;
            }
    }
    else if (type == "play") internalPlay = true;
    else if (type == "stop") internalPlay = false;
    else if (type == "on") pushNote ((int) msg["d"], (int) msg["a"] != 0, true);
    else if (type == "off") pushNote ((int) msg["d"], false, false);
}

juce::var MicrodoseProcessor::stateForUi()
{
    if (! uiState.isObject()) return {};
    auto copy = juce::JSON::parse (juce::JSON::toString (uiState, true));
    if (auto* o = copy.getDynamicObject())
    {
        auto pv = o->getProperty ("p");
        if (! pv.isObject()) { pv = juce::var (new juce::DynamicObject()); o->setProperty ("p", pv); }
        const auto& defs = md::paramDefs();
        for (size_t i = 0; i < defs.size(); ++i)
        {
            const float v = raw[i]->load(); uiKnown[i] = v;
            pv.getDynamicObject()->setProperty (defs[i].id, v);
        }
    }
    return copy;
}

juce::var MicrodoseProcessor::collectAutomationChanges()
{
    juce::DynamicObject::Ptr o; const auto& defs = md::paramDefs();
    for (size_t i = 0; i < defs.size(); ++i)
    {
        const float v = raw[i]->load();
        if (std::abs (v - uiKnown[i]) > 1e-5f)
        {
            uiKnown[i] = v;
            if (o == nullptr) o = new juce::DynamicObject();
            o->setProperty (defs[i].id, v);
        }
    }
    return o != nullptr ? juce::var (o.get()) : juce::var();
}

//============================================================================== state
void MicrodoseProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("MICRODOSE");
    root.appendChild (apvts.copyState(), nullptr);
    root.setProperty ("ui", uiState.isObject() ? juce::JSON::toString (uiState, true) : juce::String(), nullptr);
    root.setProperty ("scale", editorScale.load(), nullptr);
    root.setProperty ("v", 2, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void MicrodoseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("MICRODOSE")) return;
    const auto params = root.getChildWithName (apvts.state.getType());
    const bool legacy = ! params.isValid() || ! params.getChildWithProperty ("id", "pattern").isValid();   // saved before v2
    if (params.isValid()) apvts.replaceState (params);
    const auto ui = root["ui"].toString();
    if (ui.isNotEmpty()) uiState = juce::JSON::parse (ui);
    editorScale = juce::jlimit (0.42, 1.4, (double) root.getProperty ("scale", 0.75));
    if (legacy)
    {
        if (root.hasProperty ("bpm")) setParamFromUi (indexOf ("bpm"), (float) (double) root["bpm"]);
        stateToParams();                // old sets: the panel state is the truth
    }
    else paramsToState();
    rebuildModels();
    for (size_t i = 0; i < raw.size(); ++i) uiKnown[i] = raw[i]->load();
    ++stateVer;
}

juce::AudioProcessorEditor* MicrodoseProcessor::createEditor() { return new MicrodoseEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MicrodoseProcessor(); }
