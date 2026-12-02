#!/usr/bin/env python3
"""51 extra starter patterns for MICRODOSE. Notation per step:
  digits = scale degree (0 = karar), suffix A = accent, S = slide, prefix + / _ = octave up / down
  '-' = rest, '~' = tie, '|' = bar separator (ignored)
Emits JS entries for the PRE array after validating them."""
import json, sys, re

T, A = 'tr', 'ar'
# (group, name, sys, makam, tonic, oct, tune, bpm, meter, steps, description)
P = [
# ---------------- Turkish makam ----------------
('Turkish makam','Rast — Neva pump',T,'Rast',7,1,0,126,'4/4',
 '0A 0 4 0 0 4 5S 4 0A 0 4 0 3 2S 1 0',
 'Karar G, güçlü Neva (degree 5). A tonic–fifth pump, then down through Çargâh and the koma-flat Segâh (degree 3) to Rast. The Segâh note is the Rast colour, so let it ring.'),
('Turkish makam','Rast — two-bar seyir',T,'Rast',7,1,0,124,'4/4',
 '0A 1 2 3 4A 4 5S 4 | 7A 6 5 4 3S 2 1 2 | 4A 3 2 3 4 5 4S 3 | 2A 1 2S 1 0 _4 0 0',
 'Thirty-two steps: climb Rast → Dügâh → Segâh → Çargâh to Neva, touch the octave (Gerdaniye), then come down and settle with the low fifth (Yegâh) under the karar.'),
('Turkish makam','Uşşak — low ostinato',T,'Uşşak',9,1,0,124,'4/4',
 '0A 0 1 0 3A 2 1S 0 0A 0 1 0 4A 3 2S 1',
 'Karar A, güçlü Neva (degree 4). A tight loop round the koma-flat second (Segâh): Dügâh–Segâh–Dügâh, a jump to Neva, and a slide back down the tetrachord.'),
('Turkish makam','Uşşak — Acem touch',T,'Uşşak',9,1,0,122,'4/4',
 '3A 3 4 5S 4 3 2 3 | 3A 2 1S 0 1 2 3 4 | 5A 4 3 4 5S 6 5 4 | 3A 2 1 2S 1 0 0 _6',
 'Two bars. The upper tetrachord on Neva brings in Acem (degree 6, a flat sixth). The line hovers there before the classic Uşşak descent Neva → Çargâh → Segâh → Dügâh.'),
('Turkish makam','Hüseyni — long arch',T,'Hüseyni',9,1,0,122,'4/4',
 '0A 1 2 3 4A 4 5S 4 | 3 4 7A 5 4S 3 2 1 | 4A 3 4 5 4A 3 2S 1 | 2 3 1A 0 1S 0 _4 0',
 'Thirty-two steps: rise to the güçlü Hüseyni (degree 5) and the octave, then a long walk home. The koma-flat Eviç (degree 6) gives the top its sweetness.'),
('Turkish makam','Hicaz — Neva descent',T,'Hicaz',9,1,0,126,'4/4',
 '3A 2 1 2 3 2 1S 0 3A 2 4 3S 2 1 0 7',
 'Starts on güçlü Neva (degree 4) and keeps falling into the Hicaz cadence: Neva → Nim Hicaz → Dik Kürdi → Dügâh, crossing the augmented second every time.'),
('Turkish makam','Hicaz — augmented-second lick',T,'Hicaz',9,1,0,130,'4/4',
 '0A 1 2 1 0 1 2A 3 2 1S 0 0 7A 0 1 2S',
 'Zooms in on the first tetrachord: Dügâh, Dik Kürdi, Nim Hicaz. The jump between degrees 2 and 3 (12 komas) is the whole sound, played as a tight acid riff.'),
('Turkish makam','Hicaz — Hümayun-style turn',T,'Hicaz',9,1,0,120,'4/4',
 '0A 0 1 2A 3 4 3S 2 | 3A 4 5 4 3S 2 1 2 | 4A 3 5 4 3 2A 1S 0 | 1 2 1S 0 0A 0 7 0',
 'Two bars round Hüseyni and Acem above Neva, then the long Hicaz fall back to the karar. Hicaz-Hümayun and Hicaz-Uzzal both live near this line.'),
('Turkish makam','Saba — pressing the fourth',T,'Saba',9,1,0,116,'4/4',
 '0A 1 2 2 3A 2 1 2 2A 1 0 1 2 3S 2 1',
 'Karar A, güçlü Çargâh (degree 3). The line keeps reaching for the diminished fourth (degree 4) and falling back. Saba never feels at rest, so leave the tension unresolved.'),
('Turkish makam','Saba — two-bar lament',T,'Saba',9,1,0,112,'4/4',
 '2A 2 3 2 1 2 3S 4 | 3A 2 1 2 2S 1 0 1 | 2A 3 4 5 4A 3 2 3 | 2A 1S 0 1 0 0 _6 0',
 'Thirty-two steps. Leans on Çargâh, climbs through the Hicaz note to Neva, and sinks back. The phrase ends low under the karar, which is typical of Saba.'),
('Turkish makam','Kürdî — Phrygian acid',T,'Kürdî',9,1,0,132,'4/4',
 '0A 0 0 1S 0 0 7A 0 0 0 1S 0 3A 2 1S 0',
 'Karar A. The 4-koma second (about 91¢) sits right on the root, the darkest thing in the makam world, so it works naturally as acid techno. Slides fall onto the narrow second.'),
('Turkish makam','Nihâvend — leading tone',T,'Nihâvend',7,1,0,126,'4/4',
 '0A 2 4 7 6S 7A 4 2 0A 2 4 5 4S 3 2 1S',
 'Karar G, güçlü Neva (degree 5). A minor arpeggio, then the raised seventh (13-koma step) leads into the octave. It closes down through Çargâh → Kürdî → Dügâh and slides into Rast.'),
('Turkish makam','Karcığar — upper Hicaz',T,'Karcığar',9,1,0,128,'4/4',
 '0A 1 3 3 4A 5 4S 3 3A 4 5 6 5S 4 3 1',
 'Uşşak below, Hicaz above Neva. The riff climbs past güçlü Neva into the augmented second (degrees 5 and 6), then drops straight back through Uşşak.'),
('Turkish makam','Suzinak — two-bar',T,'Suzinak',7,1,0,124,'4/4',
 '0A 2 4 2 0 2 4 4A | 5 6 7A 6 5S 4 5 4 | 4A 5 6 5 4 3S 2 3 | 2A 1 2S 1 0 0 _4 0',
 'Rast below, Hicaz on Neva above. Bar 2 sits in the upper Hicaz (degrees 5–7); bars 3–4 come home through Rast. It sounds major-ish below and Hicaz above.'),
('Turkish makam','Nikriz — ostinato',T,'Nikriz',7,1,0,128,'4/4',
 '0A 1 2 3A 2 1 0 4 3A 2 3 4 3S 2 1S 0',
 'Karar G, güçlü Neva (degree 5). Circles the Nikriz augmented second between degrees 3 and 4, a Balkan/Roman flavour that loops well.'),
('Turkish makam','Uzzal — from Hüseyni',T,'Uzzal',9,1,0,124,'4/4',
 '4A 3 2 3 4 5S 4 3 2A 1 2 3S 2 1S 0 0',
 'Hicaz family with its centre moved up to Hüseyni (degree 5). Opens on Hüseyni and walks down through the Hicaz pentachord to Dügâh.'),
('Turkish makam','Segâh — inward',T,'Segâh',11,1,-.15,120,'4/4',
 '0A 0 1 2 1 0 7 0 2A 1 2 3S 2 1 0 0',
 'Karar Segâh (koma-flat B, Tune −15¢), güçlü Neva (degree 3). Small steps round the karar, a brief reach up to Hüseyni, and back. Calm and devotional.'),
('Turkish makam','Hüzzam — dark Hicaz on Neva',T,'Hüzzam',11,1,-.15,120,'4/4',
 '0A 2 3 4A 3 2 0 2 4A 5 4S 3 2A 1S 0 0',
 'Karar Segâh, güçlü Neva (degree 3). The Hicaz above Neva (degrees 4–5) gives it a darker drama than Segâh. The line goes up into it once, then sinks.'),
('Turkish makam','Mahur — bright run',T,'Mahur',7,1,0,128,'4/4',
 '0A 4 7 4 0 4 7A +2S 7 4 5 4 2A 1S 0 0',
 'Karar G, güçlü Neva (degree 5). The Turkish major, with 9-koma whole steps slightly wider than piano. Arpeggio up to the high third, then down the scale.'),
('Turkish makam','Hicazkâr — double Hicaz',T,'Hicazkâr',7,1,0,128,'4/4',
 '0A 0 7 0 6S 7 5 4A 3 2 1S 0 4A 2 1S 0',
 'Hicaz on Rast and again on Neva, so degree 7 pulls hard into the octave. The octave bounce sets it up, then the line descends through both augmented seconds.'),
('Turkish makam','Zirgüleli Hicaz — climb',T,'Zirgüleli Hicaz',9,1,0,128,'4/4',
 '0A 1S 2 3 2 1 0 7A 6 5 4S 3 2A 1 2S 1',
 'Hicaz on Dügâh and higher up. Starts on the karar, leaps to the octave, and falls through both augmented seconds, ending on Dik Kürdi to pull back into the downbeat.'),
# ---------------- Turkish usul ----------------
('Turkish usul (rhythm)','Rast — aksak 9/8',T,'Rast',7,1,0,138,'9/16 (2+2+2+3)',
 '0A 0 4A 3 2A 3 1A 0 0',
 'Aksak 9/8 grouped 2+2+2+3. An accent opens each group; the long last group lands on the karar. Rast in a Roman/Thracian dance groove.'),
('Turkish usul (rhythm)','Nihâvend — sofyan',T,'Nihâvend',7,1,0,118,'4/4',
 '0A 0 - 4 0A 0 - 4 0A 0 - 5 4A 3 2S 1',
 'Sofyan, the plain 4-beat usul (düm–tek–tek). Low düm on the karar, the teks answered by Neva. It suits şarkı-style Nihâvend.'),
('Turkish usul (rhythm)','Hicaz — düyek',T,'Hicaz',9,1,0,112,'4/4',
 '0A 0 3A 2 1 2 4A 3 0A 0 1 2 3A 2 1S 0',
 'Düyek (düm–tek–·–tek–düm–·–tek–·), the backbone of a lot of Turkish song. Dums sit on Dügâh and the teks reach into the Hicaz tetrachord.'),
('Turkish usul (rhythm)','Hüzzam — aksak semai 10/8',T,'Hüzzam',11,1,-.15,132,'10/8 (3+2+2+3)',
 '0A 0 2 2 1 0 2A 3 4 3 2A 1 2 3 4A 3 2 1 0 0',
 'Aksak semai, 10 beats grouped 3+2+2+3 (20 steps). Accents mark each group, and the long final group settles on the karar. This is the usul of many saz semaisi.'),
('Turkish usul (rhythm)','Saba — 7/8 (2+2+3)',T,'Saba',9,1,0,128,'7/8 (2+2+3)',
 '0A 1 2 1 2A 3 2 1 2A 1 0 1 2 1',
 'A 7-beat cycle grouped 2+2+3 (14 steps). The diminished fourth lands on the second beat and the long third beat sinks back to Çargâh.'),
('Turkish usul (rhythm)','Karcığar — 5/8 (3+2)',T,'Karcığar',9,1,0,136,'5/8 (3+2)',
 '0A 0 3 4 5 4 3A 1 0 1',
 'A limping 5/8 grouped 3+2 (10 steps). The long beat holds the karar, then the short beat flicks up into the upper Hicaz.'),
('Turkish usul (rhythm)','Uşşak — 11/8 (2+2+3+2+2)',T,'Uşşak',9,1,0,132,'11/8 (2+2+3+2+2)',
 '0A 0 1 0 3A 2 1 2 3A 4 3 2 1 0 1A 2 1 0 0A 1 0 0',
 'An 11-beat Balkan/Thracian cycle (22 steps). Uşşak in its comfortable middle range, with accents marking every group and the long middle group on Neva.'),
('Turkish usul (rhythm)','Hicazkâr — 6/8 (3+3)',T,'Hicazkâr',7,1,0,124,'6/8 (3+3)',
 '0A 0 7 0 6 7 5A 4 3 2 1S 0',
 'Fast 6/8 grouped 3+3 (12 steps). Octave jumps on the first beat, then the second beat falls through both Hicaz tetrachords to the karar.'),
('Turkish usul (rhythm)','Kürdî — 12/8 roll',T,'Kürdî',9,1,0,116,'12/8 (3+3+3+3)',
 '0A 0 1 0 0 7 0A 0 1 3 2 1 0A 0 1 0 0 7 3A 2 1 2 1 0',
 'Four triple beats (24 steps). Kürdî’s narrow second rolls on every beat, with a lift to the fourth in the last group.'),
# ---------------- Arabic maqam ----------------
('Arabic maqam','Bayati — ostinato',A,'Bayati',2,2,0,122,'4/4',
 '0A 1 2 1 0 1 3A 2 0A 1 2 3 4A 3 2S 1',
 'Tonic D, ghammaz G (degree 4). Revolves round E half-flat (degree 2), the heart of Bayati, then up to G and back down the jins.'),
('Arabic maqam','Bayati — two-bar taqsim line',A,'Bayati',2,2,0,116,'4/4',
 '0A 0 1 2 1 0 1 2 | 3A 3 2 3 4S 3 2 1 | 3A 4 5 4 3 2 3S 2 | 1A 2 1 0 1S 0 _6 0',
 'Thirty-two steps: like a short taqsim, it opens on the tonic, climbs to G, touches A and B♭, then comes back down through the half-flat E.'),
('Arabic maqam','Rast — neutral thirds',A,'Rast',0,2,0,124,'4/4',
 '0A 2 4 2 0 2 4 7A 6S 4 3 2 1A 2 1S 0',
 'Tonic C, ghammaz G (degree 5). The arpeggio puts E half-flat and B half-flat up front. Neither major nor minor: that is Rast.'),
('Arabic maqam','Hijaz — tight lick',A,'Hijaz',2,2,0,128,'4/4',
 '0A 1 2 1 0 7 0 1A 2 3 4S 3 2 1 2S 1',
 'Tonic D, ghammaz G (degree 4). Built round E♭–F♯, the augmented second, and ends on E♭ so it falls back into D each time.'),
('Arabic maqam','Saba — sorrow',A,'Saba',2,2,0,114,'4/4',
 '0A 1 2 3 2 1 2 2A 1 0 1 2 3A 2 1S 0',
 'Tonic D, ghammaz F (degree 3). Lingers on F and keeps leaning on G♭ above it. The most sorrowful of the maqamat.'),
('Arabic maqam','Sikah — tonic in between',A,'Sikah',4,2,-.5,120,'4/4',
 '0A 0 1 2A 1 0 7 0 2A 3 2 1 0A 1S 0 0',
 'Tonic E half-flat (Tune −50¢), ghammaz G (degree 3). The first step up is only three quarter tones, which you hear right at the start.'),
('Arabic maqam','Huzam — Hijaz on G',A,'Huzam',4,2,-.5,120,'4/4',
 '0A 2 3 4A 3 2 0 2 4A 5 4S 3 2A 1S 0 0',
 'Tonic E half-flat, ghammaz G (degree 3). Hijaz on G (G–A♭–B) above Sikah gives a darker turn in the middle of the bar.'),
('Arabic maqam','Nahawand — minor with a lift',A,'Nahawand',0,2,0,126,'4/4',
 '0A 2 4 2 0 2 4 7A 6S 7 5 4 3A 2 1S 0',
 'Tonic C, ghammaz G (degree 5). Harmonic-minor shape: B natural lifts into the octave, then a straight descent.'),
('Arabic maqam','Kurd — narrow second',A,'Kurd',2,2,0,130,'4/4',
 '0A 0 1S 0 0 3 1S 0 0A 0 1 2 3A 2 1S 0',
 'Tonic D, ghammaz G (degree 4). The semitone E♭ hugs the tonic: the Arabic cousin of Kürdî, dark and hypnotic.'),
('Arabic maqam','Ajam — bright',A,'Ajam',10,1,0,126,'4/4',
 '0A 2 4 7 4 2 0 4A 5 4 3 2 1A 0 1S 0',
 'Tonic B♭, ghammaz F (degree 5). The major-scale maqam, here as a bright arpeggio riff in the low register.'),
('Arabic maqam','Husseini — two-bar',A,'Husseini',2,2,0,120,'4/4',
 '4A 4 5 4 3 2 1 2 | 3A 4 5S 6 5 4 3 4 | 4A 3 2 1 2 3 2S 1 | 0A 1 2 1 0 0 _6 0',
 'Tonic D, ghammaz A (degree 5). Opens high around A with B half-flat above, then descends to the tonic through the half-flat E.'),
('Arabic maqam','Nawa Athar — double augmented',A,'Nawa Athar',0,2,0,124,'4/4',
 '0A 1 2 3S 4 3 2 1 4A 5 6S 7 6 5 4 2',
 'Tonic C, ghammaz G (degree 5). Two augmented seconds (E♭–F♯ and A♭–B): one lift in each half of the bar.'),
('Arabic maqam','Nikriz — Arabic',A,'Nikriz',0,2,0,126,'4/4',
 '0A 1 2 3A 2 1 0 4 3A 2 3 4 3S 2 1S 0',
 'Tonic C. The same line as the Turkish Nikriz ostinato, tuned in quarter tones: switch between them to hear the difference.'),
('Arabic maqam','Suznak — Rast meets Hijaz',A,'Suznak',0,2,0,124,'4/4',
 '0A 2 4 2 4A 5 6S 7 6 5 4 2 3A 2 1S 0',
 'Tonic C, ghammaz G (degree 5). E half-flat below, A♭–B above. The line passes from one colour to the other within a bar.'),
('Arabic maqam','Hijazkar — octave pull',A,'Hijazkar',0,2,0,128,'4/4',
 '0A 0 7 6S 7 4 5 4A 3 2 1S 0 4A 2 1S 0',
 'Tonic C, ghammaz G (degree 5). Hijaz on C and on G, so the octave is always pulling. Same idea as the Turkish Hicazkâr, in 24-TET.'),
('Arabic maqam','Jiharkah — bittersweet seventh',A,'Jiharkah',5,2,0,124,'4/4',
 '0A 2 4 5 6S 7 4 2 0A 2 4 6 5S 4 3 2',
 'Tonic F, ghammaz C (degree 5). Sounds like major until E half-flat (degree 7), a quarter tone low right under the octave.'),
# ---------------- Arabic iqa‘ ----------------
('Arabic iqa‘ (rhythm)','Rast — maqsum',A,'Rast',0,2,0,120,'4/4',
 '0A 0 2A 1 2 1 4A 2 0A 0 1 2 4A 3 2S 1',
 'Maqsum (dum–tek–·–tek–dum–·–tek–·), the most common Egyptian rhythm. Dums on C, teks jumping to the half-flat E and to G.'),
('Arabic iqa‘ (rhythm)','Bayati — wahda',A,'Bayati',2,2,0,110,'4/4',
 '0A 0 1 0 1 2 3A 2 1 0 4A 3 2 1 2 1',
 'Wahda: a slow 4/4 with one heavy dum and teks on the back half (steps 7 and 11). Lots of space; let the slide time breathe.'),
('Arabic iqa‘ (rhythm)','Hijaz — ayyoub',A,'Hijaz',2,2,0,128,'4/4',
 '0A 0 1 2A 0A 0 1 2A 0A 0 3 2A 1A 0 1 2A',
 'Ayyoub: a fast 2/4 trance rhythm (dum–·–dum–tek) used in zar ceremonies. Hypnotic, repetitive, very close to acid.'),
('Arabic iqa‘ (rhythm)','Nahawand — masmoudi kabir',A,'Nahawand',0,2,0,104,'4/4',
 '0A 0 2 2 0A 0 2 4 4 3 2 3 4A 3 2 1 | 0A 0 2 4 2 0 4 5 7A 6 5 4 3A 2 1S 0',
 'Masmoudi kabir, an 8-beat cycle (32 steps): dum–dum–·–tek–dum–·–tek–·. Two heavy dums open each half, so the bass line feels slow and grand.'),
('Arabic iqa‘ (rhythm)','Bayati — samai thaqil 10/8',A,'Bayati',2,2,0,118,'10/8 (3+2+2+3)',
 '0A 0 1 2 1 0 3A 2 1 2 3A 4 3 2 1A 2 1 0 0 1',
 'Samai thaqil, 10 beats (20 steps), the cycle of the classical sama‘i. Accents mark the 3+2+2+3 groups; the last group returns to the tonic.'),
('Arabic iqa‘ (rhythm)','Saba — jurjina 10/16',A,'Saba',2,2,0,124,'10/16 (3+2+2+3)',
 '0A 1 2 3A 2 2A 1 0A 1 2',
 'Jurjina, the Iraqi 10/16 groove (3+2+2+3), on Saba. It runs fast; the short beats press on G♭.'),
('Arabic iqa‘ (rhythm)','Kurd — fallahi',A,'Kurd',2,2,0,134,'4/4',
 '0A 1 0A 1 3A 1 0A 1 0A 1 0A 1 4A 3 1A 0',
 'Fallahi: the quick 2/4 village rhythm, a constant drive of dums. The Kurd semitone flickers between every hit.'),
('Arabic iqa‘ (rhythm)','Sikah — khaleeji',A,'Sikah',4,2,-.5,112,'4/4',
 '0A 0 1 2A 1 0 2A 1 0 1 3A 2 1A 0 1 0',
 'Khaleeji: the Gulf groove, with dotted accents (steps 1, 4, 7, 11, 14) and a lazy swing. Try Swing at 20–30%.'),
]

tok = re.compile(r'^([_+]?)(\d+)([AS]*)$')
def parse(s):
    out = []
    for t in s.replace('|', ' ').split():
        if t == '-': out.append({'m': 'r'})
        elif t == '~': out.append({'m': 't'})
        else:
            m = tok.match(t)
            if not m: raise ValueError('bad token ' + t)
            o = 1 if m.group(1) == '+' else -1 if m.group(1) == '_' else 0
            out.append({'m': 'n', 'd': int(m.group(2)), 'a': 'A' in m.group(3), 's': 'S' in m.group(3), 'o': o})
    return out

BAR = {'4/4': 16, '9/16 (2+2+2+3)': 9, '10/8 (3+2+2+3)': 20, '7/8 (2+2+3)': 14, '5/8 (3+2)': 10,
       '11/8 (2+2+3+2+2)': 22, '6/8 (3+3)': 12, '12/8 (3+3+3+3)': 24, '10/16 (3+2+2+3)': 10}
SCALES = json.load(open(sys.argv[1])) if len(sys.argv) > 1 else None

js = []; names = set(); err = 0
for g, n, sy, mk, tn, to, tune, bpm, ts, steps, d in P:
    st = parse(steps); L = len(st)
    if ts not in BAR: print('meter?', n, ts); err += 1
    elif L % BAR[ts]: print('len not whole bars', n, L, ts); err += 1
    if L > 64: print('too long', n); err += 1
    if n in names: print('dup', n); err += 1
    names.add(n)
    if SCALES and mk not in SCALES[sy]: print('no scale', n, mk); err += 1
    for i, x in enumerate(st):
        if x['m'] == 'n' and not (0 <= x['d'] <= 14): print('deg', n, i); err += 1
        if x['m'] == 't' and (i == 0 or st[i-1]['m'] == 'r'): print('tie after rest', n, i); err += 1
    if st[0]['m'] != 'n' or st[0]['d'] != 0 and g.startswith('Arabic maqam') is False and False: pass
    def f(x):
        if x['m'] == 'r': return 'R()'
        if x['m'] == 't': return 'T()'
        return f"N({x['d']},{1 if x['a'] else 0},{1 if x['s'] else 0},{x['o']})"
    js.append("{g:%s,n:%s,sys:'%s',mk:%s,tn:%d,to:%d,tune:%s,bpm:%d,len:%d,ts:%s,\n s:[%s],\n d:%s}" % (
        json.dumps(g, ensure_ascii=False), json.dumps(n, ensure_ascii=False), sy, json.dumps(mk, ensure_ascii=False), tn, to,
        repr(tune), bpm, L, json.dumps(ts), ','.join(f(x) for x in st), json.dumps(d, ensure_ascii=False)))
print(f'{len(P)} patterns, {err} errors', file=sys.stderr)
if not err: open('/tmp/pre51.js', 'w', encoding='utf8').write(',\n'.join(js))
sys.exit(1 if err else 0)
