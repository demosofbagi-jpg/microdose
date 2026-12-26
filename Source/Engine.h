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
           fxt = 0, fxr = .3, fxd = .75, fxf = .55, fxm = .8, analog = .6, dtype = 0, dlvl = .5, dwet = 1, dlt = 0, dmode = 1,
           rvt = 0, rvc = 0, rvd = .45, rvm = 0, rvpre = .1, rvsz = .5, rvhp = .5, rvlp = .62, rvmod = .5, rvdk = .25,
           dron = 1, dlon = 1, rvon = 1, fxon = 1, vnon = 1, scpw = 1,   // section on/off switches
           eqon = 1, eqhp = 0, eqsf = 2, eqsg = 0, eqsc = 0, eqbf = 3, eqbg = .5, eqmf = 2, eqmg = .5, eqlp = 0,               // EQ (after the drive)
           cpon = 1, cpamt = 0, cprat = 1, cpatk = 1, cprel = 3, cptyp = 0, cpsc = 1, cpmix = 1, cpout = .5;         // compressor (after the EQ)
    // host-automatable panel controls the processor resolves itself (the engine does not read these)
    double midimode = 0, pattern = 0, steps = 16, meter = 0, scale = 3, karar = 9, kararoct = 1, bpmlock = 0, scext = 0;
    double tmul = 1;   // Time: 0 half, 1 normal, 2 double (the whole engine runs at tempo x 0.5 / 1 / 2)
    double avr = 0;    // Analog character: 0 original, 1 analog (a typical TB-303), 2 analog (a rough one)
};


// vintage algorithmic reverb (port of class Verb): predelay, early reflections, 4 allpass diffusers, 8-line modulated FDN,
// spring tanks, era colour (1970s / 1980s / Now), nonlin gate, ducker, 12 dB HPF + LPF on the tail
class Verb
{
public:
    void prepare (double sampleRate);
    void clear();
    void prep (const Params& P);
    void proc (double l, double r);
    bool idle = true; double oL = 0, oR = 0;
private:
    double sr = 44100; int N = 0, PN = 0, AN = 0, SN = 0;
    std::vector<float> ln[8], pb, ab[4], sb[3];
    int lw = 0, pw = 0, aw = 0, sw = 0, t = 0, sK = 1, sp = 0;
    double lo[8] {}, hi[8] {}, gL[8] {}, gH[8] {}, erG[24] {}, eLp = 0, eRp = 0, cLo = 0, cHi = 0, eA2 = 0;
    double Lt[8] {}, lc[8] {}, g[8] {}, lp[8] {}, hx[8] {}, hy[8] {}, mp[8] {}, nz[8] {}, nt[8] {}, s[8] {}, M[8] {}, F[8] {};
    double pc = -1, pre = 0, at[4] {}, ac[4] {}, st[3] {}, scur[3] {}, gS[3] {}, sap[3 * 32 * 32 * 2] {}, snz[3] {}, snt[3] {}, slp[3] {}, shx[3] {}, shy[3] {}, erT[24] {};
    double i1 = 0, i2 = 0, de = 0, ef = 0, es = 0, gh = 0, gg = 0;
    double dA = 0, hA = 0, ib = 0, dif = 0, mI = 0, mD = 0, nzA = 0, q = 0, er = 0, sA = 0, sH = 0, hold = 0, gA = 0, gR = 0, eA = 0, eS = 0, dk = 0, dkA = 0, dkR = 0,
           h1 = 0, h2 = 0, h3 = 0, l1 = 0, l2 = 0, l3 = 0, lv = 1; bool sat = false;
    uint32_t seed = 7777;
    double rnd() { uint32_t x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; seed = x; return seed / 4294967296.0; }
};

struct Lfo                                     // one LFO: a drawn shape (256 points, 0..1) routed to up to 8 parameters
{
    bool on = false;
    std::array<double, 256> tab {};
    bool sync = true; double beats = 1, hz = 2;   // cycle length in beats (sync) or rate in Hz
    int mode = 1;                                 // 0 retrigger on each note, 1 free running (default), 2 one-shot envelope
    double ph0 = 0; bool bi = false;              // start phase, bipolar output
    int nd = 0; std::array<double Params::*, 8> f {}; std::array<double, 8> d {}, mn {}, mx {};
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
    void setHost (bool hostPlaying, double ppqAtBlockStart, double hostBpm, bool looping = false, double loopStartPpq = 0, double loopEndPpq = 0);

    // live notes (scale degrees, like the panel keys; MIDI note 48 = degree 0)
    void noteOn (int degree, bool accent, int fixedTonic = -1);
    void noteOff (int degree);
    void allNotesOff();

    void process (float* outL, float* outR, int n);
    void setLfo (const Lfo& l) { lfo = l; }

    // MIDI sequence mode: the key transposes the pattern (cents) and gates it
    double keyCents = 0;   // unused (kept for state compatibility)
    int keyTonic = -1;     // sequence mode: karar set by the held MIDI key (MIDI number), -1 = the root
    int noteTonic = -1;    // karar of the notes being played: fixed for MIDI, -1 = the root (panel keys)
    bool seqGate = true;
    int heldKeys() const { return nheld; }
    // external sidechain (the host's sidechain input, mono), or nullptr; set before each process() call
    const float* scIn = nullptr;

    // UI feedback
    std::atomic<int> uiStep { -1 };
    std::atomic<bool> uiRunning { false };
    std::atomic<float> uiLfo { 0.0f };
    std::atomic<float> uiGR { 0.0f };              // compressor gain reduction (dB), for the panel's meter
    // playhead events with their exact sample position, so the panel can show each step when it is heard
    std::array<int, 64> evStep {}; std::array<long long, 64> evAbs {}; std::atomic<int> evW { 0 };
    std::atomic<long long> absDone { 0 };          // samples rendered so far          // LFO phase 0..1, for the panel's playhead

private:
    double sr = 44100, fs = 88200;
    Model M;
    std::vector<bool> gs;                                   // beat-start flags across one bar
    // sequencer
    bool playing = false; double cnt = 0; int step = -1; long rel = -1; bool hold = false; long absStep = 0;
    bool hostRunning = false; double hostPos = 0, hostInc = 0, hostExpected = -1e9; long nextK = 0; double hostBase = 0; bool hostLoop = false; double loopA = 0, loopB = 0;
    // voice
    double ph = 0, lf = 6.78, lt = 6.78; bool glide = false, gate = false; double meg = 0, veg = 0; int vs = 0; bool acc = false; double ac = 0;
    int held[16] {}; int nheld = 0;
    double z1 = 0, z2 = 0, z3 = 0, z4 = 0; int k8 = 0; double hpx = 0, hpy = 0, vhx = 0, vhy = 0, sqx = 0, sqy = 0, dcx = 0, dcy = 0;
    double fbs = 0, gS = 0, sqL = 0, pA = .45, vc1 = 0, vc2 = 0, scG = 1;   // + accent punch amount, 2-pole VCA declicker, sidechain gain smoother
    Lfo lfo; double lfoPh = 0; bool lfoEnd = false; double lfoVal() const;
    long long procBase = 0; int runI = 0; void pushStep (int s) { const int w = evW.load (std::memory_order_relaxed); evStep[(size_t) (w & 63)] = s; evAbs[(size_t) (w & 63)] = procBase + runI; evW.store (w + 1, std::memory_order_release); }
    Params Ps; bool psInit = false;   // smoothed copy of P the audio loop reads (knob moves and automation glide, no zipper clicks)
    void run (float* outL, float* outR, int i0, int i1);   // in-loop resonance highpass state, smoothed gate (MEG->VCA), square edge rounding
    double hb[16] {}; int hbi = 0; double tlp = 0;
    double eqz[14] {}, eqc[35] {}, eqI[3] {}, cpGR = 0, cpS = 0, cpMs = 0, cpz[2] {}, cpc[5] {}, cpF = 0, cpSl = 0, cpM = 0, cpFb = 0, cpO[4] {}; bool eqA = false;   // EQ biquads, compressor state
    static void bq (double* c, int o, int t, double f, double g, double Q, double sr);
    static void eqDesign (double* c, const Params& p, double sr);   // analog-matched EQ (shared with the UI curve in the browser build)
    std::vector<float> dL, dR; int dN = 0, dw = 0; double dts = -1, flL = 0, flR = 0;
    float wL[8192] {}, wR[8192] {}; int ww = 0; double wph = 0, fph = 0, drift = 0, dtg = 0;
    double lph = 1, lhL = 0, lhR = 0, a1L = 0, a2L = 0, a1R = 0, a2R = 0, pop = 0, sn = 0, vRot = 0, ckA = 0, ckP = .5, vpA = 0, cvL = 0, cvB = 0, pLp = 0, pHp = 0, vs1 = 0, vs2 = 0, vs3 = 0; int ckN = 0, vpN = 0, clN = 0, clT = 0; double ckD = .72, ckF = .3; uint32_t seed = 22222;
    double sc = 0, scDet = 0; bool scA = false;
    double f2L = 0, f2R = 0, dhxL = 0, dhyL = 0, dhxR = 0, dhyR = 0, dmPh = 0;
    double th0 = 0, th1 = 0, th2 = 0, th3 = 0, hs1 = 0, ahPh = 0;   // analog character: gate-CV thump filter, hiss filter, hum phase
    double drP = 0, drPt = 0, drC = 0, drCt = 0, nDet = 0, nCut = 0, nDec = 1, humPh = 0, pk0 = 0, pk1 = 0, pk2 = 0, trLo = 0, oLP = 0, oLP2 = 0;
    Verb rv;
    double psL[6] {}, psR[6] {}, pfL = 0, pfR = 0, mlfo = 0; float fgL[4096] {}, fgR[4096] {}; int fgw = 0; double dpl = 0, denv = 0, chL = 0, chR = 0, dvc = 0, dvd = 0, exL = 0, exR = 0, cmL = 0, cmR = 0, bbPh = 1, aa[8] {}, bhL = 0, bhR = 0, hbL1 = 0, hbL2 = 0, hbR1 = 0, hbR2 = 0;
    // filter coefficients
    double gam = 0, S1 = 0, S2 = 0, S3 = 0, al = 0, g = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, m1 = 0, m2 = 0, m3 = 0, e1 = 0, e2 = 0, e3 = 0;

    void setGroups();
    static double dsh (int t, double x);
    double rnd() { uint32_t x = seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; seed = x; return seed / 4294967296.0; }
    static double blep (double t, double dt);
    void coef (double fc);
    double pitch (int d, int o) const; double pitchFrom (int d, int o, int T, int oct) const; double notePitch (int d) const;
    void trig (double t, bool a);
    void slideTo (double t, bool a) { lt = t; glide = true; acc = a; }
    void gateOff() { gate = false; hold = false; if (vs == 1 || vs == 2) vs = 3; }
    void doStep (int stepIndex, long kickIndex, double dur);
};
} // namespace md
