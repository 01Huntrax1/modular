#!/usr/bin/env python3
"""Uebertraegt den Effekt-Teil von Njohrr (Cmajor) nach C++.

    python3 transpile.py <njhorr-Checkout> <Zielordner>

Schreibt NjoFxGen.h (DSP) und NjoFxTypes.h (Namen, Betriebsarten, Vorgaben).
"""
import re,sys,collections
repo,dest=sys.argv[1],sys.argv[2]
src=open(repo+'/patch_fx/Eisenpuls_Synth.cmajor').read()
src=re.sub(r'/\*.*?\*/','',src,flags=re.S); src=re.sub(r'//[^\n]*','',src)
i=src.index('processor Eisenpuls_Synth'); i=src.index('{',i)+1
def match(s,i):
    o=s[i]; c={'{':'}','(':')','[':']'}[o]; d=0
    while True:
        if s[i]==o:d+=1
        elif s[i]==c:
            d-=1
            if d==0:return i
        i+=1
items=[]; n=len(src); start=i; depth=0
while i<n:
    ch=src[i]
    if ch in '([': i=match(src,i)+1; continue
    if ch==';': items.append(src[start:i+1].strip()); i+=1; start=i; continue
    if ch=='{':
        e=match(src,i); head=src[start:i]
        if '=' in head and '(' not in head.split('=')[0]: i=e+1; continue
        items.append(src[start:e+1].strip()); i=e+1
        if i<n and src[i]==';': i+=1
        start=i; continue
    if ch=='}': break
    i+=1
defs=collections.defaultdict(list)
for it in items:
    head=it.split('{')[0].split('=')[0]
    if it.startswith(('struct ','namespace ')): names=[it.split()[1]]
    elif it.startswith(('input ','output ','node ','connection')): continue
    elif it.startswith('event '): names=[re.match(r'event\s+(\w+)',it)[1]]
    elif '(' in head: names=[re.search(r'(\w+)\s*\(',head)[1]]
    else:
        h=head.rstrip(';').strip()
        parts=[p.strip() for p in h.split(',')]
        names=[re.findall(r'\w+',p)[-1] for p in parts if re.findall(r'\w+',p)]
    for nm in names: defs[nm].append(it)
roots='fxRunSlot,fxSetType,fxInit,fxResetSlot,fxDerive,fxGateInit,fxExSet,fxWetSet,fxEnvSetP,eqLoad,vzInit,cvInit,tblDefault'.split(',')
need=[]; seen=set(); q=list(roots)
while q:
    nm=q.pop()
    if nm in seen or nm not in defs: continue
    seen.add(nm)
    for it in defs[nm]:
        if it not in need: need.append(it)
        q+=re.findall(r'(?<![\.\w])([A-Za-z_]\w*)',it)
order={it:k for k,it in enumerate(items)}
need.sort(key=order.get)
print(len(items),'items,',len(need),'needed,',sum(x.count('\n') for x in need),'lines',file=sys.stderr)
big={'float':0}
def arrays(s):
    return s
SHARED=re.compile(r'^(sfxCos|sfxSin|sfxWin|sfxRev|sfxZr|sfxZi|sfxXr|sfxXi|sfxOr|sfxOi|ftxCos|ftxSin|ftxWin|ftxRev|ftxZr|ftxZi|ftxG|fxGate|csTmp|teqP|cv)')
def conv(s):
    s=s.replace('processor.frequency','sampleRate').replace('processor.period','period')
    s=re.sub(r'\bfloat<(\d)>',r'F\1',s)
    s=re.sub(r'\bfloat64\b','double',s); s=re.sub(r'\bint64\b','i64',s); s=re.sub(r'\bint32\b','int',s)
    s=re.sub(r'\bloop\s*\(([^{;]*)\)\s*(?=[{\w])',lambda m:'for (int _l = 0, _n = (%s); _l < _n; ++_l) '%m[1],s)
    s=re.sub(r'\bloop\b',' for (;;) ',s)
    s=re.sub(r'(?<![\w.])(?:const\s+)?(float|int|double|F2|bool|i64)\[(\w+)\]\s*(&)?\s+(\w+)(?=\s*[;,)=])',lambda m:'%s<%s, %s>%s %s'%('LArr',m[1],m[2],m[3] or '',m[4]),s) if not re.match(r'(const\s+)?\w+\[[^\]]+\][^{]*;$',s,re.S) else s
    s=re.sub(r'(L?Arr<[^>]+>\s+\w+)\s*=\s*\(([^;]*)\);',lambda m:'%s {{ %s }};'%(m[1],m[2]),s)
    s=re.sub(r'\bfxViz\s*<-[^;]*;',';',s)
    s=re.sub(r'\blet\b','const auto',s); s=re.sub(r'(?<![\w.])var\b','auto',s)
    return s
structs=[];mem=[];funcs=[]
for it in need:
    c=conv(it)
    head=c.split('{')[0].split('=')[0]
    if c.startswith('struct '): structs.append(c+';'); continue
    if c.startswith('event '):
        funcs.append('void '+c[6:]); continue
    if '(' in head: funcs.append(c); continue
    m=re.match(r'(const\s+)?(\w+)\[([^\]]+)\]\s*(.*);$',c,re.S)
    if m:
        cst,ty,sz,rest=m.groups()
        if '=' in rest:
            nm,val=rest.split('=',1); val=val.strip()
            assert val.startswith('(')
            mem.append('Arr<%s, %s> %s {{ %s }};'%(ty,sz,nm.strip(),val[1:-1]))
        else:
            for nm in rest.split(','):
                nm=nm.strip()
                try: size=eval(sz)
                except Exception: size=None
                if size and size>=256 and not SHARED.match(nm) and cst is None:
                    size=max(256,(size+31)//32)
                    if nm=='fxArena': size=196608
                    if nm=='tblBuf': size=1212416
                    if nm=='fxPd': size=32768
                    p=1
                    while p<size:p*=2
                    sz2=str(size if nm in ('fxArena','tblBuf') else p)
                else: sz2=sz
                mem.append('Arr<%s, %s> %s;'%(ty,sz2,nm))
        continue
    mem.append(c)
open(dest+'/NjoFxGen.h','w').write('\n'.join(['// Erzeugt von tools/njo/transpile.py aus patch_fx/Eisenpuls_Synth.cmajor (Njohrr FX). Nicht von Hand aendern.','#pragma once','#include "NjoPrelude.h"','namespace njofx {','using namespace njom;']+structs+['struct NjoFxCore : NjoBase {']+mem+funcs+['};','} // namespace njofx'])+'\n')

# ------------------------------------------------------------------ Typtabelle
g=open(repo+'/native_ui/NjoData.gen.cpp').read()
g=g[g.index('static void fxTypes_0'):]
def strs(x): return re.findall(r'NJ_S\("((?:[^"\\]|\\.)*)"\)',x)
def top(s):
    out=[];d=0;cur='';q=False
    for ch in s:
        if ch=='"': q=not q
        if not q:
            if ch in '{(':d+=1
            if ch in '})':d-=1
            if ch==',' and d==0: out.append(cur.strip()); cur=''; continue
        cur+=ch
    if cur.strip(): out.append(cur.strip())
    return out
types=[]
for m in re.finditer(r'FxType \{',g):
    e=match(g,m.end()-1); f=top(g[m.end():e])
    ps=[]
    for p in top(f[4][1:-1]):
        a=top(p[1:-1]); ps.append((strs(a[0])[0], float(a[2].rstrip('f'))))
    types.append((strs(f[0])[0],float(f[1].rstrip('f')),strs(f[2]),ps))
# keine Herstellernamen auf den Frontplatten
def clean(x):
    for a,b in [(' (Jupiter)',''),(' (Prophet)',''),(' (303)',''),('Korg35','K35'),('MackEQ','Desk EQ')]: x=x.replace(a,b)
    return '"%s"'%x
o=['// Erzeugt von tools/njo/transpile.py aus native_ui/NjoData.gen.cpp. Nicht von Hand aendern.','#pragma once','namespace njofx {',
   'struct NjoParamDef { const char* name; float def; };',
   'struct NjoTypeDef { const char* name; float mix; const char* modes[48]; NjoParamDef params[6]; };','static const NjoTypeDef kTypes[] = {']
for n,mix,modes,ps in types:
    o.append('    { %s, %rf, { %s }, { %s } },'%(clean(n),mix,', '.join(map(clean,modes)) or 'nullptr',', '.join('{ %s, %rf }'%(clean(a),d) for a,d in ps)))
o+=['};','} // namespace njofx']
open(dest+'/NjoFxTypes.h','w').write('\n'.join(o)+'\n')
