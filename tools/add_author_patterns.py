#!/usr/bin/env python3
"""Add friends' shared MICRODOSE pattern codes (MD1.…) to the built-in "Authors" section.
Usage: python3 tools/add_author_patterns.py <pattern files, folders or text files with codes>...
(e.g. a folder full of "… (MICRODOSE pattern).json" files your friends sent)
Rewrites web/microdose.html; then run tools/make_plugin_ui.py as usual."""
import base64, json, re, sys

def fnv(t):
    h = 0x811c9dc5
    b = t.encode('utf-16-le')
    for i in range(0, len(b), 2):
        h ^= b[i] | (b[i + 1] << 8)
        h = (h * 16777619) & 0xffffffff
    s, d = '', '0123456789abcdefghijklmnopqrstuvwxyz'
    while True:
        s = d[h % 36] + s; h //= 36
        if h == 0: return s.rjust(7, '0')

def decode(code):
    m = re.fullmatch(r'MD1\.([A-Za-z0-9_-]+)\.([0-9a-z]{7})', code)
    raw = m.group(1).replace('-', '+').replace('_', '/'); raw += '=' * (-len(raw) % 4)
    j = base64.b64decode(raw).decode('utf-8')
    if fnv(j) != m.group(2): raise ValueError('checksum mismatch (code changed or cut off)')
    o = json.loads(j); d = o['d']; p = d['pat']
    steps = []
    for k in p['s'].split():
        if k == '-': steps.append('R()'); continue
        if k == '~': steps.append('T()'); continue
        t = re.fullmatch(r'(\d+)(A?)(S?)(\+{0,2}|_{0,2})', k)
        if not t: raise ValueError('bad step ' + k)
        o_ = len(t.group(4)) * (1 if t.group(4)[:1] == '+' else -1)
        steps.append(f"N({int(t.group(1))},{1 if t.group(2) else 0},{1 if t.group(3) else 0},{o_})")
    name = re.sub(r'[\x00-\x1f<>]', '', o.get('n', 'Untitled')).strip()[:40] or 'Untitled'
    auth = re.sub(r'[\x00-\x1f<>]', '', o.get('a', 'Anonymous')).strip()[:32] or 'Anonymous'
    return ("{g:'Authors',n:%s,sys:%s,mk:%s,tn:%d,to:%d,tune:%s,bpm:%d,len:%d,ts:%s,\n s:[%s],\n d:%s}" % (
        json.dumps(name + ' · by ' + auth, ensure_ascii=False), json.dumps(d['sys']), json.dumps(d['mk'], ensure_ascii=False),
        int(d['tn']), int(d['to']), repr(float(d.get('tune') or 0)), int(d.get('bpm') or 128), int(p['len']), json.dumps(p.get('ts') or '4/4'),
        ','.join(steps), json.dumps('A pattern by ' + auth + '.', ensure_ascii=False))), name + ' · by ' + auth

import os
text = ''
for a in sys.argv[1:]:
    paths = [os.path.join(r, f) for r, _, fs in os.walk(a) for f in fs] if os.path.isdir(a) else [a]
    for q in paths:
        if os.path.getsize(q) <= 65536:
            try: text += '\n' + open(q, encoding='utf-8').read()
            except UnicodeDecodeError: pass
codes = re.findall(r'MD1\.[A-Za-z0-9_-]+\.[0-9a-z]{7}', re.sub(r'\s+', '', text))
html = open('web/microdose.html', encoding='utf-8').read()
marker = '\n];\nPRE.forEach(p=>{p.ts=ensureTs('
entries = []
for c in codes:
    try:
        e, label = decode(c)
        if json.dumps(label, ensure_ascii=False) in html or any(json.dumps(label, ensure_ascii=False) in x for x in entries): print('skip (already added):', label); continue
        entries.append(e); print('added:', label)
    except Exception as ex:
        print('REJECTED:', c[:24] + '…', ex)
if entries:
    html = html.replace(marker, ',\n' + ',\n'.join(entries) + marker, 1)
    open('web/microdose.html', 'w', encoding='utf-8').write(html)
print(len(entries), 'pattern(s) added')
