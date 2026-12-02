#include "PluginProcessor.h"
#include "PluginEditor.h"

MicrodoseProcessor::MicrodoseProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", md::createLayout())
{
    for (const auto& p : md::paramDefs())
    {
        raw.push_back (apvts.getRawParameterValue (p.id));
        uiKnown.push_back (p.def);
    }
}

bool MicrodoseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MicrodoseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    monoR.assign ((size_t) std::max (samplesPerBlock, 8192), 0.f);
    modelDirty = true;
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

    if (modelDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (modelLock);
        if (lock.isLocked()) { audioModel = model; modelDirty = false; engine.setModel (audioModel); }
    }

    // parameters -> engine
    const auto& defs = md::paramDefs();
    for (size_t i = 0; i < defs.size(); ++i) engine.P.*(defs[i].field) = (double) raw[i]->load();
    engine.P.bpm = internalBpm.load();

    // transport: Live's clock when it is playing, the panel's Play button otherwise
    bool hp = false; double ppq = 0, bpm = internalBpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hp = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
        }
    hostPlaying = hp; hostBpm = bpm;
    if (hp) internalPlay = false;
    engine.setHost (hp, ppq, bpm);
    if (! hp)
    {
        const bool want = internalPlay.load();
        if (want && ! engine.isPlaying()) engine.playInternal();
        else if (! want && engine.isPlaying()) engine.stop();
    }

    // notes from the panel keys
    {
        int s1, n1, s2, n2; noteFifo.prepareToRead (noteFifo.getNumReady(), s1, n1, s2, n2);
        for (int k = 0; k < n1; ++k) { const auto& m = noteBuf[(size_t) (s1 + k)]; m.on ? engine.noteOn (m.d, m.accent) : engine.noteOff (m.d); }
        for (int k = 0; k < n2; ++k) { const auto& m = noteBuf[(size_t) (s2 + k)]; m.on ? engine.noteOn (m.d, m.accent) : engine.noteOff (m.d); }
        noteFifo.finishedRead (n1 + n2);
    }

    // render, splitting the block at MIDI events so notes land sample-accurately
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (! R) { if ((int) monoR.size() < n) return; R = monoR.data(); }
    int done = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > done) { engine.process (L + done, R + done, at - done); done = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber() - 48, m.getVelocity() > 100);   // C3 = karar, each key = next scale degree
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber() - 48);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
    }
    if (n > done) engine.process (L + done, R + done, n - done);
    if (buffer.getNumChannels() == 1) for (int i = 0; i < n; ++i) L[i] = .5f * (L[i] + R[i]);
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    midi.clear();
}

//============================================================================== UI bridge
void MicrodoseProcessor::parseEngine (const juce::var& eng)
{
    if (! eng.isObject()) return;
    md::Model m;
    if (auto* pat = eng["pat"].getArray())
        for (int i = 0; i < juce::jmin (md::MAXSTEPS, pat->size()); ++i)
        {
            const auto& s = (*pat)[i]; md::Step st;
            const auto mm = s["m"].toString();
            st.m = mm == "n" ? 1 : mm == "t" ? 2 : 0;
            st.d = (int) s["d"]; st.o = (int) s["o"]; st.a = (int) s["a"] != 0; st.s = (int) s["s"] != 0;
            m.pat[(size_t) i] = st;
        }
    m.len = juce::jlimit (1, md::MAXSTEPS, (int) eng["len"]);
    if (auto* g = eng["g"].getArray()) { m.ngroups = juce::jlimit (1, 16, g->size()); for (int i = 0; i < m.ngroups; ++i) m.groups[(size_t) i] = juce::jmax (1, (int) (*g)[i]); }
    if (auto* sc = eng["scale"].getArray()) { m.nscale = juce::jlimit (1, md::MAXDEG, sc->size()); for (int i = 0; i < m.nscale; ++i) m.scale[(size_t) i] = (double) (*sc)[i]; }
    if (eng.hasProperty ("tonic")) m.tonic = (int) eng["tonic"];
    if (auto* p = eng["params"].getDynamicObject()) if (p->hasProperty ("bpm")) internalBpm = juce::jlimit (40.0, 240.0, (double) p->getProperty ("bpm"));
    { const juce::SpinLock::ScopedLockType lock (modelLock); model = m; }
    modelDirty = true;
}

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
        engJson = juce::JSON::toString (msg["eng"], true);
        parseEngine (msg["eng"]);
    }
    else if (type == "p")
    {
        const auto k = msg["k"].toString(); const float v = (float) (double) msg["v"];
        if (k == "bpm") { internalBpm = juce::jlimit (40.0, 240.0, (double) v); return; }
        const auto& defs = md::paramDefs();
        for (size_t i = 0; i < defs.size(); ++i) if (defs[i].id == k) { setParamFromUi (i, v); break; }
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
        pv.getDynamicObject()->setProperty ("bpm", internalBpm.load());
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
    root.setProperty ("eng", engJson, nullptr);
    root.setProperty ("bpm", internalBpm.load(), nullptr);
    root.setProperty ("scale", editorScale.load(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void MicrodoseProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = juce::ValueTree::fromXml (*xml);
    if (! root.hasType ("MICRODOSE")) return;
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    const auto ui = root["ui"].toString();
    if (ui.isNotEmpty()) uiState = juce::JSON::parse (ui);
    engJson = root["eng"].toString();
    if (engJson.isNotEmpty()) parseEngine (juce::JSON::parse (engJson));
    internalBpm = (double) root.getProperty ("bpm", 128.0);
    editorScale = juce::jlimit (0.42, 1.4, (double) root.getProperty ("scale", 0.75));
    for (size_t i = 0; i < raw.size(); ++i) uiKnown[i] = raw[i]->load();
    ++stateVer;
}

juce::AudioProcessorEditor* MicrodoseProcessor::createEditor() { return new MicrodoseEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MicrodoseProcessor(); }
