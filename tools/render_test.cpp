// Renders a fixed pattern with the C++ engine to raw float32 (stdout) for comparison with the JS engine.
#include "../Source/Engine.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
    if (preset >= 10) { e.P.dmix = .5; e.P.dfb = .78; e.P.dlt = preset - 10; e.P.analog = .3; }
    e.playInternal();
    const int N = 44100 * 6; float* L = new float[N]; float* R = new float[N];
    for (int i = 0; i < N; i += 128) e.process (L + i, R + i, std::min (128, N - i));
    fwrite (L, sizeof (float), N, stdout); fwrite (R, sizeof (float), N, stdout);
    return 0;
}
