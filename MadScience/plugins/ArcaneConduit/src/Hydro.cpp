#include "Hydro.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "WaveField.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Hydro
{
	namespace
	{
		enum class Mode : std::uint8_t
		{
			Jet = 0,
			Splash,
			Geyser,
			Undertow,
			Vortex,
			Whirlpool,
			Wave,
			Fog,
			Freeze,
			Boil,
			Riptide,
			Step,
			Brine,
			IceLance,
			Fall
		};

		struct Force
		{
			FLP::Particles::HydroForce gpu{};
			float                      life{ 0 };
		};

		struct Hit
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			float         cooldown{ 0 };
		};

		struct Bleed
		{
			RE::TESFormID victim{ 0 };
			RE::TESFormID caster{ 0 };
			float         dps{ 0 };
			float         left{ 0 };
		};

		struct Puddle
		{
			RE::NiPoint3  pos{};
			std::uint32_t mat{ 0 };
			float         life{ 0 };
			float         radius{ 160.0f };
			float         drip{ 0 };
			RE::TESFormID caster{ 0 };
		};

		std::vector<Force>  g_forces;
		std::vector<Bleed>  g_bleeds;
		std::vector<Puddle> g_puddles;
		Hit                g_hit;
		RE::NiPoint3       g_last{};
		bool               g_haveLast{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<unsigned char>(a_hay[i + j]);
					const auto b = static_cast<unsigned char>(a_needle[j]);
					if (std::tolower(a) != std::tolower(b)) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] Mode ModeOf(std::string_view a_edid, std::string_view a_hint)
		{
			std::string s;
			s.reserve(a_edid.size() + a_hint.size() + 1);
			s.append(a_edid);
			s.push_back(' ');
			s.append(a_hint);
			if (ContainsI(s, "waterfall") || ContainsI(s, "icefall") ||
			    ContainsI(s, "voidfall") || ContainsI(s, "cascade")) {
				return Mode::Fall;
			}
			if (ContainsI(s, "riptide")) {
				return Mode::Riptide;
			}
			if (ContainsI(s, "splashstep") || ContainsI(s, "splash_step")) {
				return Mode::Step;
			}
			if (ContainsI(s, "brine") || ContainsI(s, "watershield") || ContainsI(s, "water_shield")) {
				return Mode::Brine;
			}
			if (ContainsI(s, "icelance") || ContainsI(s, "ice_lance")) {
				return Mode::IceLance;
			}
			if (ContainsI(s, "geyser")) {
				return Mode::Geyser;
			}
			if (ContainsI(s, "undertow")) {
				return Mode::Undertow;
			}
			if (ContainsI(s, "whirlpool")) {
				return Mode::Whirlpool;
			}
			if (ContainsI(s, "whirl") || ContainsI(s, "vortex") || ContainsI(s, "maelstrom")) {
				return Mode::Vortex;
			}
			if (ContainsI(s, "deluge") || ContainsI(s, "tidal") || ContainsI(s, "wave")) {
				return Mode::Wave;
			}
			if (ContainsI(s, "freeze") || ContainsI(s, "flashfreeze")) {
				return Mode::Freeze;
			}
			if (ContainsI(s, "steam") || ContainsI(s, "boil")) {
				return Mode::Boil;
			}
			if (ContainsI(s, "fog") || ContainsI(s, "mist")) {
				return Mode::Fog;
			}
			if (ContainsI(s, "splash")) {
				return Mode::Splash;
			}
			return Mode::Jet;
		}

		[[nodiscard]] std::uint32_t WaterFamily(std::uint32_t a_mat) noexcept
		{
			// Water is MaterialID 0. Unset/gel default from Construct becomes water.
			if (a_mat == 0 || a_mat == 14) {
				return static_cast<std::uint32_t>(FLP::Emit::Material::Water);
			}
			return a_mat;
		}

		[[nodiscard]] std::uint32_t IceOf(std::uint32_t a_mat) noexcept
		{
			const auto sib = FLP::Catalog::PhaseSibling(a_mat, "ice");
			return sib ? sib : static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
		}

		[[nodiscard]] std::uint32_t MistOf(std::uint32_t a_mat) noexcept
		{
			const auto sib = FLP::Catalog::PhaseSibling(a_mat, "mist");
			return sib ? sib : static_cast<std::uint32_t>(FLP::Emit::Material::Mist);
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

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_last = a_pos;
			g_haveLast = true;
		}

		void PushForce(const FLP::Particles::HydroForce& a_force, float a_life)
		{
			if (g_forces.size() >= FLP::Particles::kMaxHydroForces) {
				g_forces.erase(g_forces.begin());
			}
			Force f;
			f.gpu = a_force;
			f.life = std::max(0.05f, a_life);
			g_forces.push_back(f);
		}

		enum class HitKind : std::uint8_t
		{
			Blunt = 0,
			Cut,
			Soak
		};

		[[nodiscard]] float CutDamage(std::uint32_t a_mat, std::uint32_t a_count, float a_fat)
		{
			const auto& cfg = Config::Get();
			const float mass = std::max(0.20f, FLP::Catalog::Density(a_mat)) *
				static_cast<float>(std::max(8u, a_count)) * cfg.HydroMassPerParticle();
			const float v = cfg.HydroCutSpeed();
			const float ke = 0.5f * mass * v * v * std::max(1.0f, a_fat);
			return std::min(ke * cfg.HydroCutEnergyToDamage(), cfg.HydroMaxDamage());
		}

		void AddBleed(RE::Actor* a_victim, RE::Actor* a_caster, float a_cut)
		{
			const auto& cfg = Config::Get();
			const float total = a_cut * cfg.HydroBleedPerDamage();
			const float life = cfg.HydroBleedDuration();
			if (!a_victim || total < 0.35f || life < 0.20f) {
				return;
			}
			const auto id = a_victim->GetFormID();
			for (auto& b : g_bleeds) {
				if (b.victim == id) {
					b.dps += total / life;
					b.left = std::max(b.left, life);
					b.caster = a_caster ? a_caster->GetFormID() : b.caster;
					return;
				}
			}
			if (g_bleeds.size() >= 24) {
				g_bleeds.erase(g_bleeds.begin());
			}
			Bleed b;
			b.victim = id;
			b.caster = a_caster ? a_caster->GetFormID() : 0;
			b.dps = total / life;
			b.left = life;
			g_bleeds.push_back(b);
		}

		void SoakActors(
			RE::Actor*                     a_caster,
			RE::SpellItem*                 a_spell,
			const RE::NiPoint3&            a_pos,
			float                          a_radius,
			std::uint32_t                  a_mat,
			float                          a_damage,
			float                          a_shove,
			const std::vector<RE::TESFormID>& a_payloads,
			HitKind                        a_hit = HitKind::Blunt,
			float                          a_soakBonus = 0.0f)
		{
			const auto& cfg = Config::Get();
			auto* exclude = cfg.HydroHurtsCaster() ? nullptr : a_caster;
			const auto caught = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, exclude);
			const auto blood = static_cast<std::uint32_t>(FLP::Emit::Material::Blood);
			std::size_t hurt = 0;
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				const float dist = a_pos.GetDistance(victim->GetPosition());
				const float share = 1.0f - std::clamp(dist / std::max(a_radius, 1.0f), 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				const float wet = Wetness::Of(victim);
				float dmg = a_damage * share * (1.0f + wet * a_soakBonus);
				if (a_hit == HitKind::Soak) {
					dmg *= 0.25f;
				}
				dmg = std::min(dmg, cfg.HydroMaxDamage());
				if (dmg > 0.05f) {
					MaterialFx::Wound(victim, dmg, a_mat);
					MaterialFx::Soak(victim, a_mat, dmg, a_hit == HitKind::Cut);
					Wetness::Splash(victim, a_mat, cfg.HydroSoak() * share);
					if (a_hit == HitKind::Cut) {
						AddBleed(victim, a_caster, dmg);
						const auto at = victim->GetPosition();
						(void)FLP::Emit::SplashAt(at.x, at.y, at.z + 70.0f, blood, 12, 2.4f);
					}
					if (a_caster && a_shove > 0.0f) {
						(void)Motion::Shove(a_caster, victim, a_shove * share);
					}
					Kinetics::Track(victim, a_caster);
					if (a_spell) {
						(void)VmBridge::CastSpell(a_caster, a_spell, victim);
					}
					for (const auto id : a_payloads) {
						if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
							(void)VmBridge::CastSpell(a_caster, payload, victim);
						}
					}
					++hurt;
				}
			}
			if (hurt > 0) {
				Triggers::ReportImpact();
			}
			SurfaceFlow::Seed(a_caster, a_pos, a_mat, 0.55f);
			WaveField::Ingest(a_pos.x, a_pos.y, a_mat, 0.85f);
			const float worldE = a_hit == HitKind::Cut ? a_damage : a_damage * 0.55f;
			MaterialFx::HitWorld(a_pos, a_mat, a_hit == HitKind::Cut ? a_radius * 0.45f : a_radius, worldE);
		}

		void StampGpu()
		{
			FLP::Particles::HydroForce buf[FLP::Particles::kMaxHydroForces]{};
			const auto n = (std::min)(g_forces.size(), static_cast<std::size_t>(FLP::Particles::kMaxHydroForces));
			for (std::size_t i = 0; i < n; ++i) {
				buf[i] = g_forces[i].gpu;
			}
			FLP::Particles::SetHydroForces(buf, static_cast<std::uint32_t>(n));
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		void PlantPuddle(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			std::uint32_t       a_mat,
			Audio::Contact      a_contact,
			float               a_height)
		{
			const auto& cfg = Config::Get();
			const auto  cap = cfg.HydroMaxPuddles();
			while (g_puddles.size() >= cap && !g_puddles.empty()) {
				g_puddles.erase(g_puddles.begin());
			}
			Puddle p;
			p.pos = a_pos;
			p.mat = a_mat;
			p.life = cfg.HydroLeftoverLife();
			p.radius = cfg.HydroLeftoverRadius();
			if (a_contact == Audio::Contact::Column || a_height > 200.0f) {
				p.life *= 1.35f;
				p.radius *= 1.35f;
			} else if (a_contact == Audio::Contact::Cut) {
				p.life *= 0.70f;
				p.radius *= 0.65f;
			}
			p.caster = a_caster ? a_caster->GetFormID() : 0;
			g_puddles.push_back(p);
		}

		void FinishCast(
			RE::Actor*          a_caster,
			RE::SpellItem*      a_spell,
			std::uint32_t       a_mat,
			bool                a_dump,
			float               a_energy,
			Audio::Contact      a_contact,
			float               a_height)
		{
			const auto pos = g_haveLast ? g_last : a_caster->GetPosition();
			VisualFx::OverlayBurst(pos, a_mat, a_dump ? 0.70f : 1.05f);
			if (a_dump) {
				Audio::Impact hit;
				hit.pos = pos;
				hit.material = a_mat;
				hit.energy = a_energy;
				hit.contact = a_contact;
				hit.height = a_height;
				hit.leftover = true;
				hit.seed = a_caster->GetFormID() ^ a_mat;
				(void)Audio::PlayImpact(hit);
			}
			if (const auto hazard = HazardFor(a_spell)) {
				(void)VmBridge::PlaceOverlayProp(
					hazard, a_caster, pos.x, pos.y, pos.z, 0.0f);
			}
			PlantPuddle(a_caster, pos, a_mat, a_contact, a_height);
			if (a_dump) {
				Construct::Dump(a_caster, pos, Construct::LastCost() * 0.18f, 0.0f);
			}
		}
	}

	std::uint32_t Jet(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count,
		float               a_speed,
		float               a_radius)
	{
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = RE::NiPoint3{ 0, 1, 0 };
		}
		const auto mat = WaterFamily(a_material);
		const auto n = std::clamp(a_count, 8u, 280u);
		const auto spawned = FLP::Emit::EmitAt(
			a_origin.x, a_origin.y, a_origin.z, dir.x, dir.y, dir.z, mat, n, std::max(0.4f, a_speed));
		FLP::Particles::HydroForce f;
		f.x = a_origin.x + dir.x * a_radius * 0.35f;
		f.y = a_origin.y + dir.y * a_radius * 0.35f;
		f.z = a_origin.z + dir.z * a_radius * 0.35f;
		f.radius = std::max(40.0f, a_radius);
		f.dx = dir.x;
		f.dy = dir.y;
		f.dz = dir.z;
		f.strength = std::max(8.0f, a_speed * 0.55f);
		f.kind = 1;
		PushForce(f, 0.35f);
		StampGpu();
		Remember(a_origin + (dir * f.radius));
		return spawned;
	}

	std::uint32_t Splash(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count)
	{
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = RE::NiPoint3{ 0, 1, 0 };
		}
		const auto mat = WaterFamily(a_material);
		const auto n = std::clamp(a_count, 12u, 220u);
		const auto spawned = FLP::Emit::SplashAt(
			a_origin.x, a_origin.y, a_origin.z, mat, n, std::max(1.2f, FLP::Catalog::Speed(mat)));
		(void)FLP::Emit::EmitAt(
			a_origin.x, a_origin.y, a_origin.z, dir.x, dir.y, dir.z, mat, n / 3, 2.2f);
		Remember(a_origin);
		return spawned;
	}

	std::uint32_t Geyser(const RE::NiPoint3& a_pos, std::uint32_t a_material, std::uint32_t a_count)
	{
		const auto mat = WaterFamily(a_material);
		const auto n = std::clamp(a_count, 16u, 320u);
		const auto spawned = FLP::Emit::EmitAt(a_pos.x, a_pos.y, a_pos.z, 0.0f, 0.0f, 1.0f, mat, n, 4.2f);
		(void)FLP::Emit::SplashAt(a_pos.x, a_pos.y, a_pos.z, mat, n / 2, 2.4f);
		FLP::Particles::HydroForce f;
		f.x = a_pos.x;
		f.y = a_pos.y;
		f.z = a_pos.z;
		f.radius = 180.0f;
		f.dx = 0.0f;
		f.dy = 0.0f;
		f.dz = 1.0f;
		f.strength = 28.0f;
		f.kind = 3;
		PushForce(f, 0.55f);
		WaveField::Ingest(a_pos.x, a_pos.y, mat, 1.6f);
		StampGpu();
		Remember(a_pos);
		return spawned;
	}

	std::uint32_t Wave(
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count)
	{
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = RE::NiPoint3{ 0, 1, 0 };
		}
		const auto mat = WaterFamily(a_material);
		const auto n = std::clamp(a_count, 24u, 400u);
		std::uint32_t spawned = 0;
		RE::NiPoint3 side{ -dir.y, dir.x, 0.0f };
		if (side.Unitize() <= 0.0f) {
			side = RE::NiPoint3{ 1, 0, 0 };
		}
		for (int i = -3; i <= 3; ++i) {
			const auto p = a_origin + (side * (40.0f * static_cast<float>(i)));
			spawned += FLP::Emit::EmitAt(p.x, p.y, p.z, dir.x, dir.y, dir.z, mat, n / 7, 3.4f);
		}
		FLP::Particles::HydroForce f;
		f.x = a_origin.x;
		f.y = a_origin.y;
		f.z = a_origin.z;
		f.radius = 420.0f;
		f.dx = dir.x;
		f.dy = dir.y;
		f.dz = dir.z;
		f.strength = 36.0f;
		f.kind = 2;
		PushForce(f, 0.80f);
		WaveField::Ingest(a_origin.x, a_origin.y, mat, 2.2f);
		StampGpu();
		Remember(a_origin + (dir * 220.0f));
		return spawned;
	}

	void Vortex(const RE::NiPoint3& a_pos, float a_radius, float a_pull, float a_spin, float a_lift, float a_life)
	{
		const auto r = std::max(40.0f, a_radius);
		FLP::Particles::HydroForce f;
		f.x = a_pos.x;
		f.y = a_pos.y;
		f.z = a_pos.z;
		f.radius = r;
		f.dx = a_spin;
		f.dy = 0.0f;
		f.dz = a_lift;
		f.strength = a_pull;
		f.kind = 5;
		PushForce(f, a_life);
		(void)FLP::Emit::SplashAt(
			a_pos.x, a_pos.y, a_pos.z, static_cast<std::uint32_t>(FLP::Emit::Material::Water), 48, 1.6f);
		StampGpu();
		Remember(a_pos);
	}

	void Undertow(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_toward, float a_radius)
	{
		auto dir = a_toward - a_pos;
		if (dir.Unitize() <= 0.0f) {
			dir = RE::NiPoint3{ 0, 0, -1 };
		}
		FLP::Particles::HydroForce f;
		f.x = a_pos.x;
		f.y = a_pos.y;
		f.z = a_pos.z;
		f.radius = std::max(60.0f, a_radius);
		f.dx = dir.x;
		f.dy = dir.y;
		f.dz = dir.z;
		f.strength = 22.0f;
		f.kind = 1;
		PushForce(f, 0.70f);
		StampGpu();
		Remember(a_pos);
	}

	void Pressure(const RE::NiPoint3& a_pos, float a_radius, float a_strength, float a_life)
	{
		FLP::Particles::HydroForce f;
		f.x = a_pos.x;
		f.y = a_pos.y;
		f.z = a_pos.z;
		f.radius = std::max(40.0f, a_radius);
		f.strength = a_strength;
		f.kind = 3;
		PushForce(f, a_life);
		StampGpu();
		Remember(a_pos);
	}

	void Freeze(const RE::NiPoint3& a_pos, float a_radius)
	{
		const auto water = static_cast<std::uint32_t>(FLP::Emit::Material::Water);
		const auto ice = IceOf(water);
		const auto r = std::max(40.0f, a_radius);
		FLP::Particles::ConvertSphere(a_pos.x, a_pos.y, a_pos.z, r, water, ice, 96);
		const auto sea = FLP::Catalog::WorldId::Seawater;
		if (FLP::Particles::HasMaterial(a_pos.x, a_pos.y, a_pos.z, sea)) {
			FLP::Particles::ConvertSphere(a_pos.x, a_pos.y, a_pos.z, r, sea, ice, 48);
		}
		Remember(a_pos);
	}

	void Boil(const RE::NiPoint3& a_pos, float a_radius)
	{
		const auto water = static_cast<std::uint32_t>(FLP::Emit::Material::Water);
		const auto mist = MistOf(water);
		const auto r = std::max(40.0f, a_radius);
		FLP::Particles::ConvertSphere(a_pos.x, a_pos.y, a_pos.z, r, water, mist, 120);
		Remember(a_pos);
	}

	std::uint32_t Fog(const RE::NiPoint3& a_pos, std::uint32_t a_count)
	{
		const auto mist = static_cast<std::uint32_t>(FLP::Emit::Material::Mist);
		const auto n = std::clamp(a_count, 16u, 280u);
		const auto spawned = FLP::Emit::SplashAt(a_pos.x, a_pos.y, a_pos.z, mist, n, 1.1f);
		Remember(a_pos);
		return spawned;
	}

	std::uint32_t Fall(
		const RE::NiPoint3& a_overhead,
		const RE::NiPoint3& a_ground,
		std::uint32_t       a_material,
		std::uint32_t       a_count,
		float               a_radius)
	{
		const auto mat = WaterFamily(a_material);
		const auto n = std::clamp(a_count, 16u, 360u);
		const float radius = std::max(80.0f, a_radius);
		auto down = a_ground - a_overhead;
		if (down.Unitize() <= 0.0f) {
			down = RE::NiPoint3{ 0.0f, 0.0f, -1.0f };
		}
		const auto spawned = FLP::Emit::EmitAt(
			a_overhead.x, a_overhead.y, a_overhead.z, down.x, down.y, down.z, mat, n, 5.2f);
		(void)FLP::Emit::SplashAt(a_ground.x, a_ground.y, a_ground.z, mat, n / 2, 2.8f);
		FLP::Particles::HydroForce column;
		column.x = a_overhead.x;
		column.y = a_overhead.y;
		column.z = (a_overhead.z + a_ground.z) * 0.5f;
		column.radius = radius;
		column.dx = 0.0f;
		column.dy = 0.0f;
		column.dz = -1.0f;
		column.strength = 32.0f;
		column.kind = 1;
		PushForce(column, 0.55f);
		FLP::Particles::HydroForce splash;
		splash.x = a_ground.x;
		splash.y = a_ground.y;
		splash.z = a_ground.z;
		splash.radius = radius * 1.4f;
		splash.dx = 0.0f;
		splash.dy = 0.0f;
		splash.dz = 0.25f;
		splash.strength = 18.0f;
		splash.kind = 3;
		PushForce(splash, 0.40f);
		WaveField::Ingest(a_ground.x, a_ground.y, mat, 1.8f);
		SurfaceFlow::Seed(nullptr, a_ground, mat, 0.85f);
		StampGpu();
		Remember(a_ground);
		return spawned;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveLast) {
			return false;
		}
		a_out = g_last;
		return true;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
	FLP::Emit::MagicScope magicBorn;  // spell liquid: magic-born
		if (!a_caster || !Config::Get().HydroEnabled()) {
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max(1u, a_projectiles);
		const float fat = std::sqrt(static_cast<float>(emitters));
		auto        mat = WaterFamily(Construct::LastMaterial());
		const char* edid = a_spell ? a_spell->GetFormEditorID() : "";
		const auto  mode = ModeOf(edid ? edid : "", a_hint);

		std::vector<RE::TESFormID> payloadIDs;
		if (a_payloads) {
			payloadIDs.reserve(a_payloads->size());
			for (auto* p : *a_payloads) {
				if (p) {
					payloadIDs.push_back(p->GetFormID());
				}
			}
		}

		auto origin = a_origin ? *a_origin : a_caster->GetPosition();
		if (!a_origin) {
			origin = Muzzle::From(a_caster, origin + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
		}
		auto dir = AimFrom(a_caster, origin);
		RE::NiPoint3 focus = origin;
		if (auto* target = Targeting::CombatTarget(a_caster)) {
			focus = target->GetPosition();
		} else {
			focus = origin + (dir * 420.0f);
		}

		auto       count = static_cast<std::uint32_t>(cfg.HydroJetCount() * fat);
		float      damage = cfg.HydroMaxDamage() * 0.22f * fat;
		float      shove = 8.0f * fat;
		float      radius = cfg.HydroHitRadius();
		float      fallHeight = 0.0f;
		const char* id = edid ? edid : "";

		switch (mode) {
		case Mode::Splash:
			(void)Splash(origin, dir, mat, count);
			radius *= 0.85f;
			damage *= 0.55f;
			shove = 4.0f * fat;
			SoakActors(a_caster, a_spell, origin + (dir * 140.0f), radius, mat, damage, shove, payloadIDs);
			break;
		case Mode::Geyser:
			(void)Geyser(focus, mat, count);
			radius *= 1.35f;
			damage *= 1.10f;
			shove = 14.0f * fat;
			SoakActors(a_caster, a_spell, focus, radius, mat, damage, shove, payloadIDs);
			break;
		case Mode::Undertow:
			Undertow(focus, origin, radius * 1.6f);
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto pull = origin - target->GetPosition();
				if (pull.Unitize() > 0.0f) {
					(void)Motion::Push(target, pull * 220.0f);
				}
			}
			SoakActors(a_caster, a_spell, focus, radius * 1.1f, mat, damage * 0.85f, 2.0f, payloadIDs);
			break;
		case Mode::Vortex:
			Vortex(focus, radius * 1.8f, 24.0f * fat, 12.0f, 16.0f, cfg.HydroVortexTime());
			SoakActors(a_caster, a_spell, focus, radius * 1.5f, mat, damage, 6.0f, payloadIDs);
			break;
		case Mode::Whirlpool:
		{
			(void)Splash(focus, dir, mat, count);
			FLP::Particles::HydroForce f;
			f.x = focus.x;
			f.y = focus.y;
			f.z = focus.z;
			f.radius = radius * 1.4f;
			f.dx = 0.0f;
			f.dy = 0.0f;
			f.dz = 0.35f;
			f.strength = 22.0f * fat;
			f.kind = 3;
			PushForce(f, 0.45f);
			StampGpu();
			SoakActors(
				a_caster, a_spell, focus, radius * 1.3f, mat, damage * 1.15f, shove, payloadIDs, HitKind::Blunt, 1.2f);
			break;
		}
		case Mode::Wave:
		{
			auto n = static_cast<std::uint32_t>(cfg.HydroWaveCount() * fat);
			if (ContainsI(id, "deluge") || ContainsI(a_hint, "deluge")) {
				n = static_cast<std::uint32_t>(n * 1.35f);
				radius *= 2.7f;
				damage *= 1.95f;
				shove = 22.0f * fat;
			} else {
				radius *= 2.2f;
				damage *= 1.45f;
				shove = 18.0f * fat;
			}
			(void)Wave(origin, dir, mat, n);
			SoakActors(a_caster, a_spell, origin + (dir * 200.0f), radius, mat, damage, shove, payloadIDs);
			break;
		}
		case Mode::Fog:
		{
			const bool self = ContainsI(id, "mistform") || ContainsI(a_hint, "mistform");
			const auto at = self ? origin : focus;
			(void)Fog(at, count);
			SoakActors(a_caster, a_spell, at, radius, MistOf(mat), damage * 0.20f, 0.0f, payloadIDs, HitKind::Soak);
			break;
		}
		case Mode::Freeze:
			Freeze(focus, radius * 1.4f);
			SoakActors(a_caster, a_spell, focus, radius, IceOf(mat), damage * 0.70f, 2.0f, payloadIDs);
			break;
		case Mode::Boil:
			Boil(focus, radius * 1.4f);
			SoakActors(a_caster, a_spell, focus, radius, MistOf(mat), damage * 0.80f, 4.0f, payloadIDs);
			break;
		case Mode::Riptide:
		{
			damage = CutDamage(mat, count, fat);
			radius *= 0.42f;
			(void)Jet(origin, dir, mat, count, cfg.HydroJetSpeed(), radius);
			SoakActors(a_caster, a_spell, origin + (dir * 180.0f), radius, mat, damage, shove, payloadIDs, HitKind::Cut);
			const auto near = Targeting::ActorsNearPoint(a_caster, focus, radius * 2.2f, a_caster);
			std::uint32_t hops = 0;
			for (auto* victim : near) {
				if (!victim || hops >= 2) {
					break;
				}
				auto hop = victim->GetPosition();
				hop.z += 80.0f;
				auto hdir = hop - origin;
				if (hdir.Unitize() <= 0.0f) {
					continue;
				}
				(void)Jet(origin, hdir, mat, count / 2, cfg.HydroJetSpeed(), radius * 0.7f);
				SoakActors(
					a_caster, a_spell, hop, radius * 0.7f, mat, CutDamage(mat, count / 2, fat), shove * 0.6f, payloadIDs, HitKind::Cut);
				++hops;
			}
			break;
		}
		case Mode::Step:
		{
			const auto land = origin + (dir * 280.0f);
			(void)Motion::Push(a_caster, dir * 420.0f);
			(void)Splash(origin, dir, mat, count / 2);
			(void)Splash(land, dir, mat, count / 2);
			SoakActors(a_caster, a_spell, land, radius * 0.7f, mat, damage * 0.40f, 3.0f, payloadIDs);
			break;
		}
		case Mode::Brine:
		{
			if (const auto sea = FLP::Catalog::Lookup("seawater")) {
				mat = *sea;
			}
			(void)Splash(origin, dir, mat, count);
			Wetness::Splash(a_caster, mat, cfg.HydroSoak() * 1.35f);
			FLP::Particles::HydroForce f;
			f.x = origin.x;
			f.y = origin.y;
			f.z = origin.z;
			f.radius = radius * 0.7f;
			f.dx = 0.0f;
			f.dy = 0.0f;
			f.dz = 0.0f;
			f.strength = 10.0f * fat;
			f.kind = 3;
			PushForce(f, 2.8f);
			StampGpu();
			SoakActors(a_caster, a_spell, origin, radius * 0.65f, mat, damage * 0.35f, 3.0f, payloadIDs);
			break;
		}
		case Mode::IceLance:
		{
			const auto ice = IceOf(mat);
			damage = CutDamage(ice, count, fat);
			radius *= 0.38f;
			(void)Jet(origin, dir, ice, count, cfg.HydroJetSpeed() * 1.15f, radius);
			SoakActors(a_caster, a_spell, origin + (dir * 220.0f), radius, ice, damage, shove * 0.6f, payloadIDs, HitKind::Cut);
			break;
		}
		case Mode::Fall:
		{
			auto ground = origin;
			ground.z -= 700.0f;
			if (WaveField::Contains(origin.x, origin.y)) {
				ground.z = WaveField::PlaneZ() + WaveField::HeightAt(origin.x, origin.y);
			}
			if (origin.z - ground.z < 120.0f) {
				ground.z = origin.z - 420.0f;
			}
			const float height = std::max(80.0f, origin.z - ground.z);
			fallHeight = height;
			radius *= 1.15f;
			damage = cfg.HydroMaxDamage() * 0.28f * fat + height * 0.018f * fat;
			shove = 10.0f * fat;
			const auto n = static_cast<std::uint32_t>(count * 1.15f);
			(void)Fall(origin, ground, mat, n, radius);
			if (ContainsI(id, "ice") || ContainsI(a_hint, "ice")) {
				Freeze(ground, radius * 1.1f);
			}
			SoakActors(
				a_caster,
				a_spell,
				ground,
				radius * 1.45f,
				mat,
				damage,
				shove,
				payloadIDs);
			break;
		}
		case Mode::Jet:
		default:
		{
			if (ContainsI(id, "bolt") && !ContainsI(id, "jet")) {
				count = std::max(8u, count * 2u / 3u);
				shove *= 0.70f;
			}
			damage = CutDamage(mat, count, fat);
			radius *= 0.42f;
			(void)Jet(origin, dir, mat, count, cfg.HydroJetSpeed(), radius);
			SoakActors(a_caster, a_spell, origin + (dir * 220.0f), radius, mat, damage, shove, payloadIDs, HitKind::Cut);
			break;
		}
		}

		g_hit.caster = a_caster->GetFormID();
		g_hit.spell = a_spell ? a_spell->GetFormID() : 0;
		g_hit.payloads = std::move(payloadIDs);
		g_hit.cooldown = 0.12f;

		Audio::Contact contact = Audio::Contact::Direct;
		float          energy = std::clamp(damage / std::max(1.0f, cfg.HydroMaxDamage()), 0.12f, 1.35f);
		switch (mode) {
		case Mode::Splash:
		case Mode::Geyser:
		case Mode::Undertow:
		case Mode::Vortex:
		case Mode::Whirlpool:
		case Mode::Wave:
		case Mode::Brine:
		case Mode::Step:
			contact = Audio::Contact::Splash;
			break;
		case Mode::Fog:
		case Mode::Boil:
			contact = Audio::Contact::Splash;
			energy *= 0.45f;
			break;
		case Mode::Jet:
		case Mode::Riptide:
		case Mode::IceLance:
			contact = Audio::Contact::Cut;
			break;
		case Mode::Fall:
			contact = Audio::Contact::Column;
			break;
		case Mode::Freeze:
			contact = Audio::Contact::Direct;
			break;
		}
		FinishCast(a_caster, a_spell, mat, a_origin == nullptr, energy, contact, fallHeight);
		return true;
	}

	void MixInto(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material,
		std::uint32_t       a_count)
	{
		if (!a_caster || !Config::Get().HydroEnabled()) {
			return;
		}
		const auto& cfg = Config::Get();
		const auto  mat = WaterFamily(a_material);
		auto        dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = AimFrom(a_caster, a_origin);
		}
		const auto n = std::clamp(a_count, 8u, 160u);
		(void)Splash(a_origin, dir, mat, n);
		(void)Jet(a_origin, dir, mat, n / 2, cfg.HydroJetSpeed() * 0.85f, cfg.HydroHitRadius() * 0.65f);
		const auto at = a_origin + (dir * 160.0f);
		SoakActors(
			a_caster,
			nullptr,
			at,
			cfg.HydroHitRadius() * 0.70f,
			mat,
			cfg.HydroMaxDamage() * 0.08f,
			3.5f,
			{},
			HitKind::Blunt);
		WaveField::Ingest(a_origin.x, a_origin.y, mat, 0.55f);
		Audio::Impact hit;
		hit.pos = at;
		hit.material = mat;
		hit.energy = 0.28f;
		hit.contact = Audio::Contact::Splash;
		hit.seed = a_caster->GetFormID();
		(void)Audio::PlayImpact(hit);
	}

	void Update(float a_seconds)
	{
	FLP::Emit::MagicScope magicBorn;  // spell liquid: magic-born
		if (a_seconds <= 0.0f) {
			return;
		}
		if (g_hit.cooldown > 0.0f) {
			g_hit.cooldown -= a_seconds;
		}
		for (auto it = g_puddles.begin(); it != g_puddles.end();) {
			it->life -= a_seconds;
			if (it->life <= 0.0f) {
				it = g_puddles.erase(it);
				continue;
			}
			it->drip += a_seconds;
			if (it->drip < 0.40f) {
				++it;
				continue;
			}
			it->drip = 0.0f;
			const auto& cfg = Config::Get();
			const float share = std::clamp(it->life / std::max(0.5f, cfg.HydroLeftoverLife()), 0.25f, 1.0f);
			WaveField::Ingest(it->pos.x, it->pos.y, it->mat, cfg.HydroLeftoverIngest() * share);
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				caster = Essence::PlayerActor();
			}
			SurfaceFlow::Seed(caster, it->pos, it->mat, 0.35f * share);
			const auto ice = static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
			const auto slush = static_cast<std::uint32_t>(FLP::Emit::Material::Slush);
			const auto mist = static_cast<std::uint32_t>(FLP::Emit::Material::Mist);
			if (it->mat == ice || it->mat == slush) {
				Freeze(it->pos, it->radius * 0.55f);
			} else if (it->mat == mist) {
				(void)Fog(it->pos, 12);
			}
			const auto near = Targeting::ActorsNearPoint(caster, it->pos, it->radius, nullptr);
			for (auto* victim : near) {
				if (victim && !victim->IsDead()) {
					Wetness::Splash(victim, it->mat, cfg.HydroSoak() * 0.22f * share);
				}
			}
			VisualFx::OverlayBurst(it->pos, it->mat, 0.22f * share);
			++it;
		}
		for (auto it = g_bleeds.begin(); it != g_bleeds.end();) {
			it->left -= a_seconds;
			if (it->left <= 0.0f || it->dps <= 0.02f) {
				it = g_bleeds.erase(it);
				continue;
			}
			if (auto* victim = RE::TESForm::LookupByID<RE::Actor>(it->victim)) {
				if (!victim->IsDead()) {
					Kinetics::ApplyDamage(victim, it->dps * a_seconds);
				} else {
					it = g_bleeds.erase(it);
					continue;
				}
			} else {
				it = g_bleeds.erase(it);
				continue;
			}
			++it;
		}
		bool dirty = false;
		for (auto it = g_forces.begin(); it != g_forces.end();) {
			it->life -= a_seconds;
			if (it->life <= 0.0f) {
				it = g_forces.erase(it);
				dirty = true;
				continue;
			}
			++it;
		}
		if (dirty || !g_forces.empty()) {
			StampGpu();
		}
	}

	void Clear()
	{
		g_forces.clear();
		g_bleeds.clear();
		g_puddles.clear();
		g_hit = {};
		g_haveLast = false;
		FLP::Particles::ClearHydroForces();
	}
}
