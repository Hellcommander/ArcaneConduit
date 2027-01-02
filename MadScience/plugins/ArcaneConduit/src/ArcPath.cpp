#include "ArcPath.h"
#include "WeaveVisual.h"
#include "AstralRuntime.h"
#include "RE/T/TESObjectCELL.h"
#include "WorldRay.h"

#include "Chamber.h"
#include "Config.h"
#include "Construct.h"
#include "Kinetics.h"
#include "NonLethal.h"
#include "StaticMark.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "WaveField.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "FrameBudget.h"
#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace ARC::ArcPath
{
	namespace
	{
		constexpr std::uint32_t kPlasma = static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
		constexpr std::uint32_t kIron = static_cast<std::uint32_t>(FLP::Emit::Material::Iron);
		constexpr std::uint32_t kMercury = static_cast<std::uint32_t>(FLP::Emit::Material::Mercury);
		constexpr std::uint32_t kMetal = static_cast<std::uint32_t>(FLP::Emit::Material::Metal);
		constexpr std::uint32_t kAlloy = static_cast<std::uint32_t>(FLP::Emit::Material::Alloy);
		constexpr std::uint32_t kCopper = static_cast<std::uint32_t>(FLP::Emit::Material::Copper);
		constexpr std::uint32_t kSilver = static_cast<std::uint32_t>(FLP::Emit::Material::Silver);
		constexpr std::uint32_t kGold = static_cast<std::uint32_t>(FLP::Emit::Material::Gold);
		constexpr std::uint32_t kWater = static_cast<std::uint32_t>(FLP::Emit::Material::Water);
		constexpr std::uint32_t kAcid = static_cast<std::uint32_t>(FLP::Emit::Material::Acid);
		constexpr std::uint32_t kUrine = static_cast<std::uint32_t>(FLP::Emit::Material::Urine);
		constexpr std::uint32_t kBlood = static_cast<std::uint32_t>(FLP::Emit::Material::Blood);
		constexpr std::uint32_t kGel = static_cast<std::uint32_t>(FLP::Emit::Material::Gel);
		constexpr std::uint32_t kSlush = static_cast<std::uint32_t>(FLP::Emit::Material::Slush);
		constexpr std::uint32_t kIce = static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
		constexpr std::uint32_t kTar = static_cast<std::uint32_t>(FLP::Emit::Material::Tar);
		constexpr std::uint32_t kMist = static_cast<std::uint32_t>(FLP::Emit::Material::Mist);

		struct Afterglow
		{
			Strike strike;
			float  remain{ 0.0f };
		};

		std::uint32_t          g_arcsThisFrame{ 0 };
		std::vector<Afterglow> g_afterglow;
		struct Fork {
			unsigned owner,cell,material;
			float intensity,age{};
			std::vector<RE::NiPoint3> path;
		};
		std::vector<Fork> forks;
		int                    g_poolDepth{ 0 };

		[[nodiscard]] std::uint32_t HashMix(std::uint32_t a_x) noexcept
		{
			a_x ^= a_x >> 16;
			a_x *= 0x7feb352du;
			a_x ^= a_x >> 15;
			a_x *= 0x846ca68bu;
			a_x ^= a_x >> 16;
			return a_x;
		}

		[[nodiscard]] float Hash01(std::uint32_t a_seed, std::uint32_t a_i) noexcept
		{
			return static_cast<float>(HashMix(a_seed + a_i * 747796405u) & 0x00FFFFFFu) /
			       static_cast<float>(0x01000000u);
		}

		[[nodiscard]] float HashSigned(std::uint32_t a_seed, std::uint32_t a_i) noexcept
		{
			return Hash01(a_seed, a_i) * 2.0f - 1.0f;
		}

		struct Profile
		{
			float noiseMul{ 1.0f };
			float branchMul{ 1.0f };
			float hopMul{ 1.0f };
			float shoveMul{ 1.0f };
			float damageMul{ 1.0f };
			float teleport{ 0.0f };
			float flicker{ 0.0f };
		};

		[[nodiscard]] Profile ProfileOf(std::uint32_t a_mat) noexcept
		{
			Profile p;
			if (a_mat == kIron || a_mat == kMercury || a_mat == kMetal || a_mat == kAlloy ||
			    a_mat == kCopper || a_mat == kSilver || a_mat == kGold) {
				p.noiseMul = 0.85f;
				p.branchMul = 1.35f;
				p.hopMul = 1.55f;
				p.shoveMul = 1.40f;
				p.damageMul = 1.20f;
				return p;
			}
			if (a_mat == kPlasma) {
				p.noiseMul = 1.10f;
				p.branchMul = 1.15f;
				p.flicker = 0.55f;
				p.damageMul = 1.05f;
				return p;
			}
			if (a_mat == kTar || a_mat == kMist) {
				p.noiseMul = 1.45f;
				p.branchMul = 0.80f;
				p.hopMul = 0.85f;
				p.teleport = 0.35f;
				p.damageMul = 0.95f;
				return p;
			}
			if (a_mat == kSlush || a_mat == kIce) {
				p.noiseMul = 1.25f;
				p.branchMul = 1.20f;
				p.hopMul = 0.90f;
				p.shoveMul = 0.75f;
				p.damageMul = 1.00f;
				return p;
			}
			if (a_mat == kGel) {
				p.noiseMul = 1.15f;
				p.branchMul = 0.90f;
				p.hopMul = 1.10f;
				p.shoveMul = 0.55f;
				p.damageMul = 0.90f;
				return p;
			}
			if (a_mat == kWater || a_mat == kAcid || a_mat == kUrine || a_mat == kBlood ||
			    a_mat == FLP::Catalog::WorldId::Seawater) {
				const float cond = std::clamp(FLP::Catalog::Conductivity(a_mat), 0.0f, 1.0f);
				p.noiseMul = 1.20f;
				p.branchMul = 1.10f;
				p.hopMul = 1.15f + cond * 0.55f;
				p.shoveMul = 0.80f + cond * 0.35f;
				p.damageMul = 1.05f + cond * 0.25f;
				return p;
			}
			const float cond = FLP::Catalog::Conductivity(a_mat);
			if (cond >= 0.55f) {
				p.hopMul = 1.0f + (cond - 0.55f);
				p.shoveMul = 1.0f + (cond - 0.55f) * 0.5f;
				p.damageMul = 1.0f + (cond - 0.55f) * 0.35f;
			}
			return p;
		}

		[[nodiscard]] bool BudgetOk()
		{
			return g_arcsThisFrame < FrameBudget::ArcCap(Config::Get().ArcPathMaxArcsPerFrame());
		}

		void Spend()
		{
			++g_arcsThisFrame;
		}

		[[nodiscard]] std::vector<RE::NiPoint3> BuildPath(
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to,
			std::uint32_t       a_segments,
			float               a_noiseAmp,
			float               a_teleport,
			std::uint32_t       a_seed)
		{
			std::vector<RE::NiPoint3> pts;
			pts.reserve(a_segments + 1);
			pts.push_back(a_from);

			RE::NiPoint3 u;
			RE::NiPoint3 v;
			Chamber::Axes(a_to - a_from, u, v);

			for (std::uint32_t i = 1; i < a_segments; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(a_segments);
				// Mid-path heavy, endpoints quiet.
				const float envelope = std::sin(t * 3.14159265f);
				RE::NiPoint3 p = a_from + ((a_to - a_from) * t);
				if (a_teleport > 0.0f && Hash01(a_seed, i + 90) < a_teleport * envelope) {
					const float jump = a_noiseAmp * (0.55f + Hash01(a_seed, i + 120) * 0.9f);
					p = p + (u * (HashSigned(a_seed, i + 130) * jump)) +
					    (v * (HashSigned(a_seed, i + 140) * jump * 0.7f));
				} else {
					const float amp = a_noiseAmp * envelope;
					p = p + (u * (HashSigned(a_seed, i) * amp)) +
					    (v * (HashSigned(a_seed, i + 17) * amp * 0.72f));
				}
				pts.push_back(p);
			}
			pts.push_back(a_to);
			return pts;
		}

		bool DrawPolyline(
			const std::vector<RE::NiPoint3>& a_pts,
			std::uint32_t                    a_mat,
			float                            a_intensity,
			float                            a_life)
		{
			if (a_pts.size() < 2) {
				return false;
			}
			const float         speed = 1.35f + (a_intensity * 0.55f);
			const std::uint32_t count = FrameBudget::ScaleCount(
				static_cast<std::uint32_t>(
					std::clamp(2.0f + (a_intensity * 3.0f), 2.0f, 6.0f)),
				2);
			bool accepted = false;
			for (std::size_t i = 1; i < a_pts.size(); ++i) {
				auto step = a_pts[i] - a_pts[i - 1];
				if (step.Unitize() <= 0.0f) {
					continue;
				}
				const auto& p = a_pts[i - 1];
				if (!FLP::Emit::EmitAt(
					p.x,
					p.y,
					p.z,
					step.x,
					step.y,
					step.z,
					a_mat,
					count,
					speed,
					a_life)) return false;
				accepted = true;
			}
			return accepted;
		}
	}

	void BeginFrame()
	{
		g_arcsThisFrame = 0;
	}

	void Update(float a_seconds)
	{
		const float dt = std::clamp(a_seconds, 0.0f, 0.08f);
		// Instant strikes keep their paid trunk. Side leaders grow along
		// the solved polyline, without generating a second wound.
		std::erase_if(forks,[&](Fork& fork) {
			auto* owner=RE::TESForm::LookupByID<RE::Actor>(fork.owner);
			if(!owner || !owner->parentCell || owner->parentCell->GetFormID()!=fork.cell ||
				(fork.age+=dt)>.32f || FrameBudget::SkipCosmetic()) return true;
			float left=std::min(12.f*fork.age,24.f*(.32f-fork.age));
			std::vector<RE::NiPoint3> path{fork.path.front()};
			for(std::size_t i=1;i<fork.path.size() && left>0;++i) {
				const auto a=path.back();
				const float length=a.GetDistance(fork.path[i]);
				if(length<.0001f) continue;
				auto b=a+(fork.path[i]-a)*std::min(1.f,left/length);
				const auto ray=WorldRay::CastFor(owner,a,b);
				if(!ray.queried) return true;
				if(ray.hit) b=ray.point;
				const auto t=AstralFire::ShieldStop(owner,a,b,0);
				path.push_back(a+(b-a)*float(std::min(1.,t)));
				if(t<=1 || ray.hit) break;
				left-=length;
			}
			return !DrawPolyline(path,fork.material,fork.intensity,.045f);
		});
		for (auto it = g_afterglow.begin(); it != g_afterglow.end();) {
			it->remain -= dt;
			if (it->remain <= 0.0f) {
				it = g_afterglow.erase(it);
				continue;
			}
			if (!FrameBudget::SkipCosmetic()) {
				Strike faint = it->strike;
				faint.intensity *= 0.40f;
				DrawPolyline(faint.points, faint.material, faint.intensity, 0.06f);
				for (const auto& branch : faint.branches) {
					DrawPolyline(branch, faint.material, faint.intensity * 0.55f, 0.05f);
				}
			}
			++it;
		}
	}

	void Clear()
	{
		g_arcsThisFrame = 0;
		g_afterglow.clear();
		forks.clear();
		g_poolDepth = 0;
	}

	std::uint32_t ActiveMaterial() noexcept
	{
		const auto mat = Construct::LastMaterial();
		return mat != 0 ? mat : kPlasma;
	}

	float DamageMul(std::uint32_t a_mat, float a_instability) noexcept
	{
		const auto  p = ProfileOf(a_mat);
		const float inst = 1.0f + (std::clamp(a_instability, 0.0f, 1.5f) * 0.35f);
		return std::clamp(p.damageMul * inst, 0.35f, 2.5f);
	}

	float ShoveMul(std::uint32_t a_mat) noexcept
	{
		return std::clamp(ProfileOf(a_mat).shoveMul, 0.25f, 2.0f);
	}

	float HopMul(std::uint32_t a_mat) noexcept
	{
		return std::clamp(ProfileOf(a_mat).hopMul, 0.35f, 2.5f);
	}

	bool BelowConductivityGate(std::uint32_t a_mat) noexcept
	{
		return FLP::Catalog::Conductivity(a_mat) < Config::Get().ArcPathConductivityGate();
	}

	float ConductAt(const RE::NiPoint3& a_pos) noexcept
	{
		const float gate = Config::Get().ArcPathConductivityGate();
		float       best = 0.0f;
		auto take = [&](std::uint32_t a_mat, float a_weight) {
			if (!FLP::Catalog::IsLiquid(a_mat) && a_mat != kBlood) {
				return;
			}
			const float c = FLP::Catalog::Conductivity(a_mat);
			if (c < gate) {
				return;
			}
			best = std::max(best, c * std::clamp(a_weight, 0.25f, 1.0f));
		};

		const auto sample = [&](float a_x, float a_y, float a_z) {
			const auto s = FLP::Particles::At(a_x, a_y, a_z);
			if (s.material >= 0 && s.count > 0) {
				take(static_cast<std::uint32_t>(s.material),
					static_cast<float>(s.count) / 8.0f);
			}
		};
		sample(a_pos.x, a_pos.y, a_pos.z);
		sample(a_pos.x, a_pos.y, a_pos.z + FromLegacyUnits(40.0f));
		sample(a_pos.x, a_pos.y, a_pos.z - FromLegacyUnits(20.0f));

		if (WaveField::Active() && WaveField::Contains(a_pos.x, a_pos.y)) {
			auto mat = WaveField::GrainAt(a_pos.x, a_pos.y);
			if (!mat) {
				mat = WaveField::BoundMaterial();
			}
			take(mat, 1.0f);
		}
		return best;
	}

	float ActorConduct(RE::Actor* a_actor) noexcept
	{
		if (!a_actor) {
			return 0.0f;
		}
		float c = ConductAt(a_actor->GetPosition());
		const float wet = Wetness::Of(a_actor);
		if (wet > 0.08f) {
			auto mat = Wetness::MaterialOf(a_actor);
			if (!mat) {
				mat = kWater;
			}
			const float wc = FLP::Catalog::Conductivity(mat);
			if (wc >= Config::Get().ArcPathConductivityGate()) {
				c = std::max(c, wc * wet);
			}
		}
		return c;
	}

	void ElectrifyVolume(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_pos,
		float               a_energy,
		std::uint32_t       a_bolt,
		RE::Actor*          a_ignore)
	{
		if (!a_anchor || a_energy < 0.8f || g_poolDepth > 0) {
			return;
		}
		const auto& cfg = Config::Get();
		float       medium = ConductAt(a_pos);
		if (a_ignore) {
			medium = std::max(medium, ActorConduct(a_ignore));
		}
		if (medium < cfg.ArcPathConductivityGate()) {
			return;
		}

		++g_poolDepth;
		const float radius = FromLegacyUnits(cfg.ArcPathPoolRadius()) * (0.55f + medium);
		const auto  around = Targeting::ActorsNearPoint(a_anchor, a_pos, radius, a_ignore);
		std::uint32_t hits = 0;
		for (auto* victim : around) {
			if (!victim || victim->IsDead() || hits >= 8) {
				continue;
			}
			const float vc = ActorConduct(victim);
			if (vc < cfg.ArcPathConductivityGate()) {
				continue;
			}
			const float dist = victim->GetPosition().GetDistance(a_pos);
			const float fall = 1.0f - std::clamp(dist / std::max(radius, 1.0f), 0.0f, 1.0f);
			const float taken = a_energy * cfg.ArcPathPoolShare() * medium * fall * (0.55f + vc * 0.45f);
			if (taken < 0.8f) {
				continue;
			}
			Kinetics::ApplyDamage(victim, taken);
			NonLethal::Stun(victim, taken * 0.55f);
			StaticMark::Mark(victim);
			Spec spec;
			spec.from = a_pos;
			auto chest = victim->GetPosition();
			chest.z += FromLegacyUnits(80.0f);
			spec.to = chest;
			spec.material = a_bolt ? a_bolt : kPlasma;
			spec.intensity = 0.45f + medium * 0.35f;
			spec.seed = victim->GetFormID() ^ static_cast<std::uint32_t>(hits * 17u);
			(void)DrawBolt(spec);
			++hits;
		}
		--g_poolDepth;
	}

	static Strike BuildStrike(const Spec& a_spec, bool gameplay)
	{
		const auto& cfg = Config::Get();
		const auto  profile = ProfileOf(a_spec.material);

		std::uint32_t segments = a_spec.segments ? a_spec.segments : cfg.ArcPathSegments();
		// A cosmetic LOD change must not reshape the collision trunk.
		segments = std::clamp(segments, 4u, 24u);
		if (!gameplay) {
			segments = FrameBudget::ScaleCount(segments, 4u);
			segments = std::clamp(segments, 4u, FrameBudget::SkipCosmetic() ? 10u : 24u);
		}

		float noise = a_spec.noiseAmp;
		if (noise <= 0.0f) {
			noise = FromLegacyUnits(cfg.ArcPathNoiseAmp()) * profile.noiseMul;
			noise *= 1.0f + (std::clamp(a_spec.instability, 0.0f, 1.5f) * cfg.ArcPathInstabilityNoise());
		}

		std::uint32_t branches = a_spec.branchDepth;
		if (branches == 0) {
			const float want =
				static_cast<float>(cfg.ArcPathMaxBranches()) * profile.branchMul *
				(0.55f + std::clamp(a_spec.instability, 0.0f, 1.5f) * cfg.ArcPathInstabilityBranch());
			branches = static_cast<std::uint32_t>(std::clamp(want, 0.0f, 4.0f));
		}
		branches = std::min(branches, cfg.ArcPathMaxBranches());

		Strike out;
		out.material = a_spec.material ? a_spec.material : kPlasma;
		out.intensity = std::clamp(a_spec.intensity, 0.15f, 2.5f);
		out.points = BuildPath(
			a_spec.from,
			a_spec.to,
			segments,
			noise,
			profile.teleport * (0.5f + a_spec.instability),
			a_spec.seed ? a_spec.seed : 1u);

		if (profile.flicker > 0.0f && Hash01(a_spec.seed, 7) < profile.flicker * 0.35f) {
			out.intensity *= 0.55f + Hash01(a_spec.seed, 8) * 0.55f;
		}

		if (branches > 0 && out.points.size() >= 4) {
			out.branches.reserve(branches);
			RE::NiPoint3 u;
			RE::NiPoint3 v;
			Chamber::Axes(a_spec.to - a_spec.from, u, v);
			for (std::uint32_t b = 0; b < branches; ++b) {
				const std::size_t mid =
					1 + static_cast<std::size_t>(
							Hash01(a_spec.seed, 200 + b) * static_cast<float>(out.points.size() - 3));
				const auto& root = out.points[std::min(mid, out.points.size() - 2)];
				const float len = noise * (0.45f + Hash01(a_spec.seed, 220 + b) * 0.55f);
				const auto  tip =
					root + (u * (HashSigned(a_spec.seed, 240 + b) * len)) +
					(v * (HashSigned(a_spec.seed, 260 + b) * len * 0.8f));
				const std::uint32_t stubSegs = 2u + (HashMix(a_spec.seed + b) & 1u);
				out.branches.push_back(BuildPath(
					root,
					tip,
					stubSegs,
					noise * 0.45f,
					profile.teleport * 0.5f,
					a_spec.seed + 300u + b));
			}
		}
		return out;
	}

	Strike Solve(const Spec& a_spec)
	{
		return BuildStrike(a_spec, false);
	}

	static bool Submit(const Strike& a_strike)
	{
		if (a_strike.points.size() < 2) {
			return false;
		}
		const float life = 0.10f + (a_strike.intensity * 0.04f);
		if (!DrawPolyline(a_strike.points, a_strike.material, a_strike.intensity, life)) return false;
		for (const auto& branch : a_strike.branches) {
			DrawPolyline(branch, a_strike.material, a_strike.intensity * 0.45f, life * 0.85f);
		}
		return true;
	}

	// The live stroke is already solved by the growing tip. Never jitter it
	// into a second path, or permit contact when submission is refused.
	bool Filament(RE::Actor* caster,const Spec& spec)
	{
		const auto length=spec.from.GetDistance(spec.to);
		if(!caster || !(length>.0001f) || !BudgetOk()) return false;
		const auto ray=WorldRay::CastFor(caster,spec.from,spec.to);
		if(!ray.queried || (ray.hit && ray.point.GetDistance(spec.to)>.001f)) return false;
		Spend();
		Strike s;
		s.material=spec.material;
		s.intensity=spec.intensity;
		const auto n=std::clamp(int(std::ceil(length/.12f)),2,24);
		for(int i=0;i<=n;++i) s.points.push_back(spec.from+(spec.to-spec.from)*(float(i)/float(n)));
		if(!Submit(s)) return false;
		WeaveVisual::Illuminate(caster,{spec.to.x,spec.to.y,spec.to.z},true);
		return true;
	}

	void Draw(const Strike& strike) { (void)Submit(strike); }

	void Flash(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale)
	{
		VisualFx::OverlayBurst(a_pos, a_mat ? a_mat : kPlasma, std::clamp(a_scale, 0.10f, 1.25f));
	}

	static bool RenderBolt(const Spec& a_spec, Strike& strike, bool gameplay,
		RE::Actor* caster = nullptr, bool stream = false)
	{
		strike = {};
		if (!BudgetOk()) {
			return false;
		}
		Spend();
		strike = BuildStrike(a_spec, gameplay);
		if (caster) {
			auto& path = strike.points;
			for (std::size_t i = 1; i < path.size(); ++i) {
				if (path[i-1].GetDistance(path[i]) < 0.0001f) continue;
				const auto body = WorldRay::CastFor(caster, path[i-1], path[i]);
				if (!body.queried) return false;
				const auto stop=AstralFire::ShieldStop(caster,path[i-1],body.hit ? body.point:path[i],0);
				if(stop<=1) {
					if(!stream) return false;
					const auto end=body.hit ? body.point:path[i];
					path[i]=path[i-1]+(end-path[i-1])*float(stop);
					path.resize(i+1);
					strike.branches.clear();
					break;
				}
				if (!body.hit) continue;
				// The collector has no actor identity. Use the same terminal
				// proxy for all targeted arcs, never extrapolate past contact.
				if (!stream && body.point.GetDistance(a_spec.to) > 0.32f) return false;
				path[i] = body.point;
				path.resize(i+1);
				strike.branches.clear();
				break;
			}
		}
		auto growing=caster ? std::move(strike.branches):decltype(strike.branches){};
		if(caster) strike.branches.clear();
		if (!Submit(strike)) return false;
		if(caster && caster->parentCell) {
			const auto& end=strike.points.back();
			WeaveVisual::Illuminate(caster,{end.x,end.y,end.z},true);
			for(auto& branch:growing) if(branch.size()>1 && forks.size()<16)
				forks.push_back({caster->GetFormID(),caster->parentCell->GetFormID(),strike.material,
					strike.intensity*.45f,0,std::move(branch)});
		}
		if (!strike.points.empty()) {
			const std::size_t mid = strike.points.size() / 2;
			Flash(strike.points[mid], strike.material, 0.22f + (strike.intensity * 0.18f));
		}
		const float glow = Config::Get().ArcPathAfterglow();
		const std::size_t glowCap = FrameBudget::SkipCosmetic() ? 2 : 6;
		if (glow > 0.0f && !FrameBudget::SkipCosmetic() && g_afterglow.size() < glowCap) {
			g_afterglow.push_back(Afterglow{ strike, glow });
		}
		return true;
	}

	bool Transfer(RE::Actor* caster, const Spec& spec, Strike* stream)
	{
		Strike solved;
		if (!caster || !RenderBolt(spec, solved, true, caster, stream != nullptr)) return false;
		if (stream) *stream = std::move(solved);
		return true;
	}

	bool DrawBolt(const Spec& a_spec)
	{
		Strike strike;
		return RenderBolt(a_spec, strike, false);
	}

	bool DrawBolt(const Spec& a_spec, Strike& strike)
	{
		return RenderBolt(a_spec, strike, true);
	}

	RE::Actor* SelectTarget(
		RE::Actor*                    a_caster,
		const RE::NiPoint3&           a_from,
		float                         a_reach,
		RE::Actor*                    a_excludeCaster,
		const std::vector<std::uint32_t>* a_ignore)
	{
		if (!a_caster || a_reach <= 1.0f) {
			return nullptr;
		}
		std::unordered_set<std::uint32_t> skip;
		if (a_ignore) {
			skip.insert(a_ignore->begin(), a_ignore->end());
		}
		const float fromCond = ConductAt(a_from);
		const float search = a_reach * (1.0f + fromCond * Config::Get().ArcPathLiquidReach());
		const auto around = Targeting::ActorsNearPoint(a_caster, a_from, search, a_excludeCaster);
		RE::Actor* best = nullptr;
		float      bestScore = -1.0f;
		for (auto* victim : around) {
			if (!victim || victim->IsDead()) {
				continue;
			}
			if (skip.contains(victim->GetFormID())) {
				continue;
			}
			if (!victim->IsHostileToActor(a_caster)) {
				continue;
			}
			const float dist = victim->GetPosition().GetDistance(a_from);
			const float vc = ActorConduct(victim);
			const bool  bridged = fromCond >= Config::Get().ArcPathConductivityGate() &&
				vc >= Config::Get().ArcPathConductivityGate();
			const float limit = bridged ? search : a_reach;
			if (dist > limit) {
				continue;
			}
			const float near01 = 1.0f - (dist / std::max(limit, 1.0f));
			const float wet = Wetness::ShockMul(victim);
			const float score = (near01 * 1.0f) + ((wet - 1.0f) * 0.55f) + (vc * 0.70f) +
				(bridged ? 0.45f : 0.0f);
			if (score > bestScore) {
				bestScore = score;
				best = victim;
			}
		}
		return best;
	}
}
