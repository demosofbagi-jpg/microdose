# MICRODOSE

Microtonal acid bass line synthesizer: 303-style diode ladder, accent sweep and slide, tuned in
Turkish makam (53-TET) and Arabic maqam (24-TET), with a 64-step sequencer, odd meters, drive, an analog-modelled EQ (Neve-style low cut and mid,
Pultec-style sub boost/atten, proportional-Q bass bell) and compressor (VCA, opto and FET models),
delay, mod FX, reverb, sidechain, vintage and analog character.

- `web/microdose.html` — the browser version (single file, Web Audio).
- `Source/` — the plugin: a C++ port of the browser engine (`Engine.cpp`) inside a JUCE 8 AU/VST3/Standalone.
- `UI/index.html` — the plugin panel, generated from the browser page:
  `python3 tools/make_plugin_ui.py web/microdose.html UI/index.html`
- `tools/render_test.cpp` — renders the C++ engine for comparison with the browser engine.

Every push builds a universal macOS binary (Apple Silicon + Intel) with GitHub Actions and
publishes `MICRODOSE-mac.zip` under Releases. See `INSTALL.txt` inside it.
