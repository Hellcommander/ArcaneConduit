#include "Amalgam.h"
#include "FieldImpact.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "Air.h"
#include "MaterialConservation.h"
#include "PlanetContext.h"

#include "BodyMaterial.h"
#include "Config.h"
#include "Construct.h"
#include "DualCast.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"

#include "RE/A/Actor.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/EffectItem.h"
#include "RE/E/Events.h"
#include "RE/M/MagicSystem.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::Amalgam
{
	namespace
	{
		constexpr std::size_t  kMaxNodes = 8;
		constexpr std::uint8_t kMaxGen = 2;
		constexpr float        kCasterShare = 0.12f;
		constexpr float        kSwarmShare = 0.24f;
		constexpr float        kBillCap = 40.0f;
		constexpr float        kTax = 3.0f;
		constexpr float        kMergeRange = 58.0f;
		constexpr float        kCordRest = 88.0f;
		constexpr float        kFormInvuln = 0.22f;
		constexpr std::size_t  kMaxInnates = 8;
		constexpr float        kInnatePulse = 1.35f;
		constexpr float        kInstabPerBody = 0.016f;
		constexpr float        kFractureAt = 0.58f;
		constexpr float        kBlinkAt = 0.88f;
		constexpr float        kTightenAt = 1.12f;
		constexpr float        kMutateCool = 2.2f;
		constexpr float        kBleedEssence = 0.028f;

		struct MatCache
		{
			float         visc{ 0.4f };
			float         density{ 1.0f };
			float         moltenDensity{ 0.f };
			float         meltC{ FLP::Catalog::kNoTemp };
			float         initialC{ 15.f };
			float         seek{ 220.0f };
			std::uint8_t  splitMin{ 1 };
		};

		// Plain data the worker is allowed to touch. No TES pointers.
		struct SimNode
		{
			std::uint32_t id{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  vel;
			float         mass{ 1.0f };
			float         temperatureC{ 15.f };
			float         radius{ 70.0f };
			float         hitCool{ 0.0f };
			float         pulse{ 0.0f };
			float         durability{ 0.0f };
			float         maxDurability{ 0.0f };
			float         potential{ 0.0f };
			float         arcane{ 0.0f };
			std::uint32_t material{ 14 };
			std::uint8_t  gen{ 0 };
			bool          leader{ false };
			MatCache      mat{};
		};

		struct SnapVictim
		{
			std::uint32_t id{ 0 };
			RE::TESFormID actor{ 0 };
			bool          hostile{ false };
		};

		struct SnapHit
		{
			RE::NiPoint3 pos;
			float        damage{ 0.0f };
		};

		struct Snapshot
		{
			std::uint64_t              serial{ 0 };
			float                      dt{ 0.0f };
			bool                       starve{ false };
			bool                       swarm{ false };
			bool                       invuln{ false };
			float                      pool{ 0.0f };
			float                      share{ kCasterShare };
			float                      instability{ 0.35f };
			float                      mutateCool{ 0.0f };
			std::uint8_t               mutateTier{ 0 };
			RE::NiPoint3               seek;
			std::vector<SimNode>       nodes;
			std::vector<SnapVictim>    victims;
			std::vector<SnapHit>       hits;
			std::vector<std::uint32_t> broken;
		};

		enum class CmdKind : std::uint8_t
		{
			Bleed,
			Morph,
			Strike,
			Burst,
			Bill,
			Stress,
			Merge,
			Fragment,
			Cord,
			Drain
		};

		struct Cmd
		{
			CmdKind       kind{ CmdKind::Bleed };
			std::uint32_t nodeId{ 0 };
			std::uint32_t otherId{ 0 };
			RE::TESFormID victim{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  posB;
			float         scale{ 0.0f };
			float         damage{ 0.0f };
			float         radius{ 0.0f };
			float         mass{ 0.0f };
			float         potential{ 0.0f };
			float         arcane{ 0.0f };
			std::uint32_t material{ 14 };
			bool          hostile{ false };
			bool          leader{ false };
		};

		struct TickResult
		{
			std::uint64_t        serial{ 0 };
			std::vector<SimNode> nodes;
			std::vector<Cmd>     cmds;
			float                pool{ 0.0f };
			float                instability{ 0.0f };
			float                mutateCool{ 0.0f };
			std::uint8_t         mutateTier{ 0 };
		};

		struct Bind
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::vector<RE::TESFormID> innates;
			std::string                school;
			float                      instability{ 0.35f };
			float                      pulseCool{ 0.0f };
			float                      pool{ 0.0f };
			float                      poolMax{ 0.0f };
			float                      formInvuln{ 0.0f };
			float                      mutateCool{ 0.0f };
			std::uint32_t              donors{ 0 };
			std::uint32_t              innateCursor{ 0 };
			std::uint8_t               mutateTier{ 0 };
			bool                       swarm{ false };
		};

		std::vector<SimNode>                                 g_nodes;
		std::unordered_map<std::uint32_t, Construct::Charge> g_charges;
		std::unordered_set<RE::TESFormID>                    g_eaten;
		std::vector<SnapHit>                                 g_hits;
		std::vector<std::uint32_t>                           g_broken;
		std::mutex                                           g_hitMutex;
		Bind                                                 g_bind;
		std::atomic<std::uint64_t>                           g_serial{ 1 };
		SFCF::Jobs::Pending g_pendingJob;
		std::uint32_t                                        g_nextId{ 1 };
		bool                                                 g_hitInstalled{ false };
		bool                                                 g_enabled{ true };

		[[nodiscard]] float EffectiveDensity(const MatCache& mat, float temperatureC)
		{
			return MaterialConservation::PhaseDensity(mat.density, mat.moltenDensity, mat.meltC, temperatureC);
		}

		[[nodiscard]] float RadiusOf(const SimNode& node)
		{
			return MaterialConservation::Radius(76.f, node.mass, EffectiveDensity(node.mat, node.temperatureC));
		}

		[[nodiscard]] MatCache CacheMat(std::uint32_t a_mat)
		{
			MatCache out;
			out.visc = std::clamp(FLP::Catalog::Viscosity(a_mat), 0.05f, 1.0f);
			out.density = FLP::Catalog::Density(a_mat);
			const auto& def = FLP::Catalog::Get(a_mat);
			out.meltC = def.meltC;
			if (def.becomeLiquid) out.moltenDensity = FLP::Catalog::Density(def.becomeLiquid);
			out.initialC = PlanetContext::TemperatureC();
			if (!def.solid && !def.gas && def.meltC < FLP::Catalog::kNoTemp)
				out.initialC = std::max(out.initialC, def.meltC);
			out.seek = 220.0f * (1.15f - out.visc);
			out.splitMin = FLP::Catalog::SplitMin(a_mat);
			return out;
		}

		[[nodiscard]] std::uint32_t CatalogOr(const char* a_name, std::uint32_t a_fallback)
		{
			if (auto id = FLP::Catalog::Lookup(a_name)) {
				return *id;
			}
			return a_fallback;
		}

		[[nodiscard]] std::string FoldEdid(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] bool DonorHasKeyword(RE::Actor* a_actor, std::string_view a_keyword)
		{
			if (!a_actor || a_keyword.empty()) {
				return false;
			}
			if (auto* npc = a_actor->GetNPC(); npc && npc->HasKeyword(a_keyword)) {
				return true;
			}
			return a_actor->race && a_actor->race->HasKeywordString(a_keyword);
		}

		[[nodiscard]] bool EdidHas(std::string_view a_folded, std::string_view a_needle)
		{
			return a_folded.find(a_needle) != std::string_view::npos;
		}

		// Record identity only: NPC/race editor IDs, this mod's BodyKeywords,
		// then vanilla ActorType* / race name. MorphDrive nif tags are skipped
		// because almost no world corpse carries them.
		[[nodiscard]] std::uint32_t ReagentOf(RE::Actor* a_actor)
		{
			if (auto id = BodyMaterial::OfRecord(a_actor)) {
				return *id;
			}
			const std::uint32_t flesh = CatalogOr("flesh", 14);
			if (!a_actor) {
				return flesh;
			}
			if (DonorHasKeyword(a_actor, "ActorTypeRobot") ||
			    DonorHasKeyword(a_actor, "ActorTypeTurret")) {
				return CatalogOr("metal", flesh);
			}
			std::string raceFold;
			if (a_actor->race) {
				if (const auto* edid = a_actor->race->GetFormEditorID(); edid && edid[0]) {
					raceFold = FoldEdid(edid);
				}
			}
			if (!raceFold.empty() &&
			    (EdidHas(raceFold, "robot") || EdidHas(raceFold, "turret") ||
			     EdidHas(raceFold, "mech"))) {
				return CatalogOr("metal", flesh);
			}
			if (DonorHasKeyword(a_actor, "ActorTypePredator") ||
			    DonorHasKeyword(a_actor, "ActorTypeCreature") ||
			    EdidHas(raceFold, "terrormorph") || EdidHas(raceFold, "ashta") ||
			    EdidHas(raceFold, "cataxi") || EdidHas(raceFold, "heatleech") ||
			    EdidHas(raceFold, "exocow") || EdidHas(raceFold, "kreet")) {
				if (auto chitin = FLP::Catalog::Lookup("chitin")) {
					return *chitin;
				}
				return CatalogOr("slime", flesh);
			}
			return flesh;
		}

		[[nodiscard]] bool SchoolEq(std::string_view a_a, std::string_view a_b)
		{
			if (a_a.size() != a_b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_a.size(); ++i) {
				if (std::tolower(static_cast<unsigned char>(a_a[i])) !=
				    std::tolower(static_cast<unsigned char>(a_b[i]))) {
					return false;
				}
			}
			return true;
		}

		void ApplySchool(MatCache& a_cache, float& a_instability, std::string_view a_school)
		{
			if (a_school.empty()) {
				return;
			}
			if (SchoolEq(a_school, "Pyrolysis")) {
				a_cache.seek *= 1.12f;
				a_instability += 0.08f;
			} else if (SchoolEq(a_school, "Cryonics")) {
				a_cache.visc = std::min(1.0f, a_cache.visc * 1.22f);
				a_cache.seek *= 0.90f;
				a_instability += 0.06f;
			} else if (SchoolEq(a_school, "Voltaics")) {
				a_cache.seek *= 1.18f;
			} else if (SchoolEq(a_school, "Bindings")) {
				a_cache.visc = std::min(1.0f, a_cache.visc * 1.35f);
				a_cache.seek *= 0.78f;
			} else if (SchoolEq(a_school, "Gravitics")) {
				a_cache.density *= 1.25f;
				a_cache.seek *= 0.85f;
			} else if (SchoolEq(a_school, "Entropy")) {
				a_instability += 0.12f;
			} else if (SchoolEq(a_school, "Photonics")) {
				a_cache.seek *= 1.15f;
				a_cache.density *= 0.85f;
			} else if (SchoolEq(a_school, "Osmotics")) {
				a_cache.visc = std::min(1.0f, a_cache.visc * 1.40f);
			} else if (SchoolEq(a_school, "Atmospherics")) {
				a_cache.density *= 0.70f;
				a_cache.seek *= 1.20f;
			} else if (SchoolEq(a_school, "Phasics")) {
				a_cache.seek *= 1.10f;
				a_instability += 0.08f;
			} else if (SchoolEq(a_school, "Abyssal")) {
				a_instability += 0.04f;
			} else if (SchoolEq(a_school, "Celestial")) {
				a_cache.seek *= 1.08f;
			}
		}

		struct Seed
		{
			RE::NiPoint3  pos;
			float         mass{ 1.0f };
			std::uint32_t material{ 14 };
		};

		struct Blend
		{
			RE::NiPoint3  pos;
			float         mass{ 0.0f };
			std::uint32_t primary{ 14 };
			MatCache      cache{};
			float         instability{ 0.25f };
			std::uint32_t donors{ 0 };
		};

		[[nodiscard]] Blend MixSeeds(const std::vector<Seed>& a_seeds)
		{
			Blend out;
			if (a_seeds.empty()) {
				return out;
			}
			float visc = 0.0f;
			float volume = 0.0f;
			float heat = 0.f;
			float seek = 0.0f;
			float split = 0.0f;
			float weight = 0.0f;
			float cx = 0.0f;
			float cy = 0.0f;
			float cz = 0.0f;
			float best = -1.0f;
			for (const auto& seed : a_seeds) {
				const auto cache = CacheMat(seed.material);
				visc += cache.visc * seed.mass;
				volume += MaterialConservation::Volume(seed.mass, EffectiveDensity(cache, cache.initialC));
				heat += cache.initialC * seed.mass;
				seek += cache.seek * seed.mass;
				split += static_cast<float>(cache.splitMin) * seed.mass;
				weight += seed.mass;
				cx += seed.pos.x * seed.mass;
				cy += seed.pos.y * seed.mass;
				cz += seed.pos.z * seed.mass;
				if (seed.mass > best) {
					best = seed.mass;
					out.primary = seed.material;
				}
				out.instability += MaterialFx::MergeInstability(seed.material, seed.mass) * 0.04f;
			}
			out.mass = weight;
			out.cache.visc = std::clamp(visc / weight, 0.05f, 1.0f);
			out.cache.density = MaterialConservation::DensityOf(weight, volume);
			out.cache.initialC = heat / weight;
			out.cache.seek = seek / weight;
			out.cache.splitMin = static_cast<std::uint8_t>(
				std::clamp(static_cast<int>(std::lround(split / weight)), 1, 3));
			out.pos = { cx / weight, cy / weight, cz / weight };
			out.donors = static_cast<std::uint32_t>(a_seeds.size());
			out.instability += 0.18f * static_cast<float>(out.donors - 1);
			return out;
		}

		void FoldBranch(Blend& a_blend, const FieldDelivery::Impact* impact = nullptr)
		{
			const auto overlay = impact ? impact->material : Construct::LastMaterial();
			if (overlay != 0 && overlay != 14 && overlay != a_blend.primary && a_blend.mass > 0.0f) {
				const auto oc = CacheMat(overlay);
				const float ow = a_blend.mass * 0.35f;
				const float tw = a_blend.mass + ow;
				a_blend.cache.visc = std::clamp((a_blend.cache.visc * a_blend.mass + oc.visc * ow) / tw, 0.05f, 1.0f);
				a_blend.cache.density = MaterialConservation::DensityOf(tw,
					MaterialConservation::Volume(a_blend.mass, a_blend.cache.density) +
					MaterialConservation::Volume(ow, EffectiveDensity(oc, oc.initialC)));
				a_blend.cache.moltenDensity = 0.f; // mixed effective volume, no single phase sibling
				a_blend.cache.seek = (a_blend.cache.seek * a_blend.mass + oc.seek * ow) / tw;
				a_blend.instability += MaterialFx::MergeInstability(overlay, ow) * 0.04f;
			}
			ApplySchool(a_blend.cache, a_blend.instability, impact ? std::string_view(impact->traits.impactSchool) : Construct::LastSchool());
			a_blend.instability = std::clamp(a_blend.instability, 0.25f, 1.45f);
		}

		void StampBlend(const Blend& a_blend)
		{
			for (auto& node : g_nodes) {
				const float density = EffectiveDensity(node.mat, node.temperatureC);
				node.mat = a_blend.cache;
				node.mat.density = density;
				node.mat.moltenDensity = 0.f;
				node.material = a_blend.primary;
				node.radius = RadiusOf(node);
				if (auto it = g_charges.find(node.id); it != g_charges.end()) {
					it->second.material = a_blend.primary;
				}
			}
		}

		void AppendPayloads(const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* p : *a_payloads) {
				if (!p) {
					continue;
				}
				const auto id = p->GetFormID();
				if (std::ranges::find(g_bind.payloads, id) == g_bind.payloads.end()) {
					g_bind.payloads.push_back(id);
				}
			}
		}

		void TakeInnate(RE::SpellItem* a_spell)
		{
			if (!a_spell || g_bind.innates.size() >= kMaxInnates) {
				return;
			}
			if (Targeting::IsAmalgamSpell(a_spell) || Targeting::IsDeliverySpell(a_spell) ||
			    Targeting::IsSelfSpell(a_spell)) {
				return;
			}
			const auto type = a_spell->GetSpellType();
			if (type != RE::MagicSystem::SpellType::kSpell &&
			    type != RE::MagicSystem::SpellType::kPower &&
			    type != RE::MagicSystem::SpellType::kLesserPower) {
				return;
			}
			if (a_spell->GetDelivery() == RE::MagicSystem::Delivery::kSelf) {
				return;
			}
			if (a_spell->GetCastingType() == RE::MagicSystem::CastingType::kConstantEffect) {
				return;
			}
			if (a_spell->hostileCount <= 0) {
				return;
			}
			const auto id = a_spell->GetFormID();
			if (std::ranges::find(g_bind.innates, id) != g_bind.innates.end()) {
				return;
			}
			g_bind.innates.push_back(id);
		}

		void TakeInnateEdid(const char* a_editorID)
		{
			if (!a_editorID || !*a_editorID) {
				return;
			}
			TakeInnate(SFCF::Forms::ByEditorID<RE::SpellItem>(a_editorID));
		}

		void HarvestSpellList(const RE::BSTArray<RE::SpellItem*>& a_spells)
		{
			for (auto* spell : a_spells) {
				TakeInnate(spell);
			}
		}

		void HarvestDonorIdentity(RE::Actor* a_corpse)
		{
			if (!a_corpse) {
				return;
			}
			if (DonorHasKeyword(a_corpse, "ActorTypeRobot") ||
			    DonorHasKeyword(a_corpse, "ActorTypeTurret")) {
				TakeInnateEdid("Arc_Spell_Arcbolt");
				return;
			}
			if (DonorHasKeyword(a_corpse, "ActorTypePredator")) {
				TakeInnateEdid("Arc_Spell_Rotbrand");
				return;
			}
			if (DonorHasKeyword(a_corpse, "ActorTypeCreature")) {
				TakeInnateEdid("Arc_Spell_Miasma");
				return;
			}
			std::string raceFold;
			if (a_corpse->race) {
				if (const auto* edid = a_corpse->race->GetFormEditorID(); edid && edid[0]) {
					raceFold = FoldEdid(edid);
				}
			}
			if (EdidHas(raceFold, "robot") || EdidHas(raceFold, "turret") ||
			    EdidHas(raceFold, "mech")) {
				TakeInnateEdid("Arc_Spell_Arcbolt");
			} else if (
				EdidHas(raceFold, "terrormorph") || EdidHas(raceFold, "ashta") ||
				EdidHas(raceFold, "cataxi") || EdidHas(raceFold, "heatleech")) {
				TakeInnateEdid("Arc_Spell_Rotbrand");
			}
		}

		void HarvestDonor(RE::Actor* a_corpse)
		{
			if (!a_corpse) {
				return;
			}
			if (auto* npc = a_corpse->GetNPC()) {
				HarvestSpellList(npc->spells);
			}
			if (a_corpse->race) {
				HarvestSpellList(a_corpse->race->spells);
			}
			HarvestDonorIdentity(a_corpse);
		}

		void AppendSchoolInnate(std::string_view a_school)
		{
			if (SchoolEq(a_school, "Pyrolysis")) {
				TakeInnateEdid("Arc_Spell_Emberlance");
			} else if (SchoolEq(a_school, "Cryonics")) {
				TakeInnateEdid("Arc_Spell_Rimeshard");
			} else if (SchoolEq(a_school, "Voltaics")) {
				TakeInnateEdid("Arc_Spell_Arcbolt");
			} else if (SchoolEq(a_school, "Gravitics")) {
				TakeInnateEdid("Arc_Spell_Gravlance");
			} else if (SchoolEq(a_school, "Bindings")) {
				TakeInnateEdid("Arc_Spell_Lashwire");
			} else if (SchoolEq(a_school, "Entropy")) {
				TakeInnateEdid("Arc_Spell_Rotbrand");
			} else if (SchoolEq(a_school, "Photonics")) {
				TakeInnateEdid("Arc_Spell_PhotonicEdge");
			} else if (SchoolEq(a_school, "Osmotics")) {
				TakeInnateEdid("Arc_Spell_Siphonlash");
			} else if (SchoolEq(a_school, "Atmospherics")) {
				TakeInnateEdid("Arc_Spell_Pressurejet");
			} else if (SchoolEq(a_school, "Phasics")) {
				TakeInnateEdid("Arc_Spell_Darkphoton");
			} else if (SchoolEq(a_school, "Celestial")) {
				TakeInnateEdid("Arc_Spell_Tracerflare");
			} else {
				TakeInnateEdid("Arc_Spell_Unmake");
			}
		}

		void CastListed(RE::Actor* a_caster, RE::Actor* a_victim, const std::vector<RE::TESFormID>& a_ids)
		{
			for (const auto id : a_ids) {
				if (auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, spell, a_victim);
				}
			}
		}

		void CastNextInnate(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || g_bind.innates.empty()) {
				return;
			}
			const auto id = g_bind.innates[g_bind.innateCursor % g_bind.innates.size()];
			++g_bind.innateCursor;
			if (auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
		}

		void InvalidateWorker()
		{
			g_serial.fetch_add(1, std::memory_order_acq_rel);
			g_pendingJob.Reset();
		}

		[[nodiscard]] SimNode* Leader()
		{
			for (auto& node : g_nodes) {
				if (node.leader && node.mass > 0.0f) {
					return &node;
				}
			}
			return g_nodes.empty() ? nullptr : &g_nodes.front();
		}

		[[nodiscard]] float EffectArea(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 420.0f;
			}
			const float area = a_spell->listOfEffects.front()->data.area;
			return area > 0.0f ? area : 420.0f;
		}

		[[nodiscard]] RE::NiPoint3 Origin(RE::Actor* a_caster)
		{
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				return hit;
			}
			if (auto* combat = Targeting::CombatTarget(a_caster)) {
				auto pos = combat->GetPosition();
				pos.z += 20.0f;
				return pos;
			}
			auto pos = a_caster->GetPosition();
			pos.z += 40.0f;
			return pos;
		}

		Cmd MakeBleed(const SimNode& a_node, float a_scale)
		{
			Cmd c;
			c.kind = CmdKind::Bleed;
			c.nodeId = a_node.id;
			c.pos = a_node.pos;
			c.scale = a_scale;
			c.mass = a_node.mass;
			c.material = a_node.material;
			return c;
		}

		Cmd MakeMorph(const SimNode& a_node, float a_strength)
		{
			Cmd c;
			c.kind = CmdKind::Morph;
			c.nodeId = a_node.id;
			c.pos = a_node.pos;
			c.radius = a_node.radius;
			c.scale = a_strength;
			c.material = a_node.material;
			return c;
		}

		Cmd MakeBurst(const SimNode& a_node)
		{
			Cmd c;
			c.kind = CmdKind::Burst;
			c.nodeId = a_node.id;
			c.pos = a_node.pos;
			c.mass = a_node.mass;
			c.potential = a_node.potential;
			c.arcane = a_node.arcane;
			c.material = a_node.material;
			c.leader = a_node.leader;
			return c;
		}

		Cmd MakeCord(const SimNode& a_from, const SimNode& a_to)
		{
			Cmd c;
			c.kind = CmdKind::Cord;
			c.nodeId = a_from.id;
			c.otherId = a_to.id;
			c.pos = a_from.pos;
			c.posB = a_to.pos;
			c.material = a_from.material;
			c.scale = 0.35f;
			return c;
		}

		void Conjoin(SimNode& a_node, const SimNode& a_anchor, float a_dt, float a_rest)
		{
			auto        delta = a_anchor.pos - a_node.pos;
			const float dist = delta.Unitize();
			if (dist <= 1.0f) {
				return;
			}
			a_node.vel = a_node.vel + (delta * ((dist - a_rest) * 9.5f * a_dt));
		}

		void FractureSwarm(
			SimNode&              a_leader,
			std::vector<SimNode>& a_nodes,
			std::vector<Cmd>&     a_cmds,
			std::uint32_t&        a_nextId)
		{
			if (!a_leader.leader || a_nodes.size() >= kMaxNodes || a_leader.mass < 1.15f) {
				return;
			}
			auto gust = MakeMorph(a_leader, 0.f);
			gust.kind = CmdKind::Fragment;
			a_cmds.push_back(gust);
			const float share = a_leader.mass * 0.36f;
			a_leader.mass -= share;
			a_leader.radius = RadiusOf(a_leader);
			SimNode n = a_leader;
			n.id = a_nextId++;
			n.leader = false;
			n.gen = static_cast<std::uint8_t>(std::min<std::uint8_t>(kMaxGen, a_leader.gen + 1));
			n.mass = share;
			n.radius = RadiusOf(n);
			n.pos.x += 50.0f;
			n.pos.y += 28.0f;
			n.hitCool = 0.15f;
			a_nodes.push_back(n);
			a_cmds.push_back(MakeBleed(a_leader, 0.70f));
			a_cmds.push_back(MakeCord(n, a_leader));
			a_cmds.push_back(MakeMorph(n, 0.40f));
		}

		void BlinkNode(SimNode& a_node, const RE::NiPoint3& a_seek, std::vector<Cmd>& a_cmds)
		{
			auto dir = a_seek - a_node.pos;
			if (dir.Unitize() <= 0.0f) {
				return;
			}
			a_node.pos = a_node.pos + (dir * 92.0f);
			a_node.vel = dir * 80.0f;
			a_cmds.push_back(MakeBleed(a_node, 0.55f));
			a_cmds.push_back(MakeMorph(a_node, 0.35f));
		}

		void SplitFrom(SimNode& a_leader, std::vector<SimNode>& a_nodes, std::vector<Cmd>& a_cmds, std::uint32_t& a_nextId)
		{
			if (!a_leader.leader || a_leader.gen >= kMaxGen || a_leader.mass < 1.35f) {
				return;
			}
			if (a_nodes.size() >= kMaxNodes) {
				return;
			}
			const int extra = std::min(std::clamp(static_cast<int>(a_leader.mat.splitMin), 1, 3),
				static_cast<int>(kMaxNodes - a_nodes.size()));
			auto gust = MakeMorph(a_leader, 0.f);
			gust.kind = CmdKind::Fragment;
			a_cmds.push_back(gust);
			const float share = MaterialConservation::EqualShare(a_leader.mass, static_cast<unsigned>(extra));
			a_leader.mass = share;
			a_leader.radius = RadiusOf(a_leader);
			for (int i = 0; i < extra && a_nodes.size() < kMaxNodes; ++i) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(extra);
				SimNode n = a_leader;
				n.id = a_nextId++;
				n.leader = false;
				n.gen = static_cast<std::uint8_t>(a_leader.gen + 1);
				n.mass = share;
				n.radius = RadiusOf(n);
				n.pos.x += std::cos(ang) * 55.0f;
				n.pos.y += std::sin(ang) * 55.0f;
				n.durability = a_leader.durability * 0.45f;
				n.maxDurability = a_leader.maxDurability * 0.45f;
				n.potential = a_leader.potential * 0.35f;
				n.arcane = a_leader.arcane * 0.25f;
				a_nodes.push_back(n);
			}
			a_cmds.push_back(MakeBleed(a_leader, 0.55f));
		}

		void HurtLeader(SimNode& a_leader, float a_damage, std::vector<SimNode>& a_nodes, std::vector<Cmd>& a_cmds, std::uint32_t& a_nextId)
		{
			if (a_damage > 0.0f) {
				Cmd bill;
				bill.kind = CmdKind::Bill;
				bill.damage = a_damage * kCasterShare;
				a_cmds.push_back(bill);
				Cmd stress;
				stress.kind = CmdKind::Stress;
				stress.nodeId = a_leader.id;
				stress.damage = a_damage * 0.35f;
				a_cmds.push_back(stress);
			}
			a_leader.mass = std::max(0.0f, a_leader.mass - a_damage * 0.012f);
			a_leader.radius = RadiusOf(a_leader);
			if (a_leader.mass <= 0.20f) {
				a_cmds.push_back(MakeBurst(a_leader));
				a_leader.mass = 0.0f;
				return;
			}
			a_cmds.push_back(MakeBleed(a_leader, 0.40f));
			SplitFrom(a_leader, a_nodes, a_cmds, a_nextId);
		}

		void HurtSwarm(
			Snapshot&             a_snap,
			SimNode&              a_hit,
			std::vector<SimNode>& a_nodes,
			std::vector<Cmd>&     a_cmds,
			float&                a_billed,
			float                 a_damage)
		{
			if (a_snap.invuln || a_damage <= 0.0f) {
				return;
			}
			const float hit = std::max(8.0f, a_damage);
			a_billed = std::min(kBillCap, a_billed + hit * a_snap.share);
			a_snap.pool = std::max(0.0f, a_snap.pool - hit);
			const float drip = hit * 0.004f;
			for (auto& node : a_nodes) {
				if (node.mass > 0.0f) {
					node.mass = std::max(0.20f, node.mass - drip);
					node.radius = RadiusOf(node);
					node.durability = a_snap.pool;
				}
			}
			a_cmds.push_back(MakeBleed(a_hit, 0.40f));
			if (hit * kBleedEssence > 0.0f) {
				Cmd drain;
				drain.kind = CmdKind::Drain;
				drain.damage = hit * kBleedEssence;
				a_cmds.push_back(drain);
			}
			if (a_snap.pool > 0.0f) {
				return;
			}
			for (auto& node : a_nodes) {
				if (node.mass > 0.0f) {
					a_cmds.push_back(MakeBurst(node));
					node.mass = 0.0f;
				}
			}
		}

		[[nodiscard]] TickResult Simulate(Snapshot a_snap, std::uint32_t a_nextId)
		{
			TickResult out;
			out.serial = a_snap.serial;
			out.pool = a_snap.pool;
			out.instability = a_snap.instability;
			out.mutateCool = a_snap.mutateCool;
			out.mutateTier = a_snap.mutateTier;
			auto& nodes = a_snap.nodes;
			nodes.reserve(kMaxNodes); // split helpers retain references while pushing
			auto& cmds = out.cmds;
			std::uint32_t nextId = a_nextId;
			float billed = 0.0f;

			if (a_snap.starve) {
				for (auto& node : nodes) {
					if (node.mass > 0.0f) {
						cmds.push_back(MakeBurst(node));
					}
				}
				out.pool = 0.0f;
				return out;
			}

			if (!a_snap.invuln) {
				for (const auto id : a_snap.broken) {
					if (a_snap.swarm) {
						for (auto& node : nodes) {
							if (node.mass > 0.0f) {
								cmds.push_back(MakeBurst(node));
								node.mass = 0.0f;
							}
						}
						out.pool = 0.0f;
						out.nodes = std::move(nodes);
						return out;
					}
					for (auto& node : nodes) {
						if (node.id == id && node.mass > 0.0f) {
							cmds.push_back(MakeBurst(node));
							node.mass = 0.0f;
						}
					}
				}

				for (const auto& hit : a_snap.hits) {
					for (auto& node : nodes) {
						if (node.mass <= 0.0f) {
							continue;
						}
						if (node.pos.GetDistance(hit.pos) > node.radius + 50.0f) {
							continue;
						}
						if (a_snap.swarm) {
							HurtSwarm(a_snap, node, nodes, cmds, billed, hit.damage);
						} else if (node.leader) {
							HurtLeader(node, std::max(8.0f, hit.damage), nodes, cmds, nextId);
						} else {
							node.mass = std::max(0.0f, node.mass - hit.damage * 0.018f);
							cmds.push_back(MakeBleed(node, 0.30f));
						}
						break;
					}
				}
			}

			if (!a_snap.swarm) {
			for (std::size_t i = 0; i < nodes.size(); ++i) {
				if (nodes[i].mass <= 0.0f) {
					continue;
				}
				for (std::size_t j = i + 1; j < nodes.size(); ++j) {
					if (nodes[j].mass <= 0.0f || nodes[i].material != nodes[j].material) {
						continue;
					}
					if (nodes[i].pos.GetDistance(nodes[j].pos) > kMergeRange) {
						continue;
					}
					const bool keepI = nodes[i].leader || (!nodes[j].leader && nodes[i].mass >= nodes[j].mass);
					auto& keep = keepI ? nodes[i] : nodes[j];
					auto& eat = keepI ? nodes[j] : nodes[i];
					const float total = keep.mass + eat.mass;
					const float volume = MaterialConservation::Volume(keep.mass, EffectiveDensity(keep.mat, keep.temperatureC)) +
						MaterialConservation::Volume(eat.mass, EffectiveDensity(eat.mat, eat.temperatureC));
					keep.vel = MaterialConservation::Weighted(keep.vel, keep.mass, eat.vel, eat.mass);
					keep.pos = MaterialConservation::Weighted(keep.pos, keep.mass, eat.pos, eat.mass);
					keep.temperatureC = MaterialConservation::Weighted(keep.temperatureC, keep.mass, eat.temperatureC, eat.mass);
					keep.mat.density = MaterialConservation::DensityOf(total, volume);
					keep.mat.moltenDensity = 0.f;
					keep.mass = total;
					keep.potential += eat.potential;
					keep.arcane += eat.arcane * 0.5f;
					keep.durability = std::min(keep.maxDurability, keep.durability + eat.durability * 0.4f);
					keep.radius = RadiusOf(keep);
					cmds.push_back(MakeMorph(keep, 0.45f));
					Cmd merge;
					merge.kind = CmdKind::Merge;
					merge.pos = keep.pos;
					merge.radius = keep.radius;
					merge.nodeId = keep.id;
					merge.otherId = eat.id;
					cmds.push_back(merge);
					eat.mass = 0.0f;
					if (!keepI) break;
				}
			}
			}

			SimNode* leader = nullptr;
			for (auto& node : nodes) {
				if (node.mass > 0.0f && node.leader) {
					leader = &node;
					break;
				}
			}
			if (!leader) {
				for (auto& node : nodes) {
					if (node.mass > 0.0f) {
						node.leader = true;
						leader = &node;
						break;
					}
				}
			}

			for (auto& node : nodes) {
				if (node.mass <= 0.0f) {
					continue;
				}
				node.hitCool = std::max(0.0f, node.hitCool - a_snap.dt);
				node.pulse += a_snap.dt;
				node.radius = RadiusOf(node);

				RE::NiPoint3 goal = a_snap.seek;
				if (!node.leader && leader) {
					auto flank = a_snap.seek - leader->pos;
					RE::NiPoint3 side{ -flank.y, flank.x, 0.0f };
					if (side.Unitize() <= 0.0f) {
						side = { 1.0f, 0.0f, 0.0f };
					}
					const float sign = (node.id % 2u) == 0u ? 1.0f : -1.0f;
					goal = (leader->pos * 0.55f) + (a_snap.seek * 0.45f) + (side * (48.0f * sign));
					if (a_snap.swarm) {
						const float rest =
							(kCordRest + node.radius * 0.25f) *
							(a_snap.instability >= kTightenAt ? 0.58f : 1.0f);
						Conjoin(node, *leader, a_snap.dt, rest);
					}
				}
				auto dir = goal - node.pos;
				dir.z *= 0.35f;
				if (dir.Unitize() > 0.0f) {
					node.vel = node.vel + (dir * (node.mat.seek * a_snap.dt));
				}
				node.vel = node.vel * std::exp(-1.6f * node.mat.visc * a_snap.dt);
				node.vel.z -= 40.0f * EffectiveDensity(node.mat, node.temperatureC) * a_snap.dt;
				node.pos = node.pos + (node.vel * a_snap.dt);

				if (node.pulse >= 0.22f) {
					node.pulse = 0.0f;
					cmds.push_back(MakeBleed(node, node.leader ? 0.28f : 0.18f));
					cmds.push_back(MakeMorph(node, 0.25f));
					if (a_snap.swarm && leader && !node.leader) {
						cmds.push_back(MakeCord(node, *leader));
						for (auto& other : nodes) {
							if (other.mass <= 0.0f || other.leader || other.id == node.id) {
								continue;
							}
							cmds.push_back(MakeCord(node, other));
							break;
						}
					}
				}

				if (node.hitCool <= 0.0f) {
					for (const auto& vic : a_snap.victims) {
						if (vic.id != node.id || !vic.actor) {
							continue;
						}
						node.hitCool = a_snap.swarm ? 0.22f : 0.28f;
						const float massHit = a_snap.swarm && !node.leader ? node.mass * 0.70f : node.mass;
						Cmd strike;
						strike.kind = CmdKind::Strike;
						strike.nodeId = node.id;
						strike.victim = vic.actor;
						strike.pos = node.pos;
						strike.damage = std::min(18.0f + massHit * 22.0f, 160.0f);
						strike.radius = node.radius;
						strike.material = node.material;
						strike.hostile = vic.hostile;
						cmds.push_back(strike);
						cmds.push_back(MakeMorph(node, 0.30f));
						break;
					}
				}

				if (!a_snap.swarm && node.mass <= 0.15f) {
					cmds.push_back(MakeBurst(node));
					node.mass = 0.0f;
				}
			}

			if (a_snap.swarm) {
				for (std::size_t i = 0; i < nodes.size(); ++i) {
					if (nodes[i].mass <= 0.0f) {
						continue;
					}
					for (std::size_t j = i + 1; j < nodes.size(); ++j) {
						if (nodes[j].mass <= 0.0f || nodes[i].leader || nodes[j].leader) {
							continue;
						}
						if (nodes[i].pos.GetDistance(nodes[j].pos) < kCordRest * 1.35f) {
							const float rest =
								(kCordRest + nodes[i].radius * 0.20f) *
								(a_snap.instability >= kTightenAt ? 0.58f : 1.0f);
							Conjoin(nodes[j], nodes[i], a_snap.dt * 0.45f, rest);
							Conjoin(nodes[i], nodes[j], a_snap.dt * 0.45f, rest);
						}
					}
				}
			}

			if (a_snap.swarm) {
				std::uint32_t live = 0;
				for (const auto& node : nodes) {
					if (node.mass > 0.0f) {
						++live;
					}
				}
				a_snap.instability = std::clamp(
					a_snap.instability +
						kInstabPerBody * static_cast<float>(std::max(1u, live) - 1) * a_snap.dt,
					0.25f,
					1.45f);
				a_snap.mutateCool = std::max(0.0f, a_snap.mutateCool - a_snap.dt);
				SimNode* lead = nullptr;
				for (auto& node : nodes) {
					if (node.leader && node.mass > 0.0f) {
						lead = &node;
						break;
					}
				}
				if (lead && a_snap.mutateCool <= 0.0f) {
					if (a_snap.instability >= kFractureAt && a_snap.mutateTier < 1) {
						FractureSwarm(*lead, nodes, cmds, nextId);
						a_snap.mutateTier = 1;
						a_snap.mutateCool = kMutateCool;
					} else if (a_snap.instability >= kBlinkAt && a_snap.mutateTier < 2) {
						for (auto& node : nodes) {
							if (!node.leader && node.mass > 0.0f) {
								BlinkNode(node, a_snap.seek, cmds);
								break;
							}
						}
						a_snap.mutateTier = 2;
						a_snap.mutateCool = kMutateCool;
					}
				}
			}

			if (billed > 0.0f) {
				Cmd bill;
				bill.kind = CmdKind::Bill;
				bill.damage = billed;
				cmds.push_back(bill);
			}

			std::erase_if(nodes, [](const SimNode& a_n) { return a_n.mass <= 0.0f; });
			bool hasLeader = false;
			for (auto& node : nodes) {
				if (node.leader) {
					hasLeader = true;
					break;
				}
			}
			if (!hasLeader && !nodes.empty()) {
				nodes.front().leader = true;
			}
			out.pool = a_snap.pool;
			out.instability = a_snap.instability;
			out.mutateCool = a_snap.mutateCool;
			out.mutateTier = a_snap.mutateTier;
			out.nodes = std::move(nodes);
			return out;
		}

		void BleedFx(const Cmd& a_cmd)
		{
			MaterialFx::EmitDebris(a_cmd.pos, a_cmd.material, a_cmd.scale);
			SurfaceFlow::Seed(nullptr, a_cmd.pos, a_cmd.material, std::max(0.25f, a_cmd.mass * a_cmd.scale));
			(void)FLP::Emit::SplashAt(
				a_cmd.pos.x,
				a_cmd.pos.y,
				a_cmd.pos.z,
				a_cmd.material,
				static_cast<std::uint32_t>(std::clamp(10.0f * a_cmd.scale, 6.0f, 48.0f)),
				std::max(0.35f, FLP::Catalog::Speed(a_cmd.material) * 0.45f));
		}

		void CordFx(const Cmd& a_cmd)
		{
			auto        delta = a_cmd.posB - a_cmd.pos;
			const float len = delta.Unitize();
			if (len < 12.0f) {
				return;
			}
			const int   steps = std::clamp(static_cast<int>(len / 38.0f), 2, 8);
			const float speed = std::max(0.30f, FLP::Catalog::Speed(a_cmd.material) * 0.40f);
			for (int i = 0; i <= steps; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(steps);
				const auto  p = a_cmd.pos + (a_cmd.posB - a_cmd.pos) * t;
				(void)FLP::Emit::EmitAt(
					p.x,
					p.y,
					p.z,
					delta.x,
					delta.y,
					delta.z,
					a_cmd.material,
					4,
					speed);
			}
			SurfaceFlow::Seed(nullptr, a_cmd.pos, a_cmd.material, 0.12f);
			(void)FLP::Morph::ReactIncoming(
				a_cmd.pos.x, a_cmd.pos.y, a_cmd.pos.z, 28.0f, a_cmd.material, 0.12f);
		}

		void ApplyPayloads(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			CastListed(a_caster, a_victim, g_bind.payloads);
			CastNextInnate(a_caster, a_victim);
		}

		void BurstNode(const Cmd& a_cmd, RE::Actor* a_caster)
		{
			Construct::Charge charge{};
			if (auto it = g_charges.find(a_cmd.nodeId); it != g_charges.end()) {
				charge = it->second;
				g_charges.erase(it);
			} else {
				charge.material = a_cmd.material;
				charge.potential = a_cmd.potential;
				charge.arcane = a_cmd.arcane;
			}
			MaterialFx::AfterBreak(
				a_caster,
				a_cmd.pos,
				a_cmd.material,
				140.0f * std::max(0.20f, a_cmd.mass),
				g_bind.instability);
			MaterialFx::HitWorld(a_cmd.pos, a_cmd.material, 70.0f, 120.0f * std::max(0.20f, a_cmd.mass));
			SurfaceFlow::Seed(a_caster, a_cmd.pos, a_cmd.material, std::max(0.20f, a_cmd.mass));
			Construct::Burst(a_caster, a_cmd.pos, charge, true);
		}

		void ApplyResult(TickResult&& a_result)
		{
			if (a_result.serial != g_serial.load(std::memory_order_acquire)) {
				return;
			}

			auto* caster = g_bind.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bind.caster) : nullptr;

			for (const auto& cmd : a_result.cmds) {
				switch (cmd.kind) {
				case CmdKind::Bleed:
					BleedFx(cmd);
					break;
				case CmdKind::Cord:
					CordFx(cmd);
					break;
				case CmdKind::Morph:
					(void)FLP::Morph::ReactIncoming(
						cmd.pos.x, cmd.pos.y, cmd.pos.z, cmd.radius, cmd.material, cmd.scale);
					break;
				case CmdKind::Bill:
					if (caster && cmd.damage > 0.0f) {
						Kinetics::ApplyDamage(caster, cmd.damage);
					}
					break;
				case CmdKind::Drain:
					if (caster && cmd.damage > 0.0f) {
						Essence::Drain(caster, cmd.damage);
					}
					break;
				case CmdKind::Strike:
					{
						auto* victim = cmd.victim ? RE::TESForm::LookupByID<RE::Actor>(cmd.victim) : nullptr;
						if (!victim || victim->IsDead() || victim->IsPlayerRef() || !cmd.hostile) {
							break;
						}
						if (caster && victim == caster) {
							break;
						}
						MaterialFx::Wound(victim, cmd.damage, cmd.material);
						MaterialFx::Soak(victim, cmd.material, cmd.damage, MaterialFx::WantsDetach(cmd.material));
						if (caster) {
							ApplyPayloads(caster, victim);
							(void)Motion::Shove(caster, victim, std::clamp(cmd.damage * 0.04f, 1.0f, 10.0f));
							Kinetics::Track(victim, caster);
							if (SchoolEq(g_bind.school, "Voltaics") || SchoolEq(g_bind.school, "Pyrolysis")) {
								MaterialFx::ArcChain(caster, cmd.pos, cmd.material, cmd.damage);
							}
						}
						Triggers::ReportImpact();
						Triggers::RememberHit(cmd.pos);
					}
					break;
				case CmdKind::Burst:
					BurstNode(cmd, caster);
					break;
				case CmdKind::Stress:
					if (auto it = g_charges.find(cmd.nodeId); it != g_charges.end()) {
						if (Construct::Stress(it->second, cmd.damage)) {
							g_broken.push_back(cmd.nodeId);
						}
					}
					break;
				case CmdKind::Fragment:
					Air::Gust(cmd.pos, cmd.radius, false);
					break;
				case CmdKind::Merge:
					Air::Gust(cmd.pos, cmd.radius, true);
					if (auto eat = g_charges.find(cmd.otherId); eat != g_charges.end()) {
						if (auto keep = g_charges.find(cmd.nodeId); keep != g_charges.end()) {
							keep->second.potential += eat->second.potential;
							keep->second.arcane += eat->second.arcane * 0.5f;
						}
						g_charges.erase(eat);
					}
					break;
				}
			}

			g_nodes = std::move(a_result.nodes);
			if (g_bind.swarm) {
				g_bind.pool = a_result.pool;
				g_bind.instability = a_result.instability;
				g_bind.mutateCool = a_result.mutateCool;
				g_bind.mutateTier = a_result.mutateTier;
			}
			for (auto& node : g_nodes) {
				if (g_bind.swarm) {
					node.durability = g_bind.pool;
					node.maxDurability = g_bind.poolMax;
				}
				if (auto it = g_charges.find(node.id); it != g_charges.end()) {
					it->second.durability = node.durability;
					it->second.maxDurability = node.maxDurability;
					it->second.potential = node.potential;
					it->second.arcane = node.arcane;
					it->second.material = node.material;
				} else {
					auto charge = Construct::Forge(12.0f * node.mass);
					charge.material = node.material;
					charge.durability = node.durability;
					charge.maxDurability = node.maxDurability;
					charge.potential = node.potential;
					charge.arcane = node.arcane;
					g_charges.emplace(node.id, charge);
				}
			}
			for (auto it = g_charges.begin(); it != g_charges.end();) {
				bool live = false;
				for (const auto& node : g_nodes) {
					if (node.id == it->first) {
						live = true;
						break;
					}
				}
				if (live) {
					++it;
				} else {
					it = g_charges.erase(it);
				}
			}
		}

		void ConsumeCorpse(RE::Actor* a_caster, RE::Actor* a_corpse, std::uint32_t a_mat, float a_mass)
		{
			if (!a_corpse) {
				return;
			}
			HarvestDonor(a_corpse);
			(void)VmBridge::DropAllItems(a_corpse);
			const auto pos = a_corpse->GetPosition();
			MaterialFx::Soak(a_corpse, a_mat, 90.0f * a_mass, true);
			MaterialFx::EmitDebris(pos, a_mat, 1.15f);
			SurfaceFlow::Seed(a_caster, pos, a_mat, a_mass);
			MaterialFx::AfterBreak(a_caster, pos, a_mat, 48.0f * a_mass, 0.30f);
			g_eaten.insert(a_corpse->GetFormID());
			(void)VmBridge::DeleteConstruct(a_corpse);
		}

		void OverlayNodeMat(SimNode& a_node, const FieldDelivery::Impact* impact)
		{
			Blend fold;
			fold.primary = a_node.material;
			fold.cache = a_node.mat;
			fold.mass = a_node.mass;
			FoldBranch(fold, impact);
			a_node.mat = fold.cache;
		}

		void BindCharge(SimNode& a_node, float a_forgeMul, const FieldDelivery::Impact* impact)
		{
			const float mass = a_forgeMul * a_node.mass;
			auto charge = impact ? FieldDelivery::Charge(impact->traits.impactCost, mass, a_node.material) : Construct::Forge(mass);
			charge.material = a_node.material;
			a_node.durability = charge.durability;
			a_node.maxDurability = charge.maxDurability;
			a_node.potential = charge.potential;
			a_node.arcane = charge.arcane;
			g_charges[a_node.id] = charge;
		}

		void RecalcPool()
		{
			float sum = 0.0f;
			float sumMax = 0.0f;
			for (const auto& node : g_nodes) {
				if (auto it = g_charges.find(node.id); it != g_charges.end()) {
					sum += it->second.durability;
					sumMax += it->second.maxDurability;
				}
			}
			g_bind.pool = sum;
			g_bind.poolMax = std::max(1.0f, sumMax);
			for (auto& node : g_nodes) {
				node.durability = g_bind.pool;
				node.maxDurability = g_bind.poolMax;
				if (auto it = g_charges.find(node.id); it != g_charges.end()) {
					it->second.durability = g_bind.pool;
					it->second.maxDurability = g_bind.poolMax;
				}
			}
		}

		[[nodiscard]] SimNode MakeBody(const Seed& a_seed, bool a_leader, std::uint32_t a_index, std::uint32_t a_count, const FieldDelivery::Impact* impact = nullptr)
		{
			SimNode n;
			n.id = g_nextId++;
			n.pos = a_seed.pos;
			n.pos.z += impact ? FromLegacyUnits(24.f) : 24.f;
			if (a_count > 1) {
				const float ang = (6.2831853f * static_cast<float>(a_index)) / static_cast<float>(a_count);
				const float spread = impact ? FromLegacyUnits(52.f) : 52.f;
				n.pos.x += std::cos(ang) * spread;
				n.pos.y += std::sin(ang) * spread;
			}
			n.mass = a_seed.mass;
			n.material = a_seed.material;
			n.mat = CacheMat(a_seed.material);
			n.temperatureC = n.mat.initialC;
			OverlayNodeMat(n, impact);
			n.leader = a_leader;
			n.gen = 0;
			n.radius = RadiusOf(n);
			return n;
		}

		void PushBody(SimNode a_node, float a_forgeMul, const FieldDelivery::Impact* impact = nullptr)
		{
			BindCharge(a_node, a_forgeMul, impact);
			BleedFx(MakeBleed(a_node, a_node.leader ? 0.85f : 0.55f));
			MaterialFx::HitWorld(a_node.pos, a_node.material, 70.0f, 48.0f);
			g_nodes.push_back(std::move(a_node));
		}

		void FormationPulse()
		{
			auto* caster = g_bind.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bind.caster) : nullptr;
			for (const auto& node : g_nodes) {
				MaterialFx::HitWorld(node.pos, node.material, 110.0f, 96.0f);
				if (!caster) {
					continue;
				}
				const auto caught = Targeting::ActorsNearPoint(caster, node.pos, 140.0f, caster);
				for (auto* victim : caught) {
					if (!victim || victim->IsPlayerRef() || victim->IsDead()) {
						continue;
					}
					if (!victim->IsHostileToActor(caster)) {
						continue;
					}
					(void)Motion::Shove(caster, victim, 7.5f);
				}
			}
		}

		void TaxSwarmForge(std::uint32_t a_bodies)
		{
			auto* caster = g_bind.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bind.caster) : nullptr;
			if (!caster) {
				return;
			}
			(void)Essence::Spend(
				caster,
				6.0f + 2.4f * static_cast<float>(std::max(3u, a_bodies)));
		}

		void ActivateSwarm()
		{
			g_bind.swarm = true;
			g_bind.formInvuln = kFormInvuln;
			g_bind.mutateCool = 0.0f;
			g_bind.mutateTier = 0;
			g_bind.instability = std::clamp(g_bind.instability + 0.18f, 0.25f, 1.45f);
			RecalcPool();
			FormationPulse();
			TaxSwarmForge(static_cast<std::uint32_t>(g_nodes.size()));
		}

		void SpawnSwarm(const std::vector<Seed>& a_seeds, float a_forgeMul)
		{
			std::vector<Seed> parts = a_seeds;
			if (parts.empty()) {
				return;
			}
			const auto want = std::clamp(
				std::max(3u, static_cast<std::uint32_t>(a_seeds.size())),
				3u,
				static_cast<std::uint32_t>(kMaxNodes));
			while (parts.size() < want) {
				auto donor = std::max_element(parts.begin(), parts.end(), [](const Seed& a, const Seed& b) { return a.mass < b.mass; });
				Seed extra = *donor;
				extra.mass *= 0.5f;
				donor->mass -= extra.mass;
				parts.push_back(extra);
			}
			if (parts.size() > want) {
				parts.resize(want);
			}
			std::size_t lead = 0;
			for (std::size_t i = 1; i < parts.size(); ++i) {
				if (parts[i].mass > parts[lead].mass) {
					lead = i;
				}
			}
			if (lead != 0) {
				std::swap(parts[0], parts[lead]);
			}
			g_nodes.clear();
			g_charges.clear();
			for (std::uint32_t i = 0; i < parts.size(); ++i) {
				PushBody(MakeBody(parts[i], i == 0, i, static_cast<std::uint32_t>(parts.size())), a_forgeMul);
			}
			ActivateSwarm();
		}

		void AppendSwarm(const std::vector<Seed>& a_seeds, float a_forgeMul, const FieldDelivery::Impact* impact)
		{
			for (const auto& seed : a_seeds) {
				if (g_nodes.size() >= kMaxNodes) {
					// A full swarm still consumes the donor into its leader, rather than
					// deleting the corpse and silently dropping its material.
					if (auto* leader = Leader()) {
						const auto cache = CacheMat(seed.material);
						const float oldMass = leader->mass;
						const float total = oldMass + seed.mass;
						const float volume = MaterialConservation::Volume(oldMass, EffectiveDensity(leader->mat, leader->temperatureC)) +
							MaterialConservation::Volume(seed.mass, EffectiveDensity(cache, cache.initialC));
						leader->temperatureC = MaterialConservation::Weighted(leader->temperatureC, oldMass, cache.initialC, seed.mass);
						leader->vel = leader->vel * (oldMass / total);
						leader->mat.density = MaterialConservation::DensityOf(total, volume);
						leader->mat.moltenDensity = 0.f;
						leader->mass = total;
						leader->radius = RadiusOf(*leader);
						if (auto it = g_charges.find(leader->id); it != g_charges.end()) {
							const float mass = a_forgeMul * seed.mass;
							auto extra = impact ? FieldDelivery::Charge(impact->traits.impactCost, mass, seed.material) : Construct::Forge(mass);
							it->second.potential += extra.potential;
							it->second.arcane += extra.arcane;
							it->second.durability += extra.durability;
							it->second.maxDurability += extra.maxDurability;
							leader->potential = it->second.potential;
							leader->arcane = it->second.arcane;
						}
					}
					continue;
				}
				PushBody(
					MakeBody(seed, false, static_cast<std::uint32_t>(g_nodes.size()), 4, impact),
					a_forgeMul, impact);
			}
			g_bind.formInvuln = kFormInvuln;
			RecalcPool();
		}

		void FragmentIntoSwarm(float a_forgeMul)
		{
			auto* leader = Leader();
			if (!leader) {
				ActivateSwarm();
				return;
			}
			if (g_nodes.size() >= 3) {
				ActivateSwarm();
				return;
			}
			const auto original = *leader;
			Seed slice{ original.pos, MaterialConservation::EqualShare(original.mass, 2), original.material };
			leader->mass = slice.mass;
			leader->radius = RadiusOf(*leader);
			const auto count = static_cast<std::uint32_t>(g_nodes.size() + 2);
			for (unsigned i = 1; i <= 2; ++i) {
				auto fragment = MakeBody(slice, false, i, count);
				fragment.mat = original.mat;
				fragment.temperatureC = original.temperatureC;
				fragment.vel = original.vel;
				fragment.radius = RadiusOf(fragment);
				PushBody(fragment, a_forgeMul);
			}
			Air::Gust(original.pos, original.radius, false);
			ActivateSwarm();
		}

		class HitSink final : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESHitEvent& a_event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				if (g_nodes.empty()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* target = a_event.target.get();
				if (!target) {
					return RE::BSEventNotifyControl::kContinue;
				}
				float damage = 16.0f;
				if (a_event.usesHitData) {
					damage = std::max(a_event.hitData.healthDamage, a_event.hitData.totalDamage);
				}
				const std::scoped_lock lock{ g_hitMutex };
				g_hits.push_back({ target->GetPosition(), damage });
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		HitSink g_hitSink{};
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell || !g_enabled) {
			return false;
		}

		const bool mergeIn = !g_nodes.empty();
		if (impact && mergeIn && g_bind.caster != a_caster->GetFormID()) return false;
		if (!impact && !mergeIn) Collapse();

		const auto budget = a_projectiles == 0
			? 0u
			: std::min(static_cast<std::uint32_t>(kMaxNodes), std::max(1u, a_projectiles));
		const auto origin = impact ? impact->point : Origin(a_caster);
		const auto radius = (impact ? FromLegacyUnits(420.f) : EffectArea(a_spell)) * SpellForms::TuningFor(a_spell, 'M').extent;
		std::vector<RE::Actor*> corpses;
		if (budget > 0) {
			corpses = Targeting::CorpsesNearPoint(a_caster, origin, radius);
			std::erase_if(corpses, [](RE::Actor* a_actor) {
				return !a_actor || g_eaten.contains(a_actor->GetFormID());
			});
			if (corpses.size() > budget) {
				corpses.resize(budget);
			}
		}

		// A stray hit must not rebind or move an existing organism.
		if (impact && corpses.empty()) return false;
		if (mergeIn) InvalidateWorker();
		else if (impact) Collapse();

		std::vector<Seed> seeds;
		seeds.reserve(corpses.size());
		for (auto* corpse : corpses) {
			const float mass = std::clamp(Kinetics::MassOf(corpse) * 0.12f, 0.55f, 4.5f);
			const auto  mat = ReagentOf(corpse);
			seeds.push_back({ corpse->GetPosition(), mass, mat });
			ConsumeCorpse(a_caster, corpse, mat, mass);
		}

		if (seeds.empty() && !mergeIn) {
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Amalgam] '{}' found no corpses in r={:.0f}.", a_spell->GetFullName(), radius);
			}
			return false;
		}

		AppendPayloads(a_payloads);
		g_bind.caster = a_caster->GetFormID();
		g_bind.spell = a_spell->GetFormID();
		g_bind.school = impact ? impact->traits.impactSchool : std::string{ Construct::LastSchool() };
		AppendSchoolInnate(g_bind.school);

		Blend blend{};
		if (!seeds.empty()) {
			blend = MixSeeds(seeds);
		} else if (auto* leader = Leader()) {
			blend.pos = leader->pos;
			blend.mass = leader->mass;
			blend.primary = leader->material;
			blend.cache = leader->mat;
			blend.instability = g_bind.instability;
			blend.donors = 0;
		}
		FoldBranch(blend, impact);

		const bool wantSwarm = !impact && DualCast::FusionRequested() && budget > 0;
		const auto forge = [impact](float mass) {
			return impact ? FieldDelivery::Charge(impact->traits.impactCost, mass, impact->material) : Construct::Forge(mass);
		};
		const float lift = impact ? FromLegacyUnits(24.f) : 24.f;
		const float forgeMul = 16.0f * SpellForms::TuningFor(a_spell, 'M').secondary / (1.0f + 0.35f * static_cast<float>(std::max(1u, blend.donors) - 1));

		if (mergeIn) {
			if (wantSwarm && !g_bind.swarm) {
				FragmentIntoSwarm(forgeMul);
			}
			if (g_bind.swarm) {
				if (!seeds.empty()) {
					AppendSwarm(seeds, forgeMul, impact);
					g_bind.donors += blend.donors;
				}
				g_bind.instability = std::clamp(
					(g_bind.instability + blend.instability) * 0.5f,
					0.25f,
					1.45f);
				if (Config::Get().Verbose()) {
					REX::DEBUG(
						"[Amalgam] swarm absorbed {} donor(s) ({} bodies, {} total donors, {} innate(s)).",
						blend.donors,
						g_nodes.size(),
						g_bind.donors,
						g_bind.innates.size());
				}
				return true;
			}
			if (auto* leader = Leader()) {
				if (blend.donors > 0) {
					const float oldMass = leader->mass;
					const float newMass = oldMass + blend.mass;
					leader->mat.visc = std::clamp(
						(leader->mat.visc * oldMass + blend.cache.visc * blend.mass) / newMass,
						0.05f,
						1.0f);
					leader->mat.density = MaterialConservation::DensityOf(newMass,
						MaterialConservation::Volume(oldMass, EffectiveDensity(leader->mat, leader->temperatureC)) +
						MaterialConservation::Volume(blend.mass, blend.cache.density));
					leader->mat.moltenDensity = 0.f;
					leader->temperatureC = MaterialConservation::Weighted(leader->temperatureC, oldMass, blend.cache.initialC, blend.mass);
					// Corpse seeds enter at rest; their incoming momentum is zero.
					leader->vel = leader->vel * (oldMass / newMass);
					leader->mat.seek =
						(leader->mat.seek * oldMass + blend.cache.seek * blend.mass) / newMass;
					leader->mat.splitMin = blend.cache.splitMin;
					if (blend.mass >= oldMass) {
						leader->material = blend.primary;
					}
					leader->mass = newMass;
					leader->radius = RadiusOf(*leader);
					leader->pos = blend.pos;
					leader->pos.z += lift;
					if (auto it = g_charges.find(leader->id); it != g_charges.end()) {
						auto extra = forge(forgeMul * blend.mass);
						it->second.potential += extra.potential;
						it->second.arcane += extra.arcane * 0.5f;
						it->second.maxDurability += extra.maxDurability * 0.5f;
						it->second.durability = std::min(
							it->second.maxDurability,
							it->second.durability + extra.durability * 0.5f);
						it->second.material = leader->material;
						leader->durability = it->second.durability;
						leader->maxDurability = it->second.maxDurability;
						leader->potential = it->second.potential;
						leader->arcane = it->second.arcane;
					}
					g_bind.donors += blend.donors;
					blend.cache = leader->mat;
					blend.primary = leader->material;
				}
				g_bind.instability = std::clamp(
					(g_bind.instability + blend.instability) * 0.5f,
					0.25f,
					1.45f);
				StampBlend(blend);
				BleedFx(MakeBleed(*leader, 0.70f));
				VisualFx::OverlayBurst(blend.pos, blend.primary, 0.70f);
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[Amalgam] absorbed {} donor(s) into one body ({} total, budget {}, {} innate(s)).",
					blend.donors,
					g_bind.donors,
					budget,
					g_bind.innates.size());
			}
			return true;
		}

		g_bind.instability = blend.instability;
		g_bind.donors = blend.donors;
		g_nodes.clear();
		g_charges.clear();
		g_broken.clear();
		g_bind.swarm = false;
		g_bind.pool = 0.0f;
		g_bind.poolMax = 0.0f;
		g_bind.formInvuln = 0.0f;
		g_bind.mutateCool = 0.0f;
		g_bind.mutateTier = 0;
		{
			const std::scoped_lock lock{ g_hitMutex };
			g_hits.clear();
		}

		if (wantSwarm) {
			SpawnSwarm(seeds, forgeMul);
			if (!g_nodes.empty()) {
				VisualFx::OverlayBurst(origin, blend.primary, 0.90f);
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[Amalgam] dual-cast swarm {} body(s) from {} donor(s) pool={:.0f} (budget {}, {} innate(s)).",
					g_nodes.size(),
					blend.donors,
					g_bind.pool,
					budget,
					g_bind.innates.size());
			}
			return !g_nodes.empty();
		}

		SimNode n;
		n.id = g_nextId++;
		n.pos = blend.pos;
		n.pos.z += lift;
		n.mass = blend.mass;
		n.material = blend.primary;
		n.mat = blend.cache;
			n.temperatureC = blend.cache.initialC;
		n.leader = true;
		n.gen = 0;
		n.radius = RadiusOf(n);
		auto charge = forge(forgeMul * n.mass);
		charge.material = n.material;
		n.durability = charge.durability;
		n.maxDurability = charge.maxDurability;
		n.potential = charge.potential;
		n.arcane = charge.arcane;
		g_charges.emplace(n.id, charge);
		g_nodes.push_back(n);
		BleedFx(MakeBleed(n, 0.85f));
		VisualFx::OverlayBurst(n.pos, n.material, 0.90f);

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Amalgam] averaged {} donor(s) into one body mat {} instability={:.2f} (budget {}, {} innate(s)).",
				blend.donors,
				blend.primary,
				blend.instability,
				budget,
				g_bind.innates.size());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_nodes.empty() || a_seconds <= 0.0f || !g_enabled) {
			const std::scoped_lock lock{ g_hitMutex };
			g_hits.clear();
			return;
		}
		for (const auto& body : g_nodes)
			Air::Draft(body.pos, body.radius, body.temperatureC);
		if (g_pendingJob.Busy()) {
			return;
		}

		auto* caster = g_bind.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bind.caster) : nullptr;
		if (!caster) {
			Clear();
			return;
		}

		const float bodies = static_cast<float>(std::max<std::size_t>(1, g_nodes.size()));
		const float taxMul = g_bind.swarm ? (1.0f + 0.40f * (bodies - 1.0f)) : 1.0f;
		g_bind.formInvuln = std::max(0.0f, g_bind.formInvuln - a_seconds);
		const bool starve = !Essence::Spend(caster, kTax * taxMul * a_seconds);

		auto* prey = Targeting::CombatTarget(caster);
		if (!prey) {
			prey = Targeting::NearestHostile(caster, 1800.0f);
		}
		const auto seek = prey ? prey->GetPosition() : (caster->GetPosition() + RE::NiPoint3{ 0.0f, 200.0f, 0.0f });

		g_bind.pulseCool -= a_seconds;
		if (prey && !prey->IsDead() && !prey->IsPlayerRef() && prey->IsHostileToActor(caster) &&
		    g_bind.pulseCool <= 0.0f) {
			g_bind.pulseCool = kInnatePulse;
			CastNextInnate(caster, prey);
		}

		Snapshot snap;
		snap.serial = g_serial.load(std::memory_order_relaxed);
		snap.dt = a_seconds;
		snap.starve = starve;
		snap.swarm = g_bind.swarm;
		snap.invuln = g_bind.formInvuln > 0.0f;
		snap.pool = g_bind.pool;
		snap.share = g_bind.swarm ? kSwarmShare : kCasterShare;
		snap.instability = g_bind.instability;
		snap.mutateCool = g_bind.mutateCool;
		snap.mutateTier = g_bind.mutateTier;
		snap.seek = seek;
		snap.nodes = g_nodes;
		// Sample on the game thread. The worker only receives the velocity delta.
		for (auto& body : snap.nodes) {
			const float response = -std::expm1(-1.6f * std::max(0.f, body.mat.visc) * snap.dt);
			body.vel = body.vel + Air::Flow(body.pos) * (70.f * response);
		}
		{
			const std::scoped_lock lock{ g_hitMutex };
			snap.hits = std::move(g_hits);
			g_hits.clear();
		}
		snap.broken = std::move(g_broken);
		g_broken.clear();
		snap.victims.reserve(g_nodes.size() * 2);
		for (const auto& node : g_nodes) {
			const auto caught = Targeting::ActorsNearPoint(caster, node.pos, node.radius, caster);
			for (auto* victim : caught) {
				if (!victim || victim->IsPlayerRef() || victim == caster || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(caster)) {
					continue;
				}
				snap.victims.push_back({
					node.id,
					victim->GetFormID(),
					true
				});
			}
		}

		const auto nextId = g_nextId;
		const auto serial = snap.serial;
		std::function<TickResult()> work = [snap = std::move(snap), nextId]() {
			return Simulate(snap, nextId);
		};
		std::function<void(TickResult&&)> apply = [nextId, serial](TickResult&& a_result) {
			if (a_result.serial != g_serial.load(std::memory_order_acquire) ||
			    a_result.serial != serial) {
				return;
			}
			if (!a_result.nodes.empty()) {
				std::uint32_t high = nextId;
				for (const auto& node : a_result.nodes) {
					high = std::max(high, node.id + 1);
				}
				g_nextId = std::max(g_nextId, high);
			}
			ApplyResult(std::move(a_result));
		};
		SFCF::Jobs::Submit(std::move(work), std::move(apply), &g_pendingJob);
	}

	void Install()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Amalgam", "bEnabled", true);
		if (g_hitInstalled) {
			return;
		}
		if (auto* source = RE::TESHitEvent::GetEventSource()) {
			source->RegisterSink(&g_hitSink);
			g_hitInstalled = true;
			REX::INFO("[Amalgam] TESHitEvent sink registered.");
		}
	}

	void Clear()
	{
		g_serial.fetch_add(1, std::memory_order_acq_rel);
		g_pendingJob.Reset();
		g_nodes.clear();
		g_charges.clear();
		g_broken.clear();
		{
			const std::scoped_lock lock{ g_hitMutex };
			g_hits.clear();
		}
		g_bind = {};
		g_eaten.clear();
	}

	void Collapse()
	{
		g_serial.fetch_add(1, std::memory_order_acq_rel);
		g_pendingJob.Reset();
		auto* caster = g_bind.caster ? RE::TESForm::LookupByID<RE::Actor>(g_bind.caster) : nullptr;
		for (auto& node : g_nodes) {
			BurstNode(MakeBurst(node), caster);
		}
		g_nodes.clear();
		g_charges.clear();
		g_broken.clear();
		{
			const std::scoped_lock lock{ g_hitMutex };
			g_hits.clear();
		}
		g_bind = {};
	}

	std::size_t Count()
	{
		return g_nodes.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& [id, charge] : g_charges) {
			total += charge.potential + charge.arcane;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& [id, charge] : g_charges) {
			taken += Construct::TakePotential(charge, frac);
		}
		for (auto& node : g_nodes) {
			if (auto it = g_charges.find(node.id); it != g_charges.end()) {
				node.potential = it->second.potential;
				node.arcane = it->second.arcane;
			}
		}
		return taken;
	}
}
