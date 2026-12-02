#!/usr/bin/env python3
"""Make the MICRODOSE skin themeable: colours become CSS variables driven by a Colours panel."""
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf8').read()
i = s.find('/* ===== SKIN'); j = s.find('</style>', i)
sk = s[i:j]

# --- colour literals in the skin -> variables (only inside the skin layer) ---
M = {
 # lights
 '#f6ffd6': 'var(--lit-hi)', '#fbffe0': 'var(--lit-hi2)', '#e6ff70': 'var(--lit-md2)', '#e2ff4d': 'var(--lit-md)',
 '#d4ff1a': 'var(--lit)', '#c4ec00': 'var(--lit-c)',
 '#6e8a00': 'var(--lit-lo)', '#7a9900': 'var(--lit-lo2)', '#a6c900': 'var(--lit-l3)', '#9bbd00': 'var(--lit-l4)', '#9fbf1a': 'var(--lit-l5)',
 '#4f6100': 'var(--lit-dk)', '#4f6400': 'var(--lit-dk2)', '#3c4a00': 'var(--lit-dk3)', '#2f3a00': 'var(--lit-dk4)',
 # accents
 '#ffe8e0': 'var(--hot-hi2)', '#ff7a6a': 'var(--hot-md)', '#a80000': 'var(--hot-lo)', '#ff5a4a': 'var(--hot-md2)', '#d4180b': 'var(--hot-lo2)', '#ff3b2f': 'var(--hot)',
 # panel
 '#222120': 'var(--panel-hi)', '#171716': 'var(--panel)', '#121212': 'var(--panel-lo)',
 # wood
 '#3b2414': 'var(--wood-lo)', '#5a3820': 'var(--wood-hi)', '#4a2c17': 'var(--wood)', '#2e1b0e': 'var(--wood-dk)', '#3a2414': 'var(--wood-lo2)', '#1c1009': 'var(--wood-dk2)',
 # tape
 '#8a8780': 'var(--tape-hi)', '#77746d': 'var(--tape)', '#6a6761': 'var(--tape-lo)',
 # display / print
 '#ffad1f': 'var(--disp)', '#dcd7c9': 'var(--print)',
 # grid off-cells
 '#1d2016': 'var(--off-a)', '#0d0f09': 'var(--off-b)', '#2b301d': 'var(--tr-a)', '#15180d': 'var(--tr-b)',
 '#311915': 'var(--gc-a)', '#170a08': 'var(--gc-b)', '#2e3a12': 'var(--off-a)', '#0c1004': 'var(--off-b)',
}
for k, v in M.items():
    sk = re.sub(re.escape(k), v, sk, flags=re.I)
sk = sk.replace('var(--acid)', 'var(--lit)').replace('var(--amber)', 'var(--disp)')
sk = re.sub(r'rgba\(212,255,26,', 'rgba(var(--lit-rgb),', sk)
sk = re.sub(r'rgba\(255,59,47,', 'rgba(var(--hot-rgb),', sk)
sk = re.sub(r'rgba\(255,173,31,', 'rgba(var(--disp-rgb),', sk)
sk = re.sub(r'rgba\(220,215,201,', 'rgba(var(--print-rgb),', sk)
# panel low end: the last stop of the panel gradient
# select arrow follows the display colour
sk = re.sub(r"url\(\"data:image/svg\+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='10' height='6'%3E%3Cpath d='M0 0h10L5 6z' fill='%23ffad1f'/%3E%3C/svg%3E\"\)", 'var(--arrow)', sk)
s = s[:i] + sk + s[j:]

css = r'''
/* ===== THEME: user colours (defaults = the house look) ===== */
:root{--panel:#171716;--panel-hi:#212120;--panel-lo:#121211;--print:#dcd7c9;--print-rgb:220,215,201;--dim:#9c978a;--lit:#d4ff1a;--lit-rgb:212,255,26;--lit-hi:#f2ffbf;--lit-lo:#748c0e;--lit-dk:#404d08;--on-lit:#0b0b0b;--on-hot:#ffffff;
 --hot:#ff3b2f;--hot-rgb:255,59,47;--hot-hi:#ff9f97;--hot-lo:#99231c;--disp:#ffad1f;--disp-rgb:255,173,31;--wood:#4a2c17;--wood-hi:#603f28;--wood-lo:#3b2312;--wood-dk:#2e1b0e;--tape:#77746d;--tape-hi:#8a8780;--tape-lo:#68655e;
 --off-a:#1d2016;--off-b:#0d0f09;--tr-a:#2b301d;--tr-b:#15180d;--gc-a:#311915;--gc-b:#170a08}
.sub,label.f,.steps,#stat,#kbo{color:var(--dim)}
.lip span{color:var(--dim)}
button{color:#dcd7c9}
#play,.badge,#keys button.t0{color:var(--on-lit)}
#play.on{color:var(--on-hot)!important}
h1 i{color:var(--lit)!important}
.box{background-color:var(--panel)}
html.nowear .box{background:linear-gradient(172deg,var(--panel-hi) 0%,var(--panel) 40%,var(--panel-lo) 100%)!important}
html.nowear .kn span,html.nowear .sub,html.nowear .lip span,html.nowear .tape,html.nowear h1,html.nowear .badge{-webkit-mask-image:none!important;mask-image:none!important}
html.nowear .kr{background:none!important}html.nowear .kn .tk{opacity:1!important}
html.nowear .cheek{background:linear-gradient(90deg,var(--wood-lo) 0%,var(--wood-hi) 30%,var(--wood) 62%,var(--wood-dk) 100%)!important}
html.nowear .s2,html.nowear .s3{background:radial-gradient(circle at 38% 32%,#6a6a6a 0%,#2c2c2c 55%,#111 100%)!important;transform:none}
html.nowear .s2::before,html.nowear .s2::after{display:block}
html.nostick .note,html.nostick .club,html.nostick .warn{display:none!important}
html.knob-black .sk{background:radial-gradient(circle at 36% 28%,rgba(255,255,255,.28),rgba(255,255,255,0) 46%),repeating-conic-gradient(#3a3a3c 0 4deg,#161617 4deg 8deg)!important}
html.knob-black .capz{background:radial-gradient(circle at 50% 42%,#3a3c41 0%,#1c1d20 55%,#0d0d0f 100%)!important}
html.knob-black .disc{background:repeating-radial-gradient(circle,#2a2b2e 0 1px,#202124 1px 2px)!important}
html.knob-black .rot{background:linear-gradient(var(--lit),var(--lit)) no-repeat 50% 2px/3px 11px!important}
html.knob-brass .sk{background:radial-gradient(circle at 36% 28%,rgba(255,255,255,.5),rgba(255,255,255,0) 46%),repeating-conic-gradient(#e6c77a 0 4deg,#9a7a32 4deg 8deg)!important}
html.knob-brass .capz{background:conic-gradient(from 25deg,#a8842f,#f6e3a6 11%,#b58f3c 24%,#ecd38c 37%,#9c7a2c 50%,#f8e7ad 62%,#b38e3a 76%,#edd590 89%,#a8842f)!important}
html.knob-brass .disc{background:repeating-radial-gradient(circle,#d9b866 0 1px,#c4a252 1px 2px)!important}
/* Colours drawer */
#themeBtn{min-width:0}
.thm{position:fixed;top:0;right:0;bottom:0;width:min(340px,92vw);z-index:50;overflow:auto;padding:18px 18px 24px;background:#111;color:#dcd7c9;box-shadow:-18px 0 40px rgba(0,0,0,.6);transform:translateX(105%);transition:transform .22s ease;font:500 14px/1.4 "Barlow Condensed",sans-serif}
.thm.open{transform:none}
.thm h3{margin:0 0 12px;font:400 18px "Permanent Marker","Barlow Condensed",cursive;color:#dcd7c9;display:flex;justify-content:space-between;align-items:center}
.thm h4{margin:16px 0 8px;font:700 11px "Barlow Condensed",sans-serif;letter-spacing:.2em;text-transform:uppercase;color:#8d887c}
.thm .sw6{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}
.thm .pz{display:flex;flex-direction:column;align-items:center;gap:5px;padding:8px 4px;min-height:58px;border-radius:6px;font-size:11px;letter-spacing:.08em}
.thm .pz i{display:flex;gap:3px}.thm .pz i b{width:14px;height:14px;border-radius:50%;box-shadow:0 0 0 1px rgba(255,255,255,.25)}
.thm .row2{display:grid;grid-template-columns:1fr auto;align-items:center;gap:10px;padding:6px 0;border-bottom:1px solid rgba(255,255,255,.06)}
.thm input[type=color]{width:52px;height:30px;padding:0;border:1px solid #333;border-radius:5px;background:#000;cursor:pointer;box-shadow:none}
.thm .seg{display:flex;gap:6px;flex-wrap:wrap}.thm .seg button{min-height:32px;font-size:12px}
.thm .reset{width:100%;margin-top:18px;min-height:40px}
.thm .x{min-height:32px;min-width:32px;padding:0}
@media(prefers-reduced-motion:reduce){.thm{transition:none}}
'''
k = s.rindex('</style>'); s = s[:k] + css + s[k:]

# --- button + drawer markup ---
a = '<button id="midi" class="led">MIDI in</button>'
assert s.count(a) == 1
s = s.replace(a, a + '\n  <button id="themeBtn" aria-expanded="false" aria-controls="thm">Colours</button>')
drawer = '''<aside class="thm" id="thm" aria-label="Colours">
 <h3>Colours <button class="x" id="thmX" aria-label="Close">✕</button></h3>
 <h4>Presets</h4><div class="sw6" id="thmPre"></div>
 <h4>Colours</h4><div id="thmCols"></div>
 <h4>Knobs</h4><div class="seg" id="thmKnob"><button class="led" data-kf="alu">Aluminium</button><button class="led" data-kf="black">Black</button><button class="led" data-kf="brass">Brass</button></div>
 <h4>Character</h4><div class="seg"><button class="led" id="thmWear">Wear</button><button class="led" id="thmStick">Stickers</button></div>
 <button class="reset" id="thmReset">Reset to default</button>
</aside>
'''
a = '\n<script>\n/*ENGINE*/'
assert s.count(a) == 1
s = s.replace(a, '\n' + drawer + a.lstrip('\n') if False else '\n' + drawer + '<script>\n/*ENGINE*/')

# --- JS ---
js = r'''
const THEME_DEF={panel:'#171716',print:'#dcd7c9',lit:'#d4ff1a',hot:'#ff3b2f',disp:'#ffad1f',wood:'#4a2c17',tape:'#77746d',knob:'alu',wear:1,stick:1};
const THEMES=[['Warehouse',{}],['Acid house',{panel:'#e9c40a',print:'#141414',lit:'#ff3b2f',hot:'#141414',disp:'#ffad1f',wood:'#2b2b2b',tape:'#f2efe6',knob:'black'}],
 ['Ice',{panel:'#c9d0d6',print:'#1b2229',lit:'#18c4ff',hot:'#ff2e6e',disp:'#18c4ff',wood:'#3a3f45',tape:'#e9edf0',knob:'alu'}],
 ['Vapor',{panel:'#25153a',print:'#f3dcff',lit:'#ff4fd8',hot:'#ffd23f',disp:'#7df9ff',wood:'#3b1f55',tape:'#ffd6f4',knob:'black'}],
 ['Military',{panel:'#3a3f2e',print:'#e6e2c8',lit:'#ff8a00',hot:'#ff3b2f',disp:'#9cff57',wood:'#2c2a1f',tape:'#c9bf94',knob:'black'}],
 ['Blood',{panel:'#140808',print:'#ead6d0',lit:'#ff2a1a',hot:'#ffffff',disp:'#ff5a3c',wood:'#2a0f0c',tape:'#8f7b77',knob:'brass'}]];
const THEME_COLS=[['panel','Panel'],['print','Text & markings'],['lit','Lights'],['hot','Accents'],['disp','Display'],['wood','Wood cheeks'],['tape','Tape labels']];
const hx=h=>{h=String(h||'').replace('#','');if(!/^[0-9a-f]{6}$/i.test(h))h='000000';return[0,2,4].map(i=>parseInt(h.slice(i,i+2),16));};
const toHx=c=>'#'+c.map(v=>Math.max(0,Math.min(255,Math.round(v))).toString(16).padStart(2,'0')).join('');
const mix=(a,b,t)=>{const x=hx(a),y=hx(b);return toHx(x.map((v,i)=>v+(y[i]-v)*t));};
const lum=h=>{const[r,g,b]=hx(h).map(v=>{v/=255;return v<=.03928?v/12.92:Math.pow((v+.055)/1.055,2.4)});return .2126*r+.7152*g+.0722*b;};
function themeOf(){return Object.assign({},THEME_DEF,S.theme||{});}
const EXACT={panel:{'--panel-hi':'#222120','--panel-lo':'#121212'},
 lit:{'--lit-hi':'#f6ffd6','--lit-hi2':'#fbffe0','--lit-md':'#e2ff4d','--lit-md2':'#e6ff70','--lit-c':'#c4ec00','--lit-lo':'#6e8a00','--lit-lo2':'#7a9900','--lit-l3':'#a6c900','--lit-l4':'#9bbd00','--lit-l5':'#9fbf1a','--lit-dk':'#4f6100','--lit-dk2':'#4f6400','--lit-dk3':'#3c4a00','--lit-dk4':'#2f3a00','--off-a':'#1d2016','--off-b':'#0d0f09','--tr-a':'#2b301d','--tr-b':'#15180d'},
 hot:{'--hot-hi2':'#ffe8e0','--hot-md':'#ff7a6a','--hot-md2':'#ff5a4a','--hot-lo':'#a80000','--hot-lo2':'#d4180b','--gc-a':'#311915','--gc-b':'#170a08'},
 wood:{'--wood-hi':'#5a3820','--wood-lo':'#3b2414','--wood-lo2':'#3a2414','--wood-dk':'#2e1b0e','--wood-dk2':'#1c1009'},
 tape:{'--tape-hi':'#8a8780','--tape-lo':'#6a6761'},print:{'--dim':'#9c978a'}};
function applyTheme(){const t=themeOf(),R=document.documentElement.style,set=(k,v)=>R.setProperty(k,v),W='#ffffff',B='#000000';
 set('--panel',t.panel);set('--panel-hi',mix(t.panel,W,.045));set('--panel-lo',mix(t.panel,B,.22));
 set('--print',t.print);set('--print-rgb',hx(t.print).join(','));set('--dim',mix(t.print,t.panel,.36));
 const L=t.lit;set('--lit',L);set('--lit-rgb',hx(L).join(','));
 [['--lit-hi',W,.82],['--lit-hi2',W,.88],['--lit-md',W,.28],['--lit-md2',W,.38],['--lit-c',B,.08],['--lit-lo',B,.46],['--lit-lo2',B,.4],['--lit-l3',B,.22],['--lit-l4',B,.27],['--lit-l5',B,.26],['--lit-dk',B,.62],['--lit-dk2',B,.62],['--lit-dk3',B,.71],['--lit-dk4',B,.77]].forEach(([k,c,a])=>set(k,mix(L,c,a)));
 set('--on-lit',lum(L)>.35?'#0b0b0b':'#ffffff');
 set('--off-a',mix('#131410',L,.06));set('--off-b',mix('#0b0c09',L,.02));set('--tr-a',mix('#222419',L,.06));set('--tr-b',mix('#111209',L,.03));
 const Hh=t.hot;set('--hot',Hh);set('--on-hot',lum(Hh)>.35?'#0b0b0b':'#ffffff');set('--hot-rgb',hx(Hh).join(','));
 [['--hot-hi2',W,.88],['--hot-md',W,.3],['--hot-md2',W,.15],['--hot-lo',B,.38],['--hot-lo2',B,.18]].forEach(([k,c,a])=>set(k,mix(Hh,c,a)));
 set('--gc-a',mix('#1a1412',Hh,.1));set('--gc-b',mix('#0d0907',Hh,.04));
 set('--disp',t.disp);set('--disp-rgb',hx(t.disp).join(','));
 set('--arrow',`url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='10' height='6'%3E%3Cpath d='M0 0h10L5 6z' fill='%23${t.disp.slice(1)}'/%3E%3C/svg%3E")`);
 set('--wood',t.wood);set('--wood-hi',mix(t.wood,W,.12));set('--wood-lo',mix(t.wood,B,.2));set('--wood-lo2',mix(t.wood,B,.21));set('--wood-dk',mix(t.wood,B,.38));set('--wood-dk2',mix(t.wood,B,.62));
 set('--tape',t.tape);set('--tape-hi',mix(t.tape,W,.12));set('--tape-lo',mix(t.tape,B,.12));
 for(const k in EXACT)if(String(t[k]).toLowerCase()===THEME_DEF[k])for(const v in EXACT[k])set(v,EXACT[k][v]);
 const H=document.documentElement.classList;H.remove('knob-black','knob-brass');if(t.knob!=='alu')H.add('knob-'+t.knob);H.toggle('nowear',!t.wear);H.toggle('nostick',!t.stick);
 const tl=String(t.tape).toLowerCase()===THEME_DEF.tape?'':(lum(t.tape)>.3?'#141414':'#f2efe6');document.querySelectorAll('.tape').forEach(e=>e.style.color=tl);
 drawThemeUI();}
function drawThemeUI(){const t=themeOf();
 document.querySelectorAll('#thmCols input').forEach(i=>{if(i.value.toLowerCase()!==t[i.dataset.c].toLowerCase())i.value=t[i.dataset.c];});
 document.querySelectorAll('[data-kf]').forEach(b=>b.classList.toggle('on',b.dataset.kf===t.knob));
 document.getElementById('thmWear').classList.toggle('on',!!t.wear);document.getElementById('thmStick').classList.toggle('on',!!t.stick);}
function setTheme(o){S.theme=Object.assign({},S.theme||{},o);applyTheme();save();}
{
 document.getElementById('thmCols').innerHTML=THEME_COLS.map(([k,l])=>`<label class="row2">${l}<input type="color" data-c="${k}"></label>`).join('');
 document.getElementById('thmPre').innerHTML=THEMES.map(([n,o],i)=>{const t=Object.assign({},THEME_DEF,o);return `<button class="pz" data-tp="${i}"><i><b style="background:${t.panel}"></b><b style="background:${t.lit}"></b><b style="background:${t.disp}"></b></i>${n}</button>`;}).join('');
 const dr=document.getElementById('thm'),tb=document.getElementById('themeBtn');
 const openT=v=>{dr.classList.toggle('open',v);tb.setAttribute('aria-expanded',v);tb.classList.toggle('on',v);};
 tb.addEventListener('click',()=>openT(!dr.classList.contains('open')));document.getElementById('thmX').addEventListener('click',()=>openT(false));
 document.addEventListener('keydown',e=>{if(e.key==='Escape')openT(false);});
 document.getElementById('thmCols').addEventListener('input',e=>{const i=e.target.closest('input[data-c]');if(i)setTheme({[i.dataset.c]:i.value});});
 document.getElementById('thmPre').addEventListener('click',e=>{const b=e.target.closest('[data-tp]');if(!b)return;const[n,o]=THEMES[+b.dataset.tp];S.theme=Object.assign({},THEME_DEF,o);applyTheme();save();lcd('Theme',n);});
 document.getElementById('thmKnob').addEventListener('click',e=>{const b=e.target.closest('[data-kf]');if(b)setTheme({knob:b.dataset.kf});});
 document.getElementById('thmWear').addEventListener('click',()=>setTheme({wear:themeOf().wear?0:1}));
 document.getElementById('thmStick').addEventListener('click',()=>setTheme({stick:themeOf().stick?0:1}));
 document.getElementById('thmReset').addEventListener('click',()=>{S.theme={};applyTheme();save();lcd('Theme','default');});
}
'''
a = "applyZoom();renderSlots();drawWave();renderTuning();renderGrid();lcd('MD-53',"
assert s.count(a) == 1
s = s.replace(a, js + "applyTheme();" + a)
# theme keys must not break keyboard play: ignore keys typed into the drawer
s = s.replace("document.addEventListener('keydown',e=>{if(e.target.matches('input,select')||e.metaKey||e.ctrlKey)return;",
              "document.addEventListener('keydown',e=>{if(e.target.matches('input,select')||e.target.closest('.thm')||e.metaKey||e.ctrlKey)return;")
s = s.replace("Zoom scales the whole panel (50–200%).", "Zoom scales the whole panel (50–200%). Colours opens a panel to recolour everything (panel, text, lights, accents, display, wood, tape), pick a knob finish, switch wear and stickers, or load a preset. Reset brings back the default.")
open(p, 'w', encoding='utf8').write(s)
print('themed')
