"""Plan normalized plugin records without copying load-order-dependent IDs.

Input is a reviewed JSON export made with a game-aware record reader, e.g.
Mutagen's Starfield API. The raw original plugin remains the source of truth.
"""
import re
from shared.incremental import key
VIRTUAL={"SPEL","MGEF","AVIF","KYWD","GLOB"}
SHARED={"PROJ","EXPL","HAZD","ARTO","MATO","MSWP","STAT","ACTI","SOUN","SNDR","LIGH","TXST"}
PERSISTENT={"WEAP","ARMO","NPC_","QUST","CELL","WRLD","PACK","COBJ","PERK","LVLI"}
def plan(records,target,existing=None,budget=2048):
    if records.get("version")!=1 or records.get("game")!="starfield":
        raise ValueError("Expected normalized Starfield export version 1")
    if type(budget)!=int or budget<0: raise ValueError("Invalid record budget")
    existing=existing or {}
    out={}; seen=set()
    for row in records["records"]:
        plugin=row["plugin"]; form=row["formKey"]; typ=row["type"]
        if not isinstance(plugin,str) or not plugin or not isinstance(form,str) or not form or not re.fullmatch(r"[A-Z0-9_]{4}",typ):
            raise ValueError("Invalid source record identity")
        identity=key([plugin.casefold(),form.casefold()])
        if identity in seen: raise ValueError("Duplicate source record definition")
        seen.add(identity)
        # The user-supplied map must refer to a verified target-game binding.
        binding=existing.get(identity)
        policy="supplied-target-reference-review" if binding else ("virtual-handler-candidate" if typ in VIRTUAL else
               "shared-resource-candidate" if typ in SHARED else "persistent-record-review" if typ in PERSISTENT else "manual-review")
        out[identity]={"source":row,"policy":policy,"binding":binding,"numericId":None}
    counts={}
    for r in out.values():counts[r["policy"]]=counts.get(r["policy"],0)+1
    review=counts.get("persistent-record-review",0)+counts.get("shared-resource-candidate",0)
    return {"version":1,"target":target,"source":records.get("source"),"records":out,"counts":counts,
            "candidateBudget":budget,"candidateRecordCount":review,"withinBudget":review<=budget,
            "note":"A candidate is not a translated record; links and unknown fields retained for authoring. No IDs assigned or plugin flags changed."}
