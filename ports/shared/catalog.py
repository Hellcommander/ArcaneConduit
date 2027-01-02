"""Generate an immutable C++ catalog from the digest-validated source tables.

IDs, spell editor names, costs, component payloads and complete raw option
documents remain available. No target-game record IDs or fabricated costs.
"""
import json
import math

def j(v):
    return json.dumps(v,ensure_ascii=True,separators=(",",":"),allow_nan=False)
def literal(v):
    # C++ UTF-8 byte escaping, not universal character names (surrogates are
    # invalid). Octal is fixed-width, including adjacent ASCII digits.
    return '"' + ''.join(chr(c) if 32<=c<127 and c not in (34,92) else '\\%03o'%c for c in str(v).encode('utf-8')) + '"'
def num(x, default=0):
    if x is None: x=default
    if type(x) not in (int,float) or not math.isfinite(x): raise ValueError("Invalid number in catalog")
    return repr(float(x))

def generate(db,parts,out):
    # Record types live in SpellRuntime.hpp. Each rune retains original raw
    # JSON (including unsupported modifier/trigger parameters). Dynamic preset
    # cost isn't in SpellDB, so it must be supplied by a verified cost adapter.
    rows=[]
    for f in db['forms']:
        p=parts['presets'][f['rune']]
        effects=parts['payloads'][p['payload']]
        rows.append((1,f['rune'],f['name'],f['spellEditorID'],f['cost'],1,0,"","","",0,0,0,0,"",p['school'],p['material'],effects,parts['patterns'][p['pattern']],f))
    for kind,table in [(2,'elements'),(3,'modifiers'),(4,'triggers')]:
        for r in db[table]:
            rows.append((kind,r['rune'],r['name'],'',0,r.get('costMult') or 1,r.get('extraProjectiles') or 0,
                         r.get('payloadSpell') or r.get('addSpell') or '',r.get('overrideSpell') or '',r.get('kind') or '',
                         r.get('delay') or 0,r.get('repeats') or 0,r.get('threshold') or 0,r.get('consume') or 0,
                         r.get('rank') or '', '', '', [],[],r))
    arch={r['edid']:r['key'] for r in db['archetypes']}
    for key,(name,layers,spec) in db.get('dynamicPresets',{}).items():
        effects=[[arch[e[0]],e[1],0,e[2]] for e in spec.get('effects',[])]
        rows.append((5,key,name,'',0,1,0,'','','',0,0,0,0,'',spec.get('school',''),spec.get('material',''),effects,[],[name,layers,spec]))
    ids=[r[1] for r in rows]
    if len(ids)!=len(set(ids)): raise ValueError("Duplicate canonical rune")
    lines=['// Generated; do not edit.','// SPDX-License-Identifier: GPL-3.0-or-later','#pragma once','#include "SpellRuntime.hpp"','namespace ACport {','namespace CatalogData {',
           'struct Fx { const char* key; double magnitude,area,duration; };',
           'struct Row { int kind; const char *id,*name,*edid; double cost,mult; int extra; const char *added,*over,*trigger; double delay; int repeats; double threshold,consume; const char *rank,*school,*material; std::size_t fxStart,fxCount,patStart,patCount; const char* raw; };']
    fxrows=[]; patrows=[]; rowlines=[]
    for kind,key,name,edid,cost,mult,extra,add,override,trig,delay,repeats,threshold,consume,rank,school,material,effects,patterns,raw in rows:
        offsets=[len(fxrows),len(effects),len(patrows),len(patterns)]
        fxrows += ['{'+','.join([literal(e[0]),*(num(n) for n in e[1:])])+'},' for e in effects]
        patrows += [literal(s)+',' for s in patterns]
        vals=[str(kind),literal(key),literal(name),literal(edid),num(cost),num(mult),str(int(extra)),literal(add),literal(override),literal(trig),num(delay),str(int(repeats)),num(threshold),num(consume),literal(rank),literal(school),literal(material),*map(str,offsets),literal(j(raw))]
        rowlines.append('{'+','.join(vals)+'},')
    lines+=['inline constexpr Fx effects[]={']+fxrows+['{"",0,0,0}};', 'inline constexpr const char* patterns[]={']+patrows+['""};','inline constexpr Row rows[]={']+rowlines+['};','}']
    lines+=['inline const Catalog& BuiltinCatalog() {','static const Catalog catalog([] { std::vector<Rune> v; v.reserve(sizeof(CatalogData::rows)/sizeof(CatalogData::Row));',
            'for(auto& r:CatalogData::rows) { Rune rune{r.kind,r.id,r.name,r.edid,r.cost,r.mult,r.extra,r.added,r.over,r.trigger,r.delay,r.repeats,r.threshold,r.consume,r.rank,r.school,r.material,{},{},r.raw};',
            'for(std::size_t i=r.fxStart;i<r.fxStart+r.fxCount;++i){auto& e=CatalogData::effects[i];rune.effects.push_back({e.key,e.magnitude,e.area,e.duration});}',
            'for(std::size_t i=r.patStart;i<r.patStart+r.patCount;++i)rune.patterns.emplace_back(CatalogData::patterns[i]);',
            'v.push_back(std::move(rune));} return v;}()); return catalog; }','}']
    out.write_text('\n'.join(lines)+'\n',encoding='utf-8')
