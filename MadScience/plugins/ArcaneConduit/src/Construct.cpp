#include "Construct.h"
#include "SwapPreview.h"

#include "Air.h"
#include "Angel.h"
#include "Sway.h"
#include "Bloom.h"
#include "Boost.h"
#include "ChaosBalls.h"
#include "ConductorStream.h"
#include "Frostwall.h"
#include "LightningOrb.h"
#include "Voltspike.h"
#include "ArcingBolt.h"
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
#include "DimRift.h"
#include "Meteorite.h"
#include "MagmaOrb.h"
#include "DragonBreath.h"
#include "FlameLance.h"
#include "ImportedSpellRuntime.h"
#include "MagiTechRuntime.h"
#include "VineOrb.h"
#include "Wildmagic.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Orbit.h"
#include "SpiralCold.h"
#include "Config.h"
#include "Device.h"
#include "RatSwarm.h"
#include "Essence.h"
#include "Field.h"
#include "Vortex.h"
#include "Flail.h"
#include "Flight.h"
#include "Flora.h"
#include "Gravity.h"
#include "Horror.h"
#include "Host.h"
#include "Amalgam.h"
#include "Imbue.h"
#include "Liquid.h"
#include "Portal.h"
#include "Repair.h"
#include "AnchorSwing.h"
#include "Saw.h"
#include "SurfaceFlow.h"
#include "Telekinesis.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Targeting.h"
#include "Tether.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "Ward.h"
#include "Cloak.h"
#include "SlowTime.h"
#include "Wave.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSMovableStatic.h"
#include "RE/B/BGSTerminal.h"
#include "RE/B/BSContainer.h"
#include "RE/F/FormTypes.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESFlora.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESFurniture.h"
#include "RE/T/TESObjectACTI.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectCONT.h"
#include "RE/T/TESObjectMISC.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"
#include "ChangeFormSidecar.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Construct
{
	namespace
	{
		float         g_lastCost{ 0.0f };
		float         g_payload{ 0.0f };
		std::uint32_t g_payloadShares{ 1 };
		std::uint32_t g_lastMaterial{ 14 };
		std::uint32_t g_lastReagent{ 0 };
		std::string   g_lastSchool;

		[[nodiscard]] std::uint32_t ExplosionFor(float a_radius)
		{
			const auto& cfg = Config::Get();
			const char* edid = cfg.BloomExplosionSmall().c_str();
			if (a_radius >= cfg.BloomLargeRadius()) {
				edid = cfg.BloomExplosionLarge().c_str();
			} else if (a_radius >= cfg.BloomMediumRadius()) {
				edid = cfg.BloomExplosionMedium().c_str();
			}
		if (auto* form = SFCF::Forms::ByEditorID(edid)) {
			return form->GetFormID();
		}
		return 0;
	}

	// Asymptotic cap: Soft(x) = x*c / (x+c). Tiny values pass almost unchanged;
	// a microscopic mass at orbital speed cannot dump a city-killing blast.
	// a_cap <= 0 disables the clamp.
	[[nodiscard]] float SoftCap(float a_value, float a_cap)
	{
		const float x = std::max(0.0f, a_value);
		if (a_cap <= 0.0f) {
			return x;
		}
		return (x * a_cap) / (x + a_cap);
	}

	[[nodiscard]] float BoundRadius(RE::TESBoundObject* a_base)
	{
		if (!a_base) {
			return 0.0f;
		}
		const auto d = a_base->boundMax - a_base->boundMin;
		return 0.5f * std::sqrt((d.x * d.x) + (d.y * d.y) + (d.z * d.z));
	}

	// DEST data lives on the concrete form mix-in, not on TESForm. As<> is
	// form-type strict, so furniture (which *is* an ACTI) has to be switched.
	[[nodiscard]] bool HasDest(RE::TESForm* a_form)
	{
		if (!a_form) {
			return false;
		}
		switch (a_form->GetFormType()) {
		case RE::FormType::kACTI:
			return static_cast<RE::TESObjectACTI*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kFLOR:
			return static_cast<RE::TESFlora*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kFURN:
			return static_cast<RE::TESFurniture*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kTERM:
			return static_cast<RE::BGSTerminal*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kCONT:
			return static_cast<RE::TESObjectCONT*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kMSTT:
			return static_cast<RE::BGSMovableStatic*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		case RE::FormType::kMISC:
			return static_cast<RE::TESObjectMISC*>(a_form)->BGSDestructibleObjectForm::data != nullptr;
		default:
			return false;
		}
	}

	[[nodiscard]] bool IsWorkbench(RE::TESForm* a_form)
	{
		if (!a_form) {
			return false;
		}
		if (a_form->GetFormType() == RE::FormType::kFURN) {
			return static_cast<RE::TESFurniture*>(a_form)->workBenchData.type !=
			       RE::WorkbenchData::Type::kNone;
		}
		if (a_form->GetFormType() == RE::FormType::kTERM) {
			return static_cast<RE::BGSTerminal*>(a_form)->workBenchData.type !=
			       RE::WorkbenchData::Type::kNone;
		}
		return false;
	}

	[[nodiscard]] bool AdoptKind(RE::FormType a_type)
	{
		switch (a_type) {
		case RE::FormType::kACTI:
		case RE::FormType::kCONT:
		case RE::FormType::kMSTT:
		case RE::FormType::kFURN:
		case RE::FormType::kTERM:
		case RE::FormType::kFLOR:
		case RE::FormType::kMISC:
			return true;
		default:
			return false;
		}
	}

	[[nodiscard]] RE::TESFormID AdoptShaderID()
	{
		static bool          tried = false;
		static RE::TESFormID id = 0;
		if (tried) {
			return id;
		}
		tried = true;
		const auto& edid = Config::Get().ConstructAdoptShader();
		if (edid.empty()) {
			return 0;
		}
		if (auto* form = SFCF::Forms::ByEditorID(edid.c_str())) {
			id = form->GetFormID();
		} else {
			REX::WARN("[Construct] adopt shader '{}' not found; possessed props will not glow.", edid);
		}
		return id;
	}

	void PlayAdoptShader(RE::TESObjectREFR* a_ref, float a_seconds, bool& a_on)
	{
		const auto shader = AdoptShaderID();
		if (!shader || !a_ref) {
			return;
		}
		a_on = VmBridge::PlayShader(shader, a_ref, std::max(a_seconds, 1.0f));
	}

	void StopAdoptShader(RE::TESObjectREFR* a_ref, bool& a_on)
	{
		if (!a_on || !a_ref) {
			return;
		}
		const auto shader = AdoptShaderID();
		if (shader) {
			(void)VmBridge::StopShader(shader, a_ref);
		}
		a_on = false;
	}
}

	void RememberCast(float a_cost)
	{
		g_lastCost = std::max(0.0f, a_cost);
	}

	float LastCost()
	{
		return g_lastCost;
	}

	void RememberMaterial(std::string_view a_name)
	{
		if (a_name.empty()) {
			g_lastMaterial = 14;
			return;
		}
		if (const auto id = FLP::Catalog::Lookup(a_name)) {
			g_lastMaterial = *id;
			return;
		}
		g_lastMaterial = 14;
	}

	std::uint32_t LastMaterial()
	{
		return g_lastMaterial;
	}

	void RememberReagent(std::string_view a_name)
	{
		g_lastReagent = 0;
		if (a_name.empty()) {
			return;
		}
		if (const auto id = FLP::Catalog::Lookup(a_name)) {
			g_lastReagent = *id;
		}
	}

	std::uint32_t LastReagent()
	{
		return g_lastReagent;
	}

	void RememberSchool(std::string_view a_name)
	{
		g_lastSchool.assign(a_name);
	}

	std::string_view LastSchool()
	{
		return g_lastSchool;
	}

	void SplashLiquid(const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_scale)
	{
		MaterialFx::EmitDebris(a_pos, a_mat, a_scale);
	}

	Charge Make(float a_essenceCost, float a_mass)
	{
		const auto& cfg = Config::Get();
		Charge      out;
		const float cost = std::max(0.0f, a_essenceCost);
		const float mass = std::max(0.0f, a_mass);
		out.maxDurability = std::max(
			1.0f,
			(cost * cfg.ConstructDurabilityPerEssence()) +
				(mass * cfg.ConstructDurabilityPerMass()));
		out.durability = out.maxDurability;
		out.arcane = cost;
		out.potential = g_payload / static_cast<float>(std::max(1u, g_payloadShares));
		out.material = g_lastMaterial;
		out.wild = Wildmagic::Active();
		out.hydra = Hydra::Active();
		out.clusterBomb = ClusterBomb::Active();
		out.piercing = Piercing::Active();
		out.forking = Forking::Active();
		out.splitter = Splitter::Active();
		out.devouringChaos = DevouringChaos::Active();
		out.seeking = Seeking::Wanted();
		out.seekTurnMul = Seeking::TurnMulNow();
		out.grenade = LobbingGrenade::Active();
		out.gravityMatrix = GravityMatrix::Active();
		out.gravityVolley = GravityMatrix::Active() ? GravityMatrix::Volley() : 0;
		out.spirally = Spirally::Active();
		out.energyLeach = EnergyLeach::Active();
		out.groundburst = Groundburst::Active();
		return out;
	}

	Charge Forge(float a_mass)
	{
		return Make(g_lastCost, a_mass);
	}

	void AddPotential(Charge& a_charge, float a_energy)
	{
		if (a_energy > 0.0f) {
			a_charge.potential += a_energy;
		}
	}

	float TakePotential(Charge& a_charge, float a_fraction)
	{
		if (a_charge.potential <= 0.0f || a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		const float take = a_charge.potential * frac;
		a_charge.potential -= take;
		return take;
	}

	void RememberPayload(float a_energy, std::uint32_t a_shares)
	{
		g_payload = std::max(0.0f, a_energy);
		g_payloadShares = std::max(1u, a_shares);
	}

	void TickLife(Charge& a_charge, float a_seconds, float a_lifeLeft)
	{
		if (a_charge.arcane <= 0.0f || a_seconds <= 0.0f) {
			return;
		}
		const float span = a_lifeLeft + a_seconds;
		if (span <= 0.0f) {
			a_charge.arcane = 0.0f;
			return;
		}
		a_charge.arcane *= std::clamp(a_lifeLeft / span, 0.0f, 1.0f);
	}

	bool Stress(Charge& a_charge, float a_amount)
	{
		if (a_amount <= 0.0f || a_charge.maxDurability <= 0.0f) {
			return false;
		}
		a_charge.durability -= a_amount;
		if (a_charge.durability > 0.0f) {
			return false;
		}
		a_charge.durability = 0.0f;
		return true;
	}

	bool Alive(const Charge& a_charge) noexcept
	{
		return a_charge.durability > 0.0f;
	}

	struct Body
	{
		RE::TESFormID caster{ 0 };
		RE::TESFormID ref{ 0 };
		Charge        charge{};
		// Seconds still on the clock. 0 means the body lives until DEST
		// break or a loadout swap -- no natural whimper.
		float life{ 0.0f };
		// Claimed world furniture/crate/tank. Never Delete()'d; DEST
		// OnDestroyed still converts leftover. Shader marks possession.
		bool adopted{ false };
		bool dest{ false };
		bool shaderOn{ false };
		std::uint32_t material{ 14 };
	};

	std::vector<Body> g_bodies;

	[[nodiscard]] bool AlreadyOwned(RE::TESFormID a_id)
	{
		if (a_id == 0) {
			return false;
		}
		for (const auto& body : g_bodies) {
			if (body.ref == a_id) {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] bool EligibleProp(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_anchor)
	{
		if (!a_ref || a_ref == a_anchor) {
			return false;
		}
		if (a_ref->As<RE::Actor>()) {
			return false;
		}
		if (a_ref->IsDeleted() || a_ref->IsDisabled()) {
			return false;
		}
		if (AlreadyOwned(a_ref->GetFormID())) {
			return false;
		}

		auto* base = a_ref->GetBaseObject().get();
		if (!base) {
			return false;
		}
		if (!AdoptKind(base->GetFormType())) {
			return false;
		}
		if (IsWorkbench(base)) {
			return false;
		}

		const char* edid = base->GetFormEditorID();
		if (edid && edid[0]) {
			const auto& ours = Config::Get().ConstructObject();
			if (ours == edid) {
				return false;
			}
			if (std::string_view(edid).starts_with("Arc_")) {
				return false;
			}
		}

		const float radius = BoundRadius(base);
		const auto& cfg = Config::Get();
		if (radius < cfg.ConstructAdoptMinRadius() || radius > cfg.ConstructAdoptMaxRadius()) {
			return false;
		}
		if (cfg.ConstructAdoptRequireDest() && !HasDest(base)) {
			return false;
		}
		return true;
	}

	// Nearest eligible world prop around a_pos. Prefer DEST when
	// bAdoptPreferDest is on and any DEST candidate is in range.
	[[nodiscard]] RE::TESObjectREFR* PickProp(RE::TESObjectREFR* a_anchor, const RE::NiPoint3& a_pos)
	{
		const auto& cfg = Config::Get();
		if (!a_anchor || !cfg.ConstructAdoptWorld() || cfg.ConstructAdoptRange() <= 0.0f) {
			return nullptr;
		}
		auto* cell = a_anchor->parentCell;
		if (!cell) {
			return nullptr;
		}

		RE::TESObjectREFR* best = nullptr;
		RE::TESObjectREFR* bestDest = nullptr;
		float              bestDist = cfg.ConstructAdoptRange() * cfg.ConstructAdoptRange();
		float              bestDestDist = bestDist;

		cell->ForEachReferenceInRange(
			RE::NiPoint3A(a_pos.x, a_pos.y, a_pos.z),
			cfg.ConstructAdoptRange(),
			[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
				if (!a_ref || !EligibleProp(a_ref.get(), a_anchor)) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const float dist = a_pos.GetSquaredDistance(a_ref->GetPosition());
				if (dist < bestDist) {
					bestDist = dist;
					best = a_ref.get();
				}
				if (HasDest(a_ref->GetBaseObject().get()) && dist < bestDestDist) {
					bestDestDist = dist;
					bestDest = a_ref.get();
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});

		if (cfg.ConstructAdoptPreferDest() && bestDest) {
			return bestDest;
		}
		return best;
	}

	void Release(Body& a_body, bool a_convert, bool a_deleteSpawned)
	{
		auto*      ref = a_body.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_body.ref) : nullptr;
		auto*      caster = a_body.caster ? RE::TESForm::LookupByID<RE::Actor>(a_body.caster) : nullptr;
		const auto pos = ref ? ref->GetPosition() :
			(caster ? caster->GetPosition() : RE::NiPoint3{});
		if (a_convert) {
			static int logged = 0;
			if (logged < 10) {
				++logged;
				REX::INFO("[Construct] body {:08X} released at ({:.2f}, {:.2f}, {:.2f}).", a_body.ref, pos.x, pos.y, pos.z);
			}
			Burst(caster, pos, a_body.charge);
		}
		StopAdoptShader(ref, a_body.shaderOn);
		if (a_deleteSpawned && !a_body.adopted && ref) {
			if (!SFCF::ChangeFormSidecar::Release(ref)) {
				SFCF::ChangeFormSidecar::Forget(ref);
				(void)VmBridge::DeleteConstruct(ref);
			}
		}
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& body : g_bodies) {
			total += body.charge.potential;
		}
		total += Telekinesis::TotalPotential();
		total += Saw::TotalPotential();
		total += Flight::TotalPotential();
		total += Bloom::TotalPotential();
		total += Device::TotalPotential();
		total += Angel::TotalPotential();
		total += ChaosBalls::TotalPotential();
		total += LightningOrb::TotalPotential();
		total += ElectricOrb::TotalPotential();
		total += MiniTwister::TotalPotential();
		total += BurgeoningGrowth::TotalPotential();
		total += HostOfChains::TotalPotential();
		total += ShadowVortex::TotalPotential();
		total += ElectricCharge::TotalPotential();
		total += NeedleShower::TotalPotential();
		total += MagneticTwister::TotalPotential();
		total += Shrinkwarp::TotalPotential();
		total += Meteorite::TotalPotential();
		total += MagmaOrb::TotalPotential();
		total += SpiralCold::TotalPotential();
		total += Orbit::TotalPotential();
		total += DimRift::TotalPotential();
		total += Repair::TotalPotential();
		total += Liquid::TotalPotential();
		total += Host::TotalPotential();
		total += Amalgam::TotalPotential();
		total += VineOrb::TotalPotential();
		total += DragonBreath::TotalPotential();
		total += Portal::TotalPotential();
		return total;
	}

	namespace
	{
		float BlastDamage(float a_arcane, float a_potential)
		{
			const auto& cfg = Config::Get();
			return a_arcane * cfg.ConstructArcaneToDamage() + a_potential * cfg.ConstructPotentialToDamage();
		}
	}

	static std::string ReleaseRisk(float a_total)
	{
		const auto& cfg = Config::Get();
		float bound = 0.0f;
		bool blast = false;
		for (const auto& body : g_bodies) {
			const auto& c = body.charge;
			bound += c.potential;
			if (cfg.ConstructEnabled() && cfg.ConstructSwapReleases() &&
			    BlastDamage(SoftCap(c.arcane, cfg.ConstructArcaneCap()),
			        SoftCap(c.potential, cfg.ConstructPotentialCap())) >= cfg.ConstructMinBlast()) {
				blast = true;
			}
		}
		if (blast && Bloom::Count()) return "Swap risks a construct blast and detonates Bloom.";
		if (blast) return "Swap risk: construct blast.";
		if (Bloom::Count()) return "Swap detonates Bloom.";
		// Flight dumps kinetic energy even with zero stored PE.
		if (Flight::Count() || a_total > bound) return "Swap may release energy.";
		if (Telekinesis::Count()) return "Swap releases telekinesis.";
		if (!g_bodies.empty()) return "Swap removes constructs.";
		return {};
	}

	std::string SwapWarning(bool a_pending)
	{
		auto line = ReleaseRisk(TotalPotential());
		if (a_pending) line += line.empty() ? "Swap clears queued triggers." : " Queued triggers clear.";
		return line;
	}

	std::string SwapPreview(std::size_t a_cursor, std::uint32_t a_pending)
	{
		const auto total = TotalPotential();
		const auto bodies = g_bodies.size();
		const auto rounds = Flight::Count();
		const auto bolts = Bloom::Count();
		const auto fields = Telekinesis::Count();
		const auto count = bodies + rounds + bolts + fields;
		if (!count && total <= 0.0f && !a_pending) return {};

		auto line = ReleaseRisk(total);
		if (!line.empty()) line += " ";
		if (count) {
			const auto i = a_cursor % count;
			line += std::format("{}/{} ", i + 1, count);
			if (i < bodies) {
				line += Preview::Describe("Body", g_bodies[i].charge);
			} else if (i < bodies + rounds) {
				line += Preview::Round(i - bodies);
			} else if (i < bodies + rounds + bolts) {
				line += Preview::Bolt(i - bodies - rounds);
			} else {
				line += Preview::Field(i - bodies - rounds - bolts);
			}
			line += " | ";
		}
		line += std::format("Total PE {:.1f}", total);
		if (a_pending) line += " | " + Preview::Trigger(a_cursor);
		return line;
	}

	float ConsumePotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& body : g_bodies) {
			taken += TakePotential(body.charge, frac);
		}
		taken += Telekinesis::DrainPotential(frac);
		taken += Saw::DrainPotential(frac);
		taken += Flight::DrainPotential(frac);
		taken += Bloom::DrainPotential(frac);
		taken += Device::DrainPotential(frac);
		taken += Angel::DrainPotential(frac);
		taken += ChaosBalls::DrainPotential(frac);
		taken += LightningOrb::DrainPotential(frac);
		taken += ElectricOrb::DrainPotential(frac);
		taken += MiniTwister::DrainPotential(frac);
		taken += BurgeoningGrowth::DrainPotential(frac);
		taken += HostOfChains::DrainPotential(frac);
		taken += ShadowVortex::DrainPotential(frac);
		taken += ElectricCharge::DrainPotential(frac);
		taken += NeedleShower::DrainPotential(frac);
		taken += MagneticTwister::DrainPotential(frac);
		taken += Shrinkwarp::DrainPotential(frac);
		taken += Meteorite::DrainPotential(frac);
		taken += MagmaOrb::DrainPotential(frac);
		taken += SpiralCold::DrainPotential(frac);
		taken += Orbit::DrainPotential(frac);
		taken += DimRift::DrainPotential(frac);
		taken += Repair::DrainPotential(frac);
		taken += Liquid::DrainPotential(frac);
		taken += Host::DrainPotential(frac);
		taken += Amalgam::DrainPotential(frac);
		taken += VineOrb::DrainPotential(frac);
		taken += DragonBreath::DrainPotential(frac);
		taken += Portal::DrainPotential(frac);
		return taken;
	}

	float WeakestFraction()
	{
		if (g_bodies.empty()) {
			return 1.0f;
		}
		float worst = 1.0f;
		for (const auto& body : g_bodies) {
			if (body.charge.maxDurability <= 0.0f) {
				continue;
			}
			worst = std::min(worst, body.charge.durability / body.charge.maxDurability);
		}
		return worst;
	}

	void StoreEnergy(float a_energy)
	{
		if (a_energy <= 0.0f) {
			return;
		}
		for (auto& body : g_bodies) {
			AddPotential(body.charge, a_energy);
		}
	}

	void Spawn(RE::TESObjectREFR* a_at, float a_lifeSeconds)
	{
		if (!a_at) {
			return;
		}
		// About 50 delivery modules call Spawn(a_caster) on every cast. That put an
		// untextured construct activator (or an adopted prop) on the player, and its
		// leftover-essence blast went off there when it expired: fire on the player.
		// A body goes where the delivery is (SpawnAt with its position), never on an actor.
		if (a_at->As<RE::Actor>()) {
			static bool told = false;
			if (!told) {
				told = true;
				REX::INFO("[Construct] not placing construct bodies on actors (caster); use SpawnAt with the delivery's position.");
			}
			return;
		}
		SpawnAt(a_at, a_at->GetPosition(), a_lifeSeconds);
	}

	void SpawnAt(RE::TESObjectREFR* a_anchor, const RE::NiPoint3& a_pos, float a_lifeSeconds)
	{
		if (!a_anchor || !Config::Get().ConstructEnabled()) {
			return;
		}

		const auto& cfg = Config::Get();
		Body        body;
		auto*       player = Essence::PlayerActor();
		body.caster = player ? player->GetFormID() : a_anchor->GetFormID();
		body.life = std::max(0.0f, a_lifeSeconds);

		if (auto* prop = PickProp(a_anchor, a_pos)) {
			auto* base = prop->GetBaseObject().get();
			body.ref = prop->GetFormID();
			body.adopted = true;
			body.dest = HasDest(base);
			const float radius = BoundRadius(base);
			body.charge = Forge(std::clamp(radius * 0.8f, 20.0f, 400.0f));
			body.material = body.charge.material;
			SplashLiquid(a_pos, body.charge.material, 0.35f);
			const float glow = body.life > 0.0f ? body.life : 600.0f;
			PlayAdoptShader(prop, glow, body.shaderOn);
			g_bodies.push_back(body);
			if (cfg.Verbose()) {
				const char* name = base && base->GetFormEditorID() && base->GetFormEditorID()[0] ?
					base->GetFormEditorID() :
					"prop";
				REX::INFO(
					"[Construct] adopted '{}' {:08X} (dest {} r={:.0f}).",
					name,
					body.ref,
					body.dest ? 1 : 0,
					radius);
			}
			return;
		}

		auto* form = SFCF::Forms::ByEditorID(cfg.ConstructObject());
		if (!form) {
			REX::WARN(
				"[Construct] '{}' not found; DEST bodies will not spawn. Rebuild ArcaneConduit.esm.",
				cfg.ConstructObject());
			return;
		}

		auto* actor = a_anchor->As<RE::Actor>();
		body.charge = Forge(Kinetics::MassOf(actor));
		body.material = body.charge.material;
		body.dest = true;
		SplashLiquid(a_pos, body.charge.material, 0.35f);
		if (auto* pooled = SFCF::ChangeFormSidecar::Acquire("construct")) {
			pooled->data.location = a_pos;
			pooled->SetAltered(true);
			body.ref = pooled->GetFormID();
			g_bodies.push_back(body);
			if (cfg.Verbose()) {
				REX::INFO("[Construct] borrowed dummy {:08X}.", body.ref);
			}
			return;
		}
		g_bodies.push_back(body);
		// At a_pos, not on the anchor: on a caster that put the DEST body inside the player.
		// Half a metre up: a floor point (z = 0 on the aim marker) puts the physics body inside
		// the floor, Havok drops it through and it rests ~100 m down, where its residue spawns.
		RE::NiPoint3 at = a_pos;
		at.z += 0.5f;
		REX::INFO("[Construct] SpawnAt: placing a construct body at ({:.2f}, {:.2f}, {:.2f}).", at.x, at.y, at.z);
		(void)VmBridge::PlaceConstructAt(form->GetFormID(), a_anchor, at);
	}

	void Update(float a_seconds)
	{
		if (g_bodies.empty() || a_seconds <= 0.0f) {
			return;
		}

		for (auto it = g_bodies.begin(); it != g_bodies.end();) {
			if (it->life <= 0.0f) {
				++it;
				continue;
			}

			it->life -= a_seconds;
			TickLife(it->charge, a_seconds, std::max(it->life, 0.0f));
			if (it->life > 0.0f) {
				++it;
				continue;
			}

			Release(*it, true, true);
			it = g_bodies.erase(it);
		}
	}

	void Dump(RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_arcane, float a_potential)
	{
		Charge charge;
		charge.arcane = std::max(0.0f, a_arcane);
		charge.potential = std::max(0.0f, a_potential);
		charge.material = g_lastMaterial;
		charge.wild = Wildmagic::Active();
		charge.hydra = Hydra::Active();
		charge.clusterBomb = ClusterBomb::Active();
		charge.piercing = Piercing::Active();
		charge.forking = Forking::Active();
		charge.splitter = Splitter::Active();
		charge.devouringChaos = DevouringChaos::Active();
		charge.seeking = Seeking::Wanted();
		charge.seekTurnMul = Seeking::TurnMulNow();
		charge.grenade = LobbingGrenade::Active();
		charge.gravityMatrix = GravityMatrix::Active();
		charge.gravityVolley = GravityMatrix::Active() ? GravityMatrix::Volley() : 0;
		charge.spirally = Spirally::Active();
		charge.energyLeach = EnergyLeach::Active();
		charge.groundburst = Groundburst::Active();
		if (charge.gravityMatrix) {
			(void)GravityMatrix::OnBreak(a_caster, a_pos, charge.arcane, charge.potential, charge.gravityVolley);
		}
		if (charge.wild &&
		    Wildmagic::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.hydra &&
		    Hydra::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.clusterBomb &&
		    ClusterBomb::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.forking &&
		    Forking::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.splitter &&
		    Splitter::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.devouringChaos &&
		    DevouringChaos::OnBreak(a_caster, a_pos, charge.arcane, charge.potential)) {
			return;
		}
		if (charge.energyLeach) {
			(void)EnergyLeach::HarvestAt(a_caster, a_pos, 0.0f, charge.arcane, &charge);
		}
		Burst(a_caster, a_pos, charge);
	}

	void Bind(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		SFCF::ChangeFormSidecar::RegisterCreated(a_ref);
		for (auto& body : g_bodies) {
			if (body.ref == 0 && !body.adopted) {
				body.ref = a_ref->GetFormID();
				if (Config::Get().Verbose()) {
					REX::DEBUG("[Construct] bound DEST body {:08X}.", body.ref);
				}
				return;
			}
		}
	}

	void OnBroken(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		const auto id = a_ref->GetFormID();
		for (auto it = g_bodies.begin(); it != g_bodies.end(); ++it) {
			if (it->ref != id) {
				continue;
			}
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			const auto pos = a_ref->GetPosition();
			if (it->charge.wild &&
			    Wildmagic::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			if (it->charge.hydra &&
			    Hydra::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			if (it->charge.clusterBomb &&
			    ClusterBomb::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			if (it->charge.forking &&
			    Forking::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			if (it->charge.splitter &&
			    Splitter::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			if (it->charge.gravityMatrix) {
				(void)GravityMatrix::OnBreak(
					caster, pos, it->charge.arcane, it->charge.potential, it->charge.gravityVolley);
			}
			if (it->charge.devouringChaos &&
			    DevouringChaos::OnBreak(caster, pos, it->charge.arcane, it->charge.potential)) {
				StopAdoptShader(a_ref, it->shaderOn);
				g_bodies.erase(it);
				Triggers::ReportBroken();
				return;
			}
			Burst(caster, pos, it->charge);
			StopAdoptShader(a_ref, it->shaderOn);
			g_bodies.erase(it);
			Triggers::ReportBroken();
			return;
		}
	}

	void Wound(float a_amount)
	{
		if (a_amount <= 0.0f) {
			return;
		}
		for (auto it = g_bodies.begin(); it != g_bodies.end();) {
			const bool snapped = Stress(it->charge, a_amount);
			auto*      ref = it->ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(it->ref) : nullptr;
			if (ref && it->dest) {
				// Plugin strain and gunfire share DEST health. If bookkeeping
				// snaps first, shove the last stage through so OnDestroyed
				// (not this function) converts leftover essence.
				(void)VmBridge::DamageConstruct(
					ref,
					snapped ? std::max(a_amount, 10000.0f) : a_amount);
				++it;
				continue;
			}
			if (snapped) {
				Release(*it, true, true);
				it = g_bodies.erase(it);
				Triggers::ReportBroken();
				continue;
			}
			++it;
		}
	}

	void MendAt(const RE::NiPoint3& a_pos, float a_radius, float a_amount)
	{
		if (a_amount <= 0.0f || a_radius <= 0.0f || g_bodies.empty()) {
			return;
		}
		Body* best = nullptr;
		float bestDist = a_radius * a_radius;
		for (auto& body : g_bodies) {
			auto* ref = body.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(body.ref) : nullptr;
			if (!ref) {
				continue;
			}
			const float d = a_pos.GetSquaredDistance(ref->GetPosition());
			if (d <= bestDist) {
				bestDist = d;
				best = &body;
			}
		}
		if (!best) {
			return;
		}
		best->charge.durability = std::min(
			best->charge.maxDurability,
			best->charge.durability + a_amount);
	}

	void Burst(RE::Actor* a_caster, const RE::NiPoint3& a_pos, Charge& a_charge, bool a_materialFx)
	{
		const auto& cfg = Config::Get();
		const float leftover = SoftCap(a_charge.arcane, cfg.ConstructArcaneCap());
		const float potential = SoftCap(a_charge.potential, cfg.ConstructPotentialCap());
		const auto  mat = a_charge.material;
		a_charge = {};

		if (a_materialFx) {
			MaterialFx::EmitDebris(a_pos, mat, 1.0f);
			MaterialFx::AfterBreak(a_caster, a_pos, mat, leftover + potential, leftover * 0.002f);
			SurfaceFlow::Seed(a_caster, a_pos, mat, 0.85f);
		}

		if (!cfg.ConstructEnabled()) {
			if (a_materialFx) {
				MaterialFx::HitWorld(a_pos, mat, 80.0f, leftover + potential);
			}
			return;
		}

		const float damage = BlastDamage(leftover, potential);
		if (damage < cfg.ConstructMinBlast()) {
			if (a_materialFx) {
				MaterialFx::HitWorld(a_pos, mat, 80.0f, leftover + potential);
			}
			return;
		}

		const float radius = std::clamp(
			cfg.ConstructBlastRadius() + (damage * cfg.ConstructRadiusPerDamage()),
			40.0f,
			cfg.ConstructBlastRadiusMax());

		if (!a_caster) {
			return;
		}

		const auto caught = Targeting::ActorsNearPoint(
			a_caster,
			a_pos,
			radius,
			cfg.ConstructHurtsCaster() ? nullptr : a_caster);

		RE::TESObjectREFR* anchor = caught.empty() ? static_cast<RE::TESObjectREFR*>(a_caster) : caught.front();
		if (const auto explosion = ExplosionFor(radius)) {
			(void)VmBridge::PlaceExplosion(explosion, anchor);
		}

		MaterialFx::HitWorld(a_pos, mat, radius, damage);

		std::size_t hurt = 0;
		for (auto* victim : caught) {
			if (!victim) {
				continue;
			}
			const float distance = a_pos.GetDistance(victim->GetPosition());
			const float share = 1.0f - std::clamp(distance / radius, 0.0f, 1.0f);
			if (share <= 0.0f) {
				continue;
			}
			const float taken = damage * share;
			MaterialFx::Wound(victim, taken, mat);
			MaterialFx::Soak(victim, mat, taken, MaterialFx::WantsDetach(mat));
			const float shove = taken * cfg.ConstructShovePerDamage() * MaterialFx::ShoveMul(mat);
			if (shove > 0.0f) {
				(void)Motion::Shove(anchor, victim, shove);
			}
			Kinetics::Track(victim, a_caster);
			++hurt;
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Construct] converted {:.0f} arcane + {:.0f} potential -> {:.0f} blast "
				"({} bodies, {:.0f}u).",
				leftover,
				potential,
				damage,
				hurt,
				radius);
		}
	}

	void CollapseWorld(RE::Actor* a_caster, bool keepOwnedPair)
	{
		if (Config::Get().ConstructSwapReleases()) {
			for (auto& body : g_bodies) {
				if (!body.caster && a_caster) {
					body.caster = a_caster->GetFormID();
				}
				Release(body, true, true);
			}
		} else {
			for (auto& body : g_bodies) {
				StopAdoptShader(
					body.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(body.ref) : nullptr,
					body.shaderOn);
			}
		}
		g_bodies.clear();

		Tether::Collapse();
		Bloom::Collapse();
		Liquid::Collapse();
		Host::Collapse();
		Amalgam::Collapse();
		Field::Collapse();
		Vortex::Collapse();
		Portal::Collapse();
		Device::Collapse();
		RatSwarm::Collapse();
		Imbue::Collapse();
		Saw::Collapse();
		Flail::Collapse();
		Flight::Collapse();
		Wave::Collapse();
		ConductorStream::Collapse();
		Voltspike::Collapse();
		ArcingBolt::Collapse();
		Frostwall::Collapse();
		Horror::Collapse();
		Angel::Collapse();
		ChaosBalls::Collapse();
		LightningOrb::Collapse();
		ElectricOrb::Collapse();
		MiniTwister::Collapse();
		CatchProjectile::Collapse();
		ReflectEnergy::Collapse();
		BurgeoningGrowth::Collapse();
		HostOfChains::Collapse();
		ShadowVortex::Collapse();
		NeedleShower::Collapse();
		MagneticTwister::Collapse();
		Shrinkwarp::Collapse();
		Meteorite::Collapse();
		MagmaOrb::Collapse();
		VineOrb::Collapse();
		FlameLance::Collapse();
		FluxRuntime::Collapse();
		MagiTechRuntime::Collapse();
		DragonBreath::Collapse();
		SpiralCold::Collapse();
		Orbit::Collapse();
		DimRift::Collapse(keepOwnedPair ? a_caster : nullptr);
		Telekinesis::Collapse();
		Repair::Collapse();
		AnchorSwing::Collapse();
		Ward::Collapse();
		Cloak::Collapse();
		Boost::Collapse();
		Gravity::Collapse();
		Air::Collapse();
		Sway::Collapse();
		Flora::Collapse();
		SlowTime::Collapse();
	}
}
