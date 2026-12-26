#include "Engine.h"
#include <algorithm>

// values written into the float delay/reverb lines: anything below 1e-25 is stored as 0, so decaying tails never turn into
// denormals (which cost 5-8x CPU on Intel/AMD when the host does not flush them); same rule in the JS engine
static inline float fz (double v) noexcept { return (v > 1.0e-25 || v < -1.0e-25) ? (float) v : 0.0f; }

namespace md
{
static inline double outClip (double x) { const double a = std::abs (x); return a <= .7 ? x : std::copysign (.7 + .3 * std::tanh ((a - .7) / .3), x); }

static constexpr double TP = 6.283185307179586;
static inline double jsround (double x) { return std::floor (x + 0.5); }   // JS Math.round

// Koren triode model, 12AX7 (mu 100, ex 1.4, kg1 1060, kp 600, kvb 300) in a common-cathode stage: B+ 250 V, Ra 100k, Rk 1.5k bypassed
struct TubeTab { std::vector<double> tab; int N = 2048; double vgq = 0, vpq = 0, A0 = 1; };
static const TubeTab& tubeTab()
{
    static const TubeTab T = [] {
        TubeTab t; const double MU = 100, EX = 1.4, KG1 = 1060, KP = 600, KVB = 300, B = 250, RA = 100000, RK = 1500;
        auto ip = [&] (double vp, double vg) { const double e1 = vp / KP * std::log (1 + std::exp (KP * (1 / MU + vg / std::sqrt (KVB + vp * vp)))); return e1 > 0 ? 2 * std::pow (e1, EX) / KG1 : 0.0; };
        auto plate = [&] (double vg) { double lo = 0, hi = B; for (int k = 0; k < 52; ++k) { const double m = .5 * (lo + hi); if ((B - m) / RA - ip (m, vg) > 0) lo = m; else hi = m; } return .5 * (lo + hi); };
        double a = -6, b = 0; for (int k = 0; k < 52; ++k) { const double m = .5 * (a + b); if (m + RK * (B - plate (m)) / RA > 0) b = m; else a = m; }
        t.vgq = .5 * (a + b); t.vpq = plate (t.vgq); t.A0 = (plate (t.vgq - .01) - plate (t.vgq + .01)) / .02;
        t.tab.resize ((size_t) t.N); for (int i = 0; i < t.N; ++i) t.tab[(size_t) i] = plate (-12 + 13.0 * i / (t.N - 1));
        return t; }();
    return T;
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate; fs = sr * 2;
    dN = (int) std::ceil (sr * 6.2); dL.assign ((size_t) dN, 0.f); dR.assign ((size_t) dN, 0.f); dw = 0; dts = -1; rv.prepare (sr);
    setGroups(); coef (400);
}

void Engine::setModel (const Model& m)
{
    const bool groupsChanged = m.ngroups != M.ngroups || ! std::equal (m.groups.begin(), m.groups.begin() + m.ngroups, M.groups.begin());
    M = m;
    M.len = std::clamp (M.len, 1, MAXSTEPS);
    M.nscale = std::clamp (M.nscale, 1, MAXDEG);
    M.ngroups = std::clamp (M.ngroups, 1, 16);
    if (groupsChanged || gs.empty()) setGroups();
}

void Engine::setGroups()
{
    gs.clear();
    for (int i = 0; i < M.ngroups; ++i) { gs.push_back (true); for (int k = 1; k < std::max (1, M.groups[(size_t) i]); ++k) gs.push_back (false); }
    if (gs.empty()) gs.push_back (true);
}

double Engine::dsh (int t, double x)
{
    switch (t)
    {
        case 0: return std::tanh (x + .25) - .24491866;
        case 1: return x > 0 ? 1 - std::exp (-x) : (std::exp (1.5 * x) - 1) / 1.5;
        case 2: return x / std::pow (1 + x * x * x * x, .25);
        case 3: { const double z = x * 2.5, f = z > 0 ? 1 - std::exp (-z) : std::exp (z) - 1; return .75 * f + .35 * std::abs (f) - .12; }
        default: return std::sin (x * 1.1);
    }
}

double Engine::blep (double t, double dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}

void Engine::coef (double fc)
{
    const double gg = std::tan (M_PI * std::min (fc * 1.51, fs * .42) / fs);
    const double G4 = .5 * gg / (1 + gg), G3 = .5 * gg / (1 + gg - .5 * gg * G4), G2 = .5 * gg / (1 + gg - .5 * gg * G3), G1 = gg / (1 + gg - gg * G2);
    gam = G4 * G3 * G2 * G1; S1 = G4 * G3 * G2; S2 = G4 * G3; S3 = G4; al = gg / (1 + gg); g = gg;
    b1 = 1 / (1 + gg - gg * G2); b2 = 1 / (1 + gg - .5 * gg * G3); b3 = 1 / (1 + gg - .5 * gg * G4); b4 = 1 / (1 + gg);
    m1 = 1 + G1 * G2; m2 = 1 + G2 * G3; m3 = 1 + G3 * G4; e1 = G2; e2 = G3; e3 = G4;
}

// pitch of scale degree d from tonic T (MIDI number). The sequencer uses the root (M.tonic + pattern octave) unless a MIDI key
// holds the karar (sequence mode); MIDI-played notes always use their own fixed karar, so the root dial never moves them
double Engine::pitchFrom (int d, int o, int T, int oct) const
{
    const int L = std::max (1, M.nscale);
    const int oo = (int) std::floor ((double) d / L), i = d - oo * L;
    const double c = M.scale[(size_t) i] + 1200.0 * (oo + o + oct) + P.tune * 100;
    return std::log2 (440.0) + ((T - 69) * 100 + c) / 1200;
}
double Engine::pitch (int d, int o) const { return keyTonic >= 0 ? pitchFrom (d, o, keyTonic, 0) : pitchFrom (d, o, M.tonic, M.oct); }
double Engine::notePitch (int d) const { return noteTonic >= 0 ? pitchFrom (d, 0, noteTonic, 0) : pitch (d, 0); }

void Engine::trig (double t, bool a)
{
    if (lfo.mode != 1) { lfoPh = lfo.ph0; lfoEnd = false; }
    const double an = ((int) P.avr == 2) ? 1.0 : P.analog;
    // per-note pitch scatter: a real TB-303 moves a median 1.7 cents from one note to the next (measured at Analog 0.6)
    nDet = (rnd() - .5) * 11.2 * an * (((int) P.avr) > 0 ? .25 : 1.0); nCut = (rnd() - .5) * .12 * an; nDec = 1 + (rnd() - .5) * .12 * an;
    lf = t; lt = t; glide = false; meg = 1; acc = a; vs = 1; gate = true;
}

void Engine::doStep (int st, long kickIndex, double dur)
{
    const int len = std::max (1, M.len);
    step = ((st % len) + len) % len;
    const long gl = (long) gs.size();
    if (gs[(size_t) (((kickIndex % gl) + gl) % gl)]) scA = true;
    // keys held (MIDI or panel): they own the voice, the pattern steps past without cutting them
    if (! seqGate || nheld > 0) { if (nheld == 0) { gateOff(); rel = -1; } uiStep.store (step); pushStep (step); return; }
    const Step& s = M.pat[(size_t) step];
    const Step& nx = M.pat[(size_t) ((step + 1) % len)];
    if (s.m == 0) { gateOff(); rel = -1; }
    else
    {
        if (s.m == 1) { const double t = pitch (s.d, s.o); if (gate && hold) slideTo (t, s.a); else trig (t, s.a); }
        if (gate) { if (s.s || nx.m == 2) { hold = true; rel = -1; } else { hold = false; rel = std::max (1L, (long) std::floor (dur * .5)); } }
    }
    uiStep.store (step); pushStep (step);
}

void Engine::playInternal() { playing = true; step = -1; cnt = 0; absStep = 0; lfoPh = lfo.ph0; lfoEnd = false; }

double Engine::lfoVal() const
{
    double v;
    if (lfoPh >= 1) v = lfo.tab[255];
    else { const double x = lfoPh * 256; const int i = (int) std::floor (x); const double fr = x - i; const double a = lfo.tab[(size_t) (i & 255)], b = lfo.tab[(size_t) ((i + 1) & 255)]; v = a + (b - a) * fr; }
    return lfo.bi ? v * 2 - 1 : v;
}

void Engine::stop()
{
    playing = false; gateOff(); rel = -1; uiStep.store (-1); runI = 0; pushStep (-1);
}

void Engine::setHost (bool hostPlaying, double ppq, double hostBpm, bool looping, double loopStartPpq, double loopEndPpq)
{
    if (! hostPlaying)
    {
        if (hostRunning) { hostRunning = false; gateOff(); rel = -1; uiStep.store (-1); runI = 0; pushStep (-1); }
        return;
    }
    if (playing) playing = false;                                     // the host clock wins
    // Time: half time = a step lasts an 8th, double time = a 32nd; position, step length and loop points all scale with it
    const double TM = P.tmul < .5 ? .5 : P.tmul > 1.5 ? 2.0 : 1.0;
    hostInc = std::max (20.0, hostBpm) * TM / 60.0 * 4.0 / sr;        // steps per sample
    hostBase = sr * 60.0 / (std::max (20.0, hostBpm) * TM) / 4.0;     // samples per step
    const double pos = ppq * 4.0 * TM;
    // the host's loop (in 16ths): the engine wraps itself at the loop end, so step 1 lands on the exact sample instead of being cut by a late jump
    hostLoop = looping && loopEndPpq - loopStartPpq > 1.0 / 64; loopA = loopStartPpq * 4.0 * TM; loopB = loopEndPpq * 4.0 * TM;
    if (! hostRunning || std::abs (pos - hostExpected) > .25)         // started, looped or relocated
    {
        // landed inside the first quarter of a step: play that step now rather than skipping to the next one
        const double fl = std::floor (pos + 1e-6);
        nextK = pos - fl < .25 ? (long) fl : (long) std::ceil (pos - 1e-6);
        if (hostRunning) { gateOff(); rel = -1; }
        lfoPh = lfo.ph0; lfoEnd = false;
    }
    hostRunning = true; hostPos = pos;
}

void Engine::noteOn (int d, bool a, int fixedTonic)
{
    noteTonic = fixedTonic;
    const double t = notePitch (d);
    if (nheld > 0 && gate) slideTo (t, a); else trig (t, a);
    int k = 0; for (int i = 0; i < nheld; ++i) if (held[i] != d) held[k++] = held[i];
    nheld = k; if (nheld < 16) held[nheld++] = d;
    rel = -1; hold = false;
}

void Engine::noteOff (int d)
{
    int k = 0; for (int i = 0; i < nheld; ++i) if (held[i] != d) held[k++] = held[i];
    nheld = k;
    if (nheld == 0) gateOff(); else slideTo (notePitch (held[nheld - 1]), acc);
}

void Engine::allNotesOff() { nheld = 0; gateOff(); }

void Engine::process (float* OL, float* OR, int n)
{
    procBase = absDone.load (std::memory_order_relaxed); runI = 0;
    static double Params::* const SK[] = { &Params::cutoff, &Params::reso, &Params::envmod, &Params::decay, &Params::accent, &Params::vol, &Params::drive, &Params::dwet, &Params::dlvl, &Params::tone,
                                           &Params::dfb, &Params::dmix, &Params::scamt, &Params::tape, &Params::age, &Params::fxm, &Params::fxf, &Params::fxd, &Params::wow, &Params::lofi,
                                           &Params::rvd, &Params::rvm, &Params::rvpre, &Params::rvsz, &Params::rvhp, &Params::rvlp, &Params::rvmod, &Params::rvdk,
                                           &Params::dron, &Params::dlon, &Params::rvon, &Params::fxon, &Params::vnon, &Params::eqsg, &Params::eqsc, &Params::eqbg, &Params::eqmg,
                                           &Params::cpamt, &Params::cpmix, &Params::cpout };
    if (! psInit) { Ps = P; psInit = true; }
    const double a = 1 - std::exp (-32 / (.015 * sr));
    for (int o = 0; o < n; o += 32)
    {
        Params T = P;                                        // LFO-modulated target
        if (lfo.on && lfo.nd > 0)
        {
            const double v = lfoVal();
            for (int k = 0; k < lfo.nd; ++k)
            {
                auto f = lfo.f[(size_t) k]; if (f == nullptr) continue;
                const double mn = lfo.mn[(size_t) k], rg = lfo.mx[(size_t) k] - mn; if (! (rg > 0)) continue;
                // move toward the top or bottom of the range in proportion, so the knob never sticks at an end
                const double x = std::min (1.0, std::max (0.0, (T.*f - mn) / rg)), m = lfo.d[(size_t) k] * v, y = m >= 0 ? x + m * (1 - x) : x + m * x;
                T.*f = mn + std::min (1.0, std::max (0.0, y)) * rg;
            }
            const int m = std::min (n, o + 32) - o;
            const double bpm = hostRunning ? hostInc * sr * 60.0 / 4.0 : std::max (20.0, P.bpm) * (P.tmul < .5 ? .5 : P.tmul > 1.5 ? 2.0 : 1.0);
            const double rate = lfo.sync ? std::max (20.0, bpm) / 60.0 / lfo.beats : lfo.hz;
            lfoPh += rate * m / sr;
            if (lfo.mode == 2) { if (lfoPh >= 1) { lfoPh = 1; lfoEnd = true; } } else lfoPh -= std::floor (lfoPh);
        }
        Params nx = T;                                       // discrete controls follow at once
        for (auto f : SK) { const double d = T.*f - Ps.*f; nx.*f = std::abs (d) < 1e-5 ? T.*f : Ps.*f + d * a; }
        Ps = nx;
        run (OL, OR, o, std::min (n, o + 32));
    }
    if (hostRunning) hostExpected = hostPos + n * hostInc;
    uiRunning.store (playing || hostRunning);
    absDone.store (procBase + n, std::memory_order_relaxed);
    uiLfo.store ((float) lfoPh);
    uiGR.store ((float) cpGR);
}

// ---- analog-matched filter design (Vicanek 2016, "Matched Second Order Digital Filters"): poles by impulse invariance, zeros fitted to the analog magnitude ----
namespace
{
    void mIp (double w, double q, double& a1, double& a2) { const double e = std::exp (-q * w); a1 = q <= 1 ? -2 * e * std::cos (std::sqrt (1 - q * q) * w) : -2 * e * std::cosh (std::sqrt (q * q - 1) * w); a2 = e * e; }
    void mId (double* c, int o) { const int k = o * 5; c[k] = 1; c[k + 1] = c[k + 2] = c[k + 3] = c[k + 4] = 0; }
    struct MH { double f0, f1, f2, A0, A1, A2; };
    MH mHelp (double w, double a1, double a2) { const double s2 = std::pow (std::sin (w / 2), 2), f0 = 1 - s2, f1 = s2; return { f0, f1, 4 * f0 * f1, (1 + a1 + a2) * (1 + a1 + a2), (1 - a1 + a2) * (1 - a1 + a2), -4 * a2 }; }
    void mPeak (double* c, int o, double f, double dB, double Q, double sr)
    {
        if (! (f > 0) || std::abs (dB) < 1e-4) { mId (c, o); return; }
        const int k = o * 5; const double w = 2 * M_PI * std::min (f, sr * .49) / sr, A = std::pow (10, dB / 40), G = A * A; double a1, a2; mIp (w, 1 / (2 * Q * A), a1, a2); const MH h = mHelp (w, a1, a2);
        const double R1 = G * G * (h.A0 * h.f0 + h.A1 * h.f1 + h.A2 * h.f2), R2 = G * G * (-h.A0 + h.A1 + 4 * (h.f0 - h.f1) * h.A2), B0 = h.A0, B2 = (R1 - R2 * h.f1 - B0) / (4 * h.f1 * h.f1),
            B1 = std::max (0.0, R2 + B0 + 4 * (h.f1 - h.f0) * B2), sB0 = std::sqrt (B0), sB1 = std::sqrt (B1), W = .5 * (sB0 + sB1), b0 = .5 * (W + std::sqrt (std::max (0.0, W * W + B2)));
        c[k] = b0; c[k + 1] = .5 * (sB0 - sB1); c[k + 2] = -B2 / (4 * b0); c[k + 3] = a1; c[k + 4] = a2;
    }
    void mLP (double* c, int o, double f, double Q, double sr)
    {
        if (! (f > 0)) { mId (c, o); return; }
        const int k = o * 5; const double w = 2 * M_PI * std::min (f, sr * .49) / sr; double a1, a2; mIp (w, 1 / (2 * Q), a1, a2); const MH h = mHelp (w, a1, a2);
        const double sB0 = 1 + a1 + a2, R1 = Q * Q * (h.A0 * h.f0 + h.A1 * h.f1 + h.A2 * h.f2), B1 = std::max (0.0, (R1 - h.A0 * h.f0) / h.f1), b0 = .5 * (sB0 + std::sqrt (B1));
        c[k] = b0; c[k + 1] = sB0 - b0; c[k + 2] = 0; c[k + 3] = a1; c[k + 4] = a2;
    }
    void mHP (double* c, int o, double f, double Q, double sr)
    {
        if (! (f > 0)) { mId (c, o); return; }
        const int k = o * 5; const double w = 2 * M_PI * std::min (f, sr * .49) / sr; double a1, a2; mIp (w, 1 / (2 * Q), a1, a2); const MH h = mHelp (w, a1, a2);
        const double b0 = Q * std::sqrt (h.A0 * h.f0 + h.A1 * h.f1 + h.A2 * h.f2) / (4 * h.f1);
        c[k] = b0; c[k + 1] = -2 * b0; c[k + 2] = b0; c[k + 3] = a1; c[k + 4] = a2;
    }
    // first-order analog section (s+z)/(s+p) through the bilinear transform with each corner pre-warped (z < 0: high-pass s/(s+p))
    void o1 (double* c, int o, double z, double p, double sr)
    {
        const int k = o * 5; const double K = 2 * sr; auto W = [K] (double x) { return K * std::tan (std::min (x, K * .78) / K); };
        const double pw = W (p), d = K + pw; if (z < 0) { c[k] = K / d; c[k + 1] = -K / d; } else { const double zw = W (z); c[k] = (K + zw) / d; c[k + 1] = (zw - K) / d; }
        c[k + 2] = 0; c[k + 3] = (pw - K) / d; c[k + 4] = 0;
    }
}

// 0-1 low cut, 3rd-order Butterworth 18 dB/oct (as the Neve 1073 high-pass) | 2-3 Pultec EQP-1A low section: boost and attenuate are two first-order RC
// networks solved from the unit's parts (Cb 0.82 uF / Ca 0.027 uF at 30 Hz, 10k and 100k audio-taper pots, ~20 dB insertion loss, +13.5 / -17.5 dB max)
// 4 BASS: proportional-Q bell (constant-area law, as API 550) | 5 MID: fixed broad-Q bell (as the Neve 1073 mid) | 6 high cut 12 dB/oct
void Engine::eqDesign (double* c, const Params& p, double sr)
{
    static const double HP[6] = { 0, 20, 30, 40, 60, 80 }, SF[4] = { 20, 30, 60, 100 }, BF[7] = { 100, 150, 200, 250, 300, 400, 500 }, MF[6] = { 360, 700, 1600, 3200, 4800, 7200 }, LP[4] = { 0, 12000, 8000, 5000 };
    const double hp = HP[std::clamp ((int) p.eqhp, 0, 5)];
    if (hp > 0) { o1 (c, 0, -1, TP * hp, sr); mHP (c, 1, hp, 1, sr); } else { mId (c, 0); mId (c, 1); }
    const double kk = 30 / SF[std::clamp ((int) p.eqsf, 0, 3)], Rs = 1413, Rser = 12717, RL = 100000 / (std::pow (10, 17.5 / 20) - 1);
    auto tp = [] (double x) { return (std::pow (10, 2 * std::clamp (x, 0.0, 1.0)) - 1) / 99; };
    const double Rb = 1e4 * tp (p.eqsg), Cb = .82e-6 * kk; if (Rb > .5) o1 (c, 2, (Rs + Rb) / (Rs * Rb * Cb), (Rser + Rs + Rb) / ((Rser + Rs) * Rb * Cb), sr); else mId (c, 2);
    const double Ra = 1e5 * tp (p.eqsc), Ca = .027e-6 * kk; if (Ra > .5) o1 (c, 3, 1 / (Ra * Ca), (RL + Ra) / (RL * Ra * Ca), sr); else mId (c, 3);
    const double bg = (p.eqbg - .5) * 24; mPeak (c, 4, BF[std::clamp ((int) p.eqbf, 0, 6)], bg, std::max (.3, .15 * std::abs (bg)), sr);
    mPeak (c, 5, MF[std::clamp ((int) p.eqmf, 0, 5)], (p.eqmg - .5) * 36, .7, sr);
    mLP (c, 6, LP[std::clamp ((int) p.eqlp, 0, 3)], .70710678, sr);
}

// RBJ biquad design into c[o*5..]: t 0 peak, 1 low shelf (S=1), 2 high-pass, 3 low-pass; f <= 0 gives a pass-through
void Engine::bq (double* c, int o, int t, double f, double g, double Q, double sr)
{
    const int k = o * 5;
    if (! (f > 0)) { c[k] = 1; c[k + 1] = c[k + 2] = c[k + 3] = c[k + 4] = 0; return; }
    const double w = 2 * M_PI * std::min (f, sr * .45) / sr, cs = std::cos (w), sn = std::sin (w); double b0, b1, b2, a0, a1, a2;
    if (t == 0) { const double A = std::pow (10, g / 40), al = sn / (2 * Q); b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; }
    else if (t == 1) { const double A = std::pow (10, g / 40), al = sn / 2 * M_SQRT2, sa = 2 * std::sqrt (A) * al; b0 = A * ((A + 1) - (A - 1) * cs + sa); b1 = 2 * A * ((A - 1) - (A + 1) * cs); b2 = A * ((A + 1) - (A - 1) * cs - sa); a0 = (A + 1) + (A - 1) * cs + sa; a1 = -2 * ((A - 1) + (A + 1) * cs); a2 = (A + 1) + (A - 1) * cs - sa; }
    else { const double al = sn / (2 * Q); if (t == 2) { b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = (1 + cs) / 2; } else { b0 = (1 - cs) / 2; b1 = 1 - cs; b2 = (1 - cs) / 2; } a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
    c[k] = b0 / a0; c[k + 1] = b1 / a0; c[k + 2] = b2 / a0; c[k + 3] = a1 / a0; c[k + 4] = a2 / a0;
}

void Engine::run (float* OL, float* OR, int i0, int i1)
{
    const Params& p = Ps;
    const int AV = (int) p.avr;
    const double AN = AV == 2 ? 1.0 : p.analog;
    // analog character, measured on recordings of an unmodified TB-303 (1 = a typical unit, 2 = a rough one):
    // gate-CV bleed (a low thump as the gate opens and closes), hiss and a faint 50 Hz hum, all riding the VCA
    const double thA = AV == 2 ? .75 : AV == 1 ? .4 : 0, hsA = AV == 2 ? .013 : AV == 1 ? .0032 : 0, ahA = AV == 2 ? .0035 : AV == 1 ? .0016 : 0;
    const double thH = std::exp (-TP * 80 / fs), thL = 1 - std::exp (-TP * 150 / fs), hsL = 1 - std::exp (-TP * 12000 / fs), ahI = TP * 50 / fs;
    // Analog 1/2 only: VCA leakage, slightly asymmetric saturation in each filter stage, slow correlated pitch/cutoff drift
    const double lkA = AV == 2 ? .006 : AV == 1 ? .003 : 0, stK = AV == 2 ? 2.2 : AV == 1 ? 1.4 : 0, stB = .12, stBo = stK > 0 ? std::tanh (stK * stB) : 0, drA = AV == 2 ? 5 : 3;
    // ---- TB-303 measurements (Devil Fish manual, Open303 hardware fits, x0xb0x analysis) ----
    // MEG: decay pot is an A-taper, tau 68 ms .. 1.07 s; accented notes always use the short 68 ms MEG
    const double decT = .068 + 1.002 * (std::pow (81.0, p.decay) - 1) / 80;
    const double megN = std::exp (-1 / (decT * fs * nDec)), megA = std::exp (-1 / (.068 * fs));
    // VEG: ~3 ms attack, fixed long decay (tau 9 s: fitted to recordings of an unmodified TB-303 -- held notes keep their level
    // once the accent has faded, < 0.2 dB/s; 1.23 s lost 2-3 dB too much by 300 ms), 8 ms linear release at gate off
    // square: duty ~47% above ~105 Hz (2nd harmonic -21 dB, measured on 235 square notes), narrowing below as before
    const double attC = 1 - std::exp (-1 / (.001 * fs)), pAC = 1 - std::exp (-1 / (.003 * fs)), vcC = 1 - std::exp (-1 / (.0006 * fs)), scGC = 1 - std::exp (-1 / (.0008 * sr)), vegD = std::exp (-1 / (9.0 * fs)), relS = 1 / (.008 * fs), gC = 1 - std::exp (-1 / (.002 * fs));
    // slide: RC glide, 22 ms time constant (100k into 0.22 uF) at the default knob position
    const double glC = 1 - std::exp (-1 / (.022 * std::pow (2, (p.slide - .35) * 6) * fs));
    // accent sweep capacitor (C13): charges through a diode, tau 47 ms + 50 ms x resonance; discharges with tau 140 ms
    const double swC = 1 - std::exp (-1 / ((.004 + .03 * p.reso) * fs)), swD = 1 - std::exp (-1 / (.14 * fs));
    // cutoff / env mod law fitted to a real unit: knob spans 314 Hz .. 2.39 kHz, env depth and offset depend on both knobs
    const double cK = p.cutoff, eK = p.envmod;
    const double base = std::log2 (313.8152786) + cK * std::log2 (2394.411987 / 313.8152786);
    const double envS = (1 - cK) * (3.773996 * eK + .736966) + cK * (4.194549 * eK + .864345), envOff = .048293 * cK + .294391;
    // resonance pot law (log taper): most of the squelch arrives in the first half of the knob
    const double rS = (1 - std::exp (-3 * p.reso)) / (1 - std::exp (-3.0));
    const double K = 17.0 * rS, mk = 2.1 * (1 + K * .19), accA = p.accent; const bool saw = p.wave < .5;
    // highpass inside the resonance loop (~120 Hz): the 303 loses resonance and bass at low cutoffs
    const double gh = std::tan (M_PI * 120 / fs), fbA = gh / (1 + gh), fbG = 1 - fbA;
    // voice output coupling: 1st-order high-pass at 130 Hz, fitted to two real TB-303s (low notes lose their fundamental)
    const double vhA = std::exp (-TP * 130 / fs), hpA = std::exp (-TP * 44.5 / fs), sqA = std::exp (-TP * 25 / fs), dcA = std::exp (-TP * 24 / sr);
    const double dr = p.drive * p.dron; const int dty = (int) p.dtype; const double dg = 1 + 45 * dr * dr, dW = dr > .001 ? p.dwet : 0, dLv = std::pow (2, (p.dlvl - .5) * 2);
    const double dComp = (dty == 3 ? .4 / std::max (.08, std::abs (dsh (3, .6 * dg))) : 1) * dLv;
    static const double DCAL[5][3] = { { -1.38, -15.37, 10.39 }, { -3.81, -24.09, 14.9 }, { -2.18, -15.15, 10.96 }, { 10.16, -33.2, 23.89 }, { 10.22, 3.35, -7.35 } };   // level matching
    const double* dCal = DCAL[std::clamp (dty, 0, 4)]; const double dCo = dComp * std::pow (10, (dCal[0] + dCal[1] * dr + dCal[2] * dr * dr) / 20);
    const TubeTab& TU = tubeTab();
    // circuit constants: 1N914 (Is 2.52 nA, n 1.752, Vt 25.85 mV); overdrive clipper 4.7k + 47 nF (720 Hz), Rf 10k + 1M drive; 12AX7 grid swing; Buchla 259 gain
    const double VT1 = 1.752 * .02585, iV1 = 1 / VT1, iV2 = 1 / (2 * VT1), IS = 2.52e-9, cHP = 1 - std::exp (-TP * 720 / fs), iRf = 1 / (10000 + 1e6 * dr * dr), gD = 1 + 150 * dr * dr, gT = 2 + 40 * dr * dr, gF = 2 + 18 * dr;
    const double tA = 1 - std::exp (-TP * std::min (sr * .45, 700 * std::pow (2, p.tone * 4.8)) / sr), deA = 1 - std::exp (-1 / (.002 * fs)), deR = 1 - std::exp (-1 / (.08 * fs));
    const double TMr = p.tmul < .5 ? .5 : p.tmul > 1.5 ? 2.0 : 1.0, bpm = hostRunning ? (hostBase > 0 ? sr * 60.0 / (hostBase * 4.0) : p.bpm * TMr) : p.bpm * TMr;   // effective tempo (Time setting included)
    const double sb = sr * 60 / bpm / 4; static const double DV[6] = { .5, 1, 2, 4, 8, 16 }, DM[3] = { 1, 1.5, 2.0 / 3.0 };
    const double dT = std::min ((double) dN - 4, DV[std::clamp ((int) p.dtime, 0, 5)] * DM[std::clamp ((int) p.dmode, 0, 2)] * sb); if (dts < 0) dts = dT;
    const double fb = p.dfb * .92, dm = p.dmix * p.dlon, dlA = 1 - std::exp (-TP * 3800 / sr);
    // tape: speed = 60 mm head distance / delay time; playback spacing loss 54.6 d/lambda dB (d 3 um, worn 6 um) and head bump at speed / 7 mm
    // BBD: 4096 stages, clock = 4096 / 2T, 2:1 compander, input/output filters at 0.36 x clock
    const int dlt = (int) p.dlt; const double dTs = std::max (.001, dT / sr), tV = .06 / dTs, tF3 = 3 * tV / (54.6 * (dlt == 4 ? 6e-6 : 3e-6)), tFc = std::min (sr * .45, tF3 / .6436), fclk = 4096 / (2 * dTs), bbCk = std::min (1.0, fclk / sr), cmA = 1 - std::exp (-1 / (.01 * sr));
    const double hbW = TP * std::min (sr * .2, tV / .007) / sr, hbAm = std::pow (10, 2.5 / 40), hbAl = std::sin (hbW) / 2, hb0 = 1 + hbAl / hbAm, hbB0 = (1 + hbAl * hbAm) / hb0, hbB1 = -2 * std::cos (hbW) / hb0, hbB2 = (1 - hbAl * hbAm) / hb0, hbA2 = (1 - hbAl / hbAm) / hb0;
    const double bbF = std::max (700.0, std::min (6000.0, .36 * fclk)), dSat = dlt == 3 ? 1.4 + 1.4 * std::min (1.0, dT / sr / .6) : 1.4;
    const double dlA2 = 1 - std::exp (-TP * (dlt == 3 ? bbF : tFc) / sr), dhA = std::exp (-TP * (dlt == 4 ? 320 : dlt == 2 ? 60 : 40) / sr), dmI = TP * (dlt == 2 ? .6 : .9) / sr;
    const double lo = p.lofi * p.vnon, loW = std::min (1.0, lo * 8), lrate = std::min (1.0, 44100 * std::pow (2, -lo * 2.9) / sr), q = std::pow (2, 15 - lo * 10);
    const bool scOn = p.scon > .5 && p.scpw > .5, scEx = p.scext > .5 && p.scpw > .5 && scIn != nullptr; const double scDetR = std::exp (-1 / (.06 * sr)), scAmt = p.scamt, scAC = 1 - std::exp (-1 / (.0005 * std::pow (100, p.scatk) * sr)), scRC = 1 - std::exp (-1 / (.03 * std::pow (20, p.screl) * sr));
    const double chA = 1 - std::exp (-TP * 9000 / sr);
    const int mxT = p.fxon > .001 ? (int) p.fxt : 0; const double mxI = .05 * std::pow (160, p.fxr) / sr, mxSpan = std::pow (2, p.fxd * 5.2), mxM = p.fxm * p.fxon, mxPF = p.fxf * .85, mxFF = p.fxf * .9, mxD = p.fxd;
    const double rvM = p.rvm * p.rvon; if (rvM > .0005) rv.prep (p);
    // EQ (after the drive) -- see eqDesign; the make-up stage adds a little valve 2nd harmonic and output-transformer saturation that grows toward the lows
    const bool eqAct = p.eqon > .5 && ((int) p.eqhp > 0 || (int) p.eqlp > 0 || p.eqsg > .001 || p.eqsc > .001 || std::abs (p.eqbg - .5) > .002 || std::abs (p.eqmg - .5) > .0015);
    if (eqAct != eqA) { eqA = eqAct; std::fill (std::begin (eqz), std::end (eqz), 0.0); std::fill (std::begin (eqI), std::end (eqI), 0.0); }
    if (eqAct) eqDesign (eqc, p, sr);
    const double eqFA = 1 - std::exp (-TP * 20 / sr), eqDC = std::exp (-TP * 5 / sr);
    // compressor (after the EQ). Clean = VCA, feed-forward, true-RMS (dbx 160: attack 15/5/3 ms for 10/20/30 dB, release 125 dB/s);
    // Opto = optical cell in a feedback loop (LA-2A T4: 10 ms attack, 50% release in 60 ms, the rest over 0.5-5 s depending on how long it has worked);
    // FET = feedback peak limiter (1176: attack 20-800 us, release 50 ms-1.1 s, the FET adds 2nd harmonic as it squashes)
    const bool cpAct = p.cpon > .5 && p.cpamt > .001; double cpR = 4, cpT = 0, cpW = 1, cpA = 0, cpRc = 0, cpRm = 0, cpMk = 1, cpMx = 1, cpAm = 1, cpH = 0, cpHk = 0, cpLb = 0, cpLa = 0; int cpTy = 0, cpRl = 3;
    if (cpAct)
    {
        static const double RAT[4] = { 2, 4, 8, 20 }, AM[3] = { .5, 1, 3 }, FA[3] = { 4e-5, 5e-4, 1.6e-3 }, REL[3] = { .05, .12, .3 };
        cpTy = (int) p.cptyp; cpR = RAT[std::clamp ((int) p.cprat, 0, 3)]; cpT = -3 - 21 * p.cpamt; cpW = cpTy == 0 ? 1 : cpTy == 1 ? 10 : 4; cpAm = AM[std::clamp ((int) p.cpatk, 0, 2)]; cpRl = std::clamp ((int) p.cprel, 0, 3);
        cpA = cpTy == 1 ? 1 - std::exp (-1 / (.025 * sr)) : 1 - std::exp (-1 / (FA[std::clamp ((int) p.cpatk, 0, 2)] * sr));
        cpRc = cpRl == 3 ? 0 : 1 - std::exp (-1 / (REL[cpRl] * sr));
        if (cpTy == 2 && cpRl == 3) cpRc = 1 - std::exp (-1 / ((.05 + 1.05 * std::min (1.0, cpS / 12)) * sr));
        cpRm = 1 - std::exp (-1 / ((cpTy == 1 ? .005 : .003) * sr)); cpMk = std::pow (10, (-cpT * (1 - 1 / cpR) * .45 + (p.cpout - .5) * 24) / 20); cpMx = p.cpmix; bq (cpc, 0, 2, 100, 0, .70710678, sr);
        // transformer-coupled units: LA-2A +-1 dB 30 Hz-15 kHz, 1176 +-1 dB 20 Hz-20 kHz (first-order corners placed so the -1 dB points land there)
        if (cpTy > 0)
        {
            const double K = 2 * sr, lo = cpTy == 1 ? 15.3 : 10.2, hi = cpTy == 1 ? 15000 : 20000, pw = K * std::tan (TP * lo / K); cpH = K / (K + pw); cpHk = (pw - K) / (K + pw);
            if (hi < sr * .45) { const double wm = K * std::tan (M_PI * hi / sr), pl = wm * 1.9652; cpLb = pl / (K + pl); cpLa = (pl - K) / (K + pl); }
        }
    }
    else if (cpGR != 0 || cpMs != 0 || cpFb != 0) { cpGR = 0; cpS = 0; cpMs = 0; cpF = 0; cpSl = 0; cpFb = 0; cpz[0] = cpz[1] = 0; std::fill (std::begin (cpO), std::end (cpO), 0.0); }
    const double vn = p.vnon, tp = p.tape * vn, td = 1 + tp * 3.2, tn = 1 / std::pow (td, .65), tW = std::min (1.0, tp * 5), wo = p.wow * vn, wI = TP * .55 / sr, fI = TP * 6.3 / sr;
    const double ag = p.age * vn, agA = 1 - std::exp (-TP * std::min (sr * .45, 20000 * std::pow (2, -ag * 3.1)) / sr), hs = ag * ag * .012, cr = p.crackle * vn, vol = p.vol * p.vol * 1.4,
        crRI = TP * .55 / sr, crPK = 1 - std::exp (-TP * 3500 / sr), crHK = 1 - std::exp (-TP * 250 / sr);
    static const double H[11] = { .0118, 0, -.0587, 0, .2969, .5, .2969, 0, -.0587, 0, .0118 };
    const double drS = 1 - std::exp (-1 / (1.6 * sr)), humI = TP * 50 / sr, trA = 1 - std::exp (-TP * 120 / sr), oA = 1 - std::exp (-TP * (22000 - AN * 6500) / sr), vb = .09 * AN, vbo = std::tanh (vb), drS2 = 1 - std::exp (-1 / (2.5 * sr));
    const double sw = p.swing * .5;

    for (int i = i0; i < i1; ++i)
    {
        runI = i;
        if (hostRunning)
        {
            double pos = hostPos + i * hostInc;
            if (hostLoop && pos >= loopB - 1e-9 && hostPos < loopB - 1e-9)    // loop end reached inside this block: jump back to the loop start
            {
                hostPos -= loopB - loopA; pos -= loopB - loopA;
                gateOff(); rel = -1;
                { const double fl = std::floor (pos + 1e-6); nextK = pos - fl < .25 ? (long) fl : (long) std::ceil (pos - 1e-6); }
                lfoPh = lfo.ph0; lfoEnd = false;
            }
            for (int guard = 0; guard < 4; ++guard)
            {
                const double due = (double) nextK + ((nextK & 1) ? sw : 0.0);
                if (pos + 1e-9 < due) break;
                doStep ((int) nextK, nextK, hostBase * ((nextK & 1) ? 1 - sw : 1 + sw));   // pattern step = 16th count mod length
                ++nextK;
            }
        }
        else if (playing)
        {
            while (cnt <= 0)
            {
                const int len = std::max (1, M.len);
                const int st = (step + 1) % len;
                const double dur = sb * (st % 2 == 0 ? 1 + sw : 1 - sw);
                cnt += dur;
                doStep (st, absStep, dur);
                ++absStep;
            }
            cnt--;
        }
        if (AN > 0)
        {
            if (AV > 0)
            {
                if (rnd() < .000012) drPt = (rnd() * 2 - 1) * drA;
                if (rnd() < .00001) drCt = (rnd() * 2 - 1) * .05 * AN;
                drP += (drPt - drP) * drS2; drC += (drCt - drC) * drS2;
            }
            else
            {
                if (rnd() < .00006) drPt = (rnd() * 2 - 1) * 4.5 * AN;
                if (rnd() < .00005) drCt = (rnd() * 2 - 1) * .07 * AN;
                drP += (drPt - drP) * drS; drC += (drCt - drC) * drS;
            }
        }
        const double pOff = AN > 0 ? (drP + nDet + (rnd() - .5) * .25 * AN) / 1200 : 0, cOff = AN > 0 ? drC + nCut : 0;
        if (rel > 0) { if (--rel <= 0) { rel = -1; gateOff(); } }
        for (int o = 0; o < 2; ++o)
        {
            if (glide) lf += (lt - lf) * glC;
            const double dt = std::pow (2, lf + pOff) / fs; double pp = ph + dt; if (pp >= 1) pp -= 1; ph = pp; double x;
            if (saw) { x = 2 * pp - 1 - blep (pp, dt); x -= .07 * (x * x - .333); }
            else
            {
                // 303 square, fitted to a real TB-303 recording: the shaper's offset makes the duty and the saw leak depend on pitch
                // (duty ~47 % at 68 Hz, 50 % from ~105 Hz), and above ~85 Hz one edge softens. Then AC-coupled (it sags).
                const double lp = lf + pOff, lo = std::max (0.0, 6.714245 - lp), du = .5 - .031 * std::max (0.0, 1 - 2 * lo) - .05 * lo - .012 * lo * lo, lk = std::min (.6, .25 + .45 * lo);
                const double te = std::clamp ((lp - 6.409391) / .304855, 0.0, 1.0), er = 400 * std::pow (.0375, te);
                double s = pp < du ? 1 : -1; s += blep (pp, dt); double p2 = pp + 1 - du; if (p2 >= 1) p2 -= 1; s -= blep (p2, dt);
                if (s > sqL) sqL = s; else sqL += (s - sqL) * std::min (1.0, TP * er * dt);
                s = sqL + (1 - .5 * te) * lk * (2 * pp - 1 - blep (pp, dt));
                const double y = sqA * (sqy + s - sqx); sqx = s; sqy = y; x = y * .9;
            }
            const double h = hpA * (hpy + x - hpx); hpx = x; hpy = h; x = h;
            meg *= acc ? megA : megN;
            if (vs == 1) { veg += (1.05 - veg) * attC; if (veg >= 1) { veg = 1; vs = 2; } }
            else if (vs == 2) veg *= vegD;
            else if (vs == 3) { veg -= relS; if (veg <= 0) { veg = 0; vs = 0; } }
            gS += ((gate ? 1.0 : 0.0) - gS) * gC;
            const double ai = acc ? meg * accA : 0; if (ai > ac) ac += (ai - ac) * swC; else ac -= ac * swD;
            if (++k8 >= 8) { k8 = 0; double f = std::pow (2, base + cOff + envS * (meg - envOff) + 2.3 * ac); if (f > sr * .45) f = sr * .45; if (f < 25) f = 25; coef (f); }
            const double fb4 = b4 * z4, fb3 = b3 * (z3 + fb4 * g), fb2 = b2 * (z2 + fb3 * g), fb1 = b1 * (z1 + fb2 * g);
            const double sig = S1 * fb1 + S2 * fb2 + S3 * fb3 + fb4;
            const double u = std::tanh ((x * .3 - K * fbG * (sig - fbs)) / (1 + K * fbG * gam));   // light drive: a real 303 keeps its resonance peak sharp
            double xi = u * m1 + fb2 + e1 * fb1; if (stK > 0) xi = (std::tanh (stK * (xi + stB)) - stBo) / stK; double v = (xi - z1) * al; const double y1 = v + z1; z1 = v + y1;
            xi = y1 * m2 + fb3 + e2 * fb2; if (stK > 0) xi = (std::tanh (stK * (xi + stB)) - stBo) / stK; v = (.5 * xi - z2) * al; const double y2 = v + z2; z2 = v + y2;
            xi = y2 * m3 + fb4 + e3 * fb3; if (stK > 0) xi = (std::tanh (stK * (xi + stB)) - stBo) / stK; v = (.5 * xi - z3) * al; const double y3 = v + z3; z3 = v + y3;
            v = (.5 * y3 - z4) * al; const double y4 = v + z4; z4 = v + y4;
            { const double v2 = (y4 - fbs) * fbA, lp = v2 + fbs; fbs = lp + v2; }
            // VCA: VEG plus the MEG while the gate is on (normal notes get a little punch, accents +7.8 dB that decays with the MEG)
            // accent punch amount glides (3 ms) and the whole VCA gain runs through a 2-pole declicker (0.6 ms + 0.6 ms):
            // the real VCA's response is rounded, so note starts and accents slid into never jump in one sample
            pA += ((.45 + (acc ? 3.7 * accA : 0)) - pA) * pAC;
            const double punch = gS * pA * meg;
            vc1 += (veg + punch - vc1) * vcC; vc2 += (vc1 - vc2) * vcC;
            double y = y4 * mk * (vc2 + lkA) * .55 / 1.55 * 4.2;
            { const double h = vhA * (vhy + y - vhx); vhx = y; vhy = h; y = h; }
            if (AV > 0)
            {
                const double g = gS, hp = thH * (th1 + g - th0); th0 = g; th1 = hp; th2 += (hp - th2) * thL; th3 += (th2 - th3) * thL;
                const double n = rnd() * 2 - 1; hs1 += (n - hs1) * hsL; ahPh += ahI; if (ahPh > TP) ahPh -= TP;
                const double ve = vc2 < 1.2 ? vc2 : 1.2;
                y += th3 * thA + (hs1 * hsA + (std::sin (ahPh) + .3 * std::sin (3 * ahPh)) * ahA) * ve;
            }
            if (AN > 0) y += ((std::tanh (.56 * y + vb) - vbo) / .56 - y) * AN;   // VCA warmth with headroom: a real 303 passes accents (+6..+10 dB) without squashing them
            if (dW > 0)
            {
                double s;
                if (dty == 0)
                {   // asymmetric overdrive: op-amp with 2+1 x 1N914 in the feedback loop, 720 Hz high-pass in the gain leg (lows pass clean); Newton solve
                    const double hp = y - dvc; dvc += hp * cHP; const double ii = hp / 4700; double v = dvd;
                    for (int k = 0; k < 4; ++k) { const double e1 = std::exp (v * iV2), e2 = std::exp (-v * iV1), g = v * iRf + IS * (e1 - 1) - IS * (e2 - 1) - ii, gp = iRf + IS * iV2 * e1 + IS * iV1 * e2; double st = g / gp; if (st > .1) st = .1; else if (st < -.1) st = -.1; v -= st; }
                    dvd = v; s = y + v;
                }
                else if (dty == 2)
                {   // distortion: op-amp gain (rails 4.5 V) into 1 kOhm and a 1N914 pair to ground
                    const double va = 4.5 * std::tanh (y * gD / 4.5); double v = dvd;
                    for (int k = 0; k < 4; ++k) { const double e = std::exp (v * iV1), ei = 1 / e, hh = (va - v) * .001 - IS * (e - ei), hp = -.001 - IS * iV1 * (e + ei); double st = hh / hp; if (st > .1) st = .1; else if (st < -.1) st = -.1; v -= st; }
                    dvd = v; s = v;
                }
                else if (dty == 1)
                {   // 12AX7 common-cathode stage (Koren model), grid conduction above 0 V
                    double vg = y * gT + TU.vgq; if (vg > 0) vg = .03 * vg + .06 * std::tanh (vg / .06);
                    double t = (vg + 12) / 13 * (TU.N - 1); if (t < 0) t = 0; else if (t > TU.N - 1.001) t = TU.N - 1.001; const int ti = (int) t; const double tf = t - ti;
                    const double vp = TU.tab[(size_t) ti] + (TU.tab[(size_t) ti + 1] - TU.tab[(size_t) ti]) * tf; s = -(vp - TU.vpq) / TU.A0;
                }
                else if (dty == 3)
                {   // germanium-style fuzz: starved bias (asymmetric), gates on decays
                    const double ay = std::abs (y); denv += (ay - denv) * (ay > denv ? deA : deR); s = dsh (3, dg * y + .7) - dsh (3, .7); const double gt = std::min (1.0, denv * 40); s *= gt * gt * (3 - 2 * gt);
                }
                else
                {   // Buchla 259: five parallel folding cells plus the direct path (Esqueda et al., DAFx 2017)
                    const double v = y * gF, a = std::abs (v), sg = v < 0 ? -1 : 1; double o = 5 * v;
                    if (a > .6) o -= 12 * (.8333 * v - .5 * sg); if (a > 1.8) o += 17.647 * (.5743 * v - 1.0338 * sg); if (a > 2.994) o -= 27.777 * (.3768 * v - 1.1281 * sg);
                    if (a > 4.08) o += 36.363 * (.2673 * v - 1.0907 * sg); if (a > 5.46) o -= 21.428 * (.2829 * v - 1.5446 * sg);
                    s = o * .05;
                }
                s *= dCo; y += (s - y) * dW;
            }
            hb[hbi] = y; hbi = (hbi + 1) & 15;
        }
        double y = 0; for (int k = 0; k < 11; ++k) y += H[k] * hb[(hbi - 1 - k) & 15];
        const double dc = dcA * (dcy + y - dcx); dcx = y; dcy = dc; y = dc;
        tlp += (y - tlp) * tA; y += (tlp - y) * dW;
        if (eqAct)
        {
            for (int b = 0; b < 7; ++b) { const int k = b * 5, z = b * 2; const double o = eqc[k] * y + eqz[z]; eqz[z] = eqc[k + 1] * y - eqc[k + 3] * o + eqz[z + 1]; eqz[z + 1] = eqc[k + 2] * y - eqc[k + 4] * o; y = o; }
            eqI[0] += (y - eqI[0]) * eqFA; const double ph = eqI[0] * .5, v = y + .006 * y * y - .26 * ph * ph * ph, hv = eqDC * (eqI[2] + v - eqI[1]); eqI[1] = v; eqI[2] = hv; y = hv;
        }
        if (cpAct)
        {
            double xs = cpTy == 0 ? y : cpFb; if (p.cpsc > .5) { const double o = cpc[0] * xs + cpz[0]; cpz[0] = cpc[1] * xs - cpc[3] * o + cpz[1]; cpz[1] = cpc[2] * xs - cpc[4] * o; xs = o; }
            double L; if (cpTy == 2) L = 20 * std::log10 (std::abs (xs) + 1e-9); else { cpMs += (xs * xs - cpMs) * cpRm; L = 10 * std::log10 (cpMs + 1e-12) + 3.0103; }
            const double ov = L - cpT, sl = cpTy == 0 ? 1 - 1 / cpR : cpR - 1; double G = 0; if (2 * ov > cpW) G = ov * sl; else if (2 * ov > -cpW) { const double t = ov + cpW / 2; G = sl * t * t / (2 * cpW); } if (G > 40) G = 40;
            if (cpTy == 1)
            {
                if (G > cpF) cpF += (G - cpF) * cpA; else cpF += (G - cpF) * (1 - std::exp (-1 / (.037 * sr)));
                if (G > cpSl) cpSl += (G - cpSl) * cpA; else cpSl += (G - cpSl) * (1 - std::exp (-1 / ((.11 + .98 * cpM) * sr)));
                cpGR = .6 * cpF + .4 * cpSl; cpM += ((cpGR > 1 ? 1 : 0) - cpM) * (cpGR > 1 ? 1 / (2 * sr) : 1 / (10 * sr));
            }
            else if (cpTy == 0)
            {
                if (G > cpGR) { const double ta = std::max (.0005, 438 * std::pow (std::max (1.0, ov), -1.465) * .001 - .002) * cpAm; cpGR += (G - cpGR) * (1 - std::exp (-1 / (ta * sr))); }
                else if (cpRl == 3) cpGR = std::max (G, cpGR - 125 / sr); else cpGR += (G - cpGR) * cpRc;
            }
            else cpGR += (G - cpGR) * (G > cpGR ? cpA : cpRc);
            cpS += (cpGR - cpS) / sr;
            const double g = std::pow (10, -cpGR / 20); double w = y * g;
            if (cpTy == 2) w += (.018 * (1 - g) + .004) * w * w; else if (cpTy == 1) w += .01 * w * w; else w -= .008 * w * w * w;
            cpFb = w;
            if (cpTy > 0) { const double hv = cpH * (w - cpO[0]) - cpHk * cpO[1]; cpO[0] = w; cpO[1] = hv; w = hv; if (cpLb != 0) { const double lv = cpLb * (w + cpO[2]) - cpLa * cpO[3]; cpO[2] = w; cpO[3] = lv; w = lv; } }
            y += (w * cpMk - y) * cpMx;
        }
        dts += (dT - dts) * .0004; double dtL = dts, dtR = dts;
        if (dlt == 2 || dlt == 3)
        {
            dmPh += dmI; if (dmPh > TP) dmPh -= TP;
            const double mo = dlt == 2 ? .0035 * std::sin (dmPh) + .0007 * (std::sin (dmPh * 7.3) + .6 * std::sin (dmPh * 11.9 + 1.3) + .45 * std::sin (dmPh * 17.1 + .4)) : .0018 * std::sin (dmPh);
            dtL = dts * (1 + mo); dtR = dts * (1 + mo * .85) + (dlt == 2 ? sr * .0007 : 0);
        }
        double rp = dw - dtL; if (rp < 0) rp += dN; const int ri = (int) rp; const double fr = rp - ri; const int r2 = (ri + 1) % dN;
        double rq = dw - dtR; if (rq < 0) rq += dN; const int qi = (int) rq; const double fq = rq - qi; const int q2 = (qi + 1) % dN;
        const double rl = dL[(size_t) ri] + (dL[(size_t) r2] - dL[(size_t) ri]) * fr, rr = dR[(size_t) qi] + (dR[(size_t) q2] - dR[(size_t) qi]) * fq;
        double wLd, wRd, eLx = rl, eRx = rr;
        if (dlt == 0) { flL += (rl - flL) * dlA; flR += (rr - flR) * dlA; wLd = y + flR * fb; wRd = flL * fb; }
        else if (dlt == 1) { wLd = y + rl * fb; wRd = y + rr * fb; }
        else
        {
            flL += (rl - flL) * dlA2; flR += (rr - flR) * dlA2; f2L += (flL - f2L) * dlA2; f2R += (flR - f2R) * dlA2;
            double pL = f2L, pR = f2R;
            if (dlt == 3) { exL += (std::abs (pL) - exL) * cmA; exR += (std::abs (pR) - exR) * cmA; pL *= exL * 10; pR *= exR * 10; }   // 1:2 expander
            else
            {   // playback head bump
                const double bl = hbB0 * pL + hbL1; hbL1 = hbB1 * pL - hbB1 * bl + hbL2; hbL2 = hbB2 * pL - hbA2 * bl;
                const double br = hbB0 * pR + hbR1; hbR1 = hbB1 * pR - hbB1 * br + hbR2; hbR2 = hbB2 * pR - hbA2 * br; pL = bl; pR = br;
            }
            const double hl = dhA * (dhyL + pL - dhxL); dhxL = pL; dhyL = hl; const double hr = dhA * (dhyR + pR - dhxR); dhxR = pR; dhyR = hr;
            const double fg = dlt == 4 ? std::min (.97, fb * 1.12 + .05) : fb, sl = std::tanh (hl * dSat) / dSat, sx = std::tanh (hr * dSat) / dSat; eLx = sl; eRx = sx;
            if (dlt == 4) { wLd = y + sx * fg; wRd = sl * fg; }
            else { wLd = y + sl * fg; wRd = y + sx * fg; }
            if (dlt == 3)
            {   // 2:1 compressor -> bucket brigade sampled at its clock, with chip noise
                cmL += (std::abs (wLd) - cmL) * cmA; cmR += (std::abs (wRd) - cmR) * cmA; const double cl = wLd * std::sqrt (.1 / std::max (1e-4, cmL)), cr = wRd * std::sqrt (.1 / std::max (1e-4, cmR));
                aa[0] += (cl - aa[0]) * dlA2; aa[1] += (aa[0] - aa[1]) * dlA2; aa[2] += (aa[1] - aa[2]) * dlA2; aa[3] += (aa[2] - aa[3]) * dlA2;   // 4-pole anti-alias filter
                aa[4] += (cr - aa[4]) * dlA2; aa[5] += (aa[4] - aa[5]) * dlA2; aa[6] += (aa[5] - aa[6]) * dlA2; aa[7] += (aa[6] - aa[7]) * dlA2;
                const double nz = (rnd() * 2 - 1) * .0012; bbPh += bbCk; if (bbPh >= 1) { bbPh -= 1; bhL = aa[3] + nz; bhR = aa[7] + nz; } wLd = bhL; wRd = bhR;
            }
        }
        dL[(size_t) dw] = fz (wLd); dR[(size_t) dw] = fz (wRd); dw = (dw + 1) % dN;
        double l = y + dm * eLx, r = y + dm * eRx;
        if (mxT)
        {
            mlfo += mxI; if (mlfo >= 1) mlfo -= 1;
            const double sL = 1 - std::abs (2 * mlfo - 1), m2 = mlfo + .25, sR = 1 - std::abs (2 * (m2 >= 1 ? m2 - 1 : m2) - 1);   // triangle LFO
            if (mxT == 1)
            {
                const double tL = std::tan (M_PI * std::min (sr * .45, 90 * std::pow (mxSpan, sL)) / sr), aL = (tL - 1) / (tL + 1);
                const double tR = std::tan (M_PI * std::min (sr * .45, 90 * std::pow (mxSpan, sR)) / sr), aR = (tR - 1) / (tR + 1);
                double xl = l + pfL * mxPF, xr = r + pfR * mxPF;
                for (int k = 0; k < 4; ++k) { double yv = aL * xl + psL[k]; psL[k] = xl - aL * yv; xl = yv; yv = aR * xr + psR[k]; psR[k] = xr - aR * yv; xr = yv; }
                pfL = std::tanh (xl); pfR = std::tanh (xr);
                l = (l * (1 - mxM * .5) + xl * mxM * .5) * (1 + mxM * .25); r = (r * (1 - mxM * .5) + xr * mxM * .5) * (1 + mxM * .25);
            }
            else
            {
                // flanger: 0.25..5.75 ms sweep; chorus (fxt 3): bucket-brigade style 5..14 ms, voices in anti-phase, 7 kHz BBD bandwidth
                const bool ch = mxT == 3;
                const double dLs = (ch ? 1.66 + mxD * 3.69 * sL : .25 + mxD * 5.5 * sL) * .001 * sr, dRs = (ch ? 1.66 + mxD * 3.69 * (1 - sL) : .25 + mxD * 5.5 * sR) * .001 * sr;
                double pL = fgw - dLs; if (pL < 0) pL += 4096; double pR = fgw - dRs; if (pR < 0) pR += 4096;
                const int iL = (int) pL, iR = (int) pR; const double fL = pL - iL, fR = pR - iR;
                double yl = fgL[iL] + (fgL[(iL + 1) & 4095] - fgL[iL]) * fL, yr = fgR[iR] + (fgR[(iR + 1) & 4095] - fgR[iR]) * fR;
                if (ch) { chL += (yl - chL) * chA; chR += (yr - chR) * chA; yl = chL; yr = chR; }
                const double ff = ch ? mxFF * .3 : mxFF;
                fgL[fgw] = fz (std::tanh (l + yl * ff)); fgR[fgw] = fz (std::tanh (r + yr * ff)); fgw = (fgw + 1) & 4095;
                l = l * (1 - mxM * .5) + yl * mxM * .5; r = r * (1 - mxM * .5) + yr * mxM * .5;
            }
        }
        if (rvM > .0005) { if (rv.idle) { rv.clear(); rv.idle = false; } rv.proc (l, r); const double dg = std::min (1.0, 2 - 2 * rvM), wg = std::min (1.0, 2 * rvM); l = l * dg + rv.oL * wg; r = r * dg + rv.oR * wg; }
        else rv.idle = true;
        if (scEx)
        {
            // external kick: peak detector, then the Attack/Release knobs shape the duck. -30 dBFS starts it, -6 dBFS is full depth
            const double x = std::abs ((double) scIn[i]); scDet = x > scDet ? x : scDet * scDetR;
            const double tgt = std::clamp ((20 * std::log10 (scDet + 1e-9) + 30) / 24, 0.0, 1.0);
            sc += (tgt - sc) * (tgt > sc ? scAC : scRC); scA = false;
        }
        else if (scA) { sc += (1 - sc) * scAC; if (sc > .985) scA = false; } else sc -= sc * scRC;
        scG += (((scOn || scEx) ? 1 - scAmt * sc : 1.0) - scG) * scGC;           // one more pole: the duck never starts with a corner
        if (scOn || scEx || scG < .99999) { l *= scG; r *= scG; }
        if (loW > 0) { lph += lrate; if (lph >= 1) { lph -= 1; lhL = jsround (l * q) / q; lhR = jsround (r * q) / q; } l += (lhL - l) * loW; r += (lhR - r) * loW; }
        if (tW > 0) { l += (std::tanh (l * td) * tn - l) * tW; r += (std::tanh (r * td) * tn - r) * tW; }
        wL[ww] = fz (l); wR[ww] = fz (r); wph += wI; if (wph > TP) wph -= TP; fph += fI; if (fph > TP) fph -= TP;
        if (rnd() < .0004) dtg = rnd() * 2 - 1; drift += (dtg - drift) * .00006;
        const double dl = sr * (.0075 + wo * (.0032 * std::sin (wph) + .00035 * std::sin (fph) + .0015 * drift)); double wp = ww - dl; if (wp < 0) wp += 8192;
        const int wi = (int) wp; const double wf = wp - wi; const int w2 = (wi + 1) & 8191;
        l = wL[wi] + (wL[w2] - wL[wi]) * wf; r = wR[wi] + (wR[w2] - wR[wi]) * wf; ww = (ww + 1) & 8191;
        a1L += (l - a1L) * agA; a2L += (a1L - a2L) * agA; a1R += (r - a1R) * agA; a2R += (a1R - a2R) * agA; l = a2L; r = a2R;
        if (hs > 0) { l += (rnd() * 2 - 1) * hs; r += (rnd() * 2 - 1) * hs; }
        if (cr > 0)
        {
            vRot += crRI; if (vRot > TP) vRot -= TP; const double dens = 1 + .6 * std::sin (vRot);
            bool trig = false;
            if (clN > 0) { if (--clT <= 0) { trig = true; clN--; clT = (int) std::floor (sr * (.002 + .018 * rnd())); } }
            else if (rnd() < cr * (.00012 + .0007 * cr) * dens) { trig = true; if (rnd() < .4) { clN = 1 + (int) std::floor (rnd() * 4); clT = (int) std::floor (sr * (.002 + .018 * rnd())); } }
            if (trig) { const double u = rnd(); ckA = cr * (.03 + .3 * u * u * u) * (rnd() < .5 ? -1 : 1); ckN = 3 + (int) std::floor (rnd() * 16); ckD = .6 + .25 * rnd(); ckP = rnd(); ckF = 2 * std::sin (M_PI * std::min (sr * .2, 1500 + 4500 * rnd()) / sr); }
            if (rnd() < cr * cr * .00003 * dens) { vpA = cr * (.15 + .25 * rnd()) * (rnd() < .5 ? -1 : 1); vpN = 24 + (int) std::floor (rnd() * 48); }
            double ce = 0; if (ckN > 0) { ce = ckA * (rnd() * 2 - 1); ckA *= ckD; ckN--; }
            cvL += ckF * cvB; const double chp = ce - cvL - 1.4 * cvB; cvB += ckF * chp; const double cb = cvB * .85 + ce * .2;
            double pe = 0; if (vpN > 0) { pe = vpA * (.6 + .4 * (rnd() * 2 - 1)); vpA *= .93; vpN--; }
            pLp += (pe - pLp) * crPK; pHp += (pLp - pHp) * crHK; const double po = pLp - pHp;
            const double gL = 1 - .5 * ckP, gR = .5 + .5 * ckP; l += cb * gL + po; r += cb * gR + po * .85;
        }
        if (AN > 0)
        {
            humPh += humI; if (humPh > TP) humPh -= TP;
            // mains hum and circuit hiss, fitted to a real TB-303's idle output (1996 sampling-CD recording): an almost pure 50 Hz line with faint odd harmonics
            // (-78 dB re note peak at Analog 0.6), a brown (-6 dB/octave) noise floor below 1 kHz and a flat hiss floor above 3 kHz (-126 dB/Hz re note peak); no oscillator bleed
            const double wn = rnd() * 2 - 1; pk0 = .999 * pk0 + wn;
            const double hm = (std::sin (humPh) + .08 * std::sin (3 * humPh) + .05 * std::sin (5 * humPh)) * .000131 * AN + (pk0 * .00002 + wn * .00009) * AN;
            const double m = (l + r) * .5; trLo += (m - trLo) * trA; const double ls = (std::tanh (trLo * 1.25) / 1.25 - trLo) * AN; l += ls + hm; r += ls + hm;
            oLP += (l - oLP) * oA; oLP2 += (r - oLP2) * oA; l = oLP; r = oLP2;
        }
        OL[i] = (float) outClip (l * vol * .5); OR[i] = (float) outClip (r * vol * .5);   // clean up to 0.7, soft above: accent peaks keep their punch
    }
}

// ---------------- Verb (line-by-line port of the browser class Verb) ----------------
static const double VTY[8][13] = {   // baseMs diff dampHz T60min T60max modHz modMs er level | bassRatio trebleRatio ITDGms ERspanMs
    { 16, .8, 9500, .4, 7, .9, .35, 0, 1.6, .8, .75, 0, 0 },          // Plate
    { 9, .55, 4500, .5, 5, .7, .12, 0, 1.5, .7, .45, 0, 0 },          // Spring
    { 7, .62, 7500, .15, 2.5, .6, .15, .6, 1.6, 1, .6, 3, 22 },       // Room
    { 13, .72, 8000, .3, 4.5, .5, .25, .45, 1.6, 1.15, .65, 7, 35 },  // Chamber
    { 27, .7, 6500, .8, 12, .4, .5, .35, 1.6, 1.45, .55, 16, 70 },    // Hall
    { 24, .66, 5200, .6, 9, .23, 1.1, .4, 1.7, 1.55, .7, 28, 90 },    // Warehouse
    { 10, .8, 8500, 2.5, 2.5, .7, .2, .3, 1.4, 1, .8, 4, 30 },        // Nonlin
    { 42, .78, 4800, 2, 30, .25, 1.4, 0, 1.4, 1.1, .5, 0, 0 } };      // Cosmos
static const double VR[8] = { 1, 1.149, 1.271, 1.403, 1.547, 1.683, 1.861, 2.087 }, VAP[4] = { 1.21, 1.73, 2.69, 3.97 },
    VEJ[24] = { .21, -.13, .27, -.29, .06, .18, -.22, .11, -.05, .25, -.17, .03, -.24, .14, -.08, .29, -.19, .09, .23, -.11, .02, -.27, .16, -.03 },
    VES[24] = { 1, -1, 1, 1, -1, 1, -1, -1, 1, -1, 1, -1, -1, 1, 1, -1, 1, -1, -1, 1, -1, 1, 1, -1 };

void Verb::prepare (double sampleRate)
{
    sr = sampleRate;
    N = (int) std::ceil (sr * .17) + 8; for (auto& b : ln) b.assign ((size_t) N, 0.f);
    PN = (int) std::ceil (sr * .42) + 8; pb.assign ((size_t) PN, 0.f);
    AN = (int) std::ceil (sr * .016) + 4; for (auto& b : ab) b.assign ((size_t) AN, 0.f);
    SN = (int) std::ceil (sr * .07) + 8; for (auto& b : sb) b.assign ((size_t) SN, 0.f);
    sK = std::max (1, std::min (32, (int) std::floor (sr / (2 * 4300) + .5))); sp = 0; for (int j = 0; j < 3; ++j) snz[j] = snt[j] = 0;
    lw = pw = aw = sw = 0; pc = -1; for (int i = 0; i < 8; ++i) { lc[i] = -1; mp[i] = i * .79; nz[i] = nt[i] = 0; }
    for (int k = 0; k < 4; ++k) ac[k] = -1; scur[0] = scur[1] = scur[2] = -1; seed = 7777; idle = true; clear();
}

void Verb::clear()
{
    for (auto& b : ln) std::fill (b.begin(), b.end(), 0.f);
    std::fill (pb.begin(), pb.end(), 0.f);
    for (auto& b : ab) std::fill (b.begin(), b.end(), 0.f);
    for (auto& b : sb) std::fill (b.begin(), b.end(), 0.f);
    for (int i = 0; i < 8; ++i) { lp[i] = lo[i] = hi[i] = hx[i] = hy[i] = F[i] = 0; }
    eLp = eRp = 0; for (auto& x : sap) x = 0; for (int j = 0; j < 3; ++j) slp[j] = shx[j] = shy[j] = 0;
    i1 = i2 = de = ef = es = gh = gg = 0;
}

void Verb::prep (const Params& P)
{
    const double TP = 6.283185307179586;
    t = std::min (7, std::max (0, (int) P.rvt)); const int c = std::min (2, std::max (0, (int) P.rvc)); const double* Y = VTY[t];
    const double sz = .5 + P.rvsz, T60 = t == 6 ? 2.5 : Y[3] * std::pow (Y[4] / Y[3], P.rvd), base = Y[0] * sz * .001 * sr;
    const double cf = c == 0 ? .55 : c == 1 ? .8 : 1, TL = T60 * Y[9], TH = T60 * Y[10] * (c == 0 ? .7 : c == 1 ? .85 : 1);
    for (int i = 0; i < 8; ++i) { Lt[i] = std::min ((double) N - 40, base * VR[i]); g[i] = std::pow (10, -3 * Lt[i] / (T60 * sr)); gL[i] = std::pow (10, -3 * Lt[i] / (TL * sr)); gH[i] = std::pow (10, -3 * Lt[i] / (TH * sr)); }
    cLo = 1 - std::exp (-TP * 400 / sr); cHi = 1 - std::exp (-TP * std::min (sr * .4, Y[2] * cf * .45) / sr); dA = 1 - std::exp (-TP * std::min (sr * .45, Y[2] * cf * 1.8) / sr); hA = std::exp (-TP * 18 / sr);
    ib = 1 - std::exp (-TP * std::min (sr * .45, c == 0 ? 6500.0 : c == 1 ? 12000.0 : 19000.0) / sr); dif = Y[1];
    const double af = (.5 + Y[0] / 30) * sz * .001 * sr; for (int k = 0; k < 4; ++k) at[k] = std::min ((double) AN - 4, VAP[k] * af);
    mI = TP * Y[5] / sr; mD = Y[6] * .001 * sr * P.rvmod * 2; nzA = t == 5 ? 1.5 : c == 0 ? 1 : c == 1 ? .55 : 0; sat = t == 5; q = c == 0 ? 16384 : c == 1 ? 32768 : 0;
    er = Y[7]; pre = .2 * P.rvpre * sr;
    if (er > 0)
    {
        const double t0 = Y[11] * sz, sp = Y[12] * sz; double e2 = 0;
        for (int k = 0; k < 24; ++k) { const double n = (k >> 1) + 1 + VEJ[k], tm = t0 + sp * std::cbrt (std::max (0.0, n - 1) / 12); erT[k] = std::max (1.0, tm * .001 * sr); erG[k] = VES[k] * (t0 + 1) / (tm + 1); e2 += erG[k] * erG[k]; }
        const double nm = 1.1 / std::sqrt (e2); for (int k = 0; k < 24; ++k) erG[k] *= nm;
    }
    eA2 = 1 - std::exp (-TP * std::min (sr * .45, Y[2] * cf * .8) / sr);
    st[0] = .0291 * sz * sr; st[1] = .0357 * sz * sr; st[2] = .0431 * sz * sr; const double sT = Y[3] * std::pow (Y[4] / Y[3], P.rvd); for (int j = 0; j < 3; ++j) gS[j] = std::pow (10, -3 * st[j] / (sT * sr));
    sA = 1 - std::exp (-TP * 4300 * cf / sr); sH = std::exp (-TP * 140 / sr);
    hold = (.06 + .54 * P.rvd) * sr; gA = 1 - std::exp (-1 / (.001 * sr)); gR = 1 - std::exp (-1 / (.02 * sr)); eA = 1 - std::exp (-1 / (.002 * sr)); eS = 1 - std::exp (-1 / (.05 * sr));
    dk = P.rvdk; dkA = 1 - std::exp (-1 / (.003 * sr)); dkR = 1 - std::exp (-1 / (.18 * sr));
    const double k = 1.4142135623730951, ghh = std::tan (M_PI * std::min (sr * .45, 20 * std::pow (80, P.rvhp)) / sr), gl = std::tan (M_PI * std::min (sr * .45, 1000 * std::pow (18, P.rvlp)) / sr);
    h1 = 1 / (1 + ghh * (ghh + k)); h2 = ghh * h1; h3 = ghh * h2; l1 = 1 / (1 + gl * (gl + k)); l2 = gl * l1; l3 = gl * l2; lv = Y[8];
}

void Verb::proc (double l, double r)
{
    const double TP = 6.283185307179586, x = (l + r) * .5, ax = std::abs (x);
    de += (ax - de) * (ax > de ? dkA : dkR);
    pb[(size_t) pw] = fz (x); if (pc < 0) pc = pre; pc += (pre - pc) * .0005;
    double rp = pw - pc; if (rp < 0) rp += PN; if (rp >= PN) rp -= PN; const int i0 = (int) rp; const double pf = rp - i0; int ia = i0 + 1; if (ia >= PN) ia = 0;
    double d = pb[(size_t) i0] + (pb[(size_t) ia] - pb[(size_t) i0]) * pf;
    pw = pw + 1; if (pw >= PN) pw = 0;
    i1 += (d - i1) * ib; i2 += (i1 - i2) * ib; d = i2; const double dIn = d;
    double eL = 0, eR = 0;
    if (er > 0)
    {
        for (int k = 0; k < 24; ++k) { double p = rp - erT[k]; if (p < 0) p += PN; if (p >= PN) p -= PN; const double v = pb[(size_t) (int) p] * erG[k]; if (k & 1) eR += v; else eL += v; }
        eLp += (eL - eLp) * eA2; eRp += (eR - eRp) * eA2; eL = eLp * er; eR = eRp * er; d += (eL + eR) * .35;
    }
    double dA2 = 0;
    for (int k = 0; k < 4; ++k)
    {
        if (k == 2) dA2 = d;
        if (ac[k] < 0) ac[k] = at[k]; ac[k] += (at[k] - ac[k]) * .0005; auto& b = ab[k];
        double p = aw - ac[k]; if (p < 0) p += AN; if (p >= AN) p -= AN; const int j0 = (int) p; const double jf = p - j0; int j1 = j0 + 1; if (j1 >= AN) j1 = 0;
        const double v = b[(size_t) j0] + (b[(size_t) j1] - b[(size_t) j0]) * jf; const double y = v - dif * d; b[(size_t) aw] = fz (d + dif * y); d = y;
    }
    aw = aw + 1; if (aw >= AN) aw = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (lc[i] < 0) lc[i] = Lt[i]; lc[i] += (Lt[i] - lc[i]) * .0005;
        mp[i] += mI * (1 + .13 * i); if (mp[i] > TP) mp[i] -= TP; double off = std::sin (mp[i]);
        if (nzA > 0) { if (rnd() < .0008) nt[i] = rnd() * 2 - 1; nz[i] += (nt[i] - nz[i]) * .0007; off = off * (1 - .4 * std::min (1.0, nzA)) + nzA * nz[i]; }
        double p = lw - (lc[i] + mD * off); if (p < 0) p += N; if (p >= N) p -= N; const int j0 = (int) p; const double jf = p - j0; int j1 = j0 + 1; if (j1 >= N) j1 = 0;
        const auto& b = ln[i]; double v = b[(size_t) j0] + (b[(size_t) j1] - b[(size_t) j0]) * jf;
        lp[i] += (v - lp[i]) * dA; v = lp[i]; lo[i] += (v - lo[i]) * cLo; hi[i] += (v - hi[i]) * cHi; v = gL[i] * lo[i] + g[i] * (hi[i] - lo[i]) + gH[i] * (v - hi[i]);
        const double h = hA * (hy[i] + v - hx[i]); hx[i] = v; hy[i] = h; s[i] = h;
    }
    const double a0 = s[0] + s[1], a1 = s[0] - s[1], a2 = s[2] + s[3], a3 = s[2] - s[3], a4 = s[4] + s[5], a5 = s[4] - s[5], a6 = s[6] + s[7], a7 = s[6] - s[7];
    const double b0 = a0 + a2, b1 = a1 + a3, b2 = a0 - a2, b3 = a1 - a3, b4 = a4 + a6, b5 = a5 + a7, b6 = a4 - a6, b7 = a5 - a7, h8 = .35355339059327373;
    M[0] = (b0 + b4) * h8; M[1] = (b1 + b5) * h8; M[2] = (b2 + b6) * h8; M[3] = (b3 + b7) * h8; M[4] = (b0 - b4) * h8; M[5] = (b1 - b5) * h8; M[6] = (b2 - b6) * h8; M[7] = (b3 - b7) * h8;
    const double inj = d * .5;
    for (int i = 0; i < 8; ++i) { double w = M[i] + ((i & 1) ? -inj : inj); if (sat) w = std::tanh (w * 1.3) / 1.3; if (q > 0) w = std::floor (w * q + .5) / q; ln[i][(size_t) lw] = fz (w); }
    lw = lw + 1; if (lw >= N) lw = 0;
    double outL = (s[0] - s[2] + s[4] - s[6]) * .42 + (s[1] + s[7]) * .14, outR = (s[1] - s[3] + s[5] - s[7]) * .42 + (s[2] + s[4]) * .14;
    if (t == 1)
    {
        double sp0 = 0, sp1 = 0, sp2 = 0;
        for (int j = 0; j < 3; ++j)
        {
            if (scur[j] < 0) scur[j] = st[j]; scur[j] += (st[j] - scur[j]) * .0005; auto& b = sb[j];
            if (rnd() < .002) snt[j] = rnd() * 2 - 1; snz[j] += (snt[j] - snz[j]) * .0008; double p = sw - (scur[j] + mD * .8 * snz[j]); if (p < 0) p += SN; if (p >= SN) p -= SN; const int j0 = (int) p; const double jf = p - j0; int j1 = j0 + 1; if (j1 >= SN) j1 = 0;
            double v = b[(size_t) j0] + (b[(size_t) j1] - b[(size_t) j0]) * jf;
            const double ak = j == 2 ? .55 : .6; for (int k = 0; k < 32; ++k) { const int ix = ((j * 32 + k) * sK + sp) * 2; const double y = ak * v + sap[ix] - ak * sap[ix + 1]; sap[ix] = v; sap[ix + 1] = y; v = y; }   // stretched allpass (K = fs / 2 x 4.3 kHz)
            slp[j] += (v - slp[j]) * sA; v = slp[j]; const double h = sH * (shy[j] + v - shx[j]); shx[j] = v; shy[j] = h;
            b[(size_t) sw] = fz (dIn * .6 + h * gS[j]); if (j == 0) sp0 = h; else if (j == 1) sp1 = h; else sp2 = h;
        }
        sw = sw + 1; if (sw >= SN) sw = 0; sp = sp + 1; if (sp >= sK) sp = 0; outL = (sp0 + .5 * sp2) * 1.2 + outL * .3; outR = (sp1 - .5 * sp2) * 1.2 + outR * .3;
    }
    if (er == 0) { outL += d * .32; outR += dA2 * .32; }
    outL += eL; outR += eR;
    if (t == 6)
    {
        ef += (ax - ef) * eA; es += (ax - es) * eS; if (ef > es * 1.5 + .003 && ef > .006) gh = hold; else if (gh > 0) gh--;
        const double tg = gh > 0 ? 1 : 0; gg += (tg - gg) * (tg > gg ? gA : gR); outL *= gg; outR *= gg;
    }
    {
        double v3 = outL - F[1], v1 = h1 * F[0] + h2 * v3, v2 = F[1] + h2 * F[0] + h3 * v3; F[0] = 2 * v1 - F[0]; F[1] = 2 * v2 - F[1]; outL = outL - 1.4142135623730951 * v1 - v2;
        v3 = outR - F[3]; v1 = h1 * F[2] + h2 * v3; v2 = F[3] + h2 * F[2] + h3 * v3; F[2] = 2 * v1 - F[2]; F[3] = 2 * v2 - F[3]; outR = outR - 1.4142135623730951 * v1 - v2;
        v3 = outL - F[5]; v1 = l1 * F[4] + l2 * v3; v2 = F[5] + l2 * F[4] + l3 * v3; F[4] = 2 * v1 - F[4]; F[5] = 2 * v2 - F[5]; outL = v2;
        v3 = outR - F[7]; v1 = l1 * F[6] + l2 * v3; v2 = F[7] + l2 * F[6] + l3 * v3; F[6] = 2 * v1 - F[6]; F[7] = 2 * v2 - F[7]; outR = v2;
    }
    const double du = (1 - dk * std::min (1.0, de * 3)) * lv; oL = outL * du; oR = outR * du;
}
} // namespace md
