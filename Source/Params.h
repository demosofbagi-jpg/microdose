// MICRODOSE parameter table. Ids match the panel's S.p keys, so the UI and the host automate the same values.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Tables.h"

namespace md
{
enum class PKind { Float, Int, Bool, Choice };

struct ParamDef { juce::String id, name; float min, max, def; PKind kind; juce::StringArray choices; double Params::* field; int ver = 1; };

inline juce::StringArray scaleNames()  { juce::StringArray a; for (const auto& sd : SCALES) a.add (juce::String::fromUTF8 (sd.name)); return a; }
inline juce::StringArray meterNames()  { juce::StringArray a; for (const auto& m : METERS) a.add (juce::String::fromUTF8 (m.key)); return a; }
inline juce::StringArray kararNames()  { return { "C", juce::String::fromUTF8 ("C\xe2\x99\xaf"), "D", juce::String::fromUTF8 ("E\xe2\x99\xad"), "E", "F", juce::String::fromUTF8 ("F\xe2\x99\xaf"), "G", juce::String::fromUTF8 ("A\xe2\x99\xad"), "A", juce::String::fromUTF8 ("B\xe2\x99\xad"), "B" }; }
inline int defaultScaleIndex() { for (int i = 0; i < NSCALES; ++i) if (juce::String (SCALES[i].sys) == "tr" && juce::String::fromUTF8 (SCALES[i].mk) == "Hicaz") return i; return 0; }

inline const std::vector<ParamDef>& paramDefs()
{
    static const std::vector<ParamDef> defs = [] {
        std::vector<ParamDef> d;
        auto f = [&] (const char* id, const char* nm, float mn, float mx, float df, double Params::* fld) { d.push_back ({ id, nm, mn, mx, df, PKind::Float, {}, fld }); };
        auto b = [&] (const char* id, const char* nm, bool df, double Params::* fld) { d.push_back ({ id, nm, 0, 1, df ? 1.f : 0.f, PKind::Bool, {}, fld }); };
        auto c = [&] (const char* id, const char* nm, juce::StringArray ch, int df, double Params::* fld) { d.push_back ({ id, nm, 0, (float) ch.size() - 1, (float) df, PKind::Choice, ch, fld }); };
        auto i = [&] (const char* id, const char* nm, int mn, int mx, int df, double Params::* fld) { d.push_back ({ id, nm, (float) mn, (float) mx, (float) df, PKind::Int, {}, fld }); };
        // voice
        f ("tune", "Tune", -1, 1, 0, &Params::tune);            f ("cutoff", "Cutoff", 0, 1, .35f, &Params::cutoff);
        f ("reso", "Resonance", 0, 1, .7f, &Params::reso);      f ("envmod", "Env Mod", 0, 1, .55f, &Params::envmod);
        f ("decay", "Decay", 0, 1, .35f, &Params::decay);       f ("accent", "Accent", 0, 1, .7f, &Params::accent);
        f ("slide", "Slide Time", 0, 1, .35f, &Params::slide);  f ("vol", "Volume", 0, 1, .8f, &Params::vol);
        f ("analog", "Analog", 0, 1, .6f, &Params::analog);     b ("wave", "Square Wave", false, &Params::wave);
        i ("transpose", "Pattern Octave", -2, 2, 0, &Params::transpose);
        // drive
        c ("dtype", "Drive Type", { "Overdrive", "Tube", "Diode", "Fuzz", "Fold" }, 0, &Params::dtype);
        f ("drive", "Drive", 0, 1, 0, &Params::drive);          f ("tone", "Drive Tone", 0, 1, .6f, &Params::tone);
        f ("dlvl", "Drive Level", 0, 1, .5f, &Params::dlvl);    f ("dwet", "Drive Mix", 0, 1, 1, &Params::dwet);
        // delay
        c ("dtime", "Delay Time", { "1/32", "1/16", "1/8", "1/4", "1/2", "1/1" }, 2, &Params::dtime);
        c ("dmode", "Delay Feel", { "Straight", "Dotted", "Triplet" }, 1, &Params::dmode);
        c ("dlt", "Delay Type", { "Ping-Pong", "Digital", "Tape", "Analog", "Dub" }, 0, &Params::dlt);
        f ("dfb", "Delay Feedback", 0, 1, .35f, &Params::dfb);  f ("dmix", "Delay Mix", 0, 1, 0, &Params::dmix);
        // vintage
        f ("tape", "Tape", 0, 1, 0, &Params::tape);             f ("wow", "Wow & Flutter", 0, 1, 0, &Params::wow);
        f ("crackle", "Crackle", 0, 1, 0, &Params::crackle);    f ("lofi", "Lo-fi", 0, 1, 0, &Params::lofi);
        f ("age", "Age", 0, 1, 0, &Params::age);
        // mod fx
        c ("fxt", "Mod FX Type", { "Off", "Phaser", "Flanger", "Chorus" }, 0, &Params::fxt);
        f ("fxr", "Mod Rate", 0, 1, .3f, &Params::fxr);         f ("fxd", "Mod Depth", 0, 1, .75f, &Params::fxd);
        f ("fxf", "Mod Feedback", 0, 1, .55f, &Params::fxf);    f ("fxm", "Mod Mix", 0, 1, .8f, &Params::fxm);
        // sidechain + groove
        b ("scon", "Sidechain On", false, &Params::scon);       f ("scamt", "Sidechain Amount", 0, 1, .6f, &Params::scamt);
        f ("scatk", "Sidechain Attack", 0, 1, .25f, &Params::scatk); f ("screl", "Sidechain Release", 0, 1, .45f, &Params::screl);
        f ("swing", "Swing", 0, 1, 0, &Params::swing);
        // sequencer, tuning and MIDI controls (added in v2)
        const size_t v2 = d.size();
        c ("midimode", "MIDI Keys", { "Play Note", "Play Sequence" }, 0, &Params::midimode);
        c ("pattern", "Pattern", { "A", "B", "C", "D", "E", "F", "G", "H" }, 0, &Params::pattern);
        i ("steps", "Steps", 1, MAXSTEPS, 16, &Params::steps);
        c ("meter", "Meter", meterNames(), 0, &Params::meter);
        c ("scale", "Makam / Maqam", scaleNames(), defaultScaleIndex(), &Params::scale);
        c ("karar", "Karar (Tonic)", kararNames(), 9, &Params::karar);
        i ("kararoct", "Karar Octave", 1, 3, 1, &Params::kararoct);
        f ("bpm", "Tempo", 40, 240, 128, &Params::bpm);
        b ("bpmlock", "BPM Lock", false, &Params::bpmlock);
        b ("scext", "Sidechain Input", false, &Params::scext);
        for (size_t k = v2; k < d.size(); ++k) d[k].ver = 2;
        // reverb (added in v3)
        const size_t v3 = d.size();
        c ("rvt", "Reverb Type", { "Plate", "Spring", "Room", "Chamber", "Hall", "Warehouse", "Nonlin", "Cosmos" }, 0, &Params::rvt);
        c ("rvc", "Reverb Era", { "1970s", "1980s", "Now" }, 0, &Params::rvc);
        f ("rvd", "Reverb Decay", 0, 1, .45f, &Params::rvd);    f ("rvm", "Reverb Mix", 0, 1, 0, &Params::rvm);
        f ("rvpre", "Reverb Pre-delay", 0, 1, .1f, &Params::rvpre); f ("rvsz", "Reverb Size", 0, 1, .5f, &Params::rvsz);
        f ("rvhp", "Reverb Low Cut", 0, 1, .5f, &Params::rvhp); f ("rvlp", "Reverb High Cut", 0, 1, .62f, &Params::rvlp);
        f ("rvmod", "Reverb Mod", 0, 1, .5f, &Params::rvmod);   f ("rvdk", "Reverb Duck", 0, 1, .25f, &Params::rvdk);
        for (size_t k = v3; k < d.size(); ++k) d[k].ver = 3;
        // section on/off switches (added in v4)
        const size_t v4 = d.size();
        b ("dron", "Drive On", true, &Params::dron);     b ("dlon", "Delay On", true, &Params::dlon);
        b ("rvon", "Reverb On", true, &Params::rvon);    b ("fxon", "Mod FX On", true, &Params::fxon);
        b ("vnon", "Vintage On", true, &Params::vnon);   b ("scpw", "Sidechain On/Off", true, &Params::scpw);
        for (size_t k = v4; k < d.size(); ++k) d[k].ver = 4;
        // EQ + compressor (added in v5)
        const size_t v5 = d.size();
        b ("eqon", "EQ On", true, &Params::eqon);
        c ("eqhp", "EQ Low Cut", { "Off", "20 Hz", "30 Hz", "40 Hz", "60 Hz", "80 Hz" }, 0, &Params::eqhp);
        c ("eqsf", "EQ Sub Freq", { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2, &Params::eqsf);   f ("eqsg", "EQ Sub Boost", 0, 1, 0, &Params::eqsg);   f ("eqsc", "EQ Sub Atten", 0, 1, 0, &Params::eqsc);
        c ("eqbf", "EQ Bass Freq", { "100 Hz", "150 Hz", "200 Hz", "250 Hz", "300 Hz", "400 Hz", "500 Hz" }, 3, &Params::eqbf); f ("eqbg", "EQ Bass", 0, 1, .5f, &Params::eqbg);
        c ("eqmf", "EQ Mid Freq", { "360 Hz", "700 Hz", "1.6 kHz", "3.2 kHz", "4.8 kHz", "7.2 kHz" }, 2, &Params::eqmf); f ("eqmg", "EQ Mid", 0, 1, .5f, &Params::eqmg);
        c ("eqlp", "EQ High Cut", { "Off", "12 kHz", "8 kHz", "5 kHz" }, 0, &Params::eqlp);
        b ("cpon", "Comp On", true, &Params::cpon);              f ("cpamt", "Comp Squash", 0, 1, 0, &Params::cpamt);
        c ("cprat", "Comp Ratio", { "2:1", "4:1", "8:1", "Limit" }, 1, &Params::cprat);
        c ("cpatk", "Comp Attack", { "Fast", "Medium", "Slow" }, 1, &Params::cpatk);
        c ("cprel", "Comp Release", { "50 ms", "120 ms", "300 ms", "Auto" }, 3, &Params::cprel);
        c ("cptyp", "Comp Character", { "Clean", "Opto", "FET" }, 0, &Params::cptyp);
        b ("cpsc", "Comp Low-end Through", true, &Params::cpsc);
        f ("cpmix", "Comp Mix", 0, 1, 1, &Params::cpmix);        f ("cpout", "Comp Output", 0, 1, .5f, &Params::cpout);
        for (size_t k = v5; k < d.size(); ++k) d[k].ver = 5;
        // half / double time (added in v6)
        const size_t v6 = d.size();
        c ("tmul", "Time", { "Half", "Normal", "Double" }, 1, &Params::tmul);
        for (size_t k = v6; k < d.size(); ++k) d[k].ver = 6;
        // analog character (added in v7)
        const size_t v7 = d.size();
        c ("avr", "Analog Character", { "Original", "Analog 1", "Analog 2" }, 0, &Params::avr);
        for (size_t k = v7; k < d.size(); ++k) d[k].ver = 7;
        return d;
    }();
    return defs;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& p : paramDefs())
    {
        const juce::ParameterID pid { p.id, p.ver };
        switch (p.kind)
        {
            case PKind::Float:  layout.add (std::make_unique<juce::AudioParameterFloat> (pid, p.name, juce::NormalisableRange<float> (p.min, p.max, p.id == "bpm" ? 1.f : 0.f), p.def)); break;
            case PKind::Int:    layout.add (std::make_unique<juce::AudioParameterInt> (pid, p.name, (int) p.min, (int) p.max, (int) p.def)); break;
            case PKind::Bool:   layout.add (std::make_unique<juce::AudioParameterBool> (pid, p.name, p.def > .5f)); break;
            case PKind::Choice: layout.add (std::make_unique<juce::AudioParameterChoice> (pid, p.name, p.choices, (int) p.def)); break;
        }
    }
    return layout;
}
} // namespace md
