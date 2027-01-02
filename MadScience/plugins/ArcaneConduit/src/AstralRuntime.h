#pragma once
#include "ImpactMaterial.h"
#include <string_view>
#include <functional>

namespace RE { class Actor; class NiPoint3; }
namespace ARC::WeaveGrowth { struct Leader; }
namespace RE { class NiAVObject; }
namespace ARC::MeleeMesh {
    // An empty namespace falls back to the native weapon's own hit events.
    bool registered(std::string_view editor);
    bool equipped(RE::NiAVObject* socket,std::string_view editor);
    struct Hit {
        RE::Actor* actor;
        std::string_view node;
        RE::NiPoint3 const& point;
        float time;
        bool shield;
        float normalSpeed{};
        float massFraction{1};
        Interface materials{};
    };
    using Accept=std::function<bool(std::string_view)>;
    using Resolve=std::function<bool(const Hit&)>;
    void query(RE::Actor* owner,RE::Actor* only,RE::NiAVObject* root,std::string_view editor,
        const Accept& accept,const Resolve& resolve,bool solved=false,float seconds=0);
}
namespace ARC::AstralFire
{
	bool Fire(RE::Actor* caster, std::string_view recipe, std::string_view shape, float power,
		const std::function<bool()>& commit);
	// Shared game-thread queries against this frame's posed geometry.
	double OrbContact(RE::Actor*,const RE::NiPoint3& start,const RE::NiPoint3& end,float radius,bool shield,bool current=false,double finish=1);
	bool GrowOrb(WeaveGrowth::Leader&,RE::Actor* caster,RE::Actor* victim,const RE::NiPoint3& source,
		float range,float seconds,unsigned material,float intensity,float speed=12);
	bool FlameContact(RE::Actor* caster,RE::Actor* actor,const RE::NiPoint3& source,
		const RE::NiPoint3& axis,double radius,double time,bool directed);
	bool SurfacePoint(RE::Actor*,const RE::NiPoint3& source,RE::NiPoint3& aim);
	double TipContact(RE::Actor*,const RE::NiPoint3& start,const RE::NiPoint3& end,float size,
		double begin=0,double finish=1);
	// Returns a segment fraction, or 2 when no physical shield intervenes.
	double ShieldStop(RE::Actor* caster,const RE::NiPoint3& start,const RE::NiPoint3& end,
		float size,double begin=0,double finish=1);
	void PrepareCatalogs();
	void BeginFrame();
	void Update(float seconds);
	void Clear();
}
