#include "Engine.h"
#include <algorithm>

namespace md
{
static constexpr double TP = 6.283185307179586;
static inline double jsround (double x) { return std::floor (x + 0.5); }   // JS Math.round

void Engine::prepare (double sampleRate)
{
    sr = sampleRate; fs = sr * 2;
    dN = (int) std::ceil (sr * 6.2); dL.assign ((size_t) dN, 0.f); dR.assign ((size_t) dN, 0.f); dw = 0; dts = -1;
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

double Engine::pitch (int d, int o) const
{
    const int L = std::max (1, M.nscale);
    const int oo = (int) std::floor ((double) d / L), i = d - oo * L;
    const double c = M.scale[(size_t) i] + 1200.0 * (oo + o + M.oct) + P.tune * 100 + keyCents;
    return std::log2 (440.0) + ((M.tonic - 69) * 100 + c) / 1200;
}

void Engine::trig (double t, bool a)
{
    const double an = P.analog;
    nDet = (rnd() - .5) * 3.2 * an; nCut = (rnd() - .5) * .12 * an; nDec = 1 + (rnd() - .5) * .12 * an;
    lf = t; lt = t; glide = false; meg = 1; acc = a; vs = 1; gate = true;
}

void Engine::doStep (int st, long kickIndex, double dur)
{
    const int len = std::max (1, M.len);
    step = ((st % len) + len) % len;
    const long gl = (long) gs.size();
    if (gs[(size_t) (((kickIndex % gl) + gl) % gl)]) scA = true;
    if (! seqGate) { gateOff(); rel = -1; uiStep.store (step); return; }
    const Step& s = M.pat[(size_t) step];
    const Step& nx = M.pat[(size_t) ((step + 1) % len)];
    if (s.m == 0) { gateOff(); rel = -1; }
    else
    {
        if (s.m == 1) { const double t = pitch (s.d, s.o); if (gate && hold) slideTo (t, s.a); else trig (t, s.a); }
        if (gate) { if (s.s || nx.m == 2) { hold = true; rel = -1; } else { hold = false; rel = std::max (1L, (long) std::floor (dur * .5)); } }
    }
    uiStep.store (step);
}

void Engine::playInternal() { playing = true; step = -1; cnt = 0; absStep = 0; }

void Engine::stop()
{
    playing = false; gateOff(); rel = -1; uiStep.store (-1);
}

void Engine::setHost (bool hostPlaying, double ppq, double hostBpm)
{
    if (! hostPlaying)
    {
        if (hostRunning) { hostRunning = false; gateOff(); rel = -1; uiStep.store (-1); }
        return;
    }
    if (playing) playing = false;                                     // the host clock wins
    hostInc = std::max (20.0, hostBpm) / 60.0 * 4.0 / sr;             // 16ths per sample
    hostBase = sr * 60.0 / std::max (20.0, hostBpm) / 4.0;            // samples per 16th
    const double pos = ppq * 4.0;
    if (! hostRunning || std::abs (pos - hostExpected) > .25)         // started, looped or relocated
    {
        nextK = (long) std::ceil (pos - 1e-6);
        if (hostRunning) { gateOff(); rel = -1; }
    }
    hostRunning = true; hostPos = pos;
}

void Engine::noteOn (int d, bool a)
{
    const double t = pitch (d, 0);
    if (nheld > 0 && gate) slideTo (t, a); else trig (t, a);
    int k = 0; for (int i = 0; i < nheld; ++i) if (held[i] != d) held[k++] = held[i];
    nheld = k; if (nheld < 16) held[nheld++] = d;
    rel = -1; hold = false;
}

void Engine::noteOff (int d)
{
    int k = 0; for (int i = 0; i < nheld; ++i) if (held[i] != d) held[k++] = held[i];
    nheld = k;
    if (nheld == 0) gateOff(); else slideTo (pitch (held[nheld - 1], 0), acc);
}

void Engine::allNotesOff() { nheld = 0; gateOff(); }

void Engine::process (float* OL, float* OR, int n)
{
    const Params& p = P;
    const double AN = p.analog;
    const double megN = std::exp (-1 / (.2 * std::pow (12.5, p.decay) * .42 * fs * nDec)), megA = std::exp (-1 / (.075 * fs));
    const double attC = 1 - std::exp (-1 / (.0018 * fs)), vegD = std::exp (-1 / (2.2 * fs)), relC = std::exp (-1 / (.0045 * fs));
    const double glC = 1 - std::exp (-1 / (.02 * std::pow (10, p.slide) * fs));
    const double chC = 1 - std::exp (-1 / ((.002 + p.reso * .03) * fs)), disC = 1 - std::exp (-1 / ((.03 + p.reso * .45) * fs));
    const double base = std::log2 (55.0) + p.cutoff * 6.8 - p.envmod * .9, envO = p.envmod * 4.6;
    const double K = 15.4 * std::pow (p.reso, 1.25), mk = 2.1 * (1 + K * .19), accA = p.accent; const bool saw = p.wave < .5;
    const double hpA = std::exp (-TP * 44 / fs), sqA = std::exp (-TP * 25 / fs), dcA = std::exp (-TP * 20 / sr);
    const double dr = p.drive; const int dty = (int) p.dtype; const double dg = 1 + 45 * dr * dr, dW = dr > .001 ? p.dwet : 0, dLv = std::pow (2, (p.dlvl - .5) * 2);
    const double dComp = (dty == 4 ? .45 : .4 / std::max (.08, std::abs (dsh (dty, .6 * dg)))) * dLv;
    const double tA = 1 - std::exp (-TP * std::min (sr * .45, 700 * std::pow (2, p.tone * 4.8)) / sr);
    const double bpm = hostRunning ? (hostBase > 0 ? sr * 60.0 / (hostBase * 4.0) : p.bpm) : p.bpm;
    const double sb = sr * 60 / bpm / 4; static const double DV[6] = { .5, 1, 2, 4, 8, 16 }, DM[3] = { 1, 1.5, 2.0 / 3.0 };
    const double dT = std::min ((double) dN - 4, DV[std::clamp ((int) p.dtime, 0, 5)] * DM[std::clamp ((int) p.dmode, 0, 2)] * sb); if (dts < 0) dts = dT;
    const double fb = p.dfb * .92, dm = p.dmix, dlA = 1 - std::exp (-TP * 3800 / sr);
    const int dlt = (int) p.dlt; const double dlA2 = 1 - std::exp (-TP * (dlt == 2 ? 3200 : dlt == 3 ? 2300 : 1800) / sr), dhA = std::exp (-TP * (dlt == 4 ? 320 : dlt == 2 ? 110 : 40) / sr), dmI = TP * (dlt == 2 ? .6 : .9) / sr;
    const double lo = p.lofi, loW = std::min (1.0, lo * 8), lrate = std::min (1.0, 44100 * std::pow (2, -lo * 2.9) / sr), q = std::pow (2, 15 - lo * 10);
    const bool scOn = p.scon > .5, scEx = p.scext > .5 && scIn != nullptr; const double scDetR = std::exp (-1 / (.06 * sr)), scAmt = p.scamt, scAC = 1 - std::exp (-1 / (.0005 * std::pow (100, p.scatk) * sr)), scRC = 1 - std::exp (-1 / (.03 * std::pow (20, p.screl) * sr));
    const int mxT = (int) p.fxt; const double mxI = .05 * std::pow (160, p.fxr) / sr, mxSpan = std::pow (2, p.fxd * 5.2), mxM = p.fxm, mxPF = p.fxf * .85, mxFF = p.fxf * .9, mxD = p.fxd;
    const double tp = p.tape, td = 1 + tp * 3.2, tn = 1 / std::pow (td, .65), tW = std::min (1.0, tp * 5), wo = p.wow, wI = TP * .55 / sr, fI = TP * 6.3 / sr;
    const double ag = p.age, agA = 1 - std::exp (-TP * std::min (sr * .45, 20000 * std::pow (2, -ag * 3.1)) / sr), hs = ag * ag * .012, cr = p.crackle, vol = p.vol * p.vol * 1.4;
    static const double H[11] = { .0118, 0, -.0587, 0, .2969, .5, .2969, 0, -.0587, 0, .0118 };
    const double drS = 1 - std::exp (-1 / (1.6 * sr)), humI = TP * 50 / sr, trA = 1 - std::exp (-TP * 120 / sr), oA = 1 - std::exp (-TP * (22000 - AN * 6500) / sr), vb = .09 * AN, vbo = std::tanh (vb);
    const double sw = p.swing * .5;

    for (int i = 0; i < n; ++i)
    {
        if (hostRunning)
        {
            const double pos = hostPos + i * hostInc;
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
            if (rnd() < .00006) drPt = (rnd() * 2 - 1) * 4.5 * AN;
            if (rnd() < .00005) drCt = (rnd() * 2 - 1) * .07 * AN;
            drP += (drPt - drP) * drS; drC += (drCt - drC) * drS;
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
                double s = pp < .5 ? 1 : -1; s += blep (pp, dt); double p2 = pp + .5; if (p2 >= 1) p2 -= 1; s -= blep (p2, dt);
                const double y = sqA * (sqy + s - sqx); sqx = s; sqy = y; x = y * .9;
            }
            const double h = hpA * (hpy + x - hpx); hpx = x; hpy = h; x = h;
            meg *= acc ? megA : megN;
            if (vs == 1) { veg += (1.05 - veg) * attC; if (veg >= 1) { veg = 1; vs = 2; } }
            else if (vs == 2) veg *= vegD;
            else if (vs == 3) { veg *= relC; if (veg < 1e-5) { veg = 0; vs = 0; } }
            const double ai = acc ? meg * accA : 0; ac += (ai - ac) * (ai > ac ? chC : disC);
            if (++k8 >= 8) { k8 = 0; double f = std::pow (2, base + cOff + envO * meg + ac * 2.8); if (f > sr * .45) f = sr * .45; if (f < 25) f = 25; coef (f); }
            const double fb4 = b4 * z4, fb3 = b3 * (z3 + fb4 * g), fb2 = b2 * (z2 + fb3 * g), fb1 = b1 * (z1 + fb2 * g);
            const double sig = S1 * fb1 + S2 * fb2 + S3 * fb3 + fb4; const double u = std::tanh ((x * 1.3 - K * sig) / (1 + K * gam));
            double xi = u * m1 + fb2 + e1 * fb1, v = (xi - z1) * al; const double y1 = v + z1; z1 = v + y1;
            xi = y1 * m2 + fb3 + e2 * fb2; v = (.5 * xi - z2) * al; const double y2 = v + z2; z2 = v + y2;
            xi = y2 * m3 + fb4 + e3 * fb3; v = (.5 * xi - z3) * al; const double y3 = v + z3; z3 = v + y3;
            v = (.5 * y3 - z4) * al; const double y4 = v + z4; z4 = v + y4;
            double y = y4 * mk * veg * (1 + (acc ? .35 * accA : 0) + ac * .85) * .55;
            if (AN > 0) y += ((std::tanh (1.4 * y + vb) - vbo) / 1.4 - y) * AN;
            if (dW > 0) { const double s = dsh (dty, dg * y) * dComp; y += (s - y) * dW; }
            hb[hbi] = y; hbi = (hbi + 1) & 15;
        }
        double y = 0; for (int k = 0; k < 11; ++k) y += H[k] * hb[(hbi - 1 - k) & 15];
        const double dc = dcA * (dcy + y - dcx); dcx = y; dcy = dc; y = dc;
        tlp += (y - tlp) * tA; y += (tlp - y) * dW;
        dts += (dT - dts) * .0004; double dtL = dts, dtR = dts;
        if (dlt == 2 || dlt == 3)
        {
            dmPh += dmI; if (dmPh > TP) dmPh -= TP;
            const double mo = dlt == 2 ? .0035 * std::sin (dmPh) + .0012 * std::sin (dmPh * 7.3) : .0018 * std::sin (dmPh);
            dtL = dts * (1 + mo); dtR = dts * (1 + mo * .85) + (dlt == 2 ? sr * .0007 : 0);
        }
        double rp = dw - dtL; if (rp < 0) rp += dN; const int ri = (int) rp; const double fr = rp - ri; const int r2 = (ri + 1) % dN;
        double rq = dw - dtR; if (rq < 0) rq += dN; const int qi = (int) rq; const double fq = rq - qi; const int q2 = (qi + 1) % dN;
        const double rl = dL[(size_t) ri] + (dL[(size_t) r2] - dL[(size_t) ri]) * fr, rr = dR[(size_t) qi] + (dR[(size_t) q2] - dR[(size_t) qi]) * fq;
        double wLd, wRd;
        if (dlt == 0) { flL += (rl - flL) * dlA; flR += (rr - flR) * dlA; wLd = y + flR * fb; wRd = flL * fb; }
        else if (dlt == 1) { wLd = y + rl * fb; wRd = y + rr * fb; }
        else
        {
            flL += (rl - flL) * dlA2; flR += (rr - flR) * dlA2; f2L += (flL - f2L) * dlA2; f2R += (flR - f2R) * dlA2;
            const double hl = dhA * (dhyL + f2L - dhxL); dhxL = f2L; dhyL = hl; const double hr = dhA * (dhyR + f2R - dhxR); dhxR = f2R; dhyR = hr;
            const double fg = dlt == 4 ? std::min (.97, fb * 1.12 + .05) : fb, sl = std::tanh (hl * 1.4) / 1.4, sx = std::tanh (hr * 1.4) / 1.4;
            if (dlt == 4) { wLd = y + sx * fg; wRd = sl * fg; }
            else { const double nz = dlt == 3 ? (rnd() * 2 - 1) * .0015 : 0; wLd = y + sl * fg + nz; wRd = y + sx * fg + nz; }
        }
        dL[(size_t) dw] = (float) wLd; dR[(size_t) dw] = (float) wRd; dw = (dw + 1) % dN;
        double l = y + dm * rl, r = y + dm * rr;
        if (mxT)
        {
            mlfo += mxI; if (mlfo >= 1) mlfo -= 1;
            const double sL = .5 - .5 * std::cos (TP * mlfo), sR = .5 - .5 * std::cos (TP * (mlfo + .25));
            if (mxT == 1)
            {
                const double tL = std::tan (M_PI * std::min (sr * .45, 120 * std::pow (mxSpan, sL)) / sr), aL = (tL - 1) / (tL + 1);
                const double tR = std::tan (M_PI * std::min (sr * .45, 120 * std::pow (mxSpan, sR)) / sr), aR = (tR - 1) / (tR + 1);
                double xl = l + pfL * mxPF, xr = r + pfR * mxPF;
                for (int k = 0; k < 6; ++k) { double yv = aL * xl + psL[k]; psL[k] = xl - aL * yv; xl = yv; yv = aR * xr + psR[k]; psR[k] = xr - aR * yv; xr = yv; }
                pfL = std::tanh (xl); pfR = std::tanh (xr);
                l = (l * (1 - mxM * .5) + xl * mxM * .5) * (1 + mxM * .25); r = (r * (1 - mxM * .5) + xr * mxM * .5) * (1 + mxM * .25);
            }
            else
            {
                const double dLs = (.25 + mxD * 5.5 * sL) * .001 * sr, dRs = (.25 + mxD * 5.5 * sR) * .001 * sr;
                double pL = fgw - dLs; if (pL < 0) pL += 2048; double pR = fgw - dRs; if (pR < 0) pR += 2048;
                const int iL = (int) pL, iR = (int) pR; const double fL = pL - iL, fR = pR - iR;
                const double yl = fgL[iL] + (fgL[(iL + 1) & 2047] - fgL[iL]) * fL, yr = fgR[iR] + (fgR[(iR + 1) & 2047] - fgR[iR]) * fR;
                fgL[fgw] = (float) std::tanh (l + yl * mxFF); fgR[fgw] = (float) std::tanh (r + yr * mxFF); fgw = (fgw + 1) & 2047;
                l = l * (1 - mxM * .5) + yl * mxM * .5; r = r * (1 - mxM * .5) + yr * mxM * .5;
            }
        }
        if (scEx)
        {
            // external kick: peak detector, then the Attack/Release knobs shape the duck. -30 dBFS starts it, -6 dBFS is full depth
            const double x = std::abs ((double) scIn[i]); scDet = x > scDet ? x : scDet * scDetR;
            const double tgt = std::clamp ((20 * std::log10 (scDet + 1e-9) + 30) / 24, 0.0, 1.0);
            sc += (tgt - sc) * (tgt > sc ? scAC : scRC); scA = false;
        }
        else if (scA) { sc += (1 - sc) * scAC; if (sc > .985) scA = false; } else sc -= sc * scRC;
        if (scOn || scEx) { const double gg = 1 - scAmt * sc; l *= gg; r *= gg; }
        if (loW > 0) { lph += lrate; if (lph >= 1) { lph -= 1; lhL = jsround (l * q) / q; lhR = jsround (r * q) / q; } l += (lhL - l) * loW; r += (lhR - r) * loW; }
        if (tW > 0) { l += (std::tanh (l * td) * tn - l) * tW; r += (std::tanh (r * td) * tn - r) * tW; }
        wL[ww] = (float) l; wR[ww] = (float) r; wph += wI; if (wph > TP) wph -= TP; fph += fI; if (fph > TP) fph -= TP;
        if (rnd() < .0004) dtg = rnd() * 2 - 1; drift += (dtg - drift) * .00006;
        const double dl = sr * (.0075 + wo * (.0032 * std::sin (wph) + .00035 * std::sin (fph) + .0015 * drift)); double wp = ww - dl; if (wp < 0) wp += 8192;
        const int wi = (int) wp; const double wf = wp - wi; const int w2 = (wi + 1) & 8191;
        l = wL[wi] + (wL[w2] - wL[wi]) * wf; r = wR[wi] + (wR[w2] - wR[wi]) * wf; ww = (ww + 1) & 8191;
        a1L += (l - a1L) * agA; a2L += (a1L - a2L) * agA; a1R += (r - a1R) * agA; a2R += (a1R - a2R) * agA; l = a2L; r = a2R;
        if (hs > 0) { l += (rnd() * 2 - 1) * hs; r += (rnd() * 2 - 1) * hs; }
        if (cr > 0)
        {
            if (rnd() < cr * cr * .0009) pop = (rnd() * .9 + .1) * cr * .6 * (rnd() < .5 ? -1 : 1);
            const double pk = pop; pop *= -.55; sn += ((rnd() * 2 - 1) - sn) * .08; const double nz = sn * cr * .012; l += pk + nz; r += pk * .8 + nz;
        }
        if (AN > 0)
        {
            humPh += humI; if (humPh > TP) humPh -= TP;
            const double hm = (std::sin (humPh) + .5 * std::sin (2 * humPh) + .25 * std::sin (3 * humPh)) * .00028 * AN + (rnd() * 2 - 1) * .00012 * AN;
            const double m = (l + r) * .5; trLo += (m - trLo) * trA; const double ls = (std::tanh (trLo * 1.25) / 1.25 - trLo) * AN; l += ls + hm; r += ls + hm;
            oLP += (l - oLP) * oA; oLP2 += (r - oLP2) * oA; l = oLP; r = oLP2;
        }
        OL[i] = (float) std::tanh (l * vol); OR[i] = (float) std::tanh (r * vol);
    }
    if (hostRunning) hostExpected = hostPos + n * hostInc;
    uiRunning.store (playing || hostRunning);
}
} // namespace md
