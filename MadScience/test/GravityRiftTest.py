"""Run from an MSVC developer shell. Exercise the real native debit and bridge
with an in-memory store and simulated Starfield references and travel state.
"""
import subprocess
import tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[1]
d=(src/'src/DynamicAV.cpp').read_text(encoding='utf8')
v=(src/'plugins/ShipWeaponPowers/src/VmBridge.cpp').read_text(encoding='utf8')
def grab(source,start,stop):
 i=source.index(start)
 return source[i:source.index(stop,i)]
code=('''
#include <variant>
#include <thread>
#include <mutex>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <unordered_map>
#include <unordered_set>
#include "plugins/ShipWeaponPowers/src/LivingVitals.h"
namespace RE { struct TESObjectREFR {int id; bool IsDeleted(){return false;}}; }
namespace ARC::Anchorage {
enum class Phase {kSafe,kLockdown}; Phase phase{};
bool Enabled(){return true;} bool WarpMarker(){return true;} bool PlayerInSystem(){return false;}
Phase CurrentPhase(){return phase;}
}
namespace SFCF::DynamicAV {
using Handle=unsigned;
struct Declaration {float minValue=0,maxValue=1000,defaultValue=1000,regenRate=0; const char* name="ship";};
struct Def {Declaration decl;}; Def def;
struct View {int kind=0;Def* def=&SFCF::DynamicAV::def;};
Handle Find(const char*){return 1;}
bool AppliesTo(RE::TESObjectREFR*, Handle){return true;}
bool StoredFor(int, RE::TESObjectREFR*){return true;}
View ViewOf(Handle){return {};}
double Now(){return 1;}
bool InScope(RE::TESObjectREFR*,const Def&){return true;}
int IdOf(RE::TESObjectREFR* r){return r->id;}
int Key(int i,Handle){return i;}
void Publish(int,Handle,const char*,float,float){}
std::mutex g_lock; std::unordered_set<int> g_regen;
'''+grab(d,'struct Entry','struct List')+'''
std::unordered_map<int,Entry> g_store;
'''+grab(d,'float Clamp(', '[[nodiscard]] View ViewOf')+'''
template<class Fn>
'''+grab(d,'bool WriteStored(', '// --------------------------------')+grab(d,'bool TrySpendStored(', 'bool Damage(')+'''
float Get(RE::TESObjectREFR* r, Handle){return Current(def.decl,g_store.at(r->id));}
bool Restore(RE::TESObjectREFR* r,Handle h,float a){return WriteStored(r,h,def,[&](Entry& e){e.damage=std::max(0.f,e.damage-a);return true;});}
}
namespace SWP {
'''+grab(v,'float RiftEssence(', 'bool SurfaceHelm(')+'''
}
int main(){
 using namespace SFCF::DynamicAV;using namespace ARC::Anchorage;
 RE::TESObjectREFR a{1},b{2};
 g_store[1].base=1000;g_store[2].base=1000;
 auto spend=[&](){return SWP::RiftEssence({},&a,1,0);};
 phase=Phase::kLockdown;assert(spend()==-2 && Get(&a,1)==1000);
 phase=Phase::kSafe;
 assert(spend()==1000 && Get(&a,1)==750 && Get(&b,1)==1000);
 assert(spend()==750); Restore(&a,1,30);
 assert(SWP::RiftEssence({},&a,2,750)==220 && Get(&a,1)==750);
 assert(SWP::RiftEssence({},&a,2,750)==0);
 g_store[1].damage=750.25f;assert(spend()==-3 && Get(&a,1)==249.75f);
 for(int i=0;i<100;i++){
 g_store[1].damage=750;
 std::atomic_int ok=0;
 auto attempt=[&](){if(spend()==250) ++ok;};
 std::thread t(attempt);attempt();t.join();assert(ok==1 && Get(&a,1)==0);
 }
 puts("250 debit, isolation, Lockdown, regeneration-aware refund, underfunding and 100 contested debits passed");
}
''')

with tempfile.TemporaryDirectory() as folder:
    test = Path(folder) / 'GravityRiftTest.cpp'
    test.write_text(code, encoding='utf8')
    subprocess.run(['cl.exe', '/nologo', '/std:c++latest', '/EHsc', '/I' + str(src), test.name],
                   cwd=folder, check=True)
    subprocess.run([str(test.with_suffix('.exe'))], cwd=folder, check=True)
