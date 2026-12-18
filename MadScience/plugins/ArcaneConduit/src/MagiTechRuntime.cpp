#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "MagiTechRuntime.h"
#include "SpellForms.h"

#include "Config.h"
#include "Conduit.h"
#include "Util/FormLookup.h"
#include "Construct.h"
#include "Essence.h"
#include "Field.h"
#include "Input.h"
#include "MaterialFx.h"
#include "PlanetContext.h"
#include "Targeting.h"

#include "SpellGrid.h"

#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/F/FormTypes.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectWEAP.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::MagiTechRuntime
{
	namespace fs = std::filesystem;
	using json = nlohmann::json;

	namespace
	{
		struct ReagentDef
		{
			std::string                              material;
			std::string                              payload;
			float                                    tempBias{ 0.0f };
			float                                    energyMul{ 1.0f };
			std::unordered_map<std::string, float>   synergies;
			std::unordered_map<std::string, float>   oppositions;
		};

		struct ReactionDef
		{
			std::string a;
			std::string b;
			std::string product;
			std::string payload;
			float       energyMul{ 1.0f };
		};

		enum class FuseKind : std::uint8_t
		{
			Impact,
			Timer,
			Proximity
		};

		struct ShellMix
		{
			std::vector<std::string>    reagents;
			std::vector<RE::TESFormID>  spells;
			bool                        sphere{ false };
			FuseKind                    fuse{ FuseKind::Impact };
			int                         bouncesLeft{ 0 };
			float                       age{ 0.0f };
			float                       energy{ 40.0f };
			RE::TESFormID               caster{ 0 };
			RE::NiPoint3                lastPos{};
		};

		struct Socket
		{
			std::string     reagent;
			RE::TESFormID   item{ 0 };
			RE::TESFormID   spell{ 0 };
		};

		struct Stone
		{
			std::string   edid;
			RE::TESFormID spell{ 0 };
		};

		struct ModifierDef
		{
			ShotPatchDef shot;
			std::string  reagent;
			float        strength{ 1.0f };
		};

		std::unordered_map<std::string, ModifierDef> g_byEdid;
		std::unordered_map<std::string, ReagentDef>  g_reagents;
		std::unordered_map<std::string, std::string> g_edidToReagent;
		std::vector<ReactionDef>                     g_reactions;
		ShotPatchDef                                 g_loadout;
		std::vector<std::string>                     g_loadoutReagents;
		std::vector<RE::TESFormID>                   g_loadoutSpells;
		std::unordered_map<RE::TESFormID, ShellMix>  g_shells;
		std::vector<ShellMix>                        g_landed;
		std::array<Socket, 3>                        g_sockets{};
		std::array<Stone, 3>                         g_stones{};
		std::size_t                                  g_stoneSlots{ 2 };
		std::size_t                                  g_wandSlots{ 2 };
		std::size_t                                  g_staffSlots{ 3 };
		bool                                         g_consumeSockets{ true };
		bool                                         g_sphere{ false };
		FuseKind                                     g_fuse{ FuseKind::Impact };
		int                                          g_sphereBounces{ 3 };
		float                                        g_bounceEnergy{ 0.30f };
		float                                        g_expireSeconds{ 5.0f };
		float                                        g_timerSeconds{ 2.0f };
		float                                        g_proximityMetres{ 2.0f };
		bool                                         g_loaded{ false };
		std::string                                  g_hud;
		bool                                         g_watchingKey{ false };
		bool                                         g_watchingSphereKey{ false };
		bool                                         g_watchingFuseKey{ false };
		bool                                         g_watchingSlotKeys{ false };
		bool                                         g_heldLauncher{ false };
		bool                                         g_heldCaster{ false };

		constexpr float       kMixMin = 0.15f;
		constexpr float       kMixMax = 2.50f;
		constexpr float       kHotMul = 1.15f;
		constexpr float       kColdMul = 0.70f;
		constexpr std::size_t kMaxLoadoutReagents = 3;
		constexpr int         kMaxChainDepth = 3;
		constexpr std::uint32_t kSlotKeyFirst = 0x02;
		constexpr std::size_t   kSlotKeys = 3;
		constexpr std::size_t   kMaxStones = 3;

		[[nodiscard]] fs::path PluginFolder()
		{
			wchar_t buf[MAX_PATH]{};
			HMODULE self = nullptr;
			if (!GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&PluginFolder),
					&self)) {
				return {};
			}
			if (!GetModuleFileNameW(self, buf, MAX_PATH)) {
				return {};
			}
			return fs::path(buf).parent_path();
		}

		[[nodiscard]] float JsonFloat(const json& a_obj, const char* a_key, float a_def)
		{
			if (!a_obj.contains(a_key) || a_obj[a_key].is_null()) {
				return a_def;
			}
			if (a_obj[a_key].is_number()) {
				return a_obj[a_key].get<float>();
			}
			return a_def;
		}

		[[nodiscard]] std::string JsonString(const json& a_obj, const char* a_key)
		{
			if (!a_obj.contains(a_key) || !a_obj[a_key].is_string()) {
				return {};
			}
			return a_obj[a_key].get<std::string>();
		}

		[[nodiscard]] std::string FoldId(std::string_view a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			for (unsigned char c : a_text) {
				if (std::isspace(c) != 0) {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] const char* FuseLabel(FuseKind a_kind)
		{
			switch (a_kind) {
			case FuseKind::Timer:
				return "timer";
			case FuseKind::Proximity:
				return "proximity";
			case FuseKind::Impact:
			default:
				return "impact";
			}
		}

		[[nodiscard]] bool FormIsFlamelord(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const char* id = a_form->GetFormEditorID();
			return id && id[0] && FoldId(id).find("flamelord") != std::string::npos;
		}

		[[nodiscard]] FuseKind ParseFuse(std::string_view a_raw)
		{
			const auto s = FoldId(a_raw);
			if (s.find("timer") != std::string::npos || s == "fuse" || s == "time") {
				return FuseKind::Timer;
			}
			if (s.find("prox") != std::string::npos) {
				return FuseKind::Proximity;
			}
			return FuseKind::Impact;
		}

		[[nodiscard]] FuseKind NextFuse(FuseKind a_kind)
		{
			switch (a_kind) {
			case FuseKind::Impact:
				return FuseKind::Timer;
			case FuseKind::Timer:
				return FuseKind::Proximity;
			case FuseKind::Proximity:
			default:
				return FuseKind::Impact;
			}
		}

		[[nodiscard]] bool HostileNear(RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_radius)
		{
			if (!a_caster || a_radius <= 0.0f) {
				return false;
			}
			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, a_caster);
			for (auto* actor : nearby) {
				if (!actor || actor == a_caster || actor->IsDead()) {
					continue;
				}
				if (actor->IsPlayerRef()) {
					continue;
				}
				if (actor->IsHostileToActor(a_caster)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] RE::Actor* MixCaster(const ShellMix& a_mix, RE::Actor* a_fallback)
		{
			if (a_mix.caster) {
				if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_mix.caster)) {
					return actor;
				}
			}
			return a_fallback;
		}

		[[nodiscard]] bool FuseDue(const ShellMix& a_mix, RE::Actor* a_caster, bool a_flying)
		{
			switch (a_mix.fuse) {
			case FuseKind::Timer:
				return a_mix.age >= g_timerSeconds;
			case FuseKind::Proximity:
				if (HostileNear(a_caster, a_mix.lastPos, g_proximityMetres)) {
					return true;
				}
				return a_mix.age >= g_expireSeconds;
			case FuseKind::Impact:
			default:
				if (!a_flying) {
					return true;
				}
				return a_mix.sphere && a_mix.age >= g_expireSeconds;
			}
		}

		[[nodiscard]] ShotPatchDef ParseShot(const json& a_shot)
		{
			ShotPatchDef d;
			if (!a_shot.is_object()) {
				return d;
			}
			d.material = JsonString(a_shot, "material");
			d.collisionLayer = JsonString(a_shot, "collisionLayer");
			d.damageAV = JsonString(a_shot, "damageAV");
			d.effect = JsonString(a_shot, "effect");
			d.damage = JsonFloat(a_shot, "damage", d.damage);
			d.speedMult = JsonFloat(a_shot, "speedMult", d.speedMult);
			d.range = JsonFloat(a_shot, "range", d.range);
			d.scale = JsonFloat(a_shot, "scale", d.scale);
			d.pierceMult = JsonFloat(a_shot, "pierceMult", d.pierceMult);
			d.healthMult = JsonFloat(a_shot, "healthMult", d.healthMult);
			d.damageMult = JsonFloat(a_shot, "damageMult", d.damageMult);
			d.lifeScale = JsonFloat(a_shot, "lifeScale", d.lifeScale);
			d.bounceAdd = JsonFloat(a_shot, "bounceAdd", d.bounceAdd);
			d.knockBounce = JsonFloat(a_shot, "knockBounce", d.knockBounce);
			d.homingBlend = JsonFloat(a_shot, "homingBlend", d.homingBlend);
			d.condBounce = JsonFloat(a_shot, "condBounce", d.condBounce);
			d.damageMultLo = JsonFloat(a_shot, "damageMultLo", d.damageMultLo);
			d.damageMultHi = JsonFloat(a_shot, "damageMultHi", d.damageMultHi);
			d.hollowBurstFrac = JsonFloat(a_shot, "hollowBurstFrac", d.hollowBurstFrac);
			if (a_shot.contains("ricochet") && a_shot["ricochet"].is_boolean()) {
				d.ricochet = a_shot["ricochet"].get<bool>();
			}
			return d;
		}

		void ParseReagentMap(const json& a_obj, std::unordered_map<std::string, float>& a_out)
		{
			if (!a_obj.is_object()) {
				return;
			}
			for (auto it = a_obj.begin(); it != a_obj.end(); ++it) {
				if (it.value().is_number()) {
					a_out[it.key()] = it.value().get<float>();
				}
			}
		}

		[[nodiscard]] fs::path ResolveModifiersPath()
		{
			const auto& cfg = Config::Get();
			std::string name = cfg.MagitechModifiers();
			if (name.empty()) {
				name = "MagiTechModifiers.json";
			}
			const fs::path file{ name };
			if (file.is_absolute() && fs::exists(file)) {
				return file;
			}
			const fs::path root = PluginFolder();
			const fs::path nested = root / "MadScience" / file;
			if (fs::exists(nested)) {
				return nested;
			}
			const fs::path beside = root / file;
			if (fs::exists(beside)) {
				return beside;
			}
			return nested;
		}

		void ScaleOrSet(float& a_field, float a_mul)
		{
			if (a_mul == 1.0f) {
				return;
			}
			if (a_field < 0.0f) {
				a_field = a_mul;
			} else {
				a_field *= a_mul;
			}
		}

		void BlendToward(float& a_dst, float a_src, float a_ident, float a_t)
		{
			if (a_src < 0.0f || a_t <= 0.0f) {
				return;
			}
			const float from = a_dst < 0.0f ? a_ident : a_dst;
			a_dst = from + (a_src - from) * a_t;
		}

		// Magi-Tech: many modifiers on one base, each at a strength. Not Merge
		// last-wins, and not a replacement for the Echoes compile.
		void BlendShot(ShotPatchDef& a_dst, const ShotPatchDef& a_src, float a_t)
		{
			if (a_t <= 0.0f || a_src.Empty()) {
				return;
			}
			BlendToward(a_dst.damage, a_src.damage, 0.0f, a_t);
			BlendToward(a_dst.speedMult, a_src.speedMult, 1.0f, a_t);
			BlendToward(a_dst.range, a_src.range, 0.0f, a_t);
			BlendToward(a_dst.scale, a_src.scale, 1.0f, a_t);
			BlendToward(a_dst.pierceMult, a_src.pierceMult, 1.0f, a_t);
			BlendToward(a_dst.healthMult, a_src.healthMult, 1.0f, a_t);
			BlendToward(a_dst.damageMult, a_src.damageMult, 1.0f, a_t);
			BlendToward(a_dst.lifeScale, a_src.lifeScale, 1.0f, a_t);
			BlendToward(a_dst.bounceAdd, a_src.bounceAdd, 0.0f, a_t);
			BlendToward(a_dst.knockBounce, a_src.knockBounce, 0.0f, a_t);
			BlendToward(a_dst.homingBlend, a_src.homingBlend, 0.0f, a_t);
			BlendToward(a_dst.condBounce, a_src.condBounce, 0.0f, a_t);
			BlendToward(a_dst.damageMultLo, a_src.damageMultLo, 1.0f, a_t);
			BlendToward(a_dst.damageMultHi, a_src.damageMultHi, 1.0f, a_t);
			BlendToward(a_dst.hollowBurstFrac, a_src.hollowBurstFrac, 0.0f, a_t);
			if (a_t >= 0.35f) {
				if (!a_src.material.empty()) {
					a_dst.material = a_src.material;
				}
				if (!a_src.collisionLayer.empty()) {
					a_dst.collisionLayer = a_src.collisionLayer;
				}
				if (!a_src.damageAV.empty()) {
					a_dst.damageAV = a_src.damageAV;
				}
				if (!a_src.effect.empty()) {
					a_dst.effect = a_src.effect;
				}
				if (a_src.ricochet) {
					a_dst.ricochet = true;
				}
			}
			if (a_dst.bounceAdd >= 0.5f) {
				a_dst.ricochet = true;
			}
		}

		void ApplyFlamelordPatch(ShotPatchDef& a_shot, const std::vector<RE::TESFormID>& a_ids)
		{
			for (const auto id : a_ids) {
				auto* form = RE::TESForm::LookupByID(id);
				if (!FormIsFlamelord(form)) {
					continue;
				}
				const char* edid = form->GetFormEditorID();
				if (!edid || !edid[0]) {
					continue;
				}
				const auto found = g_byEdid.find(edid);
				if (found != g_byEdid.end()) {
					BlendShot(
						a_shot,
						found->second.shot,
						std::clamp(found->second.strength, kMixMin, kMixMax));
				}
				if (a_shot.material.empty()) {
					a_shot.material = "ember";
				}
				return;
			}
		}

		void SetIfEmpty(float& a_field, float a_value)
		{
			if (a_field < 0.0f && a_value >= 0.0f) {
				a_field = a_value;
			}
		}

		// Magi-Tech melee / weapon params (transferPct, torque, …) are variant
		// strengths on one base form. Bake them into ShotPatch when the JSON
		// shot row is empty so they are not dropped at load.
		void FillShotFromParams(ShotPatchDef& a_shot, const json& a_params)
		{
			if (!a_params.is_object()) {
				return;
			}
			const float transfer = JsonFloat(a_params, "transferPct", -1.0f);
			if (transfer >= 0.0f) {
				SetIfEmpty(a_shot.damageMult, 1.0f + transfer);
				SetIfEmpty(a_shot.speedMult, 1.0f + 0.5f * transfer);
				SetIfEmpty(a_shot.knockBounce, transfer);
			}
			const float torque = JsonFloat(a_params, "torque", -1.0f);
			if (torque > 0.0f) {
				SetIfEmpty(a_shot.knockBounce, std::clamp(torque / 25.0f, 0.15f, kMixMax));
				SetIfEmpty(a_shot.speedMult, 1.0f);
			}
			const float share = JsonFloat(a_params, "sharePct", -1.0f);
			if (share >= 0.0f) {
				SetIfEmpty(a_shot.speedMult, 1.0f + share);
				SetIfEmpty(a_shot.damageMult, 1.0f + 0.5f * share);
			}
			const float swing = JsonFloat(a_params, "swingFactor", -1.0f);
			if (swing > 0.0f) {
				SetIfEmpty(a_shot.scale, swing);
				if (swing > 1.0f) {
					SetIfEmpty(a_shot.homingBlend, (swing - 1.0f) * 0.4f);
				}
			}
			const float dist = JsonFloat(a_params, "distance", -1.0f);
			if (dist >= 0.0f) {
				SetIfEmpty(a_shot.speedMult, 1.0f + dist);
			}
			const float recoil = JsonFloat(a_params, "recoilPct", -1.0f);
			if (recoil >= 0.0f) {
				SetIfEmpty(a_shot.knockBounce, recoil);
			}
			const float rope = JsonFloat(a_params, "ropeLength", -1.0f);
			if (rope > 0.0f) {
				SetIfEmpty(a_shot.scale, 1.0f + rope * 0.15f);
				SetIfEmpty(a_shot.homingBlend, 0.25f);
			}
			const float rebound = JsonFloat(a_params, "reboundPct", -1.0f);
			if (rebound >= 0.0f) {
				SetIfEmpty(a_shot.bounceAdd, (std::max)(1.0f, rebound * 2.0f));
				SetIfEmpty(a_shot.knockBounce, rebound);
				a_shot.ricochet = true;
			}
			SetIfEmpty(a_shot.scale, JsonFloat(a_params, "scale", -1.0f));
			SetIfEmpty(a_shot.speedMult, JsonFloat(a_params, "speedMult", -1.0f));
			SetIfEmpty(a_shot.damageMult, JsonFloat(a_params, "damageMult", -1.0f));
		}

		[[nodiscard]] float PairMul(std::string_view a_a, std::string_view a_b)
		{
			const auto ia = g_reagents.find(std::string{ a_a });
			if (ia == g_reagents.end()) {
				return 1.0f;
			}
			const std::string b{ a_b };
			if (const auto syn = ia->second.synergies.find(b); syn != ia->second.synergies.end()) {
				return syn->second;
			}
			if (const auto opp = ia->second.oppositions.find(b); opp != ia->second.oppositions.end()) {
				return opp->second;
			}
			return 1.0f;
		}

		[[nodiscard]] float MixMul(const std::vector<std::string>& a_reagents)
		{
			float mul = 1.0f;
			if (a_reagents.size() >= 2) {
				for (std::size_t i = 0; i < a_reagents.size(); ++i) {
					for (std::size_t j = i + 1; j < a_reagents.size(); ++j) {
						const float ab = PairMul(a_reagents[i], a_reagents[j]);
						const float ba = PairMul(a_reagents[j], a_reagents[i]);
						// Geometric mean so A→B synergy and B→A opposition both count.
						mul *= std::sqrt((std::max)(0.01f, ab) * (std::max)(0.01f, ba));
					}
				}
			}

			if (!a_reagents.empty() && PlanetContext::Enabled()) {
				float bias = 0.0f;
				int   n = 0;
				for (const auto& id : a_reagents) {
					const auto it = g_reagents.find(id);
					if (it == g_reagents.end()) {
						continue;
					}
					bias += it->second.tempBias;
					++n;
				}
				if (n > 0) {
					bias /= static_cast<float>(n);
					const float t = PlanetContext::TemperatureC();
					const auto& cfg = Config::Get();
					const float hot = cfg.PlanetTempHotC();
					const float cold = cfg.PlanetTempColdC();
					if (bias > 0.05f) {
						if (t >= hot) {
							mul *= kHotMul;
						} else if (t <= cold) {
							mul *= kColdMul;
						}
					} else if (bias < -0.05f) {
						if (t <= cold) {
							mul *= kHotMul;
						} else if (t >= hot) {
							mul *= kColdMul;
						}
					}
				}
			}

			return std::clamp(mul, kMixMin, kMixMax);
		}

		[[nodiscard]] float ReagentEnergyMul(const std::vector<std::string>& a_reagents)
		{
			float mul = 1.0f;
			for (const auto& id : a_reagents) {
				const auto it = g_reagents.find(id);
				if (it == g_reagents.end()) {
					continue;
				}
				mul *= std::clamp(it->second.energyMul, kMixMin, kMixMax);
			}
			return std::clamp(mul, kMixMin, kMixMax);
		}

		void Mix(ShotPatchDef& a_shot, const std::vector<std::string>& a_reagents)
		{
			if (a_reagents.empty()) {
				return;
			}
			const float mul = MixMul(a_reagents) * ReagentEnergyMul(a_reagents);
			if (std::abs(mul - 1.0f) < 0.001f) {
				return;
			}
			ScaleOrSet(a_shot.damageMult, mul);
			ScaleOrSet(a_shot.scale, mul);
			ScaleOrSet(a_shot.speedMult, mul);
			ScaleOrSet(a_shot.pierceMult, mul);
		}

		[[nodiscard]] const ReactionDef* FindReaction(std::string_view a_a, std::string_view a_b)
		{
			for (const auto& row : g_reactions) {
				if ((row.a == a_a && row.b == a_b) || (row.a == a_b && row.b == a_a)) {
					return &row;
				}
			}
			return nullptr;
		}

		void DumpMat(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			std::uint32_t       a_mat,
			std::string_view    a_payload,
			float               a_energy,
			float               a_radius)
		{
			if (!a_mat || a_mat == FLP::Catalog::kReactDie || a_mat == FLP::Catalog::kReactNone) {
				return;
			}
			const auto& d = FLP::Catalog::Get(a_mat);
			if (!d.defined && !d.builtin) {
				return;
			}
			if (!d.name.empty()) {
				Construct::RememberMaterial(d.name);
			}
			MaterialFx::HitWorld(a_pos, a_mat, a_radius, a_energy);
			MaterialFx::AfterBreak(a_caster, a_pos, a_mat, a_energy, 0.35f);
			MaterialFx::EmitDebris(a_pos, a_mat, std::clamp(a_energy / 80.0f, 0.4f, 2.0f));
			const auto phase = FLP::Catalog::PhaseOf(a_mat);
			if (a_payload == "chain" || a_payload == "storm" ||
			    phase == FLP::Catalog::PhaseAction::ChainLink ||
			    phase == FLP::Catalog::PhaseAction::ArcBurst) {
				MaterialFx::ArcChain(a_caster, a_pos, a_mat, a_energy);
			}
		}

		void DumpCloud(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			std::string_view    a_matName,
			std::string_view    a_payload,
			float               a_energy,
			float               a_radius)
		{
			if (a_matName.empty()) {
				return;
			}
			const auto mat = FLP::Catalog::Lookup(a_matName);
			if (!mat) {
				return;
			}
			DumpMat(a_caster, a_pos, *mat, a_payload, a_energy, a_radius);
		}

		[[nodiscard]] bool DumpableProduct(std::uint32_t a_mat) noexcept
		{
			if (!a_mat || a_mat == FLP::Catalog::kReactDie || a_mat == FLP::Catalog::kReactNone) {
				return false;
			}
			const auto& d = FLP::Catalog::Get(a_mat);
			return d.defined || d.builtin;
		}

		void ReactPair(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			std::uint32_t       a_a,
			std::uint32_t       a_b,
			float               a_energy,
			float               a_radius,
			std::vector<std::uint32_t>& a_born,
			std::unordered_set<std::uint32_t>& a_seen)
		{
			(void)FLP::Morph::ReactRadius(
				a_pos.x,
				a_pos.y,
				a_pos.z,
				a_radius,
				a_a,
				a_b,
				0.35f);
			auto consider = [&](std::uint32_t self, std::uint32_t other) {
				const auto prod = FLP::Catalog::ProductOf(self, other);
				if (!prod || !DumpableProduct(*prod)) {
					return;
				}
				float e = a_energy;
				if (const auto delta = FLP::Catalog::TryReaction(self, other)) {
					e *= std::clamp(1.0f + *delta, 0.55f, 1.85f);
				}
				DumpMat(a_caster, a_pos, *prod, {}, e, a_radius);
				if (a_seen.insert(*prod).second) {
					a_born.push_back(*prod);
				}
			};
			consider(a_a, a_b);
			if (a_a != a_b) {
				consider(a_b, a_a);
			}
		}

		void PlaceMixField(RE::Actor* a_caster, const ShellMix& a_mix, const RE::NiPoint3& a_pos)
		{
			if (!a_caster) {
				return;
			}
			for (const auto spellId : a_mix.spells) {
				if (auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(spellId)) {
					Field::AtPoint(a_caster, spell, a_pos, 1, nullptr, -1.0f);
					return;
				}
			}
		}


		[[nodiscard]] bool MixHasHeal(const std::vector<std::string>& a_reagents)
		{
			return std::find(a_reagents.begin(), a_reagents.end(), "heal") != a_reagents.end();
		}

		[[nodiscard]] bool MixHasFlamelord(const ShellMix& a_mix)
		{
			for (const auto id : a_mix.spells) {
				if (FormIsFlamelord(RE::TESForm::LookupByID(id))) {
					return true;
				}
			}
			return false;
		}

		void RestoreHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, a_amount);
		}

		void DumpHeal(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_energy,
			float               a_radius)
		{
			if (!a_caster || a_energy <= 0.0f) {
				return;
			}
			const float amount = std::clamp(a_energy * 0.40f, 8.0f, 90.0f);
			if (!a_caster->IsDead()) {
				RestoreHealth(a_caster, amount);
			}
			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, a_caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || actor->IsHostileToActor(a_caster)) {
					continue;
				}
				const float dist = (actor->GetPosition() - a_pos).Length();
				const float fall = std::clamp(
					1.0f - dist / (std::max)(a_radius, 0.015f),
					0.15f,
					1.0f);
				RestoreHealth(actor, amount * fall);
			}
		}

		void DumpMix(
			const ShellMix&     a_mix,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_energy,
			float               a_intensity,
			bool                a_bang)
		{
			if (!g_loaded || a_mix.reagents.empty() || a_intensity <= 0.0f) {
				return;
			}

			const bool flamelord = MixHasFlamelord(a_mix);
			if (flamelord) {
				Construct::RememberSchool("Pyrolysis");
			}

			const float mul = MixMul(a_mix.reagents);
			const float rMul = ReagentEnergyMul(a_mix.reagents);
			const float energy = (std::max)(25.0f, a_energy) * mul * rMul * a_intensity;
			const float radius = 2.6f * std::clamp(mul * rMul, 0.55f, kMixMax) *  // metres
			                     std::clamp(a_intensity, 0.25f, 1.0f);
			bool placedField = false;

			std::vector<std::uint32_t> cloud;
			cloud.reserve(a_mix.reagents.size());
			for (const auto& id : a_mix.reagents) {
				const auto rec = g_reagents.find(id);
				if (rec == g_reagents.end()) {
					continue;
				}
				DumpCloud(a_caster, a_pos, rec->second.material, rec->second.payload, energy, radius);
				if (const auto mat = FLP::Catalog::Lookup(rec->second.material)) {
					cloud.push_back(*mat);
				}
				if (!placedField && (rec->second.payload == "field" || rec->second.payload == "slow")) {
					PlaceMixField(a_caster, a_mix, a_pos);
					placedField = true;
				}
			}

			if (flamelord) {
				DumpCloud(a_caster, a_pos, "ember", "bloom", energy * 1.20f, radius * 1.15f);
				if (const auto mat = FLP::Catalog::Lookup("ember")) {
					cloud.push_back(*mat);
				}
			}

			std::unordered_set<std::uint32_t> seen(cloud.begin(), cloud.end());
			std::vector<std::uint32_t>        live = cloud;
			for (int depth = 0; depth < kMaxChainDepth && live.size() >= 2; ++depth) {
				std::vector<std::uint32_t> born;
				for (std::size_t i = 0; i < live.size(); ++i) {
					for (std::size_t j = i + 1; j < live.size(); ++j) {
						ReactPair(a_caster, a_pos, live[i], live[j], energy, radius, born, seen);
					}
				}
				if (born.empty()) {
					break;
				}
				live.insert(live.end(), born.begin(), born.end());
			}

			for (std::size_t i = 0; i < a_mix.reagents.size(); ++i) {
				for (std::size_t j = i + 1; j < a_mix.reagents.size(); ++j) {
					const auto ia = g_reagents.find(a_mix.reagents[i]);
					const auto ib = g_reagents.find(a_mix.reagents[j]);
					if (ia == g_reagents.end() || ib == g_reagents.end()) {
						continue;
					}
					const auto ma = FLP::Catalog::Lookup(ia->second.material);
					const auto mb = FLP::Catalog::Lookup(ib->second.material);
					if (ma && mb &&
					    (FLP::Catalog::ProductOf(*ma, *mb) || FLP::Catalog::ProductOf(*mb, *ma))) {
						continue;
					}
					const auto* rx = FindReaction(a_mix.reagents[i], a_mix.reagents[j]);
					if (!rx) {
						continue;
					}
					DumpCloud(
						a_caster,
						a_pos,
						rx->product,
						rx->payload,
						energy * rx->energyMul,
						radius * std::clamp(rx->energyMul, 0.6f, 1.6f));
					if (!placedField && (rx->payload == "field" || rx->payload == "slow")) {
						PlaceMixField(a_caster, a_mix, a_pos);
						placedField = true;
					}
				}
			}

			if (a_bang) {
				// Mix mul < 1 stays potion-like (mist / neutralize / heal); > 1 is poison bang.
				const float bang = energy * (mul * rMul < 1.0f ? 0.18f : 0.35f);
				Construct::Dump(a_caster, a_pos, 0.0f, MixHasHeal(a_mix.reagents) ? bang * 0.35f : bang);
			}
			if (MixHasHeal(a_mix.reagents)) {
				DumpHeal(a_caster, a_pos, energy, radius);
			}
		}

		void ApplySpherePatch(ShotPatchDef& a_shot)
		{
			if (!g_sphere) {
				return;
			}
			a_shot.ricochet = true;
			if (a_shot.bounceAdd < 0.0f) {
				a_shot.bounceAdd = static_cast<float>(g_sphereBounces);
			}
		}

		void DetonateMix(RE::TESFormID a_id, RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_energy)
		{
			const auto it = g_shells.find(a_id);
			if (it == g_shells.end()) {
				return;
			}
			const auto mix = std::move(it->second);
			g_shells.erase(it);
			DumpMix(mix, a_caster, a_pos, a_energy, 1.0f, true);
		}

		void QueueHud(std::string a_line)
		{
			g_hud = std::move(a_line);
		}

		[[nodiscard]] std::string SocketLine()
		{
			std::string line = "Sockets:";
			for (std::size_t i = 0; i < g_sockets.size(); ++i) {
				line += (i == 0) ? " " : " / ";
				line += g_sockets[i].reagent.empty() ? "—" : g_sockets[i].reagent;
			}
			return line;
		}

		[[nodiscard]] std::string MixLine()
		{
			std::string line = g_sphere ? "Sphere" : "Grenade";
			line += " [";
			line += FuseLabel(g_fuse);
			line += "]: ";
			for (std::size_t i = 0; i < g_sockets.size(); ++i) {
				if (i) {
					line += " / ";
				}
				line += g_sockets[i].reagent.empty() ? "—" : g_sockets[i].reagent;
			}
			std::vector<std::string> reagents;
			for (const auto& slot : g_sockets) {
				if (!slot.reagent.empty()) {
					reagents.push_back(slot.reagent);
				}
			}
			std::vector<std::string> products;
			for (std::size_t i = 0; i < reagents.size(); ++i) {
				for (std::size_t j = i + 1; j < reagents.size(); ++j) {
					const auto* rx = FindReaction(reagents[i], reagents[j]);
					if (!rx || rx->product.empty()) {
						continue;
					}
					if (std::find(products.begin(), products.end(), rx->product) == products.end()) {
						products.push_back(rx->product);
					}
				}
			}
			if (!products.empty()) {
				line += " → ";
				for (std::size_t i = 0; i < products.size(); ++i) {
					if (i) {
						line += ", ";
					}
					line += products[i];
				}
			}
			return line;
		}

		[[nodiscard]] bool HoldsLauncher(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			bool held = false;
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (!weap || !a_item.IsEquipped()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const char* id = weap->GetFormEditorID();
				if ((id && std::string_view{ id } == "Arc_Weap_MagitechLauncher") ||
				    weap->HasKeywordString(Targeting::kMagitechLauncherKeyword)) {
					held = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		[[nodiscard]] bool HoldsStaff(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			bool held = false;
			a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
				auto* weap = a_item.object ? a_item.object->As<RE::TESObjectWEAP>() : nullptr;
				if (!weap || !a_item.IsEquipped()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const char* id = weap->GetFormEditorID();
				if (id && std::string_view{ id } == "Arc_Weap_MagitechStaff") {
					held = true;
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return held;
		}

		void ApplyCasterSlots(RE::Actor* a_actor)
		{
			const std::size_t want = HoldsStaff(a_actor) ? g_staffSlots : g_wandSlots;
			if (want == g_stoneSlots) {
				return;
			}
			if (want < g_stoneSlots) {
				for (std::size_t i = want; i < kMaxStones; ++i) {
					g_stones[i] = {};
				}
			}
			g_stoneSlots = want;
		}

		[[nodiscard]] bool IsCasterHeld(RE::Actor* a_actor)
		{
			return Conduit::Equipped(a_actor) && !HoldsLauncher(a_actor);
		}

		[[nodiscard]] std::string StoneHudName(std::string_view a_edid)
		{
			std::string s{ a_edid };
			constexpr std::string_view kPref[] = { "Arc_Spell_Magitech", "Magitech" };
			for (const auto pref : kPref) {
				if (s.size() > pref.size() && s.compare(0, pref.size(), pref) == 0) {
					s.erase(0, pref.size());
					break;
				}
			}
			return s.empty() ? std::string{ a_edid } : s;
		}

		[[nodiscard]] RE::SpellItem* SpellOfEdid(std::string_view a_edid)
		{
			if (a_edid.empty()) {
				return nullptr;
			}
			return RE::TESForm::LookupByEditorID<RE::SpellItem>(
				RE::BSFixedString{ std::string{ a_edid }.c_str() });
		}

		[[nodiscard]] bool StoneIsOpen(std::string_view a_edid)
		{
			if (a_edid.empty()) {
				return false;
			}
			const auto found = g_byEdid.find(std::string{ a_edid });
			if (found == g_byEdid.end()) {
				return false;
			}
			if (!found->second.reagent.empty()) {
				return false;
			}
			return SpellOfEdid(a_edid) != nullptr;
		}

		[[nodiscard]] bool StoneSlotUsed(std::string_view a_edid, std::size_t a_skip)
		{
			for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
				if (i != a_skip && g_stones[i].edid == a_edid) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] std::vector<Stone> UniqueStones(std::size_t a_skip)
		{
			std::vector<Stone> out;
			for (const auto& [edid, def] : g_byEdid) {
				if (!def.reagent.empty() || !StoneIsOpen(edid) || StoneSlotUsed(edid, a_skip)) {
					continue;
				}
				auto* spell = SpellOfEdid(edid);
				out.push_back(Stone{ edid, spell ? spell->GetFormID() : 0 });
			}
			std::sort(out.begin(), out.end(), [](const Stone& a, const Stone& b) {
				return a.edid < b.edid;
			});
			return out;
		}

		[[nodiscard]] std::string StoneLine()
		{
			std::string line = "Stones:";
			for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
				line += (i == 0) ? " " : " / ";
				line += g_stones[i].edid.empty() ? "—" : StoneHudName(g_stones[i].edid);
			}
			return line;
		}

		void AppendStoneSpells(std::vector<RE::SpellItem*>& a_spells)
		{
			std::unordered_set<RE::TESFormID> seen;
			for (auto* spell : a_spells) {
				if (spell) {
					seen.insert(spell->GetFormID());
				}
			}
			for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
				if (g_stones[i].edid.empty()) {
					continue;
				}
				auto* spell = SpellOfEdid(g_stones[i].edid);
				if (!spell || !seen.insert(spell->GetFormID()).second) {
					continue;
				}
				a_spells.push_back(spell);
			}
		}

		bool TryLoadNextStone()
		{
			const auto found = UniqueStones(g_stoneSlots);
			const Stone* pick = nullptr;
			for (const auto& row : found) {
				if (!StoneSlotUsed(row.edid, g_stoneSlots)) {
					pick = &row;
					break;
				}
			}
			if (!pick) {
				return false;
			}
			for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
				if (g_stones[i].edid.empty()) {
					g_stones[i] = *pick;
					QueueHud(StoneLine());
					return true;
				}
			}
			if (g_stoneSlots == 0) {
				return false;
			}
			for (std::size_t i = 0; i + 1 < g_stoneSlots && i + 1 < kMaxStones; ++i) {
				g_stones[i] = g_stones[i + 1];
			}
			g_stones[g_stoneSlots - 1] = *pick;
			QueueHud(StoneLine());
			return true;
		}

		bool CycleStoneAt(std::size_t a_slot)
		{
			if (a_slot >= g_stoneSlots || a_slot >= kMaxStones) {
				return false;
			}
			auto choices = UniqueStones(a_slot);
			choices.push_back(Stone{});
			std::size_t cur = choices.size() - 1;
			for (std::size_t i = 0; i < choices.size(); ++i) {
				if (choices[i].edid == g_stones[a_slot].edid) {
					cur = i;
					break;
				}
			}
			g_stones[a_slot] = choices[(cur + 1) % choices.size()];
			QueueHud(StoneLine());
			return true;
		}

		bool SetStoneAt(std::size_t a_slot, std::string_view a_edid)
		{
			if (a_slot >= g_stoneSlots || a_slot >= kMaxStones) {
				return false;
			}
			const auto want = a_edid;
			if (want.empty()) {
				g_stones[a_slot] = {};
				QueueHud(StoneLine());
				return true;
			}
			std::string match;
			for (const auto& [edid, def] : g_byEdid) {
				if (FoldId(edid) == FoldId(want) || FoldId(StoneHudName(edid)) == FoldId(want)) {
					match = edid;
					break;
				}
			}
			if (match.empty() || !StoneIsOpen(match)) {
				return false;
			}
			for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
				if (i != a_slot && g_stones[i].edid == match) {
					std::swap(g_stones[i], g_stones[a_slot]);
					QueueHud(StoneLine());
					return true;
				}
			}
			auto* spell = SpellOfEdid(match);
			g_stones[a_slot] = Stone{ match, spell ? spell->GetFormID() : 0 };
			QueueHud(StoneLine());
			return true;
		}

		[[nodiscard]] std::string MaterialToReagent(std::string_view a_mat)
		{
			const auto key = FoldId(a_mat);
			if (key.empty()) {
				return {};
			}
			if (g_reagents.find(key) != g_reagents.end()) {
				return key;
			}
			for (const auto& [id, rec] : g_reagents) {
				if (FoldId(rec.material) == key) {
					return id;
				}
			}
			if (key == "ember" || key == "lava" || key == "volatile") {
				return "fire";
			}
			if (key == "slush" || key == "ice") {
				return "frost";
			}
			if (key == "caustic_vapor" || key == "acid" || key == "bleach") {
				return "acid";
			}
			if (key == "plasma" || key == "mercury") {
				return "storm";
			}
			if (key == "tar" || key == "slime") {
				return "shadow";
			}
			if (key == "water" || key == "honey" || key == "potion" ||
			    key == "vitae" || key == "salve" || key == "heal" ||
			    key == "healing") {
				return "heal";
			}
			return {};
		}

		[[nodiscard]] std::string ReagentOfForm(RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			const char* edid = a_form->GetFormEditorID();
			if (!edid || !edid[0]) {
				return {};
			}
			const auto key = FoldId(edid);
			if (key == "arc_ammo_magitechshell" || key == "arc_proj_magitechshell") {
				return {};
			}
			if (const auto it = g_edidToReagent.find(key); it != g_edidToReagent.end()) {
				return it->second;
			}
			if (const auto it = g_byEdid.find(edid); it != g_byEdid.end() && !it->second.reagent.empty()) {
				return it->second.reagent;
			}
			if (auto rec = g_reagents.find(key); rec != g_reagents.end()) {
				return rec->first;
			}
			std::size_t start = 0;
			while (start < key.size()) {
				auto end = key.find_first_of("_-", start);
				if (end == std::string::npos) {
					end = key.size();
				}
				const auto tok = key.substr(start, end - start);
				if (auto rec = g_reagents.find(tok); rec != g_reagents.end()) {
					return rec->first;
				}
				if (const auto mapped = MaterialToReagent(tok); !mapped.empty()) {
					return mapped;
				}
				if (end == key.size()) {
					break;
				}
				start = end + 1;
			}
			if (key.find("heal") != std::string::npos ||
			    key.find("potion") != std::string::npos ||
			    key.find("mend") != std::string::npos) {
				return "heal";
			}
			return {};
		}

		[[nodiscard]] bool AcceptsSocketItem(RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			const auto t = a_form->GetFormType();
			return t == RE::FormType::kALCH || t == RE::FormType::kINGR || t == RE::FormType::kMISC ||
			       t == RE::FormType::kAMMO || t == RE::FormType::kSPEL || t == RE::FormType::kSCRL;
		}

		[[nodiscard]] std::int32_t CountOf(RE::Actor* a_actor, RE::TESFormID a_id)
		{
			if (!a_actor || !a_id) {
				return 0;
			}
			std::int32_t n = 0;
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != a_id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				if (a_item.stacks.empty()) {
					n += 1;
				} else {
					for (const auto& stack : a_item.stacks) {
						n += static_cast<std::int32_t>(stack.count);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return n;
		}

		struct Candidate
		{
			std::string     reagent;
			RE::TESFormID   item{ 0 };
			RE::TESFormID   spell{ 0 };
		};

		[[nodiscard]] std::vector<Candidate> InventoryReagents(RE::Actor* a_actor)
		{
			std::vector<Candidate> out;
			if (!a_actor) {
				return out;
			}
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || !AcceptsSocketItem(a_item.object)) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const auto reagent = ReagentOfForm(a_item.object);
				if (reagent.empty()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				RE::TESFormID spellId = 0;
				if (auto* spell = a_item.object->As<RE::SpellItem>()) {
					spellId = spell->GetFormID();
				} else if (const char* id = a_item.object->GetFormEditorID()) {
					if (g_byEdid.find(id) != g_byEdid.end()) {
						if (auto* mapped = RE::TESForm::LookupByEditorID<RE::SpellItem>(RE::BSFixedString{ id })) {
							spellId = mapped->GetFormID();
						}
					}
				}
				out.push_back(Candidate{ reagent, a_item.object->GetFormID(), spellId });
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return out;
		}

		[[nodiscard]] std::vector<Candidate> UniqueCandidates(RE::Actor* a_actor, std::size_t a_skipSlot)
		{
			std::vector<Candidate> unique;
			for (const auto& row : InventoryReagents(a_actor)) {
				bool used = false;
				for (std::size_t i = 0; i < g_sockets.size(); ++i) {
					if (i != a_skipSlot && g_sockets[i].reagent == row.reagent) {
						used = true;
						break;
					}
				}
				if (used) {
					continue;
				}
				bool seen = false;
				for (const auto& have : unique) {
					if (have.reagent == row.reagent) {
						seen = true;
						break;
					}
				}
				if (!seen) {
					unique.push_back(row);
				}
			}
			return unique;
		}

		[[nodiscard]] std::string FormLabel(RE::TESFormID a_id, std::string_view a_fallback)
		{
			if (auto* form = RE::TESForm::LookupByID(a_id)) {
				if (const char* id = form->GetFormEditorID(); id && id[0]) {
					return id;
				}
			}
			return std::string{ a_fallback };
		}

		[[nodiscard]] bool SocketHasReagent(std::string_view a_reagent)
		{
			for (const auto& slot : g_sockets) {
				if (slot.reagent == a_reagent) {
					return true;
				}
			}
			return false;
		}

		void PruneSockets(RE::Actor* a_actor)
		{
			for (auto& slot : g_sockets) {
				if (slot.reagent.empty()) {
					continue;
				}
				if (!slot.item || CountOf(a_actor, slot.item) <= 0) {
					slot = {};
				}
			}
		}

		void AutoFillSockets(RE::Actor* a_actor)
		{
			const auto found = InventoryReagents(a_actor);
			bool       filled = false;
			for (auto& slot : g_sockets) {
				if (!slot.reagent.empty()) {
					continue;
				}
				for (const auto& row : found) {
					if (SocketHasReagent(row.reagent)) {
						continue;
					}
					slot.reagent = row.reagent;
					slot.item = row.item;
					slot.spell = row.spell;
					filled = true;
					break;
				}
			}
			if (filled) {
				QueueHud(MixLine());
			}
		}

		void FillLoadoutFromSockets()
		{
			for (const auto& slot : g_sockets) {
				if (slot.reagent.empty()) {
					continue;
				}
				if (std::find(g_loadoutReagents.begin(), g_loadoutReagents.end(), slot.reagent) !=
				    g_loadoutReagents.end()) {
					continue;
				}
				if (g_loadoutReagents.size() >= kMaxLoadoutReagents) {
					break;
				}
				g_loadoutReagents.push_back(slot.reagent);
				if (slot.spell) {
					g_loadoutSpells.push_back(slot.spell);
				}
			}
		}

		void ConsumeSockets(RE::Actor* a_actor)
		{
			if (!g_consumeSockets || !a_actor) {
				return;
			}
			for (auto& slot : g_sockets) {
				if (slot.reagent.empty() || !slot.item) {
					continue;
				}
				auto* obj = SFCF::Forms::BoundByID(slot.item);
				if (!obj) {
					slot = {};
					continue;
				}
				std::uint32_t         handle = 0;
				RE::RemoveItemRequest req;
				req.object = obj;
				req.count = 1;
				req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
				a_actor->RemoveItem(handle, req);
				if (CountOf(a_actor, slot.item) <= 0) {
					slot = {};
				}
			}
		}

		bool TryLoadNextSocket(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			PruneSockets(a_actor);
			const auto found = InventoryReagents(a_actor);
			const Candidate* pick = nullptr;
			for (const auto& row : found) {
				if (!SocketHasReagent(row.reagent)) {
					pick = &row;
					break;
				}
			}
			if (!pick) {
				return false;
			}
			for (auto& slot : g_sockets) {
				if (slot.reagent.empty()) {
					slot.reagent = pick->reagent;
					slot.item = pick->item;
					slot.spell = pick->spell;
					QueueHud(MixLine());
					return true;
				}
			}
			g_sockets[0] = g_sockets[1];
			g_sockets[1] = g_sockets[2];
			g_sockets[2] = Socket{ pick->reagent, pick->item, pick->spell };
			QueueHud(MixLine());
			return true;
		}

		bool CycleSocketAt(RE::Actor* a_actor, std::size_t a_slot)
		{
			if (!a_actor || a_slot >= g_sockets.size()) {
				return false;
			}
			PruneSockets(a_actor);
			auto choices = UniqueCandidates(a_actor, a_slot);
			choices.push_back(Candidate{});
			std::size_t cur = choices.size() - 1;
			for (std::size_t i = 0; i < choices.size(); ++i) {
				if (choices[i].reagent == g_sockets[a_slot].reagent) {
					cur = i;
					break;
				}
			}
			const auto& pick = choices[(cur + 1) % choices.size()];
			g_sockets[a_slot] = Socket{ pick.reagent, pick.item, pick.spell };
			QueueHud(MixLine());
			return true;
		}

		bool SetSocketReagentAt(RE::Actor* a_actor, std::size_t a_slot, std::string_view a_reagent)
		{
			if (!a_actor || a_slot >= g_sockets.size()) {
				return false;
			}
			PruneSockets(a_actor);
			const auto want = FoldId(a_reagent);
			if (want.empty()) {
				g_sockets[a_slot] = {};
				QueueHud(MixLine());
				return true;
			}
			for (std::size_t i = 0; i < g_sockets.size(); ++i) {
				if (i != a_slot && FoldId(g_sockets[i].reagent) == want) {
					std::swap(g_sockets[i], g_sockets[a_slot]);
					QueueHud(MixLine());
					return true;
				}
			}
			for (const auto& row : UniqueCandidates(a_actor, a_slot)) {
				if (FoldId(row.reagent) == want) {
					g_sockets[a_slot] = Socket{ row.reagent, row.item, row.spell };
					QueueHud(MixLine());
					return true;
				}
			}
			return false;
		}

		void ClearSocketSlot(std::size_t a_slot)
		{
			if (a_slot >= g_sockets.size()) {
				return;
			}
			g_sockets[a_slot] = {};
			QueueHud(MixLine());
		}

		void SeedDefaultReactions()
		{
			if (!g_reactions.empty()) {
				return;
			}
			g_reactions = {
				{ "fire", "frost", "mist", "field", 0.90f },
				{ "fire", "acid", "ember", "bloom", 1.35f },
				{ "frost", "acid", "slush", "field", 0.70f },
				{ "fire", "storm", "plasma", "chain", 1.30f },
				{ "acid", "storm", "plasma", "chain", 1.20f },
				{ "frost", "storm", "mist", "field", 1.10f },
				{ "shadow", "fire", "tar", "shadowphase", 0.45f },
				{ "shadow", "frost", "tar", "field", 1.15f },
				{ "shadow", "storm", "tar", "chain", 1.25f },
				{ "shadow", "acid", "caustic_vapor", "field", 0.85f },
				{ "heal", "fire", "mist", "field", 0.50f },
				{ "heal", "acid", "water", "field", 0.40f },
				{ "heal", "frost", "mist", "field", 0.65f },
				{ "heal", "storm", "mist", "field", 0.75f },
				{ "heal", "shadow", "tar", "shadowphase", 0.45f },
			};
		}

		void ApplyModifiers(
			ShotPatchDef&                         a_shot,
			const std::vector<RE::SpellItem*>&    a_spells,
			std::size_t                           a_maxReagents)
		{
			if (!g_loaded) {
				return;
			}

			std::vector<std::string>   reagents = (a_maxReagents > 0) ? g_loadoutReagents : std::vector<std::string>{};
			std::vector<RE::TESFormID> spells = (a_maxReagents > 0) ? g_loadoutSpells : std::vector<RE::TESFormID>{};

			if (a_spells.empty()) {
				if (a_maxReagents > 0) {
					Mix(a_shot, reagents);
					ApplyFlamelordPatch(a_shot, spells);
				}
				return;
			}

			struct Hit
			{
				const ModifierDef* def{ nullptr };
				RE::SpellItem*     spell{ nullptr };
				int                copies{ 0 };
			};
			std::vector<Hit>                  hits;
			std::unordered_map<std::string, std::size_t> at;
			hits.reserve(a_spells.size());
			for (RE::SpellItem* spell : a_spells) {
				if (!spell) {
					continue;
				}
				const char* id = SpellForms::ProfileEditorID(spell);
				if (!id || !id[0]) {
					continue;
				}
				const auto found = g_byEdid.find(id);
				if (found == g_byEdid.end()) {
					continue;
				}
				const auto [it, inserted] = at.try_emplace(id, hits.size());
				if (inserted) {
					hits.push_back(Hit{ &found->second, spell, 1 });
				} else {
					++hits[it->second].copies;
				}
			}

			for (const auto& hit : hits) {
				if (!hit.def) {
					continue;
				}
				const float t = std::clamp(
					hit.def->strength * static_cast<float>(hit.copies),
					kMixMin,
					kMixMax);
				BlendShot(a_shot, hit.def->shot, t);
				if (hit.def->reagent.empty()) {
					continue;
				}
				if (std::find(reagents.begin(), reagents.end(), hit.def->reagent) != reagents.end()) {
					continue;
				}
				if (a_maxReagents > 0 && reagents.size() >= a_maxReagents) {
					continue;
				}
				reagents.push_back(hit.def->reagent);
				if (hit.spell) {
					spells.push_back(hit.spell->GetFormID());
				}
			}
			Mix(a_shot, reagents);
			if (a_maxReagents > 0) {
				ApplyFlamelordPatch(a_shot, spells);
				g_loadoutReagents = std::move(reagents);
				g_loadoutSpells = std::move(spells);
			}
		}

		[[nodiscard]] std::vector<RE::SpellItem*> LoadoutSpells(const Grid::CompiledSpell& a_compiled)
		{
			std::vector<RE::SpellItem*> out;
			if (!g_loaded || !a_compiled.valid) {
				return out;
			}

			std::unordered_set<RE::TESFormID> seen;
			for (const auto& branch : a_compiled.branches) {
				for (RE::SpellItem* spell : branch.spells) {
					if (!spell) {
						continue;
					}
					const char* id = SpellForms::ProfileEditorID(spell);
					if (!id || !id[0] || g_byEdid.find(id) == g_byEdid.end()) {
						continue;
					}
					if (!seen.insert(spell->GetFormID()).second) {
						continue;
					}
					out.push_back(spell);
				}
			}
			return out;
		}
	}

	void Collapse()
	{
		g_shells.clear();
		g_landed.clear();
	}

	void Clear()
	{
		g_byEdid.clear();
		g_reagents.clear();
		g_edidToReagent.clear();
		g_reactions.clear();
		g_loadout = {};
		g_loadoutReagents.clear();
		g_loadoutSpells.clear();
		g_shells.clear();
		g_landed.clear();
		g_sockets = {};
		g_stones = {};
		g_stoneSlots = 2;
		g_wandSlots = 2;
		g_staffSlots = 3;
		g_consumeSockets = true;
		g_sphere = false;
		g_fuse = FuseKind::Impact;
		g_sphereBounces = 3;
		g_bounceEnergy = 0.30f;
		g_expireSeconds = 5.0f;
		g_timerSeconds = 2.0f;
		g_proximityMetres = 2.0f;
		g_hud.clear();
		g_loaded = false;
	}

	void Init()
	{
		Clear();
		if (!Config::Get().MagitechEnabled()) {
			REX::INFO("[Magitech] disabled.");
			return;
		}

		const fs::path path = ResolveModifiersPath();
		std::ifstream in(path, std::ios::binary);
		if (!in) {
			REX::WARN("[Magitech] missing {}; ShotPatch mutations off.", path.string());
			return;
		}

		json root;
		try {
			root = json::parse(in);
		} catch (const json::exception& e) {
			REX::WARN("[Magitech] parse {}: {}", path.string(), e.what());
			return;
		}

		if (root.contains("reagents") && root["reagents"].is_object()) {
			for (auto it = root["reagents"].begin(); it != root["reagents"].end(); ++it) {
				if (!it.value().is_object()) {
					continue;
				}
				ReagentDef r;
				r.material = JsonString(it.value(), "material");
				r.payload = JsonString(it.value(), "payload");
				r.tempBias = JsonFloat(it.value(), "tempBias", 0.0f);
				r.energyMul = JsonFloat(it.value(), "energyMul", 1.0f);
				if (it.value().contains("synergies")) {
					ParseReagentMap(it.value()["synergies"], r.synergies);
				}
				if (it.value().contains("oppositions")) {
					ParseReagentMap(it.value()["oppositions"], r.oppositions);
				}
				g_reagents.emplace(it.key(), std::move(r));
			}
		}

		if (auto fire = g_reagents.find("fire"); fire != g_reagents.end() && fire->second.payload.empty()) {
			fire->second.payload = "bloom";
		}
		if (auto frost = g_reagents.find("frost"); frost != g_reagents.end() && frost->second.payload.empty()) {
			frost->second.payload = "slow";
		}
		if (auto acid = g_reagents.find("acid"); acid != g_reagents.end() && acid->second.payload.empty()) {
			acid->second.payload = "field";
		}
		if (auto storm = g_reagents.find("storm"); storm != g_reagents.end() && storm->second.payload.empty()) {
			storm->second.payload = "chain";
		}
		if (auto shadow = g_reagents.find("shadow"); shadow != g_reagents.end() && shadow->second.payload.empty()) {
			shadow->second.payload = "shadowphase";
		}
		if (auto heal = g_reagents.find("heal"); heal != g_reagents.end() && heal->second.payload.empty()) {
			heal->second.payload = "field";
		}

		if (root.contains("reactions") && root["reactions"].is_array()) {
			for (const auto& row : root["reactions"]) {
				if (!row.is_object()) {
					continue;
				}
				ReactionDef rx;
				rx.a = JsonString(row, "a");
				rx.b = JsonString(row, "b");
				rx.product = JsonString(row, "product");
				rx.payload = JsonString(row, "payload");
				rx.energyMul = JsonFloat(row, "energyMul", 1.0f);
				if (rx.a.empty() || rx.b.empty() || rx.product.empty()) {
					continue;
				}
				g_reactions.push_back(std::move(rx));
			}
		}
		SeedDefaultReactions();

		if (root.contains("modifiers") && root["modifiers"].is_array()) {
			for (const auto& row : root["modifiers"]) {
				if (!row.is_object()) {
					continue;
				}
				ModifierDef m;
				if (row.contains("shot")) {
					m.shot = ParseShot(row["shot"]);
				}
				if (row.contains("params")) {
					FillShotFromParams(m.shot, row["params"]);
				}
				m.reagent = JsonString(row, "reagent");
				m.strength = JsonFloat(row, "strength", JsonFloat(row, "weight", 1.0f));
				if (m.strength <= 0.0f) {
					m.strength = 1.0f;
				}
				std::string edid = JsonString(row, "edid");
				if (edid.empty()) {
					edid = JsonString(row, "id");
				}
				if (edid.empty()) {
					continue;
				}
				if (!m.reagent.empty()) {
					g_edidToReagent[FoldId(edid)] = m.reagent;
				}
				if (m.shot.Empty() && m.reagent.empty()) {
					continue;
				}
				g_byEdid.emplace(std::move(edid), std::move(m));
			}
		}

		g_consumeSockets = true;
		if (root.contains("sockets") && root["sockets"].is_object()) {
			const auto& socks = root["sockets"];
			if (socks.contains("consume") && socks["consume"].is_boolean()) {
				g_consumeSockets = socks["consume"].get<bool>();
			}
			if (socks.contains("items") && socks["items"].is_object()) {
				for (auto it = socks["items"].begin(); it != socks["items"].end(); ++it) {
					if (!it.value().is_string()) {
						continue;
					}
					const auto reagent = it.value().get<std::string>();
					if (reagent.empty()) {
						continue;
					}
					g_edidToReagent[FoldId(it.key())] = reagent;
				}
			}
		}
		if (!Config::Get().MagitechConsumeSockets()) {
			g_consumeSockets = false;
		}

		g_sphereBounces = 3;
		g_bounceEnergy = 0.30f;
		g_expireSeconds = 5.0f;
		if (root.contains("sphere") && root["sphere"].is_object()) {
			const auto& sph = root["sphere"];
			g_sphereBounces = static_cast<int>(JsonFloat(sph, "bounces", 3.0f) + 0.5f);
			if (g_sphereBounces < 1) {
				g_sphereBounces = 1;
			}
			g_bounceEnergy = std::clamp(JsonFloat(sph, "bounceEnergy", 0.30f), 0.05f, 1.0f);
			g_expireSeconds = std::clamp(JsonFloat(sph, "expireSeconds", 5.0f), 0.5f, 30.0f);
		}

		g_fuse = FuseKind::Impact;
		g_timerSeconds = 2.0f;
		g_proximityMetres = 2.0f;
		if (root.contains("fuse") && root["fuse"].is_object()) {
			const auto& fuse = root["fuse"];
			g_fuse = ParseFuse(JsonString(fuse, "default"));
			g_timerSeconds = std::clamp(JsonFloat(fuse, "timerSeconds", 2.0f), 0.3f, 12.0f);
			const float meters = std::clamp(
				JsonFloat(fuse, "proximityMeters", JsonFloat(fuse, "proximityRadius", 2.0f)),
				0.5f,
				20.0f);
			g_proximityMetres = std::clamp(meters, 1.15f, 17.0f);
		}

		g_stoneSlots = 2;
		g_wandSlots = 2;
		g_staffSlots = 3;
		if (root.contains("stones") && root["stones"].is_object()) {
			const auto& stones = root["stones"];
			g_wandSlots = static_cast<std::size_t>(JsonFloat(stones, "slots", 2.0f) + 0.5f);
			if (g_wandSlots < 1) {
				g_wandSlots = 1;
			}
			if (g_wandSlots > kMaxStones) {
				g_wandSlots = kMaxStones;
			}
			g_staffSlots = static_cast<std::size_t>(JsonFloat(stones, "staffSlots", 3.0f) + 0.5f);
			if (g_staffSlots < 1) {
				g_staffSlots = 1;
			}
			if (g_staffSlots > kMaxStones) {
				g_staffSlots = kMaxStones;
			}
			g_stoneSlots = g_wandSlots;
		}

		g_loaded = true;
		const auto key = Config::Get().MagitechSocketKey();
		if (key != 0 && key != Input::kInvalid) {
			Input::Watch(key);
			g_watchingKey = true;
		}
		const auto sphereKey = Config::Get().MagitechSphereKey();
		if (sphereKey != 0 && sphereKey != Input::kInvalid) {
			Input::Watch(sphereKey);
			g_watchingSphereKey = true;
		}
		const auto fuseKey = Config::Get().MagitechFuseKey();
		if (fuseKey != 0 && fuseKey != Input::kInvalid) {
			Input::Watch(fuseKey);
			g_watchingFuseKey = true;
		}
		for (std::size_t i = 0; i < kSlotKeys; ++i) {
			Input::Watch(kSlotKeyFirst + static_cast<std::uint32_t>(i));
		}
		g_watchingSlotKeys = true;
		REX::INFO(
			"[Magitech] {} modifiers, {} reagents, {} reactions, {} socket maps, sphere x{}, fuse {} from {}",
			g_byEdid.size(),
			g_reagents.size(),
			g_reactions.size(),
			g_edidToReagent.size(),
			g_sphereBounces,
			FuseLabel(g_fuse),
			path.string());
	}

	void Patch(ShotPatchDef& a_shot, const std::vector<RE::SpellItem*>& a_spells)
	{
		std::vector<RE::SpellItem*> spells = a_spells;
		AppendStoneSpells(spells);
		ApplyModifiers(a_shot, spells, 0);
	}

	void SyncLoadout(const Grid::CompiledSpell& a_compiled)
	{
		g_loadout = {};
		g_loadoutReagents.clear();
		g_loadoutSpells.clear();
		if (!g_loaded) {
			return;
		}
		if (auto* player = Essence::PlayerActor(); HoldsLauncher(player)) {
			PruneSockets(player);
			AutoFillSockets(player);
			FillLoadoutFromSockets();
		}
		ApplyModifiers(g_loadout, LoadoutSpells(a_compiled), kMaxLoadoutReagents);
		ApplySpherePatch(g_loadout);
	}

	const ShotPatchDef& LoadoutPatch() noexcept
	{
		return g_loadout;
	}

	void BindShell(RE::TESFormID a_id)
	{
		if (!a_id || g_shells.find(a_id) != g_shells.end()) {
			return;
		}
		ShellMix mix;
		mix.reagents = g_loadoutReagents;
		mix.spells = g_loadoutSpells;
		mix.sphere = g_sphere;
		mix.fuse = g_fuse;
		mix.bouncesLeft = g_sphere ? g_sphereBounces : 0;
		if (auto* player = Essence::PlayerActor()) {
			mix.caster = player->GetFormID();
		}
		if (auto* proj = RE::TESForm::LookupByID<RE::Projectile>(a_id)) {
			mix.lastPos = proj->GetPosition();
			mix.energy = (std::max)(40.0f, proj->damage);
		}
		g_shells[a_id] = std::move(mix);
		ConsumeSockets(Essence::PlayerActor());
	}

	void BurstShell(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_energy)
	{
		const auto it = g_shells.find(a_id);
		if (it == g_shells.end()) {
			return;
		}
		it->second.lastPos = a_pos;
		it->second.energy = (std::max)(it->second.energy, a_energy);
		if (it->second.fuse == FuseKind::Timer || it->second.fuse == FuseKind::Proximity) {
			return;
		}
		if (it->second.sphere && it->second.bouncesLeft > 1) {
			--it->second.bouncesLeft;
			DumpMix(it->second, a_caster, a_pos, a_energy, g_bounceEnergy, false);
			return;
		}
		DetonateMix(a_id, a_caster, a_pos, a_energy);
	}

	void Forget(RE::TESFormID a_id)
	{
		const auto it = g_shells.find(a_id);
		if (it == g_shells.end()) {
			return;
		}
		if (it->second.fuse == FuseKind::Timer || it->second.fuse == FuseKind::Proximity) {
			g_landed.push_back(std::move(it->second));
			g_shells.erase(it);
			return;
		}
		if (!RE::TESForm::LookupByID<RE::Projectile>(a_id) && !it->second.reagents.empty()) {
			const auto mix = std::move(it->second);
			g_shells.erase(it);
			DumpMix(mix, Essence::PlayerActor(), mix.lastPos, mix.energy, 1.0f, true);
			return;
		}
		g_shells.erase(it);
	}

	void Update(float a_seconds)
	{
		if (!g_loaded || !Config::Get().MagitechEnabled()) {
			if (g_watchingKey) {
				Input::Steal(Config::Get().MagitechSocketKey(), false);
			}
			if (g_watchingSphereKey) {
				Input::Steal(Config::Get().MagitechSphereKey(), false);
			}
			if (g_watchingFuseKey) {
				Input::Steal(Config::Get().MagitechFuseKey(), false);
			}
			if (g_watchingSlotKeys) {
				for (std::size_t i = 0; i < kSlotKeys; ++i) {
					Input::Steal(kSlotKeyFirst + static_cast<std::uint32_t>(i), false);
				}
			}
			g_heldLauncher = false;
			g_heldCaster = false;
			return;
		}
		auto* player = Essence::PlayerActor();
		const bool held = HoldsLauncher(player);
		const bool holdsCaster = IsCasterHeld(player);
		if (holdsCaster) {
			ApplyCasterSlots(player);
		}
		const bool stealSlots = held || holdsCaster;
		const auto key = Config::Get().MagitechSocketKey();
		if (key != 0 && key != Input::kInvalid) {
			if (!g_watchingKey) {
				Input::Watch(key);
				g_watchingKey = true;
			}
			Input::Steal(key, stealSlots);
			if (held && Input::ConsumeTap(key, Config::Get().TapSeconds())) {
				(void)TryLoadNextSocket(player);
			} else if (holdsCaster && Input::ConsumeTap(key, Config::Get().TapSeconds())) {
				(void)TryLoadNextStone();
			}
		}
		const auto sphereKey = Config::Get().MagitechSphereKey();
		if (sphereKey != 0 && sphereKey != Input::kInvalid) {
			if (!g_watchingSphereKey) {
				Input::Watch(sphereKey);
				g_watchingSphereKey = true;
			}
			Input::Steal(sphereKey, held);
			if (held && Input::ConsumeTap(sphereKey, Config::Get().TapSeconds())) {
				g_sphere = !g_sphere;
				QueueHud(MixLine());
			}
		}
		const auto fuseKey = Config::Get().MagitechFuseKey();
		if (fuseKey != 0 && fuseKey != Input::kInvalid) {
			if (!g_watchingFuseKey) {
				Input::Watch(fuseKey);
				g_watchingFuseKey = true;
			}
			Input::Steal(fuseKey, held);
			if (held && Input::ConsumeTap(fuseKey, Config::Get().TapSeconds())) {
				g_fuse = NextFuse(g_fuse);
				QueueHud(MixLine());
			}
		}
		if (g_watchingSlotKeys) {
			for (std::size_t i = 0; i < kSlotKeys; ++i) {
				const auto code = kSlotKeyFirst + static_cast<std::uint32_t>(i);
				const bool stoneSlot = holdsCaster && i < g_stoneSlots;
				Input::Steal(code, held || stoneSlot);
				if (held && Input::ConsumeTap(code, Config::Get().TapSeconds())) {
					(void)CycleSocketAt(player, i);
				} else if (stoneSlot && Input::ConsumeTap(code, Config::Get().TapSeconds())) {
					(void)CycleStoneAt(i);
				}
			}
		}
		if (held != g_heldLauncher) {
			g_heldLauncher = held;
			if (held) {
				QueueHud(MixLine());
			}
		}
		if (holdsCaster != g_heldCaster) {
			g_heldCaster = holdsCaster;
			if (holdsCaster) {
				QueueHud(StoneLine());
			}
		}

		const float dt = (std::max)(0.0f, a_seconds);
		for (auto it = g_shells.begin(); it != g_shells.end();) {
			auto& mix = it->second;
			mix.age += dt;
			auto* proj = RE::TESForm::LookupByID<RE::Projectile>(it->first);
			if (proj) {
				mix.lastPos = proj->GetPosition();
				mix.energy = (std::max)(mix.energy, proj->damage);
			}
			const bool flying = proj != nullptr;
			auto* caster = MixCaster(mix, player);
			if (!flying && (mix.fuse == FuseKind::Timer || mix.fuse == FuseKind::Proximity)) {
				g_landed.push_back(std::move(mix));
				it = g_shells.erase(it);
				continue;
			}
			if (!FuseDue(mix, caster, flying)) {
				++it;
				continue;
			}
			const auto dump = std::move(mix);
			const auto pos = dump.lastPos;
			const auto energy = dump.energy;
			it = g_shells.erase(it);
			if (proj) {
				proj->TurnOff(caster ? caster : player, true);
			}
			DumpMix(dump, caster, pos, energy, 1.0f, true);
		}
		for (auto it = g_landed.begin(); it != g_landed.end();) {
			it->age += dt;
			auto* caster = MixCaster(*it, player);
			if (!FuseDue(*it, caster, false)) {
				++it;
				continue;
			}
			const auto dump = std::move(*it);
			it = g_landed.erase(it);
			DumpMix(dump, caster, dump.lastPos, dump.energy, 1.0f, true);
		}
	}

	std::size_t SocketCount() noexcept
	{
		std::size_t n = 0;
		for (const auto& slot : g_sockets) {
			if (!slot.reagent.empty()) {
				++n;
			}
		}
		return n;
	}

	std::string SocketReagent(std::size_t a_slot)
	{
		if (a_slot >= g_sockets.size()) {
			return {};
		}
		return g_sockets[a_slot].reagent;
	}

	std::string DescribeSockets()
	{
		return SocketLine();
	}

	bool LoadNextSocket()
	{
		return TryLoadNextSocket(Essence::PlayerActor());
	}

	void ClearSockets()
	{
		g_sockets = {};
		QueueHud(MixLine());
	}

	std::string TakeHud()
	{
		return std::move(g_hud);
	}

	bool SphereMode() noexcept
	{
		return g_sphere;
	}

	bool ToggleSphere()
	{
		g_sphere = !g_sphere;
		QueueHud(MixLine());
		return g_sphere;
	}

	void SetSphere(bool a_on)
	{
		if (g_sphere == a_on) {
			return;
		}
		g_sphere = a_on;
		QueueHud(MixLine());
	}

	std::string FuseMode()
	{
		return FuseLabel(g_fuse);
	}

	std::string CycleFuse()
	{
		g_fuse = NextFuse(g_fuse);
		QueueHud(MixLine());
		return FuseLabel(g_fuse);
	}

	void SetFuse(std::string_view a_mode)
	{
		const auto next = ParseFuse(a_mode);
		if (g_fuse == next) {
			return;
		}
		g_fuse = next;
		QueueHud(MixLine());
	}

	bool LauncherEquipped()
	{
		return HoldsLauncher(Essence::PlayerActor());
	}

	std::string DescribeMix()
	{
		return MixLine();
	}

	bool CycleSocket(std::int32_t a_slot)
	{
		if (a_slot < 0) {
			return false;
		}
		return CycleSocketAt(Essence::PlayerActor(), static_cast<std::size_t>(a_slot));
	}

	void ClearSocket(std::int32_t a_slot)
	{
		if (a_slot < 0) {
			return;
		}
		ClearSocketSlot(static_cast<std::size_t>(a_slot));
	}

	bool SetSocketReagent(std::int32_t a_slot, std::string_view a_reagent)
	{
		if (a_slot < 0) {
			return false;
		}
		return SetSocketReagentAt(Essence::PlayerActor(), static_cast<std::size_t>(a_slot), a_reagent);
	}

	std::size_t CandidateCount()
	{
		return UniqueCandidates(Essence::PlayerActor(), g_sockets.size()).size();
	}

	std::string CandidateReagent(std::size_t a_index)
	{
		const auto rows = UniqueCandidates(Essence::PlayerActor(), g_sockets.size());
		if (a_index >= rows.size()) {
			return {};
		}
		return rows[a_index].reagent;
	}

	std::string CandidateName(std::size_t a_index)
	{
		const auto rows = UniqueCandidates(Essence::PlayerActor(), g_sockets.size());
		if (a_index >= rows.size()) {
			return {};
		}
		return FormLabel(rows[a_index].item, rows[a_index].reagent);
	}

	bool HoldsCaster()
	{
		return IsCasterHeld(Essence::PlayerActor());
	}

	std::size_t StoneCount() noexcept
	{
		std::size_t n = 0;
		for (std::size_t i = 0; i < g_stoneSlots && i < kMaxStones; ++i) {
			if (!g_stones[i].edid.empty()) {
				++n;
			}
		}
		return n;
	}

	std::string StoneEdid(std::size_t a_slot)
	{
		if (a_slot >= g_stoneSlots || a_slot >= kMaxStones) {
			return {};
		}
		return g_stones[a_slot].edid;
	}

	std::string DescribeStones()
	{
		return StoneLine();
	}

	bool LoadNextStone()
	{
		return TryLoadNextStone();
	}

	void ClearStones()
	{
		g_stones = {};
		QueueHud(StoneLine());
	}

	bool CycleStone(std::int32_t a_slot)
	{
		if (a_slot < 0) {
			return false;
		}
		return CycleStoneAt(static_cast<std::size_t>(a_slot));
	}

	void ClearStone(std::int32_t a_slot)
	{
		if (a_slot < 0) {
			return;
		}
		const auto slot = static_cast<std::size_t>(a_slot);
		if (slot >= g_stoneSlots || slot >= kMaxStones) {
			return;
		}
		g_stones[slot] = {};
		QueueHud(StoneLine());
	}

	bool SetStone(std::int32_t a_slot, std::string_view a_edid)
	{
		if (a_slot < 0) {
			return false;
		}
		return SetStoneAt(static_cast<std::size_t>(a_slot), a_edid);
	}

	std::size_t StoneCandidateCount()
	{
		return UniqueStones(g_stoneSlots).size();
	}

	std::string StoneCandidate(std::size_t a_index)
	{
		const auto rows = UniqueStones(g_stoneSlots);
		if (a_index >= rows.size()) {
			return {};
		}
		return rows[a_index].edid;
	}
}
