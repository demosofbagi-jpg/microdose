// Renders a fixed pattern with the C++ engine to raw float32 (stdout) for comparison with the JS engine.
#include "../Source/Engine.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
int main (int argc, char** argv)
{
    md::Engine e (44100);
    md::Model m; m.len = 16;
    const int D[16] = { 0,0,7,1,2,0,3,2,-1,0,4,3,2,1,-2,7 }; const bool A[16] = { 1,0,0,0,0,0,1,0,0,0,1,0,0,0,0,1 }; const bool S[16] = { 0,0,0,1,0,0,1,0,0,0,0,1,0,0,0,0 };
    for (int i = 0; i < 16; ++i) { md::Step s; if (D[i] == -1) s.m = 0; else if (D[i] == -2) s.m = 2; else { s.m = 1; s.d = D[i]; } s.a = A[i]; s.s = S[i]; m.pat[(size_t) i] = s; }
    const double sc[7] = { 0, 113.2, 384.9, 498.1, 701.9, 792.5, 996.2 }; for (int i = 0; i < 7; ++i) m.scale[(size_t) i] = sc[i]; m.nscale = 7; m.tonic = 33;
    e.setModel (m);
    // preset selected by argv[1]
    const int preset = argc > 1 ? atoi (argv[1]) : 0;
    e.P.bpm = 126;
    if (preset == 1) { e.P.analog = 0; e.P.drive = .6; e.P.dtype = 3; e.P.dmix = .4; e.P.fxt = 1; e.P.scon = 1; e.P.tape = .4; e.P.lofi = .3; e.P.crackle = .3; e.P.age = .3; e.P.wow = .4; e.P.swing = .3; e.P.wave = 1; }
    if (preset == 2) { e.P.analog = 1; e.P.fxt = 2; e.P.drive = .4; e.P.dtype = 4; e.P.reso = 1; }
    if (preset == 20 || preset == 21)
    {
        md::Lfo l; l.on = true; for (int i = 0; i < 256; ++i) l.tab[(size_t) i] = .5 + .5 * std::sin (6.283185307179586 * i / 256);
        l.sync = preset == 20; l.beats = 1; l.hz = 3.3; l.mode = preset == 20 ? 0 : 1; l.ph0 = .25; l.bi = preset == 21;
        l.nd = 2; l.f[0] = &md::Params::cutoff; l.d[0] = .4; l.mn[0] = 0; l.mx[0] = 1; l.f[1] = &md::Params::tune; l.d[1] = -.3; l.mn[1] = -1; l.mx[1] = 1;
        e.setLfo (l);
    }
    if (preset >= 10 && preset < 20) { e.P.dmix = .5; e.P.dfb = .78; e.P.dlt = preset - 10; e.P.analog = .3; }
    if (preset >= 30 && preset < 38) { const int t = preset - 30; e.P.rvm = .45; e.P.rvt = t; e.P.rvc = t % 3; e.P.rvd = .3 + .07 * t; e.P.rvsz = .2 + .1 * t; e.P.rvmod = .7; e.P.rvdk = .3; e.P.rvpre = .15; e.P.dmix = .3; }
    if (preset >= 40 && preset < 45) { e.P.drive = .6; e.P.dtype = preset - 40; e.P.tone = .6; }
    if (preset == 45) { e.P.fxt = 3; e.P.fxd = .7; e.P.fxr = .3; e.P.fxm = .8; }
    if (preset == 50) { e.P.drive = .6; e.P.dmix = .4; e.P.rvm = .4; e.P.fxt = 1; e.P.tape = .4; e.P.dron = 0; e.P.dlon = 0; e.P.rvon = 0; e.P.fxon = 0; e.P.vnon = 0; }
    if (preset == 60) { e.P.drive = .5; e.P.eqhp = 3; e.P.eqsf = 2; e.P.eqsg = .8; e.P.eqsc = .6; e.P.eqbf = 3; e.P.eqbg = .3; e.P.eqmf = 2; e.P.eqmg = .75; e.P.eqlp = 2; }
    if (preset == 61) { e.P.drive = .4; e.P.cpamt = .7; e.P.cprat = 2; e.P.cpatk = 0; e.P.cprel = 0; e.P.cptyp = 0; e.P.cpsc = 1; e.P.cpmix = 1; e.P.cpout = .5; }
    if (preset == 62) { e.P.reso = .95; e.P.cpamt = .6; e.P.cprat = 1; e.P.cpatk = 1; e.P.cprel = 3; e.P.cptyp = 1; e.P.cpsc = 0; e.P.cpmix = .6; e.P.cpout = .6; }
    if (preset == 63) { e.P.drive = .3; e.P.eqsg = .25; e.P.eqmg = .85; e.P.eqmf = 4; e.P.cpamt = .8; e.P.cprat = 3; e.P.cpatk = 2; e.P.cprel = 2; e.P.cptyp = 2; e.P.dmix = .3; }
    e.playInternal();
    const int N = 44100 * 6; float* L = new float[N]; float* R = new float[N];
    for (int i = 0; i < N; i += 128) e.process (L + i, R + i, std::min (128, N - i));
    fwrite (L, sizeof (float), N, stdout); fwrite (R, sizeof (float), N, stdout);
    return 0;
}
