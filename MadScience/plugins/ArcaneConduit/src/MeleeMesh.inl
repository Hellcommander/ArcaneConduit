// Included after AstralRuntime so melee and spells share the same posed target.
#include "MeleeMesh.h"
#include "Targeting.h"
#include "Util/ProcessActors.h"
#include "Havok.h"
#include <filesystem>
#include <map>

namespace ARC::MeleeMesh {
namespace {
struct Library {
    Materials materials;
    using Catalog=WeaveSkin::Catalog;
    std::vector<std::unique_ptr<Catalog>> sources;
    std::map<std::string,std::map<std::string,Catalog*>,std::less<>> groups;
    Library() {
        std::error_code ec;
        std::filesystem::directory_iterator it("Data/SFSE/Plugins/ArcaneConduit/MeleeMeshes",ec),end;
        for(;!ec && it!=end;it.increment(ec)) {
            if(it->path().extension()==".impact" && it->is_regular_file(ec)) {
                std::ifstream file(it->path());
                std::string line;
                while(std::getline(file,line)) {
                    if(line.empty() || line.front()=='#') continue;
                    if(!materials.insert(line)) REX::INFO("[MeleeMesh] invalid or duplicate material in {}",it->path().string());
                }
                continue;
            }
            if(it->path().extension()!=".bin" || !it->is_regular_file(ec)) continue;
            auto source=std::make_unique<Catalog>(it->path().string().c_str());
            for(const auto& [key,entry]:source->entries) {
                const auto split=key.find('\x1f');
                if(!split || split==key.npos || split+1==key.size()) continue;
                auto& parts=groups[key.substr(0,split)];
                const auto [slot,unique]=parts.emplace(key.substr(split+1),source.get());
                if(!unique) slot->second=nullptr; // conflicting providers must not guess
            }
            sources.push_back(std::move(source));
        }
        std::erase_if(groups,[](const auto& entry) {
            return std::ranges::any_of(entry.second,[](const auto& slot){return !slot.second;});
        });
        REX::INFO("[MeleeMesh] {} catalogs, {} weapon and limb groups",sources.size(),groups.size());
    }
};
Library& library() { static Library value; return value; }
RE::NiPointer<RE::NiAVObject> tree(RE::Actor* actor) {
    const auto lock=actor->loadedData.LockRead();
    auto* data=*lock;
    return data?RE::NiPointer<RE::NiAVObject>{data->data3D.get()}:RE::NiPointer<RE::NiAVObject>{};
}
}
bool registered(std::string_view editor) { return library().groups.contains(editor); }
bool equipped(RE::NiAVObject* socket,std::string_view editor) {
    const auto group=library().groups.find(editor);
    if(!socket || group==library().groups.end()) return false;
    for(const auto& [label,source]:group->second) {
        auto* node=socket->GetObjectByName(RE::BSFixedString{label.c_str()});
        if(node && node->GetAsBSGeometry() && !(node->flags&1) && node->local.scale>.001f &&
           source->Find((std::string(editor)+"\x1f"+label).c_str())) return true;
    }
    return false;
}

void query(RE::Actor* owner,RE::Actor* only,RE::NiAVObject* root,std::string_view editor,
           const Accept& accept,const Resolve& resolve,bool solved,float seconds) {
    const auto found=library().groups.find(editor);
    const bool bare=editor=="NPC_L_foot" || editor=="NPC_R_foot";
    const bool kick=bare || editor=="AG_L_shoe" || editor=="AG_R_shoe";
    const bool punch=editor=="AG_L_glove" || editor=="AG_R_glove";
    if(!owner || (!kick && !punch && found==library().groups.end())) return;
    auto skeleton=tree(owner);
    if(!skeleton) return;
    if(!root) root=skeleton.get();
    struct Surface {std::string_view label; Part mesh;};
    std::vector<Surface> surfaces;
    Box extent;
    if(!bare && found!=library().groups.end()) for(const auto& [name,source]:found->second) {
        if(!source || !accept(name)) continue;
        auto* node=root->GetObjectByName(RE::BSFixedString{name.c_str()});
        if(!node || !node->GetAsBSGeometry() || !(node->local.scale>.001f) || (node->flags&1)) continue;
        Part part{source->Find((std::string(editor)+"\x1f"+name).c_str())};
        if(!part.shape) continue;
        std::vector<WeaveScenery::Pair> palette;
        if(part.shape->width) {
            for(const auto& bone:part.shape->bones) {
                auto* joint=skeleton->GetObjectByName(RE::BSFixedString{bone.name.c_str()});
                if(!joint && part.shape->used[palette.size()]) break;
                if(joint) palette.emplace_back(joint->previousWorld,joint->world);
                else palette.emplace_back();
            }
            if(palette.size()!=part.shape->bones.size()) continue;
        } else {
            const auto now=solved && node->parent ? node->parent->world*node->local:node->world;
            if(!(now.scale>.001f)) continue;
            const auto& prior=solved?node->world:node->previousWorld;
            palette.emplace_back(prior.scale>.001f?prior:now,now);
        }
        if(solved && !part.shape->width) {
            // Braid axes are intentionally nonuniform. Apply the exact
            // renderer matrices, without treating them as rotations.
            const auto& [a,b]=palette[0];
            if(!part.Pose([&](unsigned,Point p) {
                const auto v=WeaveScenery::Write(p);
                return WeaveContact::Vertex{WeaveScenery::Read(a.translate+a.rotate*v*a.scale),
                    WeaveScenery::Read(b.translate+b.rotate*v*b.scale)};
            })) continue;
        } else if(!WeaveScenery::Pose(part,palette)) continue;
        extent.Include(part.bounds);
        surfaces.push_back({name,std::move(part)});
    }
    // A foot core can be equipped without a matching overlay for this suit.
    // In that case use the worn foot surface and keep the core's damage.
    if((kick || punch) && surfaces.empty()) {
        for(const auto& skin:AstralFire::MeleeBody(owner).skin) {
            auto foot=limbSurface(skin,editor=="NPC_L_foot" || editor=="AG_L_shoe" || editor=="AG_L_glove",punch);
            if(!foot.shape || foot.shape->indices.empty()) continue;
            extent.Include(foot.bounds);
            surfaces.push_back({editor,std::move(foot)});
        }
    }
    static unsigned whipSamples=0;
    const bool whip=solved && editor=="Arc_Weap_MagitechWhip";
    const bool traceWhip=whip && whipSamples<300;
    if(traceWhip && whipSamples++%4==0)
        REX::INFO("[WhipProbe] surfaces={} bounds={:.2f},{:.2f},{:.2f} to {:.2f},{:.2f},{:.2f}",
            surfaces.size(),extent.lo.x,extent.lo.y,extent.lo.z,extent.hi.x,extent.hi.y,extent.hi.z);
    if(surfaces.empty()) return;
    bool done=false;
    std::unordered_set<unsigned> checked;
    const auto consider=[&](RE::Actor* victim) {
        if(done || !victim || victim==owner || victim->parentCell!=owner->parentCell ||
           victim->IsDisabled() || victim->IsDead() || !checked.insert(victim->GetFormID()).second) return;
        auto model=tree(victim);
        if(!model) return;
        const auto& bound=model->worldBound;
        if(traceWhip && whipSamples%4==1 && victim->GetPosition().GetDistance(owner->GetPosition())<8.f) {
            const auto p=victim->GetPosition();
            REX::INFO("[WhipProbe] candidate={:08X} xyz={:.2f},{:.2f},{:.2f} hostile={} reverse={}",
                victim->GetFormID(),p.x,p.y,p.z,victim->IsHostileToActor(owner),owner->IsHostileToActor(victim));
        }
        if(bound.radius>0 && std::isfinite(bound.radius)) {
            Box broad;
            const Point radius{bound.radius,bound.radius,bound.radius};
            const auto center=WeaveScenery::Read(bound.center);
            broad.Add(center-radius); broad.Add(center+radius);
            // A newly moved actor can still have last frame's render bound.
            // Include the current root for candidate selection only.
            const auto feet=WeaveScenery::Read(victim->GetPosition());
            broad.Add(feet-Point{1,1,.25});
            broad.Add(feet+Point{1,1,2.5});
            if(!extent.Overlaps(broad)) return;
        }
        if(!victim->IsHostileToActor(owner) && !owner->IsHostileToActor(victim)) return;
        const auto& target=AstralFire::MeleeBody(victim);
        if(traceWhip && !target.skin.empty()) {
            Box skin;
            for(const auto& piece:target.skin) skin.Include(piece.bounds);
            REX::INFO("[WhipProbe] actor={:08X} dt={:.4f} skin={:.2f},{:.2f},{:.2f} to {:.2f},{:.2f},{:.2f} overlaps={}",
                victim->GetFormID(),seconds,skin.lo.x,skin.lo.y,skin.lo.z,skin.hi.x,skin.hi.y,skin.hi.z,extent.Overlaps(skin));
        }
        if(traceWhip && whipSamples%4==1)
            REX::INFO("[WhipProbe] target={:08X} skins={} distance={:.2f}",victim->GetFormID(),
                target.skin.size(),victim->GetPosition().GetDistance(owner->GetPosition()));
        // A rig's node names are sorted alphabetically. Select by sweep
        // time instead, breaking simultaneous contacts by normal travel.
        // Group plated shells and the braid by physical seat. Select a single
        // contact per link, independent of the number of decorative meshes.
        const bool linked=whip && seconds>0;
        std::map<std::string_view,std::vector<const Surface*>> groups;
        for(const auto& surface:surfaces) {
            const auto label=surface.label;
            groups[linked && label.size()>=2 ? label.substr(label.size()-2) : std::string_view{}].push_back(&surface);
        }
        struct Pending { std::string_view node; RE::NiPoint3 point; float time,speed; Interface materials; };
        for(bool shield:{true,false}) {
          std::vector<Pending> pending;
          for(const auto& group:groups) {
            Impact hit;
            std::string_view label;
            Point normal{};
            const Surface* striking{};
            const Part* struck{};
            float incidence{};
            float best=-1;
            for(const auto* surface:group.second)
            for(const auto& other:shield?target.shield:target.skin) {
                const auto& s=*surface;
                const auto candidate=contact(s.mesh,other,true);
                if(!candidate || candidate.time>hit.time) continue;
                const auto body=travel(other,candidate);
                const auto motion=travel(s.mesh,candidate).displacement;
                const float score=impactSpeed(motion,body.displacement,body.normal,seconds,
                                              solved?38.:(kick||punch)?14.:22.,
                                              whip && !shield ? whipMinNormalSpeed : 0.);
                // Ignore a resting overlap before choosing the earliest hit.
                // Contact-only queries (spells and provider combos) omit dt.
                if(!shield && seconds>0 && score<1.f) {
                    static unsigned rejected=0;
                    if(traceWhip && rejected++<30)
                        REX::INFO("[WhipProbe] slow={} score={:.3f} raw={:.2f} dt={:.4f}",s.label,score,
                            std::sqrt(motion.Dot(motion))/seconds,seconds);
                    continue;
                }
                if(candidate.time==hit.time && score<=best) continue;
                const auto at=WeaveScenery::Write(candidate.at);
                // Reject scenery between the weapon and the actual intersection.
                auto from=root->world.translate;
                if(root==skeleton.get()) from=owner->GetPosition()+RE::NiPoint3{0,0,1.f};
                const auto ray=WorldRay::CastFor(owner,from,at);
                if(traceWhip && !hit)
                    REX::INFO("[WhipProbe] contact={} speed={:.2f} ray={} blocked={} body={:08X}",
                        s.label,score,ray.queried,ray.hit,ray.body);
                if(!ray.queried || (ray.hit && !Havok::OwnsBody(victim,ray.body) &&
                    !Havok::OwnsBody(owner,ray.body) && ray.point.GetDistance(at)>.002f)) continue;
                hit=candidate; label=s.label; best=score;
                normal=body.normal;
                striking=&s;
                struck=&other;
                const auto relative=motion-body.displacement;
                incidence=float(std::clamp(std::abs(relative.Dot(normal))/
                    std::sqrt(std::max(1e-20,relative.Dot(relative))),0.,1.));
            }
            if(!hit) continue;
            // A surface already intersecting at the start of the sweep
            // is a continuing contact. A separated link may strike again
            // immediately, even during the same attack phase.
            if(linked && !shield && std::ranges::any_of(group.second,[&](const Surface* piece) {
                return std::ranges::any_of(target.skin,[&](const Part& skin) {
                    return piece->mesh.bounds.Overlaps(skin.bounds) && bool(edges(piece->mesh,skin,true));
                });
            })) continue;
            const auto at=WeaveScenery::Write(hit.at);
            Hit result{victim,label,at,float(hit.time),shield,best};
            const auto& db=library().materials;
            if(seconds>0 && !shield) {
                auto& m=result.materials;
                m.tool=db.weapon(editor,label,surfaces.size()==1);
                m.specified=db.find(editor,label)!=nullptr;
                if(bare && !m.specified) {
                    const auto& worn=striking->mesh.surfaceName;
                    const auto covering=db.armor(worn);
                    if(covering.resistance>0 || db.find("@armor",worn)) {
                        m.tool=covering;
                        m.tool.sharpness=0;
                        m.specified=true;
                    }
                }
                m.layer=db.armor(struck->surfaceName);
                m.incidence=incidence;
                if(m.tool.sharpness>0) m.tool.sharpness*=edgeExposure(striking->mesh,hit,normal);
            }
            if(seconds>0 && !shield && !kick && !punch && !solved) {
                MassMoments mass;
                for(const auto& s:surfaces) mass.add(s.mesh,hit.time,db.weapon(editor,s.label,surfaces.size()==1).density);
                result.massFraction=mass.fraction(hit.at,normal);
            }
            if(!linked || shield) {done=resolve(result);return;}
            pending.push_back({label,at,result.time,result.normalSpeed,result.materials});
          }
          if(!pending.empty()) {
              std::ranges::sort(pending,{},&Pending::time);
              for(const auto& p:pending) {
                  if(victim->IsDead() || victim->IsDisabled()) break;
                  if(resolve({victim,p.node,p.point,p.time,false,p.speed,1.f,p.materials})) {
                      done=true;
                      break;
                  }
              }
              return;
          }
        }
    };
    if(only) consider(only);
    else {
        SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll,consider);
        // Newly spawned combatants can be in the cell before appearing in
        // ProcessLists. Only collect candidates here. The same swept triangle
        // test above still decides whether any part actually struck them.
        if(solved && !done && owner->parentCell) {
            const auto half=WeaveScenery::Write(extent.hi-extent.lo)*.5f;
            const auto center=WeaveScenery::Write(extent.lo)+half;
            const float radius=half.Length()+3.f;
            if(std::isfinite(radius) && radius<128.f)
                for(auto* actor:Targeting::ActorsNearPoint(owner,center,radius,owner)) {
                    consider(actor);
                    if(done) break;
                }
        }
    }
}
}
