"""Check every entry in the merged native source, compiled plugin and test."""
from pathlib import Path
from roster import routes
D=Path(__file__).resolve().parent
root=D.parents[2]
header=(root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/SummonActors.h').read_text()
test=(D.parent/'ArcaneSummons/route_test.cpp').read_text()
dll=(root/'Build/FluxConstruct/Native/SFSE/Plugins/MadScience.dll').read_bytes()
for spell,base,scale,name,newscale in routes:
    row='{ "'+spell+'", "Arc_NPC_'+base+'", '+scale+', "Arc_NPC_'+name+'", '+newscale+' }'
    assert header.count(row)==1,spell
    assert 'Find("Arc_Spell_Flux'+spell+'")' in test,spell
    assert ('Arc_NPC_'+name).encode() in dll,name
    assert spell.encode() in dll,spell
print('Native summon routes checked:',len(routes))

