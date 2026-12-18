#include "VisualFx.h"

#include "ChargedRunes.h"
#include "ClusterBomb.h"
#include "Config.h"
#include "Construct.h"
#include "FrameBudget.h"
#include "DualCast.h"
#include "ElectricOrb.h"
#include "MiniTwister.h"
#include "CatchProjectile.h"
#include "ReflectEnergy.h"
#include "BurgeoningGrowth.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Hydra.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Twining.h"
#include "SpellPages.h"
#include "Spells.h"
#include "Wildmagic.h"

#include "EmitQueue.h"
#include "MaterialFx.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace ARC::VisualFx
{
	namespace
	{
		using M = FLP::Emit::Material;

		Tone          g_tone{};
		bool          g_have{ false };
		float         g_clock{ 0.0f };
		float         g_trailAcc{ 0.0f };

		[[nodiscard]] float Heat()
		{
			return Overheat::Fraction();
		}

		[[nodiscard]] bool Sear()
		{
			return Overheat::Searing() || Heat() >= 0.72f;
		}

		void MixMaterial(Tone& a_tone, std::uint32_t a_mat)
		{
			const auto id = a_mat;
			if (id == static_cast<std::uint32_t>(M::Metal) ||
			    id == static_cast<std::uint32_t>(M::Iron) ||
			    id == static_cast<std::uint32_t>(M::Alloy) ||
			    id == static_cast<std::uint32_t>(M::Silver) ||
			    id == static_cast<std::uint32_t>(M::Copper) ||
			    id == static_cast<std::uint32_t>(M::Brass) ||
			    id == static_cast<std::uint32_t>(M::Gold) ||
			    id == static_cast<std::uint32_t>(M::Magnetite)) {
				a_tone.sparkMul *= 1.18f;
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.04f);
			} else if (
				id == static_cast<std::uint32_t>(M::Gel) ||
				id == static_cast<std::uint32_t>(M::Slime) ||
				id == static_cast<std::uint32_t>(M::Oil) ||
				id == static_cast<std::uint32_t>(M::Water)) {
				a_tone.warpHz = (std::max)(a_tone.warpHz, 0.35f);
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.06f);
			} else if (id == static_cast<std::uint32_t>(M::Tar)) {
				a_tone.warpHz = (std::max)(a_tone.warpHz, 0.22f);
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.10f);
				a_tone.instability = (std::max)(a_tone.instability, 0.35f);
			} else if (
				id == static_cast<std::uint32_t>(M::Slush) ||
				id == static_cast<std::uint32_t>(M::Ice)) {
				a_tone.sparkMul *= 1.12f;
			} else if (
				id == static_cast<std::uint32_t>(M::Plasma) ||
				id == static_cast<std::uint32_t>(M::Ember) ||
				id == static_cast<std::uint32_t>(M::Lava)) {
				a_tone.warpHz = (std::max)(a_tone.warpHz, 0.40f);
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.07f);
				a_tone.sparkMul *= 1.15f;
			} else if (id == static_cast<std::uint32_t>(M::Mist)) {
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.05f);
				a_tone.instability = (std::max)(a_tone.instability, 0.20f);
			} else if (
				id == static_cast<std::uint32_t>(M::Flesh) ||
				id == static_cast<std::uint32_t>(M::Blood)) {
				a_tone.warpHz = (std::max)(a_tone.warpHz, 0.28f);
				a_tone.warpAmp = (std::max)(a_tone.warpAmp, 0.08f);
			} else if (id == static_cast<std::uint32_t>(M::Acid)) {
				a_tone.sparkMul *= 1.10f;
				a_tone.hueJitter = (std::max)(a_tone.hueJitter, 0.25f);
			} else if (id == static_cast<std::uint32_t>(M::Volatile)) {
				a_tone.sparkMul *= 1.20f;
				a_tone.instability = (std::max)(a_tone.instability, 0.40f);
			}
		}

		Tone Build()
		{
			Tone tone;
			if (!Config::Get().VisualSpellModFilter()) {
				return tone;
			}

			const bool triggerProc = Spells::TriggerBranch();
			const bool hydra = Hydra::Active() || (!triggerProc && Hydra::Armed());
			const bool cluster = ClusterBomb::Active() ||
				(!triggerProc && ClusterBomb::Armed());
			const bool piercing = Piercing::Active() ||
				(!triggerProc && Piercing::Armed());
			const bool forking = Forking::Active() ||
				(!triggerProc && Forking::Armed());
			const bool splitter = Splitter::Active() ||
				(!triggerProc && Splitter::Armed());
			const bool devouringChaos = DevouringChaos::Active() ||
				(!triggerProc && DevouringChaos::Armed());
			const bool gravityMatrix = GravityMatrix::Active() ||
				(!triggerProc && GravityMatrix::Armed());
			const bool energyLeach = EnergyLeach::Active() ||
				(!triggerProc && EnergyLeach::Armed());
			const bool storm = Storm::Count() > 0;
			const bool groundburst = Groundburst::Active() ||
				(!triggerProc && Groundburst::Armed());
			const bool shadowphase = Shadowphase::Active() ||
				(!triggerProc && Shadowphase::Armed()) ||
				Shadowphase::Count() > 0;
			const bool seeking = Seeking::Active() ||
				(!triggerProc && Seeking::Armed());
			const bool grenade = LobbingGrenade::Active() ||
				(!triggerProc && LobbingGrenade::Armed());
			const bool spirally = Spirally::Active() ||
				(!triggerProc && Spirally::Armed());
			const bool twining = Twining::Active() ||
				(!triggerProc && Twining::Armed());
			const bool runes = ChargedRunes::Active();
			const bool wild = Wildmagic::Active();
			const bool fused = DualCast::FusionRequested();
			const bool sear = Sear();

			MixMaterial(tone, Construct::LastMaterial());

			if (fused) {
				tone.sparkMul *= 1.12f;
				tone.warpAmp = (std::max)(tone.warpAmp, 0.04f);
			}
			if (Heat() > 0.35f) {
				const float cook = std::clamp((Heat() - 0.35f) / 0.65f, 0.0f, 1.0f);
				tone.instability = (std::max)(tone.instability, cook);
				tone.sparkMul *= 1.0f + cook * 0.18f;
				tone.warpAmp = (std::max)(tone.warpAmp, cook * 0.08f);
			}

			if (hydra) {
				tone.hydraTurrets = true;
				tone.sparkMul *= 1.22f;
				tone.warpHz = (std::max)(tone.warpHz, 0.30f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.07f);
				tone.scaleMul *= 1.04f;
			}
			if (cluster) {
				tone.sparkMul *= 1.28f;
				tone.warpAmp = (std::max)(tone.warpAmp, 0.05f);
			}
			if (piercing) {
				tone.sparkMul *= 1.08f;
			}
			if (forking) {
				tone.sparkMul *= 1.16f;
				tone.warpHz = (std::max)(tone.warpHz, 0.55f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.06f);
				tone.scaleMul *= 0.94f;
			}
			if (splitter) {
				tone.sparkMul *= 1.30f;
				tone.warpHz = (std::max)(tone.warpHz, 0.40f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.08f);
				tone.scaleMul *= 0.94f;
			}
			if (devouringChaos) {
				tone.sparkMul *= 1.28f;
				tone.warpHz = (std::max)(tone.warpHz, 0.85f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.12f);
				tone.scaleMul *= 1.08f;
				tone.overlayMat = static_cast<std::uint32_t>(M::Tar);
				tone.instability = (std::max)(tone.instability, 0.70f);
				tone.hueJitter = (std::max)(tone.hueJitter, 0.35f);
			}
			if (gravityMatrix) {
				tone.sparkMul *= 1.18f;
				tone.warpHz = (std::max)(tone.warpHz, 0.55f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.10f);
				tone.scaleMul *= 0.94f;
				tone.overlayMat = static_cast<std::uint32_t>(M::Magnetite);
				tone.instability = (std::max)(tone.instability, 0.45f);
			}
			if (energyLeach) {
				tone.sparkMul *= 1.16f;
				tone.warpHz = (std::max)(tone.warpHz, 0.28f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.06f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Mist);
				tone.instability = (std::max)(tone.instability, 0.35f);
			}
			if (storm) {
				tone.sparkMul *= 1.22f;
				tone.warpHz = (std::max)(tone.warpHz, 1.15f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.09f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Plasma);
				tone.instability = (std::max)(tone.instability, 0.42f);
			}
			if (groundburst) {
				tone.sparkMul *= 1.18f;
				tone.warpHz = (std::max)(tone.warpHz, 0.55f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.10f);
				tone.scaleMul *= 1.08f;
				tone.instability = (std::max)(tone.instability, 0.38f);
			}
			if (shadowphase) {
				if (Shadowphase::AnyOut()) {
					tone.sparkMul *= 0.62f;
					tone.scaleMul *= 0.88f;
					tone.warpHz = (std::max)(tone.warpHz, 0.22f);
					tone.warpAmp = (std::max)(tone.warpAmp, 0.13f);
					tone.instability = (std::max)(tone.instability, 0.50f);
					tone.overlayMat = static_cast<std::uint32_t>(M::Mist);
				} else {
					tone.sparkMul *= 1.18f;
					tone.warpHz = (std::max)(tone.warpHz, 0.55f);
					tone.warpAmp = (std::max)(tone.warpAmp, 0.08f);
					tone.overlayMat = static_cast<std::uint32_t>(M::Tar);
					tone.instability = (std::max)(tone.instability, 0.38f);
				}
			}
			if (seeking) {
				tone.sparkMul *= 1.12f;
				tone.warpHz = (std::max)(tone.warpHz, 0.40f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.05f);
			}
			if (grenade) {
				tone.sparkMul *= 1.22f;
				tone.warpHz = (std::max)(tone.warpHz, 0.35f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.08f);
				tone.scaleMul *= 1.06f;
			}
			if (spirally) {
				tone.sparkMul *= 1.14f;
				tone.warpHz = (std::max)(tone.warpHz, 0.85f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.07f);
			}
			if (twining) {
				tone.sparkMul *= 1.10f;
				tone.warpHz = (std::max)(tone.warpHz, 0.95f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.06f);
			}
			if (runes) {
				const float charge = ChargedRunes::ChargeNorm();
				tone.sparkMul *= 1.0f + charge * 0.35f;
				tone.warpHz = (std::max)(tone.warpHz, 0.25f + charge * 0.40f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.05f + charge * 0.08f);
			}
			if (ElectricOrb::Count() > 0) {
				tone.sparkMul *= 1.20f;
				tone.warpHz = (std::max)(tone.warpHz, 0.70f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Plasma);
			}
			if (MiniTwister::Count() > 0) {
				tone.warpHz = (std::max)(tone.warpHz, 1.40f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.07f);
				tone.sparkMul *= 0.72f;
			}
			if (CatchProjectile::Count() > 0) {
				tone.sparkMul *= 1.12f;
				tone.warpHz = (std::max)(tone.warpHz, 0.48f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.09f);
				tone.scaleMul *= 0.96f;
				tone.overlayMat = static_cast<std::uint32_t>(M::Mist);
				tone.instability = (std::max)(tone.instability, 0.32f);
			}
			if (ReflectEnergy::Count() > 0) {
				tone.sparkMul *= 1.28f;
				tone.warpHz = (std::max)(tone.warpHz, 1.10f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.06f);
				tone.scaleMul *= 0.94f;
				tone.overlayMat = static_cast<std::uint32_t>(M::Plasma);
				tone.instability = (std::max)(tone.instability, 0.38f);
			}
			if (BurgeoningGrowth::Count() > 0) {
				tone.sparkMul *= 1.15f;
				tone.warpHz = (std::max)(tone.warpHz, 0.35f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.08f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Gel);
				tone.scaleMul *= 1.06f;
			}
			if (HostOfChains::Count() > 0) {
				tone.sparkMul *= 1.16f;
				tone.warpHz = (std::max)(tone.warpHz, 0.70f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.07f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Magnetite);
				tone.scaleMul *= 0.96f;
			}
			if (ShadowVortex::Count() > 0) {
				tone.sparkMul *= 0.88f;
				tone.warpHz = (std::max)(tone.warpHz, 0.32f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.11f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Mist);
				tone.instability = (std::max)(tone.instability, 0.42f);
				tone.scaleMul *= 0.94f;
			}
			if (ElectricCharge::Count() > 0) {
				tone.sparkMul *= 1.22f;
				tone.warpHz = (std::max)(tone.warpHz, 0.85f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.06f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Plasma);
				tone.scaleMul *= 0.97f;
			}
			if (NeedleShower::Count() > 0) {
				tone.sparkMul *= 1.10f;
				tone.warpHz = (std::max)(tone.warpHz, 0.55f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.05f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Ice);
				tone.scaleMul *= 0.96f;
			}
			if (MagneticTwister::Count() > 0) {
				tone.sparkMul *= 1.16f;
				tone.warpHz = (std::max)(tone.warpHz, 0.70f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.07f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Iron);
				tone.scaleMul *= 0.95f;
			}
			if (Shrinkwarp::Count() > 0) {
				tone.sparkMul *= 1.08f;
				tone.warpHz = (std::max)(tone.warpHz, 1.10f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.10f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Mist);
				tone.scaleMul *= Shrinkwarp::OutgoingSize();
			}
			if (wild) {
				tone.hueJitter = (std::max)(tone.hueJitter, 0.80f);
				tone.warpHz = (std::max)(tone.warpHz, 0.45f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.11f);
				tone.sparkMul *= 1.18f;
				tone.overlayMat = static_cast<std::uint32_t>(M::Plasma);
				tone.instability = (std::max)(tone.instability, 0.55f);
			}
			if (sear) {
				tone.instability = (std::max)(tone.instability, 0.85f);
				tone.sparkMul *= 1.20f;
				tone.overlayMat = tone.overlayMat ?
					tone.overlayMat :
					static_cast<std::uint32_t>(M::Ember);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.09f);
			}

			switch (SpellPages::Band()) {
			case SpellPages::Breath::Strained:
				tone.warpAmp = (std::max)(tone.warpAmp, 0.05f);
				tone.sparkMul *= 0.96f;
				break;
			case SpellPages::Breath::Hypoxic:
				tone.warpHz = (std::max)(tone.warpHz, 0.55f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.10f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Tar);
				tone.instability = (std::max)(tone.instability, 0.45f);
				tone.scaleMul *= 0.94f;
				break;
			case SpellPages::Breath::Critical:
				tone.warpHz = (std::max)(tone.warpHz, 0.90f);
				tone.warpAmp = (std::max)(tone.warpAmp, 0.14f);
				tone.overlayMat = static_cast<std::uint32_t>(M::Tar);
				tone.instability = (std::max)(tone.instability, 0.80f);
				tone.sparkMul *= 1.25f;
				tone.hueJitter = (std::max)(tone.hueJitter, 0.40f);
				tone.scaleMul *= 0.88f;
				break;
			default:
				break;
			}

			tone.scaleMul = std::clamp(tone.scaleMul, 0.82f, 1.28f);
			tone.sparkMul = std::clamp(tone.sparkMul, 0.70f, 1.80f);
			tone.warpAmp = std::clamp(tone.warpAmp, 0.0f, 0.16f);
			tone.instability = std::clamp(tone.instability, 0.0f, 1.0f);
			return tone;
		}
	}

	void Update(float a_seconds)
	{
		g_clock += std::clamp(a_seconds, 0.0f, 0.08f);
		if (g_clock > 4096.0f) {
			g_clock -= 4096.0f;
		}
		g_have = false;
		g_trailAcc = std::min(0.25f, g_trailAcc + a_seconds);
	}

	void Clear()
	{
		g_tone = {};
		g_have = false;
		g_clock = 0.0f;
		g_trailAcc = 0.0f;
	}

	const Tone& Resolve()
	{
		if (!g_have) {
			g_tone = Build();
			g_have = true;
		}
		return g_tone;
	}

	float MeshScale()
	{
		const auto& t = Resolve();
		if (t.warpHz <= 0.001f || t.warpAmp <= 0.001f) {
			return t.scaleMul;
		}
		const float wave = std::sin(g_clock * t.warpHz * 6.2831853f);
		return std::clamp(t.scaleMul * (1.0f + t.warpAmp * wave), 0.78f, 1.38f);
	}

	float RodSpinMul()
	{
		const auto& t = Resolve();
		float mul = 1.0f + t.spiral;
		if (t.hydraTurrets) {
			mul += 0.35f;
		}
		if (t.hueJitter > 0.4f) {
			mul += 0.25f;
		}
		mul += t.instability * 0.40f;
		return std::clamp(mul, 1.0f, 2.2f);
	}

	std::string GradeAlias(std::string_view a_material)
	{
		std::string mat{ a_material };
		if (!Config::Get().VisualSpellModFilter() || mat.empty()) {
			return mat;
		}
		const auto& t = Resolve();
		if (t.hueJitter > 0.5f) {
			const float pulse = std::sin(g_clock * 3.5f);
			if (pulse > 0.15f) {
				return "plasma";
			}
			if (pulse < -0.35f) {
				return "ember";
			}
		}
		if (t.instability >= 0.80f && t.hueJitter <= 0.5f) {
			return "ember";
		}
		return mat;
	}

	void Overlay(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_mat,
		std::uint32_t       a_count,
		float               a_speed,
		float               a_lifetime)
	{
		auto dir = a_dir;
		if (dir.Unitize() <= 0.0f) {
			dir = { 0.0f, 0.0f, 1.0f };
		}
		std::uint32_t n = a_count;
		const auto&   t = Resolve();
		if (Config::Get().VisualSpellModFilter()) {
			n = static_cast<std::uint32_t>(
				std::clamp(static_cast<float>(a_count) * t.sparkMul, 4.0f, 80.0f));
		}
		n = FrameBudget::ScaleCount(n, 2);
		if (FrameBudget::SkipCosmetic() && n > 8) {
			n = 8;
		}
		(void)FLP::Emit::EmitAt(
			a_pos.x,
			a_pos.y,
			a_pos.z,
			dir.x,
			dir.y,
			dir.z,
			a_mat,
			n,
			(std::max)(0.35f, a_speed),
			a_lifetime);
		if (t.overlayMat && t.overlayMat != a_mat && n >= 8 && !FrameBudget::SkipCosmetic()) {
			(void)FLP::Emit::SplashAt(
				a_pos.x,
				a_pos.y,
				a_pos.z,
				t.overlayMat,
				(std::max)(4u, n / 5),
				(std::max)(0.80f, a_speed * 0.85f),
				a_lifetime * 0.65f);
		}
	}

	void OverlayBurst(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale)
	{
		const auto& t = Resolve();
		float       scale = a_scale;
		if (Config::Get().VisualSpellModFilter()) {
			scale *= t.sparkMul;
		}
		MaterialFx::EmitDebris(a_pos, a_mat, scale);
		if (t.overlayMat && t.overlayMat != a_mat && !FrameBudget::SkipCosmetic()) {
			MaterialFx::EmitDebris(a_pos, t.overlayMat, scale * 0.35f);
		}
	}

	void Trail(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_mat)
	{
		if (!Config::Get().VisualSpellModFilter() || FrameBudget::SkipCosmetic()) {
			return;
		}
		const auto& t = Resolve();
		const bool  want = t.sparkMul > 1.06f || t.warpHz > 0.05f ||
			t.hydraTurrets || t.instability > 0.35f;
		if (!want) {
			return;
		}
		if (Twining::Count() > 0) {
			return;
		}
		if (g_trailAcc < 0.10f) {
			return;
		}
		// One trail emit per filter tick, not per round, so a hydra fan
		// does not blow the FLP budget. Callers still pass the round that
		// happened to update last — good enough for a riding overlay.
		g_trailAcc = 0.0f;
		Overlay(a_pos, a_dir, a_mat, 6u, 1.15f, 0.22f);
	}
}
