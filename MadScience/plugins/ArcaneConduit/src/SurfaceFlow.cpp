#include "SurfaceFlow.h"

#include "Config.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "WaveField.h"
#include "WorldRay.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ARC::SurfaceFlow
{
	namespace
	{
		struct Film
		{
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  vel;
			RE::NiPoint3  spawn;
			std::uint32_t material{ 0 };
			float         mass{ 1.0f };
			float         life{ 0.0f };
			float         pulse{ 0.0f };
			float         floorZ{ 0.0f };
		};

		std::vector<Film> g_films;

		[[nodiscard]] bool WantsFilm(std::uint32_t a_mat)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			if (d.solid || d.granular) {
				return false;
			}
			return d.emitLiquid || FLP::Catalog::IsLiquid(a_mat) || d.gas || d.phaseFluid ||
			       d.viscosity >= 0.22f;
		}

		[[nodiscard]] float LifeOf(std::uint32_t a_mat, float a_mass)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			float       life = FLP::Catalog::ResidueSeconds(a_mat);
			if (life < 0.35f) {
				life = 1.4f + d.viscosity * 3.2f;
			}
			if (d.gas || d.phaseFluid) {
				life *= 0.45f;
			}
			return std::clamp(life * std::clamp(a_mass, 0.35f, 2.5f), 0.45f, 8.0f);
		}

		void MergeInto(Film& a_dst, Film& a_src)
		{
			const float m1 = a_dst.mass;
			const float m2 = a_src.mass;
			const float sum = std::max(m1 + m2, 0.01f);
			a_dst.vel = (a_dst.vel * m1 + a_src.vel * m2) / sum;
			a_dst.mass = sum;
			a_dst.life = std::max(a_dst.life, a_src.life);
			a_src.life = 0.0f;
		}

		void PulseFilm(Film& a_film, RE::Actor* a_caster)
		{
			const auto& d = FLP::Catalog::Get(a_film.material);
			const auto  n = static_cast<std::uint32_t>(std::clamp(6.0f * a_film.mass, 4.0f, 28.0f));
			(void)FLP::Emit::SplashAt(
				a_film.pos.x, a_film.pos.y, a_film.pos.z, a_film.material, n, std::max(0.25f, d.speed * 0.35f));

			const float radius = 0.6f + d.viscosity * 0.57f;  // metres (was game units 42 + 40v)
			MaterialFx::HitWorld(a_film.pos, a_film.material, radius, 12.0f * a_film.mass);

			auto* anchor = a_caster ? static_cast<RE::TESObjectREFR*>(a_caster)
				: static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
			if (!anchor) {
				return;
			}

			const float wrapR = 1.0f + d.surfaceTension * 1.3f;  // metres (was 70 + 90t units)
			for (auto* victim : Targeting::ActorsNearPoint(anchor, a_film.pos, wrapR, a_caster)) {
				if (!victim) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_film.pos);
				const float share = 1.0f - std::clamp(dist / std::max(wrapR, 1.0f), 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				MaterialFx::Soak(
					victim, a_film.material, 10.0f * a_film.mass * share, MaterialFx::WantsDetach(a_film.material));
				Wetness::Splash(victim, a_film.material, 0.22f * a_film.mass * share);
				if (d.surfaceTension >= 0.18f || d.viscosity >= 0.40f) {
					auto dir = victim->GetPosition() - a_film.pos;
					if (dir.Unitize() > 0.0f) {
						(void)FLP::Emit::EmitAt(
							a_film.pos.x,
							a_film.pos.y,
							a_film.pos.z,
							dir.x,
							dir.y,
							dir.z,
							a_film.material,
							8,
							d.speed * 0.55f);
					}
				}
			}
		}
	}

	void Seed(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_mass)
	{
		if (!WantsFilm(a_mat)) {
			return;
		}
		const float mass = std::clamp(a_mass, 0.25f, 4.0f);
		for (auto& film : g_films) {
			if (film.material == a_mat && film.pos.GetDistance(a_pos) < 0.8f) {
				film.mass = std::min(4.0f, film.mass + mass);
				film.life = std::max(film.life, LifeOf(a_mat, film.mass));
				WaveField::Ingest(a_pos.x, a_pos.y, a_mat, mass);
				return;
			}
		}
		if (g_films.size() >= 16) {
			g_films.erase(g_films.begin());
		}
		Film f;
		f.caster = a_caster ? a_caster->GetFormID() : 0;
		f.pos = a_pos;
		f.spawn = a_pos;
		f.material = a_mat;
		f.mass = mass;
		f.life = LifeOf(a_mat, mass);
		const auto& d = FLP::Catalog::Get(a_mat);
		const float drip = (1.05f - std::clamp(d.viscosity, 0.0f, 1.0f)) * 1.3f * std::clamp(d.gravMul, 0.2f, 2.4f);
		f.vel = { 0.0f, 0.0f, -drip };
		// Metres (2026-12-07; was a_pos.z - (36 + 150(1-v)) game units, so films fell ~100 m
		// through every floor). The real floor below the seed when the world ray finds one.
		f.floorZ = a_pos.z - (0.5f + (1.0f - d.viscosity) * 2.1f);
		{
			const RE::NiPoint3 top{ a_pos.x, a_pos.y, a_pos.z + 0.3f };
			const RE::NiPoint3 bottom{ a_pos.x, a_pos.y, a_pos.z - 4.0f };
			if (const auto floor = WorldRay::Cast(top, bottom); floor.hit) {
				f.floorZ = floor.point.z + 0.02f;
			}
		}
		g_films.push_back(f);
		WaveField::Ingest(a_pos.x, a_pos.y, a_mat, mass);
		if (Config::Get().Verbose()) {
			REX::DEBUG("[SurfaceFlow] seed mat {} mass {:.2f} life {:.1f}", a_mat, mass, f.life);
		}
	}

	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy)
	{
		if (a_radius <= 0.0f || g_films.empty()) {
			return;
		}
		for (auto& film : g_films) {
			const float dist = film.pos.GetDistance(a_pos);
			if (dist > a_radius) {
				continue;
			}
			const float falloff = 1.0f - std::clamp(dist / a_radius, 0.0f, 1.0f);
			film.vel = film.vel + (a_vel * falloff);
			film.life = std::min(film.life + 0.15f, 8.0f);
			film.mass = std::min(film.mass + a_energy * 0.0004f * falloff, 4.0f);
		}
	}

	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass)
	{
		float best = a_radius;
		std::size_t idx = g_films.size();
		for (std::size_t i = 0; i < g_films.size(); ++i) {
			const float d = g_films[i].pos.GetDistance(a_pos);
			if (d < best) {
				best = d;
				idx = i;
			}
		}
		if (idx >= g_films.size()) {
			return false;
		}
		a_mat = g_films[idx].material;
		a_mass = g_films[idx].mass;
		g_films.erase(g_films.begin() + static_cast<std::ptrdiff_t>(idx));
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_films.empty() || a_seconds <= 0.0f) {
			return;
		}

		for (std::size_t i = 0; i < g_films.size();) {
			if (i + 1 < g_films.size()) {
				for (std::size_t j = i + 1; j < g_films.size(); ++j) {
					if (g_films[j].material == g_films[i].material &&
					    g_films[i].pos.GetDistance(g_films[j].pos) < 0.7f) {
						MergeInto(g_films[i], g_films[j]);
					}
				}
			}
			++i;
		}
		std::erase_if(g_films, [](const Film& a_f) { return a_f.life <= 0.0f; });

		for (auto it = g_films.begin(); it != g_films.end();) {
			auto& film = *it;
			film.life -= a_seconds;
			if (film.life <= 0.0f) {
				it = g_films.erase(it);
				continue;
			}

			const auto& d = FLP::Catalog::Get(film.material);
			const float cling = std::clamp(d.viscosity * 0.65f + d.surfaceTension * 0.45f, 0.0f, 0.95f);
			film.vel.x *= std::exp(-1.8f * cling * a_seconds);
			film.vel.y *= std::exp(-1.8f * cling * a_seconds);
			film.vel.z -= 0.8f * d.gravMul * (1.0f - cling) * a_seconds;  // m/s^2 (was 55 units)
			if (cling >= 0.55f) {
				film.vel.z *= std::exp(-2.4f * a_seconds);
			}

			auto next = film.pos + (film.vel * a_seconds);
			if (next.z < film.floorZ) {
				next.z = film.floorZ;
				film.vel.z = 0.0f;
				film.vel.x *= 0.55f;
				film.vel.y *= 0.55f;
			}
			film.pos = next;

			auto* caster = film.caster ? RE::TESForm::LookupByID<RE::Actor>(film.caster) : nullptr;
			if (cling >= 0.40f && caster) {
				const auto nearby = Targeting::ActorsNearPoint(caster, film.pos, 1.2f, caster);
				if (!nearby.empty() && nearby.front()) {
					auto dir = nearby.front()->GetPosition() - film.pos;
					dir.z = 0.0f;
					if (dir.Unitize() > 0.0f) {
						film.vel = film.vel + (dir * (0.4f * d.surfaceTension * a_seconds));
					}
				}
			}

			film.pulse += a_seconds;
			if (film.pulse >= 0.38f) {
				film.pulse = 0.0f;
				PulseFilm(film, caster);
			}
			++it;
		}
	}

	void Clear()
	{
		g_films.clear();
	}
}
