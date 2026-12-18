"""Native regression harness. Run with Python from a Visual Studio developer shell.
Extracts the production casting functions with small engine stubs. No game or live saves needed.
"""
import subprocess
import tempfile
from pathlib import Path
SRC = Path(__file__).resolve().parents[1] / 'src'
def fragment(file,head,tail):
 s=(SRC/Path(file+('.h' if file=='Config' else '.cpp'))).read_bytes().decode('utf8','replace').replace('\r\n','\n')
 start=s.index(head)
 return s[start:s.index(tail,start)]
payload=(SRC/'CraftPayload.h').read_text(encoding='utf8')
# Bring the production helpers into the test's stub Grid namespace.
payload=payload[payload.index('namespace ARC::Grid::CraftPayload'):].replace(
    'namespace ARC::Grid::CraftPayload','namespace Grid::CraftPayload',1)
code=r'''
#include <algorithm>
#include <cassert>
#include <atomic>
#include <optional>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
using namespace std;
namespace RE { struct Actor{}; struct SpellItem{int kind;bool HasKeywordString(int){return false;}}; }
namespace REX{void INFO(...){} }
enum class TriggerKind{kOnDamaged,kOnCast,kImpact};
struct Event {TriggerKind kind;bool nova=false;};
namespace Config{struct C {vector<Event> Triggers() const {return {{TriggerKind::kOnDamaged},{TriggerKind::kOnCast},{TriggerKind::kImpact}};} bool EnforceCapacity()const{return true;}float ChargeReleaseWindow() const {return .25f;} }; C Get(){return {};} }
bool held=false,fusion=false,equipped=true; int ammo=100,casts=0;
float power=0; bool fused=false;
bool reload=false,blocked=false,marker=false;int refunds=0,rebates=0;
namespace ConduitVisuals{void CancelCast(){}}
namespace Conduit{bool Equipped(RE::Actor*){return equipped;}}
namespace WeaponRunes{
bool IsLeft(){return false;}float LeftPower(){return 1;}
void ClearShots(){} int* TakePaidLeft(){return nullptr;}
struct LeftScope{explicit LeftScope(int*){}};
bool IsCaster(int){return equipped;} int Weapon(bool){return 0;}
}
namespace Input{int kMouseLeft=0,kGamepadRT=1;
bool ConsumeReload(){bool b=reload;reload=false;return b;}
void CancelAttack(){blocked=held;} bool AttackBlocked(){return blocked;}
bool Held(int){return held&&!blocked;}float HeldSeconds(int){return 0;}}
namespace DualCast{bool FusionRequested(){return fusion;}}
namespace LiveProjectile{void PrimeRound(){}}
namespace ChargeMode{
bool g_active=true,g_wasHeld=false,g_latchedFusion=false,g_fusionPull=false;
float g_hold=0,g_sinceRelease=1e9f,g_castPower=1,g_full=.5f,g_min=.3f;
atomic<float> g_progress{0};
''' +fragment('ChargeMode','float Progress()', 'g_poll += a_seconds;')+r'''
}
''' +fragment('ChargeMode','void LatchShot()', 'bool Active()')+r'''
void AfterCast(bool){}
}
namespace Spells{bool Cast(){casts++;power=ChargeMode::CastPower();fused=ChargeMode::LatchedFusion();return true;}}
namespace PlaceAim{void Cancel(const char*){marker=false;}void RefundCell(RE::Actor*){ammo++;refunds++;}bool OnPull(RE::Actor*){return false;} void AfterCast(bool){}}
namespace Essence{void RebateEnergyCell(RE::Actor*){ammo++;rebates++;}}
bool HoldsConduit(RE::Actor*){return equipped;}int AmmoCount(RE::Actor*){return ammo;}
float g_cancelWindow=0;int g_lastAmmo=-1;bool g_deferredPull=false,g_gunFired=false;
''' +fragment('Triggers','void PollFire(', 'void PollDamaged(')+r'''
void tick(float dt=.01f){if(!held)blocked=false;ChargeMode::Update(dt);PollFire(nullptr,dt);}
namespace Behaviour{enum class Aura{None,Ward,Cloak};Aura AuraOf(RE::SpellItem* s){return s->kind==1?Aura::Ward:s->kind==2?Aura::Cloak:Aura::None;}}
namespace Targeting{bool IsSelfSpell(RE::SpellItem*s){return s->kind==3;}bool IsDeliverySpell(RE::SpellItem*s){return s->kind==1||s->kind==2;}}
''' +fragment('Config','struct ShotPatchDef','// One row from [PartMods]')+r'''
namespace Grid{
struct Cell{};
struct Branch{vector<RE::SpellItem*> spells; vector<size_t> children; string material,reagent,school,label;int triggerIndex=-1;
float cost=2,capacity=3; unsigned projectiles=1;ShotPatchDef shot;
bool recallAutomate=false,chargedFrostshard=false,familiarCarrier=false,familiarPounce=false;
bool anchorSwing=false,emberTorrent=false,livingVines=false,primeSecondary=false,spikeWave=false,surfaceRide=false,volatileCorpse=false;
RE::SpellItem* lookDonor=nullptr;string elementMaterial;
struct CraftedForm{RE::SpellItem* source{};size_t index{};string recipe,delivery;size_t slot{};};
vector<CraftedForm> crafted;};
struct CompiledSpell{bool valid=false,invalidRecipe=false;string error;vector<Branch> branches;
float totalCost=2,capacity=3,heatMultiplier=1,essenceMultiplier=1,instability=0;};
string UniquenessError(const vector<Cell>&,const vector<Cell>&){return {};}
}
''' + payload +r'''
namespace Targeting{int kBounceKeyword=0,kLobbingGrenadeKeyword=1;bool IsTriggerSpell(RE::SpellItem*s){return s&&s->kind==4;}bool HangsAsPayload(RE::SpellItem*,RE::SpellItem*){return false;}}
namespace Conduit{float FusionCapacity(){return 10;}}
bool Waterish(const string&s, RE::SpellItem*){return s=="water";}
string WaterNameOf(const string&s, RE::SpellItem*){return s;}
string MixMaterialName(const string&a,const string&b){return a=="water"&&b=="ember"?"mist":"";}
''' +fragment('DualCast','Grid::CompiledSpell Mutate(\n','std::string DescribeMutation()')+r'''
void route(Grid::Branch source,vector<RE::SpellItem*> expected,vector<RE::SpellItem*> self){vector<RE::SpellItem*> selfRecipes;
''' +fragment('Spells','std::vector<RE::SpellItem*> local;', '// Trigger branches spend')+r'''
assert(branch.spells==expected);assert(local==self);}
int main(){
tick();held=true;ammo--;tick();tick(.25f);
assert(casts==0 && abs(ChargeMode::Progress()-.5f)<.001);
held=false;tick();tick();assert(casts==1 && abs(power-.65f)<.001 && ammo==100);
fusion=true;held=true;tick();tick(1);assert(ChargeMode::Progress()==1 && casts==1);
fusion=false;held=false;ammo--;tick();assert(fused && casts==2 && power==1);
held=true;ammo--;tick();held=false;tick();assert(casts==3 && !fused && abs(power-.3f)<.001);
held=true;ammo--;tick();equipped=false;tick();held=false;tick();assert(casts==3 && ammo==100);
equipped=true;ChargeMode::g_active=false;held=true;ammo--;tick();assert(casts==4 && power==1);
held=false;tick();ChargeMode::g_active=true;
const int before=refunds;
held=true;ammo--;tick();reload=true;tick();tick();
assert(casts==4 && ammo==100 && refunds==before+1 && !ChargeMode::Gathering());
held=false;tick();tick(.3f);
held=true;tick();reload=true;tick();held=false;tick();ammo--;tick();
assert(casts==4 && ammo==100 && refunds==before+2 && rebates==4);
marker=true;reload=true;tick();assert(!marker && ammo==100);
held=true;tick();reload=true;held=false;ammo--;tick();
assert(casts==4 && ammo==100 && refunds==before+3);
held=true;ammo--;tick();held=false;tick();assert(casts==5 && ammo==100);
held=true;tick();held=false;reload=true;tick();ammo--;tick();
assert(casts==5 && ammo==100 && refunds==before+4 && rebates==5);
puts("PASS reload on press, delayed debit, marker cancel, simultaneous release and fresh cast");
RE::SpellItem a{0},w{1},c{2},s{3},b{0};
route({{&a,&w,&s}},{&w,&a},{&s});
route({{&s,&a}},{&a},{&s});
route({{&c,&w,&b}},{&c,&b},{&w});
route({{&a,&s,&s}},{&a},{&s});
route({{&s}},{&s},{});
route({{&a,&b}},{&a,&b},{});
Grid::CompiledSpell A,B; A.valid=B.valid=true;
A.branches={{{&a},{1},"water"},{}};
B.branches={{{&w,&b},{1},"ember"},{}};
A.branches[0].shot.damage=6;B.branches[0].shot.damage=4;
A.branches[0].shot.speedMult=2;B.branches[0].shot.speedMult=1;
A.branches[0].shot.effect="cold";B.branches[0].shot.effect="burn";
auto M=Mutate(A,B,{},{});
assert(M.valid && M.totalCost==4 && M.capacity==6 && M.branches.size()==3);
auto &r=M.branches[0];
assert(r.spells.size()==3 && r.spells.front()==&w && r.projectiles==2 && r.cost==4);
assert(r.shot.speedMult==1.5f && r.shot.damage==10 && r.shot.effect=="cold");
assert(r.children.size()==2 && r.children[1]==2 && r.material=="mist" && r.reagent=="water");
auto reverse=Mutate(B,A,{},{});assert(reverse.branches.front().spells.front()==&w);
RE::SpellItem reaction{4};
B.branches[0].spells={&reaction};
auto impact=Mutate(A,B,{},{});
assert(impact.branches.size()==4 && impact.branches.back().triggerIndex==2);
assert(impact.branches.back().spells.front()==&reaction && impact.branches.front().spells.size()==1);
A.branches[0].spells={&w};
auto defense=Mutate(A,B,{},{});
assert(defense.branches.back().triggerIndex==0);
A.branches[0].spells={&s};
auto selfTrigger=Mutate(A,B,{},{});
assert(selfTrigger.branches.back().triggerIndex==1);
// Capacity now feeds the cast-time load calculation in Spells.cpp.
B.capacity=10;
auto loaded=Mutate(A,B,{},{});
assert(loaded.valid && loaded.capacity==13 && loaded.totalCost==4);
B.branches[0].crafted.push_back({&reaction,0,"bad slot","touch",5});
auto invalid=Mutate(A,B,{},{});
assert(!invalid.valid && invalid.invalidRecipe);
B.branches[0].crafted.clear();
B.branches.clear();assert(!Mutate(A,B,{},{}).valid);
puts("PASS composite routing, material, modifiers, branches, budget, empty partner");
puts("PASS press/release, charge curve, cap, modifier latch, cancel, tap, six routing cases");
}
'''

# Compile the production starter routine and payment object as well.
starter=fragment('Spells','bool DockDefaultSpell()', 'bool                 g_selfTicking')
code=code.replace('int main(){',r'''
#include "PendingEssence.h"
namespace REX{void WARN(...){}}
namespace SFCF::Ini{
 struct Settings{string GetString(const char*,const char*,const char* d){return d;}};
 Settings FromPluginModule(const char*){return {};}
}
namespace Starter{
 namespace Grid{
 enum class RuneType{kEmpty,kForm,kModifier};
 struct Slot{RuneType type{};int index=-1;};
 Slot slots[5][5]{};
 unsigned Width(){return 5;} unsigned Height(){return 5;}
 Slot GetCell(int x,int y){return slots[x][y];}
 int RuneCount(RuneType){return 2;}
 string RuneName(RuneType,int i){return i ? "Emberlance":"Other";}
 bool SetCell(int x,int y,RuneType t,int i){slots[x][y]={t,i};return true;}
 }
''' + starter + r'''
 void check(){
  assert(DockDefaultSpell() && Grid::GetCell(1,0).index==1);
  assert(!DockDefaultSpell());
  Grid::slots[1][0]={Grid::RuneType::kModifier,4};
  assert(!DockDefaultSpell() && Grid::GetCell(1,0).index==4);
  Grid::slots[1][0]={};Grid::slots[4][4]={Grid::RuneType::kForm,0};
  assert(!DockDefaultSpell() && Grid::GetCell(1,0).index==-1);
 }
}
int main(){
Starter::check();
{
 using namespace ARC::PendingEssence;
 Receipt first,second;
 assert(Claim()==0);
 { Scope cast(7.5f); first.Record(Claim()); second.Record(Claim()); }
 { Scope repeat(2.f); first.Record(Claim()); }
 first.Record(.25f);
 assert(first.Take()==9.75f && first.Take()==0.f && second.Take()==0.f);
 assert(Claim()==0);
}
puts("PASS UI starter, existing rune preservation, Essence debit, hold cost and twin refund once");
''')

with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'weave_test.cpp'
    path.write_text(code,encoding='utf8')
    subprocess.run(['cl','/nologo','/std:c++20','/utf-8','/EHsc','/I'+str(SRC),str(path)],cwd=tmp,check=True)
    subprocess.run([str(path.with_suffix('.exe'))],cwd=tmp,check=True)
