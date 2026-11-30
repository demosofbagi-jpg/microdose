#!/usr/bin/env python3
"""Turn the browser MICRODOSE page into the plugin panel (UI/index.html).

The browser page stays the single source of truth. This script adds a plugin mode that is active
only when JUCE's native bridge (window.__JUCE__.backend) is present:
  - sound comes from the C++ engine; the page sends it state, parameters, Play/Stop and key notes
  - parameter changes go to the host (automatable), host automation comes back to the knobs
  - the playhead and Live's tempo come back from the engine
  - state lives in the Live set instead of localStorage
  - fonts are served from inside the plugin; browser-only extras (WAV export, Web MIDI) are hidden
Usage: python3 tools/make_plugin_ui.py web/microdose.html UI/index.html
"""
import sys

src, dst = sys.argv[1], sys.argv[2]
s = open(src, encoding="utf-8").read()

def rep(old, new, count=1):
    global s
    n = s.count(old)
    if n != count:
        raise SystemExit(f"expected {count} match(es), found {n}: {old[:90]!r}")
    s = s.replace(old, new)

# embedded fonts first, Google Fonts as fallback
rep('<link rel="preconnect" href="https://fonts.googleapis.com">',
    '<style>@font-face{font-family:"Barlow Condensed";src:url("fonts/BarlowCondensed-Medium.ttf") format("truetype");font-weight:500}'
    '@font-face{font-family:"Barlow Condensed";src:url("fonts/BarlowCondensed-SemiBold.ttf") format("truetype");font-weight:600}'
    '@font-face{font-family:"Barlow Condensed";src:url("fonts/BarlowCondensed-Bold.ttf") format("truetype");font-weight:700}'
    '@font-face{font-family:"Michroma";src:url("fonts/Michroma-Regular.ttf") format("truetype")}'
    '@font-face{font-family:"Share Tech Mono";src:url("fonts/ShareTechMono-Regular.ttf") format("truetype")}</style>\n'
    '<link rel="preconnect" href="https://fonts.googleapis.com">')

# bridge
rep("<script>\n{\nconst $=",
    "<script>\n{\nconst PLUG=!!(window.__JUCE__&&window.__JUCE__.backend);\n"
    "const bridge=o=>{try{window.__JUCE__.backend.emitEvent('md',o)}catch(e){}};\nconst $=")

# state lives in the Live set
rep("try{const j=JSON.parse(localStorage", "try{const j=PLUG?null:JSON.parse(localStorage")
rep("const save=()=>{clearTimeout(svT);",
    "let plugSyncT;const plugSync=()=>{clearTimeout(plugSyncT);plugSyncT=setTimeout(()=>{try{bridge({type:'state',S,eng:st()})}catch(e){}},25)};\n"
    "const save=()=>{if(PLUG){plugSync();return}clearTimeout(svT);")

# everything that went to the Web Audio engine goes to the plugin
rep("const send=m=>{",
    "const send=m=>{if(PLUG){if(m.t==='p'){bridge({type:'p',k:m.k,v:m.v});if(m.k==='bpm')plugSync()}"
    "else if(m.t==='play'||m.t==='stop')bridge({type:m.t});else if(m.t==='on'||m.t==='off')bridge({type:m.t,d:m.d,a:m.a?1:0});else plugSync();return}")
rep("async function audio(){", "async function audio(){if(PLUG)return;")
rep("function audition(d,o){if(!ac||playing)return;", "function audition(d,o){if((!ac&&!PLUG)||playing)return;")
# inside a DAW the Space bar belongs to the host
rep("if(e.code==='Space'){e.preventDefault();", "if(e.code==='Space'){if(PLUG)return;e.preventDefault();")

# plugin mode: load / automation / playhead, then handshake
rep("lcd('MD-53',`${S.mk} ${NOTES[S.tn]}`);\n}\n</script>", r"""lcd('MD-53',`${S.mk} ${NOTES[S.tn]}`);
if(PLUG){
  document.documentElement.classList.add('plug');
  {const ex=$('#exp');if(ex&&ex.parentElement)ex.parentElement.style.display='none';const mi=$('#midi');if(mi)mi.style.display='none';}
  document.querySelectorAll('.manual .hint').forEach((h,i)=>{if(i===1)h.textContent='MIDI from Live plays the synth: C3 = karar, each key up or down = the next scale degree, velocity above 100 = accent, overlapping notes slide. With Live playing, the sequencer follows Live’s tempo and position; with Live stopped, Play runs it from its own tempo. Every knob can be automated in Live. Drag knobs up/down (Shift for fine), double-click to reset. Drag the desk to rotate the 3D view.';});
  const be=window.__JUCE__.backend;
  const repaintAll=()=>{Object.keys(SPEC).forEach(drawK);drawWave();try{drawDT();drawFX();drawSC()}catch(e){}trn.value=S.p.transpose;bpm.value=S.p.bpm;};
  be.addEventListener('load',m=>{
    const st=m&&m.state;
    if(st&&Array.isArray(st.pats)&&st.pats.length===8){S=Object.assign(S,st,{p:Object.assign({...PDEF},st.p||{})});S.pats.forEach(p=>{p.s=pad(p.s);if(!TSG[p.ts])p.ts='4/4';});}
    page=0;renderSlots();renderTuning();tsSel.value=cur().ts;lenSel.value=cur().len;renderGrid();repaintAll();plugSync();
  });
  be.addEventListener('auto',a=>{if(!a)return;for(const k in a){S.p[k]=a[k];}repaintAll();});
  let plugLast=-2,plugHostBpm=null;
  be.addEventListener('pos',p=>{
    const run=!!p.run,was=playing;playing=!!(p.play||p.host);
    if(was!==playing){const b=$('#play');b.classList.toggle('on',playing);b.setAttribute('aria-pressed',playing);b.textContent=playing?'Stop':'Play';}
    if(!run){if(plugLast!==-1){plugLast=-1;onStep(-1);}}
    else if(p.s>=0&&p.s!==plugLast){plugLast=p.s;onStep(p.s);}
    if(p.host){const hb=Math.round(p.bpm);if(hb!==plugHostBpm){plugHostBpm=hb;bpm.value=hb;bpm.disabled=true;lcd('Live tempo',hb+' BPM');}}
    else if(plugHostBpm!==null){plugHostBpm=null;bpm.value=S.p.bpm;bpm.disabled=false;}
  });
  bridge({type:'ready'});
}
}
</script>""")

open(dst, "w", encoding="utf-8").write(s)
print(f"wrote {dst} ({len(s)//1024} KB)")
