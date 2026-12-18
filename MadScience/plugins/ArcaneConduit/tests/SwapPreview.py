"""Run from a VS developer prompt. Exercise production HUD code with inert queues."""
from pathlib import Path
import subprocess
import tempfile

src = Path(__file__).resolve().parents[1] / "src"


def read(name):
    return (src / name).read_text(encoding="utf-8-sig")


def section(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


fixture = r"""
#include "SwapPreview.h"
#include <cstdint>
#include <algorithm>
#include <cassert>
#include <format>
#include <string>
#include <vector>
struct Config {
 static Config& Get(){ static Config c; return c; }
 bool enabled=true,releases=true;
 float cap=0;
 bool ConstructEnabled()const{return enabled;}
 bool ConstructSwapReleases()const{return releases;}
 float ConstructMinBlast()const{return 10;}
 float ConstructArcaneCap()const{return cap;}
 float ConstructPotentialCap()const{return cap;}
 float ConstructArcaneToDamage()const{return 2;}
 float ConstructPotentialToDamage()const{return 1;}
};
struct Charge {float durability,maxDurability,arcane,potential;};
struct Body {Charge charge;};
std::vector<Body> g_bodies;
float extra=0;
float TotalPotential(){float sum=0;for(auto b:g_bodies)sum+=b.charge.potential;return sum+extra;}

namespace ARC {
struct Shot { Charge charge; float energy; };
namespace Flight {
 std::vector<Shot> g_rounds;
 auto Count(){return g_rounds.size();}
 float Energy(const Shot& s){return s.energy;}
}
namespace Bloom {
 std::vector<Shot> g_bolts;
 auto Count(){return g_bolts.size();}
 float Energy(const Shot& s){return s.energy;}
}
namespace Telekinesis {
 struct Field { float energy,remaining; std::vector<int> held,props; };
 std::vector<Field> g_live;
 auto Count(){return g_live.size();}
}
"""
fixture += section(read("Config.h"), "enum class TriggerKind", "struct TriggerDef")
fixture += """
namespace Spells {
 struct Pending { TriggerKind kind; float remaining,threshold,travelled; unsigned repeatsLeft; bool wasBelow; };
 std::vector<Pending> g_pending;
}
}
"""
for module in ("Flight", "Bloom", "Telekinesis", "Spells"):
    code = read(module + ".cpp")
    fixture += code[code.index("namespace ARC::Preview"):]
construct = read("Construct.cpp")
fixture += "namespace ARC::Construct {\n"
fixture += section(construct, "[[nodiscard]] float SoftCap", "[[nodiscard]] float BoundRadius")
fixture += "namespace {\n" + section(construct, "float BlastDamage(", "float ConsumePotential(")
fixture += r"""
}
using namespace ARC;
using Construct::SwapPreview;
int main(){
 auto& cfg=Config::Get();
 assert(SwapPreview(0,0).empty());
 assert(Construct::SwapWarning(false).empty());
 assert(Construct::SwapWarning(true).contains("clears queued triggers"));
 extra=4;
 assert(SwapPreview(0,0).contains("may release"));
 extra=0;
 g_bodies.push_back({{3,4,2,5}});
 assert(!SwapPreview(0,0).contains("blast"));
 g_bodies.push_back({{1,2,3,4}});
 assert(SwapPreview(0,0).contains("blast"));
 assert(Construct::SwapWarning(true).contains("Queued triggers clear"));
 assert(SwapPreview(1,0).contains("2/2 Body 50%"));
 assert(SwapPreview(2,0).contains("1/2 Body 75%"));
 assert(SwapPreview(1,0).contains("Total PE 9.0"));
 cfg.cap=1;
 assert(!SwapPreview(0,0).contains("blast"));
 cfg.cap=0; cfg.releases=false;
 assert(!SwapPreview(0,0).contains("blast"));
 cfg.enabled=false; cfg.releases=true;
 assert(!SwapPreview(0,0).contains("blast"));
 assert(TotalPotential()==9);
 g_bodies.clear();
 Flight::g_rounds.push_back({{2,4,3,0},62});
 assert(SwapPreview(0,0).contains("may release"));
 assert(SwapPreview(0,0).contains("62.0 kinetic"));
 assert(Construct::SwapWarning(false).contains("release energy"));
 Bloom::g_bolts.push_back({{1,1,0,0},14});
 Telekinesis::g_live.push_back({5,2,{1},{2,3}});
 assert(SwapPreview(0,0).contains("detonates Bloom"));
 assert(Construct::SwapWarning(false).contains("detonates Bloom"));
 assert(SwapPreview(1,0).contains("14.0 remaining energy"));
 assert(SwapPreview(2,0).contains("3 held"));
 assert(SwapPreview(3,0).contains("1/3 Flight"));
 assert(Preview::Round(1).empty() && Preview::Field(1).empty() && Preview::Bolt(1).empty());
 assert(Preview::Trigger(0).empty());
 using K=TriggerKind;
 auto& q=Spells::g_pending;
 q={{K::kOnDistance,0,100,67,2,false},{K::kPeriodic,1.25f,0,0,3,false}};
 assert(SwapPreview(0,2).contains("33.0 units to go (2 left)"));
 assert(SwapPreview(1,2).contains("1.25s (3 left)"));
 assert(Preview::Trigger(2).contains("1/2"));
 assert(q[0].travelled==67 && q[1].repeatsLeft==3);
 q={{K::kOnLowEssence,0,0.25f,0,1,true}};
 assert(Preview::Trigger(0).contains("essence reset >= 25.0%"));
 q[0].kind=K::kOnDurability;
 q[0].wasBelow=false;
 assert(Preview::Trigger(0).contains("weakest body < 25.0%"));
 for(auto k:{K::kOnSpeed,K::kOnMass,K::kOnPotential,K::kOnTension}){
  q[0]={k,0,100,0,1,false};
  assert(Preview::Trigger(0).contains(">= 100.0"));
  q[0].wasBelow=true;
  assert(Preview::Trigger(0).contains("reset < 100.0"));
 }
 for(auto k:{K::kImpact,K::kOnKill,K::kOnDamaged,K::kOnBroken,K::kOnCast,K::kDelay}){
  q[0].kind=k;
  assert(!Preview::Trigger(0).contains("unknown"));
 }
}
"""
with tempfile.TemporaryDirectory() as folder:
    path = Path(folder)
    (path / "preview.cpp").write_text(fixture, encoding="utf-8")
    subprocess.run(["cl", "/nologo", "/utf-8", "/std:c++latest", "/EHsc",
                    "/I" + str(src), "preview.cpp"], cwd=path, check=True)
    subprocess.run([str(path / "preview.exe")], cwd=path, check=True)
    print("Swap preview checks passed.")

