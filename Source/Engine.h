// MICRODOSE engine: a line-by-line C++ port of the browser engine (web/microdose.html, class Engine).
// Real-time safe: no allocation in process(). Everything the audio thread needs is copied in by setModel().
#pragma once
#include <array>
#include <vector>
#include <cstdint>
#include <cmath>
#include <atomic>

namespace md
{
constexpr int MAXSTEPS = 64;
constexpr int MAXDEG = 25;

struct Step { int m = 0; int d = 0; int o = 0; bool a = false; bool s = false; };   // m: 0 rest, 1 note, 2 tie

struct Params
{
    double tune = 0, cutoff = .35, reso = .7, envmod = .55, decay = .35, accent = .7, wave = 0, slide = .35, vol = .8,
           drive = 0, tone = .6, dtime = 2, dfb = .35, dmix = 0, tape = 0, wow = 0, crackle = 0, lofi = 0, age = 0,
           bpm = 128, swing = 0, transpose = 0, scon = 0, scamt = .6, scatk = .25, screl = .45,
           fxt = 0, fxr = .3, fxd = .75, fxf = .55, fxm = .8, analog = .6, dtype = 0, dlvl = .5, dwet = 1, dlt = 0, dmode = 1;
    // host-automatable panel controls the processor resolves itself (the engine does not read these)
    double midimode = 0, pattern = 0, steps = 16, meter = 0, scale = 3, karar = 9, kararoct = 1, bpmlock = 0, scext = 0;
};

struct Model                                   // pattern + tuning, set from the UI
{
    std::array<Step, MAXSTEPS> pat {};
    int len = 16;
    std::array<int, 16> groups { 4, 4, 4, 4 }; int ngroups = 4;
    std::array<double, MAXDEG> scale { 0, 200, 300, 500, 700, 800, 1000 }; int nscale = 7;
    int tonic = 33;
    int oct = 0;                               // pattern octave of this slot
};

class Engine
{
public:
    explicit Engine (double sampleRate = 44100.0) { prepare (sampleRate); }
    void prepare (double sampleRate);

    Params P;
    void setModel (const Model& m);

    // transport
    void playInternal();                                   // like the browser Play button
    void stop();
    bool isPlaying() const { return playing || hostRunning; }
    // host sync: call once per block before process(). playing=false hands control back to the internal clock.
    void setHost (bool hostPlaying, double ppqAtBlockStart, double hostBpm);

    // live notes (scale degrees, like the panel keys; MIDI note 48 = degree 0)
    void noteOn (int degree, bool accent);
    void noteOff (int degree);
    void allNotesOff();

    void process (float* outL, float* outR, int n);

    // MIDI sequence mode: the key transposes the pattern (cents) and gates it
    double keyCents = 0;
    bool seqGate = true;
    // external sidechain (the host's sidechain input, mono), or nullptr; set before each process() call
    const float* scIn = nullptr;

    // UI feedback
    std::atomic<int> uiStep { -1 };
    std::atomic<bool> uiRunning { false };

private:
    double sr = 44100, fs = 88200;
    Model M;
    std::vector<bool> gs;                                   // beat-start flags across one bar
    // sequencer
    bool playing = false; double cnt = 0; int step = -1; long rel = -1; bool hold = false; long absStep = 0;
    bool hostRunning = false; double hostPos = 0, hostInc = 0, hostExpected = -1e9; long nextK = 0; double hostBase = 0;
    // voice
    double ph = 0, lf = 6.78, lt = 6.78; bool glide = false, gate = false; double meg = 0, veg = 0; int vs = 0; bool acc = false; double ac = 0;
    int held[16] {}; int nheld = 0;
    double z1 = 0, z2 = 0, z3 = 0, z4 = 0; int k8 = 0; double hpx = 0, hpy = 0, sqx = 0, sqy = 0, dcx = 0, dcy = 0;
    double hb[16] {}; int hbi = 0; double tlp = 0;
    std::vector<float> dL, dR; int dN = 0, dw = 0; double dts = -1, flL = 0, flR = 0;
    float wL[8192] {}, wR[8192] {}; int ww = 0; double wph = 0, fph = 0, drift = 0, dtg = 0;
    double lph = 1, lhL = 0, lhR = 0, a1L = 0, a2L = 0, a1R = 0, a2R = 0, pop = 0, sn = 0; uint32_t seed = 22222;
    double sc = 0, scDet = 0; bool scA = false;
    double f2L = 0, f2R = 0, dhxL = 0, dhyL = 0, dhxR = 0, dhyR = 0, dmPh = 0;
    double drP = 0, drPt = 0, drC = 0, drCt = 0, nDet = 0, nCut = 0, nDec = 1, humPh = 0, trLo = 0, oLP = 0, oLP2 = 0;
    double psL[6] {}, psR[6] {}, pfL = 0, pfR = 0, mlfo = 0; float fgL[2048] {}, fgR[2048] {}; int fgw = 0;
    // filter coefficients
    double gam = 0, S1 = 0, S2 = 0, S3 = 0, al = 0, g = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, m1 = 0, m2 = 0, m3 = 0, e1 = 0, e2 = 0, e3 = 0;

    void setGroups();
    static double dsh (int t, double x);
    double rnd() { uint32_t x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; seed = x; return seed / 4294967296.0; }
    static double blep (double t, double dt);
    void coef (double fc);
    double pitch (int d, int o) const;
    void trig (double t, bool a);
    void slideTo (double t, bool a) { lt = t; glide = true; acc = a; }
    void gateOff() { gate = false; hold = false; if (vs == 1 || vs == 2) vs = 3; }
    void doStep (int stepIndex, long kickIndex, double dur);
};
} // namespace md
