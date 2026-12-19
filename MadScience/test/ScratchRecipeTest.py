"""Run from an MSVC developer prompt. Exercise the production parser with a tiny catalog."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = root / "plugins/ArcaneConduit/src"
includes = root.parents[1] / "SFMAG/tools/vendor/deps/json/single_include"
with tempfile.TemporaryDirectory(dir=root.parents[1] / "Build") as folder:
    work = Path(folder)
    for name in ("SpellCraft.cpp", "SpellCraft.h", "KnifeCarrier.h"):
        (work / name).write_bytes((src / name).read_bytes())
    (work / "Config.h").write_text(r"""
#pragma once
#include <string>
#include <vector>
namespace ARC {
struct FormDef { std::string spellEditorID, displayName, school, material; float essenceCost; };
struct ModifierDef { std::string displayName; };
struct Config {
    const std::vector<ModifierDef>& Modifiers() const {
        static const std::vector<ModifierDef> empty;
        return empty;
    }
    static const Config& Get() { static Config c; return c; }
    const std::vector<FormDef>& Forms() const {
        static std::vector<FormDef> forms{{"Other", "Other", "Ice", "Frost", 10}};
        return forms;
    }
};
enum class TriggerKind { kPeriodic=2, kOnDistance, kOnLowEssence, kOnDurability, kTotal=15 };
struct TriggerDef {
    TriggerKind kind{}; std::string displayName; int repeats{};
    float delaySeconds{}, threshold{}, consumePercent{}, capacity{};
};
}
""")
    (work / "SpellDB.h").write_text(r"""
#pragma once
#include "Config.h"
namespace ARC::SpellDB {
struct Effect { std::string mgef; float magnitude, area; int duration; };
struct FormSpec {
    std::string rune, spellEditorID, name, delivery, castType;
    std::vector<std::string> keywords;
    std::vector<Effect> effects;
    std::string projectile, explosion;
    float range{}; std::string behaviorRune;
};
inline std::string FormRune(std::string id) { return id; }
inline const FormSpec* Form(std::string id) {
    static FormSpec f{"Other","Other","Other","self","ff",{},{{"IceFX",1,0,2}}};
    return id=="Other" ? &f : nullptr;
}
}
""")
    (work / "test.cpp").write_text(r"""
#include "SpellCraft.cpp"
#include <cassert>
int main() {
    using namespace ARC::SpellCraft;
    auto recipe = json::parse(R"(["Snow",[],{"school":"Ice","material":"Frost","delivery":"actor",
        "mod":[1,0,0,100,100],"effects":[["IceFX",20,4]],"when":null}])");
    auto one = Decode(recipe.dump(),0);
    assert(one && one->spec.spellEditorID.empty() && one->spec.castType=="ff");
    assert(one->spec.effects.size()==1 && one->spec.effects.front().magnitude==20);
    auto portal = recipe;
    portal[2]["delivery"]="touch";
    portal[2]["shape"]="TemporalFracture";
    portal[2]["tune"]={"P",100,125};
    auto crafted = Decode(portal.dump(),0);
    assert(crafted && crafted->spec.spellEditorID.empty());
    assert(crafted->traits.tuning.variant=="TemporalFracture");
    assert(crafted->traits.tuning.secondary==1.25f);
    portal[2]["shape"]="FakeTemporalFracture";
    assert(!Decode(portal.dump(),0));
    auto& opt = recipe[2];
    opt["when"]={1,1,1,1,1}; opt["payload"]={"IceFX",5,2}; opt["target"]="self";
    auto two = Decode(recipe.dump(),0);
    assert(two && two->cost>one->cost && Decode(two->follow,0)->spec.delivery=="self");
    opt["effects"]=json::array();
    assert(!Decode(recipe.dump(),0));
    for(int i=0;i<6;++i) opt["effects"].push_back({"IceFX",10,1});
    assert(Decode(recipe.dump(),0)->spec.effects.size()==6);
    opt["effects"].push_back({"IceFX",10,1});
    assert(!Decode(recipe.dump(),0));
    opt["effects"]=json::array({{"Missing",1,0}});
    assert(!Decode(recipe.dump(),0));
    assert(Decode(R"(["Old",[["Other",100,100]]])",0)->spec.spellEditorID=="Other");
}
""")
    subprocess.run(["cl", "/nologo", "/std:c++latest", "/EHsc", "/I"+str(includes), "test.cpp"], cwd=work, check=True)
    subprocess.run([str(work / "test.exe")], cwd=work, check=True)
    print("Scratch and preset checks passed")
