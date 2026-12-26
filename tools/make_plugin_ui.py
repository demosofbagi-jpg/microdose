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
    '@font-face{font-family:"Share Tech Mono";src:url("fonts/ShareTechMono-Regular.ttf") format("truetype")}'
    '@font-face{font-family:"Permanent Marker";src:url("fonts/PermanentMarker-Regular.ttf") format("truetype")}</style>\n'
    '<link rel="preconnect" href="https://fonts.googleapis.com">')

# bridge
rep("<script>\n{\nconst $=",
    "<script>\n{\nconst PLUG=!!(window.__JUCE__&&window.__JUCE__.backend);\n"
    "const bridge=o=>{try{window.__JUCE__.backend.emitEvent('md',o)}catch(e){}};\nconst $=")

# state lives in the Live set
rep("try{const j=JSON.parse(localStorage", "try{const j=PLUG?null:JSON.parse(localStorage")
rep("const save=()=>{clearTimeout(svT);",
    "let plugSyncT;const plugSync=()=>{clearTimeout(plugSyncT);plugSyncT=setTimeout(()=>{try{bridge({type:'state',S,eng:st()})}catch(e){}},25)};\n"
    "const save=()=>{if(PLUG){histTick();plugSync();return}clearTimeout(svT);")

# everything that went to the Web Audio engine goes to the plugin
rep("const send=m=>{",
    "const send=m=>{if(PLUG){if(m.t==='p'){bridge({type:'p',k:m.k,v:m.v});if(m.k==='bpm')plugSync()}"
    "else if(m.t==='play'||m.t==='stop')bridge({type:m.t});else if(m.t==='on'||m.t==='off'){bridge({type:m.t,d:m.d,a:m.a?1:0});if(m.t==='on'&&window.__liqNote)window.__liqNote(m.d,m.a);}else plugSync();return}")
rep("async function audio(){", "async function audio(){if(PLUG)return;")
rep("function audition(d,o){if(!ac||playing)return;", "function audition(d,o){if((!ac&&!PLUG)||playing)return;")
# inside a DAW the Space bar belongs to the host
rep("if(e.code==='Space'){e.preventDefault();", "if(e.code==='Space'){if(PLUG)return;e.preventDefault();")

# plugin mode draws a flat 2D panel: the 3D scene (perspective, ~900 lit knob segments, blur filters,
# blended grain) is expensive for WebKit inside a DAW, so the plugin keeps the look but drops the depth
rep("const KNOB3D=cyl(", "const KNOB3D=true?'<i class=\"sk\"></i>':cyl(")
rep("</style></head>", r"""
html.plug .wrap{perspective:none!important;max-width:1240px}
html.plug .stage,html.plug .stage *{transform-style:flat!important}
html.plug .stage{padding:0}
html.plug .device{transform:none!important;margin:0!important;transition:none!important;box-shadow:0 18px 40px rgba(0,0,0,.55);border-radius:8px}
html.plug .floor,html.plug .gshadow,html.plug .view,html.plug .cheek::before,html.plug .cheek::after{display:none!important}
html.plug body::before{display:none}
html.plug .lip{position:relative;top:auto;left:auto;right:auto;transform:none;height:26px;border-radius:0 0 6px 6px}
html.plug .wrap{cursor:default}
html.plug button,html.plug #play,html.plug #keys button,html.plug .sw button,html.plug button:active{transform:none}
html.plug button{box-shadow:0 0 0 1px #000,0 3px 0 #050505,inset 0 1px 0 rgba(255,255,255,.22),inset 0 -2px 3px rgba(0,0,0,.35)}
html.plug button:active{transform:translateY(2px);box-shadow:0 0 0 1px #000,0 1px 0 #050505}
html.plug #play{box-shadow:0 0 0 1px #3a0503,0 4px 0 #3d0604,inset 0 1px 0 rgba(255,255,255,.35)}
html.plug #keys button{box-shadow:0 0 0 1px #000,0 5px 0 #8c8c84,0 6px 0 #000}
html.plug #keys button.t0{box-shadow:0 0 0 1px #000,0 5px 0 #8a3207,0 6px 0 #000}
html.plug #keys button.dn{transform:translateY(4px);box-shadow:0 0 0 1px #000,0 1px 0 #8c8c84}
html.plug button::after{display:none}
html.plug .kr::before{filter:none;background:radial-gradient(ellipse at 50% 58%,rgba(0,0,0,.45),rgba(0,0,0,0) 66%)}
html.plug .kk{border-radius:50%;box-shadow:0 4px 6px rgba(0,0,0,.5),0 1px 1px rgba(0,0,0,.6)}
html.plug .sk,html.plug .capz,html.plug .disc,html.plug .hl,html.plug .rot{transform:none}
html.plug .capz{box-shadow:0 3px 4px rgba(0,0,0,.65),0 0 0 1px #000}
html.plug .kk,html.plug .capz,html.plug .rot{will-change:auto}
</style></head>""")
rep("const PLUG=!!(window.__JUCE__&&window.__JUCE__.backend);", "const PLUG=!!(window.__JUCE__&&window.__JUCE__.backend);document.documentElement.classList.add('plug');if(PLUG){document.documentElement.classList.add('host');for(const sh of document.styleSheets){let rs;try{rs=sh.cssRules}catch(_){continue}for(const x of rs)if(x.media&&/max-width/.test(x.media.mediaText))x.media.mediaText='not all';}}")

# plugin window layout: a fixed DW x DH panel that fills the editor exactly (no desk, no empty space).
# The editor keeps the window at this aspect ratio and the page scales the panel to the window width.
DW, DH = 1880, 1140
rep("</style></head>", r"""
html.plug,html.plug body{height:100%;margin:0;overflow:hidden;background:#0b0b0a}
html.plug body::before{display:none}
html.plug .wrap{max-width:none!important;width:""" + str(DW) + """px;height:""" + str(DH) + """px;padding:0!important;margin:0!important;perspective:none!important;cursor:default}
html.plug .stage{padding:0!important;height:100%}
html.plug .device{height:100%;padding:0 24px!important;display:flex;flex-direction:column;border-radius:0;box-shadow:none!important;margin:0!important}
html.plug .cheek{top:0!important;bottom:0!important;width:24px!important;border-radius:0}
html.plug .box{flex:1;min-height:0;display:grid;grid-template-columns:minmax(0,1fr) 450px;grid-template-rows:auto auto auto minmax(0,1fr);column-gap:22px;padding:12px 22px 12px!important;border-radius:0}
html.plug .lip{height:22px!important;flex:none;border-radius:0}
html.plug .top{grid-column:1/-1;margin-bottom:6px!important}
html.plug .banks{grid-column:1/-1;grid-template-columns:minmax(0,2.15fr) minmax(0,1.3fr) minmax(0,1.3fr) minmax(0,1.25fr) minmax(0,1.3fr) minmax(0,1fr)!important;gap:14px!important}
html.plug .banks .bank{grid-column:auto!important;margin-top:8px}
html.plug .seq{grid-column:1;grid-row:3/5;display:flex;flex-direction:column;min-height:0;margin-top:16px}
html.plug .seq .bar{flex:none}
html.plug .seq .scroll{flex:1;min-height:0;display:flex;overflow:hidden}
html.plug #grid{flex:1;min-width:0;height:100%;grid-auto-rows:minmax(0,1fr);row-gap:3px}
html.plug #grid .c,html.plug #grid .rl{height:auto!important;margin-top:0!important;margin-bottom:0!important;min-height:0}
html.plug #grid .c{display:flex;align-items:center;justify-content:center;line-height:1}
html.plug #grid .num{padding-top:8px}
html.plug .starter{grid-column:2;grid-row:3;margin-top:16px!important}
html.plug .lower{grid-column:2;grid-row:4;grid-template-columns:minmax(0,1fr)!important;margin-top:6px!important;gap:6px!important;align-content:start;min-height:0}
html.plug .lower .bank{margin-top:10px}
html.plug #keys{grid-template-columns:repeat(auto-fit,minmax(18px,1fr));gap:3px}
html.plug .seq .bar{flex-wrap:nowrap;gap:7px;align-items:center}
html.plug .seq .bar label.f{flex:none}
html.plug #ts{width:124px}html.plug #len{width:60px}
html.plug .seq .bar .slots,html.plug .seq .bar .pages{flex-wrap:nowrap;gap:4px;flex:none}
html.plug .seq .bar button{padding:0 8px;flex:none;font-size:12px}
html.plug .seq .bar .slots button{min-width:30px;padding:0 4px}
html.plug .seq .bar .pages button{min-width:0;padding:0 6px;font-size:11px}
html.plug .seq .bar .kns .kn{width:64px}html.plug .seq .bar .kn .kr{transform:scale(.8);margin:-7px auto}
html.plug .seq .bar .sp{min-width:0}
html.plug #keys button{height:62px}
html.plug .manual,html.plug .view,html.plug .floor,html.plug .gshadow{display:none!important}
</style></head>""")
rep("function applyZoom(){", "function applyZoom(){if(!PLUG){const zz=ZOOMS.includes(+S.zoom)?+S.zoom:100;S.zoom=zz;zoomSel.value=zz;const vw=window.innerWidth,vh=window.innerHeight,sD=Math.min(vw/" + str(DW) + ",vh/" + str(DH) + "),f0=Math.max(sD,Math.min(vw/1000,vh/720,.6)),fz=f0*zz/100,wr=document.querySelector('.wrap'),RS=document.documentElement.style,CL=document.documentElement.classList,MW=vw/f0,MH=vh/f0;CL.toggle('mnarrow',MW<1640);CL.toggle('mportrait',MW<MH);RS.setProperty('--sh',Math.round(Math.max(MH*.62,Math.min(990,MH-150)))+'px');RS.setProperty('--sh2',Math.round(Math.min(520,MH*.42))+'px');setTimeout(()=>{try{window.dispatchEvent(new Event('mfit'))}catch(_){}},0);wr.style.zoom=fz;wr.style.setProperty('width',MW+'px','important');wr.style.setProperty('height',MH+'px','important');const gx=Math.max(0,(vw-MW*fz)/2),gy=Math.max(0,(vh-MH*fz)/2);wr.style.setProperty('margin-left',(gx/fz)+'px','important');wr.style.setProperty('margin-top',(gy/fz)+'px','important');RS.setProperty('overflow',zz>100?'auto':'hidden','important');document.body.style.setProperty('overflow',zz>100?'auto':'hidden','important');window.__duneL&&window.__duneL();return;}if(PLUG){const z=Math.min(window.innerWidth/" + str(DW) + ",window.innerHeight/" + str(DH) + "),pw=document.querySelector('.wrap');pw.style.zoom=z;pw.style.setProperty('height'," + str(DH) + "+'px','important');const pc=Math.round((window.__uiz||z)*100);zoomSel.value=ZOOMS.reduce((a,b)=>Math.abs(b-pc)<Math.abs(a-pc)?b:a);return;}")
rep("const ZOOMS=[50,75,90,100,110,125,150,175,200]", "const ZOOMS=PLUG?[45,50,60,65,70,75,80,90,100,110,125]:[50,75,90,100,110,125,150,175,200]")
rep("zoomSel.onchange=()=>{S.zoom=+zoomSel.value;", "zoomSel.onchange=()=>{if(PLUG){bridge({type:'size',z:+zoomSel.value/100});lcd('Window',zoomSel.value+'%');return;}S.zoom=+zoomSel.value;")
rep("const fitRO_=0;", "const fitRO_=0;window.__applyZoom=()=>applyZoom();window.addEventListener('resize',()=>applyZoom());")

# MIDI keys mode (plugin only): play the note, or play the sequence transposed from the key
rep('<button id="midi" class="led">MIDI in</button>', '<button id="midi" class="led">MIDI in</button>\n  <label class="f mmode">MIDI keys<select id="mmode"><option value="0">Play note</option><option value="1">Play sequence</option></select></label>')
rep("</style></head>", "html:not(.host) .mmode{display:none}\nhtml.plug:not(.host){height:auto;overflow:auto}html.plug:not(.host) body{height:auto;overflow:visible}\n</style></head>")

# plugin mode: load / automation / playhead, then handshake
rep("lcd('MD-53',`${S.mk} ${NOTES[S.tn]}`);\n}\n</script>", r"""lcd('MD-53',`${S.mk} ${NOTES[S.tn]}`);
if(PLUG){
  document.documentElement.classList.add('plug');
  {const ex=$('#exp');if(ex&&ex.parentElement)ex.parentElement.style.display='none';const mi=$('#midi');if(mi)mi.style.display='none';}
  document.querySelectorAll('.manual .hint').forEach((h,i)=>{if(i===1)h.textContent='MIDI keys sets what a key from Live does. Play note: C3 = karar, each key up or down = the next scale degree, velocity above 100 = accent, overlapping notes slide. Play sequence: holding a key plays the pattern, C3 = as written, other keys transpose it in semitones (the last key held wins); with Live stopped it starts from step 1 when you press, with Live playing it stays locked to Live’s grid and sounds while a key is held. Every control can be automated in Live, including Pattern A–H, Steps, Meter, Makam/Maqam, Karar, Tempo and MIDI keys. Sidechain: Kick ducks on every beat of the meter; Input ducks under any track you pick in the Sidechain section of the MICRODOSE device in Live (Amount, Attack and Release shape both). Drag knobs up/down (Shift for fine), double-click to reset. Zoom scales the whole panel (50–200%). Colours recolours the whole panel; your theme is saved with the Live set.';});
  const be=window.__JUCE__.backend;
  const mmode=$('#mmode');mmode.onchange=()=>{S.p.midimode=+mmode.value;send({t:'p',k:'midimode',v:+mmode.value});lcd('MIDI keys',+mmode.value?'play sequence':'play note');};
  const repaintAll=()=>{mmode.value=String(S.p.midimode|0);try{window.__syncT&&window.__syncT()}catch(e){}Object.keys(SPEC).forEach(drawK);drawWave();try{drawDT();drawDL();drawDM();drawFX();drawSC()}catch(e){}try{drawRV();drawPwr()}catch(e){}trn.value=S.p.transpose;bpm.value=S.p.bpm;try{drawLock()}catch(e){}try{applyZoom();applyTheme()}catch(e){}};
  be.addEventListener('load',m=>{
    const st=m&&m.state;
    if(st&&Array.isArray(st.pats)&&st.pats.length===8){S=Object.assign(S,st,{p:Object.assign({...PDEF},eqMig(st.p||{}))});S.pats.forEach(p=>{p.s=pad(p.s);p.ts=ensureTs(p.ts)||'4/4';});}
    page=0;renderSlots();renderTuning();renderTs();lenSel.value=cur().len;syncSnd();renderGrid();repaintAll();try{window.__rootHome&&window.__rootHome()}catch(e){}plugSync();histReset();
  });
  be.addEventListener('auto',a=>{if(!a)return;for(const k in a){S.p[k]=a[k];}repaintAll();});
  let plugLast=-2,plugHostBpm=null;
  be.addEventListener('note',n=>{if(n&&window.__liqNote)window.__liqNote(n.d|0,!!n.a);});
  be.addEventListener('lfo',n=>{if(n&&window.__lfoPh)window.__lfoPh(+n.p||0,0);if(n&&window.__cpGR)window.__cpGR(+n.gr||0);});
  be.addEventListener('patsaved',n=>{try{window.__mdPatSaved&&window.__mdPatSaved(n)}catch(e){}});be.addEventListener('patfile',n=>{try{window.__mdPatFile&&window.__mdPatFile(n)}catch(e){}});be.addEventListener('uiz',n=>{if(!n)return;window.__uiz=+n.z||0;window.__uizN=!!n.native;try{window.__applyZoom&&window.__applyZoom()}catch(e){}});be.addEventListener('meter',n=>{if(n&&window.__mdMeter)window.__mdMeter(+n.l||0,+n.r||0);});
  be.addEventListener('pos',p=>{
    window.__mdSc=!!p.sc;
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

# browser build of the same flat panel: one self-contained file, fonts inlined (the plugin serves them from BinaryData)
import base64, os, re
web2d = os.path.join(os.path.dirname(os.path.abspath(dst)), "..", "web", "microdose-2d.html")
fdir = os.path.join(os.path.dirname(os.path.abspath(dst)), "fonts")
def _inline(m):
    fn = m.group(1); b = base64.b64encode(open(os.path.join(fdir, fn), "rb").read()).decode()
    return 'url("data:font/ttf;base64,' + b + '")'
w = re.sub(r'url\("fonts/([^"]+\.ttf)"\)', _inline, s)
w = w.replace("<title>", "<title>", 1)
open(web2d, "w", encoding="utf-8").write(w)
print(f"wrote {os.path.normpath(web2d)} ({len(w)//1024} KB)")
