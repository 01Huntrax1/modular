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
TARGETS={
 'fx':  ('NjoFxGen.h','njofx','NjoFxCore','fxRunSlot,fxSetType,fxInit,fxResetSlot,fxDerive,fxGateInit,fxExSet,fxWetSet,fxEnvSetP,eqLoad,vzInit,cvInit,tblDefault'),
 'src': ('NjoSrcGen.h','njofx','NjoSrcCore','terSet,terNoteOn,terStep,junoStep,kickSet,kickNoteOn,kickStep,jpSet,jpNoteOn,jpStep,adSet,adNoteOn,adStep,swSet,swNoteOn,swStep,bpSet,bpNoteOn,bpStep,spSet,spNoteOn,spStep,grSet,grNoteOn,grStep,wtStep,wtFrameLen,wtStartBuild,wtBuildTick,uniGeneric,phySet,opSet,updateWtUni,resetWtUni,uniGenReset,oscRebuild,spInvalidate'),
 'seq': ('NjoSeqGen.h','njofx','NjoSeqCore','arpTick,arpPress,arpRelease'),
}
SEQ_IDS=[(5200,5264),(5500,5691),(5710,5740),(5750,5759),(5800,6257),(6300,6374),(6400,6687),(6700,6999),(15000,15399)]
def seq_id(n): return any(a<=n<=b for a,b in SEQ_IDS)
OUT,NS,CORE,rootlist=TARGETS[sys.argv[3] if len(sys.argv)>3 else 'fx']
roots=rootlist.split(',')
if CORE=='NjoSrcCore':
    # Vorgaben der Klangerzeuger aus init(): die Schleife ueber die sechs Oszillator-Slots
    ini=next(it for it in defs['init'] if it.startswith('void init'))
    a=ini.index('for (int io = 0; io < 6; ++io)'); b=ini.index('{',a)
    it='void srcInit()\n{\n    '+ini[a:match(ini,b)+1]+'\n}'
    items.append(it); defs['srcInit']=[it]; roots.append('srcInit')
HOOKS=set()
if CORE=='NjoSeqCore':
    HOOKS={'voiceNoteOn','voiceNoteOff'}   # Noten gehen an die Buchsen des Moduls
    roots+=[k for k in defs if re.fullmatch(r'param\d+',k) and seq_id(int(k[5:]))]
need=[]; seen=set(HOOKS); q=list(roots)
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
    s=s.replace('std::notes::noteToFrequency','noteHz').replace('processor.frequency','sampleRate').replace('processor.period','period')
    s=re.sub(r'\bfloat<(\d)>',r'F\1',s)
    s=re.sub(r'\bfloat64\b','double',s); s=re.sub(r'\bint64\b','i64',s); s=re.sub(r'\bint32\b','int',s)
    s=re.sub(r'\bloop\s*\(([^{;]*)\)\s*(?=[{\w])',lambda m:'for (int _l = 0, _n = (%s); _l < _n; ++_l) '%m[1],s)
    s=re.sub(r'\bloop\b',' for (;;) ',s)
    s=re.sub(r'(?<![\w.])(?:const\s+)?(float|int|double|F2|bool|i64)\[(\w+)\]\s*(&)?\s+(\w+)(?=\s*[;,)=])',lambda m:'%s<%s, %s>%s %s'%('LArr',m[1],m[2],m[3] or '',m[4]),s) if not re.match(r'(const\s+)?\w+\[[^\]]+\][^{]*;$',s,re.S) else s
    s=re.sub(r'(L?Arr<[^>]+>\s+\w+)\s*=\s*\(([^;]*)\);',lambda m:'%s {{ %s }};'%(m[1],m[2]),s)
    s=re.sub(r'\b(fxViz|seqPos)\s*<-[^;]*;',';',s)
    s=re.sub(r'\blet\b','const auto',s); s=re.sub(r'(?<![\w.])var\b','auto',s)
    return s
structs=[];mem=[];funcs=[]
for it in need:
    c=conv(it)
    head=c.split('{')[0].split('=')[0]
    if c.startswith('struct '):
        c=re.sub(r'(?m)^(\s*)([A-Za-z_]\w*)\[(\w+)\]\s+(\w+)\s*;',r'\1LArr<\2, \3> \4;',c)
        structs.append(c+';'); continue
    if c.startswith('event '):
        funcs.append('void '+c[6:]); continue
    if '(' in head: funcs.append(c); continue
    if CORE=='NjoSrcCore': c=c.replace('Voice[8] voices;','Voice[1] voices;')   # ein Modul = eine Stimme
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
                    if CORE=='NjoFxCore': size=max(256,(size+31)//32)
                    if nm=='fxArena': size=196608
                    if nm=='tblBuf': size=1212416
                    if CORE=='NjoSrcCore':   # ein Modul = Slot 0, dessen Bereich muss ganz hineinpassen
                        size={'smpBuf':524288,'smBufR':524288,'wtBuf':524288,'wtMip':1048576}.get(nm,size)
                    if nm=='fxPd': size=32768
                    p=1
                    while p<size:p*=2
                    sz2=str(size if nm in ('fxArena','tblBuf') else p)
                else: sz2=sz
                mem.append('Arr<%s, %s> %s;'%(ty,sz2,nm))
        continue
    mem.append(c)
open(dest+'/'+OUT,'w').write('\n'.join(['// Erzeugt von tools/njo/transpile.py aus patch_fx/Eisenpuls_Synth.cmajor (Njohrr FX). Nicht von Hand aendern.','#pragma once','#include "NjoPrelude.h"','namespace '+NS+' {','using namespace njom;']+structs+['struct %s : NjoBase {'%CORE]+(['std::function<void (int, float)> onNote;','std::function<void (int)> offNote;','void voiceNoteOn (int n, float v) { onNote (n, v); }','void voiceNoteOff (int n) { offNote (n); }',
    'void set (int id, float v)\n{\n    switch (id)\n    {\n'+''.join('    case %s: param%s (v); break;\n'%(k,k) for k in sorted(int(x[5:]) for x in roots if x.startswith('param') and x in defs))+'    default: break;\n    }\n}'] if CORE=='NjoSeqCore' else [])+(['float noteHz (int n) const { return 440.0f * std::pow (2.0f, (n - 69) / 12.0f); }'] if CORE=='NjoSrcCore' else [])+mem+funcs+['};','} // namespace '+NS])+'\n')

# ------------------------------------------------------------------ Typtabelle

def source_types():
    """Regler der Klangerzeuger (Name, Bereich, Vorgabe, Auswahl) aus NjoData.gen.cpp, Zuordnung aus den Events."""
    P=open(repo+'/patch_fx/Eisenpuls_Synth.cmajor').read()
    G=open(repo+'/native_ui/NjoData.gen.cpp').read()
    bodies={m[1]:m[2] for m in re.finditer(r'void (mod[pq]\d+)\s*\(float v\)\s*\{(.*?)\}',P)}
    def expand(m):
        b=re.search(r'(mod[pq]\d+) \(clamp',m[0])
        return 'event param%s (float v) {%s}'%(m[1],bodies.get(b[1],'') if b else '')
    P=re.sub(r'event param(\d+) \(float v\) \{ gen2?Base[^\n]*',expand,P)
    specs={}
    for m in re.finditer(r'Spec \{ (\d+), NJ_S\("OSC 1 ([^"]*)"\), ([^,]+), ([^,]+), ([^,]+), NJ_S\("([^"]*)"\), NJ_S\("([^"]*)"\), \{([^}]*)\}',G):
        specs[int(m[1])]=(m[2],float(m[3]),float(m[4]),float(m[5]),m[6],re.findall(r'NJ_S\("([^"]*)"\)',m[8]))
    by=collections.defaultdict(list)
    for m in re.finditer(r'event param(\d+)\s*\(float v\)\s*\{\s*(\w+)Set\s*\(0,\s*(\d+),\s*v\);',P):
        if int(m[1]) in specs: by[m[2]].append((int(m[3]),specs[int(m[1])]))
    o=['// Erzeugt von tools/njo/transpile.py aus native_ui/NjoData.gen.cpp. Nicht von Hand aendern.','#pragma once','namespace njofx {',
       'struct NjoSrcParam { int index; const char* name; float lo, hi, def; const char* unit; const char* choices[48]; };']
    for k,l in sorted(by.items()):
        if k in ('fxEx','fxWet'): continue
        o.append('static const NjoSrcParam kSrc_%s[] = {'%k)
        for j,(name,lo,hi,d,unit,ch) in sorted(l):
            name=name.replace(' −',' -').replace('−','-')
            o.append('    { %d, "%s", %rf, %rf, %rf, "%s", { %s } },'%(j,name,lo,hi,d,unit,', '.join('"%s"'%c.replace('−','-') for c in ch[:47]) or 'nullptr'))
        o.append('};')
    o.append('} // namespace njofx')
    open(dest+'/NjoSrcTypes.h','w').write('\n'.join(o)+'\n')
def seq_types():
    G=open(repo+'/native_ui/NjoData.gen.cpp').read()
    o=['// Erzeugt von tools/njo/transpile.py aus native_ui/NjoData.gen.cpp. Nicht von Hand aendern.','#pragma once','namespace njofx {',
       'struct NjoSeqParam { int id; float lo, hi, def; };','static const NjoSeqParam kSeqParams[] = {']
    for m in re.finditer(r'Spec \{ (\d+), NJ_S\("[^"]*"\), ([^,]+), ([^,]+), ([^,]+),',G):
        if seq_id(int(m[1])) and int(m[1]) in have: o.append('    { %s, %rf, %rf, %rf },'%(m[1],float(m[2]),float(m[3]),float(m[4])))
    o+=['};','} // namespace njofx']
    open(dest+'/NjoSeqTypes.h','w').write('\n'.join(o)+'\n')
if CORE=='NjoSeqCore':
    have={int(x[5:]) for x in roots if x.startswith('param') and x in defs}
    seq_types()
if CORE=='NjoSrcCore': source_types()
if CORE!='NjoFxCore': sys.exit(0)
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
