#include "Liquid.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "MaterialConservation.h"
#include "PlanetContext.h"
#include "Muzzle.h"

#include "Config.h"
#include "Construct.h"
#include "FrameBudget.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Liquid
{
	namespace
	{
		enum class Shape : std::uint8_t
		{
			Droplets = 0,
			Globs,
			Shards,
			Mist,
			Filaments,
			Chains,
			Web,
			Teleport,
			Burning,
			Motes
		};

		struct SchoolRow
		{
			const char* school;
			Shape       shape;
			float       countMul;
			float       spreadMul;
			float       velMul;
			float       mergeMul;
		};

		constexpr SchoolRow kSchools[] = {
			{ "Pyrolysis", Shape::Burning, 1.15f, 1.10f, 1.05f, 0.80f },
			{ "Cryonics", Shape::Shards, 1.20f, 0.85f, 0.90f, 1.15f },
			{ "Voltaics", Shape::Filaments, 1.10f, 1.20f, 1.15f, 0.90f },
			{ "Gravitics", Shape::Globs, 0.70f, 0.70f, 0.80f, 1.25f },
			{ "Bindings", Shape::Web, 0.85f, 0.60f, 0.75f, 1.30f },
			{ "Kinetics", Shape::Shards, 1.10f, 1.00f, 1.10f, 0.95f },
			{ "Photonics", Shape::Mist, 1.25f, 1.40f, 1.20f, 0.70f },
			{ "Vitalics", Shape::Droplets, 1.00f, 0.90f, 0.95f, 1.05f },
			{ "Synthetics", Shape::Shards, 0.90f, 0.80f, 0.85f, 1.20f },
			{ "Entropy", Shape::Droplets, 1.30f, 1.15f, 1.00f, 0.85f },
			{ "Phasics", Shape::Filaments, 1.20f, 1.25f, 1.10f, 0.75f },
			{ "Osmotics", Shape::Globs, 0.60f, 0.55f, 0.70f, 1.45f },
			{ "Atmospherics", Shape::Mist, 1.35f, 1.50f, 1.25f, 0.65f },
			{ "Abyssal", Shape::Teleport, 1.05f, 1.00f, 0.90f, 1.10f },
			{ "Celestial", Shape::Motes, 1.10f, 1.20f, 1.05f, 0.80f },
			{ "Clockwork", Shape::Shards, 0.95f, 0.75f, 0.90f, 1.15f },
			{ "Runics", Shape::Web, 0.88f, 0.65f, 0.80f, 1.22f },
			{ "Tactics", Shape::Shards, 1.05f, 0.95f, 1.05f, 0.98f },
			{ "Illumination", Shape::Motes, 1.18f, 1.30f, 1.10f, 0.72f },
		};

		[[nodiscard]] bool NameEq(std::string_view a_a, std::string_view a_b)
		{
			if (a_a.size() != a_b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_a.size(); ++i) {
				const auto a = static_cast<char>(std::tolower(static_cast<unsigned char>(a_a[i])));
				const auto b = static_cast<char>(std::tolower(static_cast<unsigned char>(a_b[i])));
				if (a != b) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] const SchoolRow* FindSchool(std::string_view a_school)
		{
			if (a_school.empty()) {
				return nullptr;
			}
			for (const auto& row : kSchools) {
				if (NameEq(row.school, a_school)) {
					return &row;
				}
			}
			return nullptr;
		}

		[[nodiscard]] Shape ShapeOf(std::uint32_t a_mat, std::string_view a_school)
		{
			if (const auto* row = FindSchool(a_school)) {
				return row->shape;
			}
			if (FLP::Catalog::IsGas(a_mat) || FLP::Catalog::IsPhaseFluid(a_mat)) {
				return Shape::Filaments;
			}
			if (FLP::Catalog::IsGranular(a_mat)) {
				return Shape::Shards;
			}
			return FLP::Catalog::Viscosity(a_mat) >= 0.70f ? Shape::Globs : Shape::Droplets;
		}

		[[nodiscard]] bool IsStreamMat(std::uint32_t a_mat)
		{
			return FLP::Catalog::IsGas(a_mat) || FLP::Catalog::IsPhaseFluid(a_mat) ||
			       FLP::Catalog::Viscosity(a_mat) < 0.22f;
		}

		struct Glob
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  vel;
			float         mass{ 1.0f };
			float         temperatureC{ 15.f };
			float         density{ 1.f };
			float         travelled{ 0.0f };
			float         radius{ 36.0f };
			std::uint32_t material{ 14 };
			std::string   school;
			Construct::Charge charge{};
			float                      instability{ 0.0f };
			std::vector<RE::TESFormID> payloads;
			bool                       live{ false };
		};

		[[nodiscard]] float GlobRadius(const Glob& glob)
		{
			return MaterialConservation::Radius(
				Config::Get().LiquidHitRadius() * (0.45f + FLP::Catalog::Viscosity(glob.material)),
				glob.mass, glob.density);
		}

		struct Stream
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::TESFormID toward{ 0 };
			float         life{ 0.0f };
			float         pulse{ 0.0f };
			float         travelled{ 0.0f };
			std::uint32_t material{ 14 };
			std::uint32_t count{ 24 };
			float         speed{ 2.8f };
			std::string   school;
			Construct::Charge charge{};
			std::vector<RE::TESFormID> payloads;
			bool                       live{ false };
		};

		std::vector<Glob>   g_globs;
		std::vector<Stream> g_streams;
		float               g_tickTravel{ 0.0f };

		[[nodiscard]] std::size_t LiveGlobCount() noexcept
		{
			std::size_t n = 0;
			for (const auto& g : g_globs) {
				if (g.live) {
					++n;
				}
			}
			return n;
		}

		[[nodiscard]] std::size_t LiveStreamCount() noexcept
		{
			std::size_t n = 0;
			for (const auto& s : g_streams) {
				if (s.live) {
					++n;
				}
			}
			return n;
		}

		[[nodiscard]] Glob* AcquireGlob()
		{
			for (auto& g : g_globs) {
				if (!g.live) {
					g = Glob{};
					g.live = true;
					return &g;
				}
			}
			if (g_globs.size() >= Config::Get().LiquidMaxGlobs()) {
				return nullptr;
			}
			g_globs.emplace_back();
			g_globs.back().live = true;
			return &g_globs.back();
		}

		[[nodiscard]] Stream* AcquireStream()
		{
			for (auto& s : g_streams) {
				if (!s.live) {
					s = Stream{};
					s.live = true;
					return &s;
				}
			}
			if (g_streams.size() >= Config::Get().LiquidMaxStreams()) {
				return nullptr;
			}
			g_streams.emplace_back();
			g_streams.back().live = true;
			return &g_streams.back();
		}

		void KillGlob(Glob& a_g)
		{
			a_g = Glob{};
		}

		void KillStream(Stream& a_s)
		{
			a_s = Stream{};
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 0.8f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] std::uint32_t SplashCount(std::uint32_t a_mat, std::string_view a_school, float a_mass)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			float n = (static_cast<float>(d.splitMin) + static_cast<float>(d.splitMax)) * 0.5f;
			n *= std::clamp(a_mass, 0.35f, 2.5f);
			if (const auto* row = FindSchool(a_school)) {
				n *= row->countMul;
			}
			const auto shape = ShapeOf(a_mat, a_school);
			if (shape == Shape::Mist || shape == Shape::Filaments || shape == Shape::Motes) {
				n *= 1.35f;
			} else if (shape == Shape::Globs || shape == Shape::Web) {
				n *= 0.65f;
			}
			return FrameBudget::ScaleCount(
				static_cast<std::uint32_t>(std::clamp(n * 14.0f, 8.0f, 240.0f)),
				8);
		}

		void ApplyPayloads(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::Actor* a_victim, const std::vector<RE::TESFormID>& a_payloads)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (a_spell) {
				(void)VmBridge::CastSpell(a_caster, a_spell, a_victim);
			}
			for (const auto id : a_payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void SplashAt(
			RE::Actor*                     a_caster,
			RE::SpellItem*                 a_spell,
			const RE::NiPoint3&            a_pos,
			std::uint32_t                  a_mat,
			std::string_view               a_school,
			float                          a_mass,
			float                          a_energy,
			const std::vector<RE::TESFormID>& a_payloads,
			float                          a_instability = 0.0f,
			float                          a_radius = 0.f, bool carrier = false, float speedScale = 1.f)
		{
			const auto& cfg = Config::Get();
			const auto& d = FLP::Catalog::Get(a_mat);
			float spread = std::max(0.20f, d.spread);
			float speed = std::max(0.40f, d.speed) * speedScale;
			if (const auto* row = FindSchool(a_school)) {
				spread *= row->spreadMul;
				speed *= row->velMul;
			}

			const auto n = carrier ?
				static_cast<std::uint32_t>(SplashCount(a_mat, a_school, 1.f) * a_mass) :
				SplashCount(a_mat, a_school, a_mass);
			if (n) (void)FLP::Emit::SplashAt(a_pos.x, a_pos.y, a_pos.z, a_mat, n, speed * spread);

			const auto shape = ShapeOf(a_mat, a_school);
			const float radius = (a_radius > 0.f ? a_radius : cfg.LiquidHitRadius() * (0.55f + d.viscosity)) * SpellForms::TuningFor(a_spell, 'J').secondary;
			MaterialFx::HitWorld(a_pos, a_mat, radius, a_energy);

			auto* exclude = cfg.LiquidHurtsCaster() ? nullptr : a_caster;
			const auto caught = carrier ? Targeting::HostilesNearPoint(a_caster, a_pos, radius) :
				Targeting::ActorsNearPoint(a_caster, a_pos, radius, exclude);
			std::size_t hurt = 0;
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				const float dist = a_pos.GetDistance(victim->GetPosition());
				const float share = 1.0f - std::clamp(dist / (carrier ? radius : std::max(radius, 1.0f)), 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				const float damage = std::min(
					a_energy * cfg.LiquidEnergyToDamage() * share * (0.70f + a_mass * 0.30f),
					cfg.LiquidMaxDamage());
				MaterialFx::Wound(victim, damage, a_mat);
				ApplyPayloads(a_caster, a_spell, victim, a_payloads);
				const bool detach = shape == Shape::Shards || shape == Shape::Globs || shape == Shape::Web ||
				                    MaterialFx::WantsDetach(a_mat);
				MaterialFx::Soak(victim, a_mat, damage, detach);
				const float shove = std::clamp(
					damage * cfg.LiquidEnergyToShove() * MaterialFx::ShoveMul(a_mat),
					1.0f,
					16.0f);
				if (a_caster) {
					(void)Motion::Shove(a_caster, victim, shove);
				}
				Kinetics::Track(victim, a_caster);
				++hurt;
			}
			if (hurt > 0 && !carrier) {
				Triggers::ReportImpact();
			}
			MaterialFx::AfterBreak(a_caster, a_pos, a_mat, a_energy, a_instability + a_mass * 0.15f);
			SurfaceFlow::Seed(a_caster, a_pos, a_mat, a_mass);
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Liquid] splash mat {} school '{}' n={} R={:.0f} hurt={} shape={}",
					a_mat,
					a_school.empty() ? "-" : std::string(a_school).c_str(),
					n,
					radius,
					hurt,
					static_cast<unsigned>(shape));
			}
		}

		bool AbsorbNearby(Glob& a_glob, std::size_t a_self)
		{
			const auto& cfg = Config::Get();
			const float reach = cfg.LiquidMergeRadius();
			if (reach <= 0.0f) {
				return false;
			}
			float tension = FLP::Catalog::SurfaceTension(a_glob.material);
			float visc = FLP::Catalog::Viscosity(a_glob.material);
			if (const auto* row = FindSchool(a_glob.school)) {
				tension *= row->mergeMul;
			}
			if (tension < 0.12f && visc < 0.35f) {
				return false;
			}
			for (std::size_t i = 0; i < g_globs.size(); ++i) {
				if (i == a_self) {
					continue;
				}
				auto& other = g_globs[i];
				if (!other.live || other.material != a_glob.material ||
					other.caster != a_glob.caster || other.spell != a_glob.spell ||
					other.school != a_glob.school || other.payloads != a_glob.payloads) {
					continue;
				}
				if (a_glob.pos.GetDistance(other.pos) > reach) {
					continue;
				}
				const float m1 = a_glob.mass;
				const float m2 = other.mass;
				const float volume = MaterialConservation::Volume(m1, a_glob.density) +
					MaterialConservation::Volume(m2, other.density);
				a_glob.vel = MaterialConservation::Weighted(a_glob.vel, m1, other.vel, m2);
				a_glob.pos = MaterialConservation::Weighted(a_glob.pos, m1, other.pos, m2);
				a_glob.temperatureC = MaterialConservation::Weighted(a_glob.temperatureC, m1, other.temperatureC, m2);
				a_glob.mass = m1 + m2;
				a_glob.density = MaterialConservation::DensityOf(a_glob.mass, volume);
				a_glob.radius = GlobRadius(a_glob);
				Construct::AddPotential(a_glob.charge, other.charge.potential);
				a_glob.charge.arcane += other.charge.arcane * 0.5f;
				a_glob.charge.arcane += MaterialFx::MergeEnergy(a_glob.material, m2);
				a_glob.instability += MaterialFx::MergeInstability(a_glob.material, m2);
				other.charge = {};
				KillGlob(other);
				return true;
			}
			return false;
		}

		void BurstGlob(Glob& a_glob, RE::Actor* a_caster)
		{
			auto* spell = a_glob.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_glob.spell) : nullptr;
			const float energy = std::max(a_glob.charge.arcane, a_glob.mass * 40.0f);
			SplashAt(
				a_caster,
				spell,
				a_glob.pos,
				a_glob.material,
				a_glob.school,
				a_glob.mass,
				energy,
				a_glob.payloads,
				a_glob.instability, a_glob.radius);
			Construct::Burst(a_caster, a_glob.pos, a_glob.charge, false);
		}
	}

	void Spill(RE::Actor* caster, const RE::NiPoint3& point, std::uint32_t material,
		std::string_view school, float mass, float energy, float radius, float speedScale)
	{
		if (!caster || !(mass > 0 && energy > 0 && radius > 0)) return;
		FLP::Emit::MagicScope magicBorn;
		SplashAt(caster, nullptr, point, material, school, mass, energy, {}, 0.f, radius, true, speedScale);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
	FLP::Emit::MagicScope magicBorn;  // spell liquid: magic-born
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.LiquidEnabled()) {
			return false;
		}

		const auto mat = Construct::LastMaterial();
		const auto school = std::string{ Construct::LastSchool() };
		const auto emitters = std::max(1u, a_projectiles);

		std::vector<RE::TESFormID> payloadIDs;
		if (a_payloads) {
			payloadIDs.reserve(a_payloads->size());
			for (auto* p : *a_payloads) {
				if (p) {
					payloadIDs.push_back(p->GetFormID());
				}
			}
		}

		if (IsStreamMat(mat)) {
			auto* s = AcquireStream();
			if (!s) {
				return false;
			}
			s->caster = a_caster->GetFormID();
			s->spell = a_spell->GetFormID();
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				s->toward = target->GetFormID();
			}
			s->life = cfg.LiquidStreamDuration();
			s->material = mat;
			s->school = school;
			s->count = SplashCount(mat, school, 1.0f) / 4;
			s->count = std::max(8u, s->count * emitters);
			s->speed = FLP::Catalog::Speed(mat) * SpellForms::TuningFor(a_spell, 'J').extent;
			s->charge = Construct::Forge(20.0f * static_cast<float>(emitters));
			s->payloads = std::move(payloadIDs);
			if (cfg.Verbose()) {
				REX::DEBUG("[Liquid] stream mat {} emitters {}", mat, emitters);
			}
			return true;
		}

		if (LiveGlobCount() + emitters > cfg.LiquidMaxGlobs()) {
			return false;
		}

		const bool pack = FLP::Catalog::Viscosity(mat) >= 0.62f;
		const auto nGlobs = pack ? 1u : emitters;
		const float massEach = pack ? static_cast<float>(emitters) : 1.0f;
		auto origin = a_caster->GetPosition();
		origin = Muzzle::From(a_caster, origin + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
		auto dir = AimFrom(a_caster, origin);
		const float speed = cfg.LiquidSpeed() * SpellForms::TuningFor(a_spell, 'J').extent * (0.55f + FLP::Catalog::Spread(mat) * 0.45f);
		if (const auto* row = FindSchool(school)) {
			dir = dir * row->velMul;
		}

		for (std::uint32_t i = 0; i < nGlobs; ++i) {
			auto* g = AcquireGlob();
			if (!g) {
				break;
			}
			g->caster = a_caster->GetFormID();
			g->spell = a_spell->GetFormID();
			g->pos = origin;
			g->vel = dir * speed;
			if (nGlobs > 1) {
				const float yaw = (static_cast<float>(i) - (static_cast<float>(nGlobs) - 1.0f) * 0.5f) * 0.12f;
				g->vel.x += std::sin(yaw) * speed * 0.15f;
				g->vel.y += std::cos(yaw) * speed * 0.15f;
			}
			g->mass = massEach;
			g->material = mat;
			g->school = school;
			const auto& def = FLP::Catalog::Get(mat);
			g->temperatureC = PlanetContext::TemperatureC();
			if (!def.solid && !def.gas && def.meltC < FLP::Catalog::kNoTemp)
				g->temperatureC = std::max(g->temperatureC, def.meltC);
			g->density = MaterialConservation::PhaseDensity(def.density,
				def.becomeLiquid ? FLP::Catalog::Density(def.becomeLiquid) : 0.f, def.meltC, g->temperatureC);
			g->radius = GlobRadius(*g);
			g->charge = Construct::Forge(18.0f * massEach);
			g->payloads = payloadIDs;
		}
		if (cfg.Verbose()) {
			REX::DEBUG("[Liquid] {} glob(s) mat {} mass {:.2f}", nGlobs, mat, massEach);
		}
		return true;
	}

	void Update(float a_seconds)
	{
	FLP::Emit::MagicScope magicBorn;  // spell liquid: magic-born
		if (a_seconds <= 0.0f || (LiveGlobCount() == 0 && LiveStreamCount() == 0)) {
			return;
		}
		const auto& cfg = Config::Get();
		float       tickMax = 0.0f;

		for (auto& stream : g_streams) {
			if (!stream.live) {
				continue;
			}
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(stream.caster);
			if (!caster) {
				KillStream(stream);
				continue;
			}
			stream.life -= a_seconds;
			stream.pulse += a_seconds;
			if (stream.pulse >= cfg.LiquidStreamInterval()) {
				stream.pulse = 0.0f;
				auto origin = caster->GetPosition();
				origin = Muzzle::From(caster, origin + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
				auto* toward = stream.toward ? RE::TESForm::LookupByID<RE::TESObjectREFR>(stream.toward) : nullptr;
				auto dir = toward ? toward->GetPosition() - origin : AimFrom(caster, origin);
				if (dir.Unitize() <= 0.0f) {
					dir = AimFrom(caster, origin);
				}
				if (!FrameBudget::SkipCosmetic()) {
					(void)FLP::Emit::EmitAt(origin.x, origin.y, origin.z, dir.x, dir.y, dir.z, stream.material, stream.count, stream.speed);
				}
				auto* spell = stream.spell ? RE::TESForm::LookupByID<RE::SpellItem>(stream.spell) : nullptr;
				const auto hit = origin + (dir * cfg.LiquidStreamRange());
				stream.travelled += cfg.LiquidStreamRange();
				tickMax = std::max(tickMax, cfg.LiquidStreamRange());
				const float slice = stream.charge.arcane * 0.18f;
				SplashAt(caster, spell, toward ? toward->GetPosition() : hit, stream.material, stream.school, 0.55f, slice, stream.payloads);
			}
			if (stream.life <= 0.0f) {
				Construct::Burst(caster, caster->GetPosition(), stream.charge);
				KillStream(stream);
			}
		}

		const float gravity = cfg.LiquidGravity();
		for (std::size_t i = 0; i < g_globs.size(); ++i) {
			auto& glob = g_globs[i];
			if (!glob.live) {
				continue;
			}
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(glob.caster);
			if (!caster) {
				KillGlob(glob);
				continue;
			}
			if (AbsorbNearby(glob, i)) {
				continue;
			}

			const float dens = std::clamp(glob.density, 0.05f, 2.8f);
			glob.vel.z -= gravity * dens * a_seconds;
			const auto from = glob.pos;
			const auto to = glob.pos + (glob.vel * a_seconds);
			const float step = from.GetDistance(to);

			const auto nearby = Targeting::ActorsNearPoint(
				caster, from + ((to - from) * 0.5f), glob.radius + (step * 0.5f),
				cfg.LiquidHurtsCaster() ? nullptr : caster);
			bool hit = false;
			for (auto* actor : nearby) {
				if (actor && actor->GetPosition().GetDistance(to) <= glob.radius + 40.0f) {
					glob.pos = actor->GetPosition();
					hit = true;
					break;
				}
			}
			if (!hit && to.z <= caster->GetPosition().z - 20.0f) {
				glob.pos = to;
				glob.pos.z = caster->GetPosition().z;
				hit = true;
			}

			glob.travelled += step;
			tickMax = std::max(tickMax, step);
			if (hit || glob.travelled >= cfg.LiquidMaxRange()) {
				BurstGlob(glob, caster);
				KillGlob(glob);
				continue;
			}
			glob.pos = to;
		}
		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return LiveGlobCount() + LiveStreamCount();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& g : g_globs) {
			if (g.live) {
				total += g.charge.potential + g.charge.arcane;
			}
		}
		for (const auto& s : g_streams) {
			if (s.live) {
				total += s.charge.potential + s.charge.arcane;
			}
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& g : g_globs) {
			if (g.live) {
				taken += Construct::TakePotential(g.charge, frac);
			}
		}
		for (auto& s : g_streams) {
			if (s.live) {
				taken += Construct::TakePotential(s.charge, frac);
			}
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float t = g_tickTravel;
		g_tickTravel = 0.0f;
		return t;
	}

	void Collapse()
	{
		for (auto& g : g_globs) {
			if (!g.live) {
				continue;
			}
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(g.caster);
			Construct::Burst(caster, g.pos, g.charge);
		}
		for (auto& s : g_streams) {
			if (!s.live) {
				continue;
			}
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(s.caster);
			if (caster) {
				Construct::Burst(caster, caster->GetPosition(), s.charge);
			}
		}
		g_globs.clear();
		g_streams.clear();
	}

	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy)
	{
		if (a_radius <= 0.0f) {
			return;
		}
		for (auto& glob : g_globs) {
			if (!glob.live) {
				continue;
			}
			const float dist = glob.pos.GetDistance(a_pos);
			if (dist > a_radius) {
				continue;
			}
			const float falloff = 1.0f - std::clamp(dist / a_radius, 0.0f, 1.0f);
			glob.vel = glob.vel + (a_vel * falloff);
			glob.instability += a_energy * 0.0006f * falloff;
		}
	}

	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass)
	{
		float       best = a_radius;
		std::size_t idx = g_globs.size();
		for (std::size_t i = 0; i < g_globs.size(); ++i) {
			if (!g_globs[i].live) {
				continue;
			}
			const float d = g_globs[i].pos.GetDistance(a_pos);
			if (d < best) {
				best = d;
				idx = i;
			}
		}
		if (idx >= g_globs.size() || !g_globs[idx].live) {
			return false;
		}
		a_mat = g_globs[idx].material;
		a_mass = g_globs[idx].mass;
		KillGlob(g_globs[idx]);
		return true;
	}

	void Clear()
	{
		g_globs.clear();
		g_streams.clear();
		g_tickTravel = 0.0f;
	}
}
