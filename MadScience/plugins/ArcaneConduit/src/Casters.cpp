#include "Util/BusPlan.h"
#include "Util/Jobs.h"
#include "Casters.h"

#include "Config.h"
#include "Conduit.h"
#include "Essence.h"
#include "Spells.h"
#include "Targeting.h"
#include "Templates.h"

#include "Util/FormLookup.h"
#include "Util/ProcessActors.h"
#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSContainer.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/ProcessLists.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <memory>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::Casters
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;

		struct GunState
		{
			std::int32_t lastAmmo{ -1 };
		};

		std::unordered_map<std::uint32_t, std::string> g_given;
		std::unordered_map<std::uint32_t, GunState>    g_guns;
		std::unordered_map<std::uint32_t, float>       g_xenoCool;
		std::unordered_map<std::uint32_t, std::string> g_compileKey;
		std::unordered_map<std::uint32_t, Grid::CompiledSpell> g_compiled;
		std::unordered_set<std::uint32_t>              g_warned;
		bool                                           g_dirty{ false };

		[[nodiscard]] std::string Fold(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0) {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] const char* EditorID(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return nullptr;
			}
			const auto* edid = a_form->GetFormEditorID();
			return edid && edid[0] ? edid : nullptr;
		}

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		[[nodiscard]] bool IsPlayer(RE::Actor* a_actor)
		{
			return a_actor && a_actor == Essence::PlayerActor();
		}

		[[nodiscard]] bool HasKeyword(RE::Actor* a_actor, std::string_view a_keyword)
		{
			if (!a_actor || a_keyword.empty()) {
				return false;
			}
			if (auto* npc = a_actor->GetNPC(); npc && npc->HasKeyword(a_keyword)) {
				return true;
			}
			return false;
		}

		[[nodiscard]] fs::path PluginFolder()
		{
			char path[MAX_PATH]{};
			HMODULE module = nullptr;
			if (GetModuleHandleExA(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCSTR>(&PluginFolder),
					&module) &&
			    GetModuleFileNameA(module, path, MAX_PATH)) {
				return fs::path(path).parent_path();
			}
			return {};
		}

		[[nodiscard]] fs::path DataRoot()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "ArcaneConduit";
			}
			return PluginFolder() / "ArcaneConduit";
		}

		[[nodiscard]] fs::path CharacterDir()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			const auto id = mgr ? mgr->currentPlayerID : 0;
			if (id == 0) {
				return {};
			}
			return DataRoot() / "Saves" / std::format("{:016X}", id);
		}

		[[nodiscard]] fs::path KitsPath()
		{
			const auto dir = CharacterDir();
			if (dir.empty()) {
				return {};
			}
			return dir / "casters.json";
		}

		[[nodiscard]] RE::TESForm* ConduitWeapon()
		{
			return SFCF::Forms::ByEditorID(Config::Get().ConduitWeapon());
		}

		[[nodiscard]] RE::TESForm* EssenceAmmo()
		{
			return SFCF::Forms::ByEditorID(Config::Get().EssenceAmmo());
		}

		[[nodiscard]] std::int32_t AmmoCount(RE::Actor* a_actor)
		{
			auto* ammo = EssenceAmmo();
			if (!a_actor || !ammo) {
				return 0;
			}
			std::int32_t count = 0;
			const auto   id = ammo->GetFormID();
			a_actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object || a_item.object->GetFormID() != id) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				for (const auto& stack : a_item.stacks) {
					count += static_cast<std::int32_t>(stack.count);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return count;
		}

		[[nodiscard]] std::string MappedKit(std::string_view a_editorID)
		{
			if (a_editorID.empty()) {
				return {};
			}
			const auto& map = Config::Get().CasterTemplates();
			const auto  it = map.find(Fold(a_editorID));
			return it != map.end() ? it->second : std::string{};
		}

		[[nodiscard]] std::string DefaultKit(RE::Actor* a_actor, bool a_xeno)
		{
			if (!a_actor) {
				return {};
			}
			if (auto* npc = a_actor->GetNPC()) {
				if (const auto* edid = EditorID(npc)) {
					if (auto kit = MappedKit(edid); !kit.empty()) {
						return kit;
					}
				}
				if (auto* race = npc->GetRace()) {
					if (const auto* edid = EditorID(race)) {
						if (auto kit = MappedKit(edid); !kit.empty()) {
							return kit;
						}
					}
				}
			}
			for (const auto& keyword : Config::Get().XenoKeywords()) {
				if (HasKeyword(a_actor, keyword)) {
					if (auto kit = MappedKit(keyword); !kit.empty()) {
						return kit;
					}
				}
			}
			return a_xeno ? Config::Get().DefaultXenoTemplate() : Config::Get().DefaultCasterTemplate();
		}

		void TickEssence(RE::Actor* a_actor, float a_seconds)
		{
			if (!a_actor || a_seconds <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float ceiling = Essence::Max(a_actor);
			const float cap = ceiling * std::clamp(cfg.PassiveCap(), 0.15f, 1.0f);
			const float current = Essence::Get(a_actor);
			if (current >= cap) {
				return;
			}
			const float rate = std::max(cfg.CasterRegen(), cfg.GridRecharge()) * Essence::RegenMultiplier(a_actor);
			Essence::Set(a_actor, std::min(current + rate * a_seconds, cap));
		}

		void VisitHigh(const std::function<void(RE::Actor*)>& a_fn)
		{
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kHighAndMiddleHigh, a_fn);
		}

		void PollGun(RE::Actor* a_actor)
		{
			const auto id = IdOf(a_actor);
			if (!id) {
				return;
			}
			auto& state = g_guns[id];
			if (!HoldsConduit(a_actor)) {
				state.lastAmmo = AmmoCount(a_actor);
				return;
			}

			const auto ammo = AmmoCount(a_actor);
			if (state.lastAmmo < 0) {
				state.lastAmmo = ammo;
				return;
			}
			if (ammo < state.lastAmmo) {
				(void)Spells::Cast(a_actor);
				Essence::RebateEnergyCell(a_actor);
				state.lastAmmo = AmmoCount(a_actor);
				return;
			}
			state.lastAmmo = ammo;
		}

		// --- Caster planning on worker threads ---------------------------------
		//
		// Snapshot / plan / apply (the Qud ThreadedAI shape, on SFCF::BusPlan):
		//   main tick  : every kPlanInterval copy plain data — who casts, at whom,
		//                where everyone nearby stands. No TES pointers leave here.
		//   worker     : score each caster's shot (crowd around the target, allies
		//                or the caster itself inside the blast, range) and decide
		//                cast now / hold, and how soon to go again.
		//   main tick  : the result event stores the decisions by FormID. PollXeno
		//                still checks the live actor before every cast, so a stale
		//                decision can at worst delay or allow one ordinary cast.
		// A load or place change drops the result (Bus era). With no fresh plan
		// (workers off, first half second) casters behave exactly as before.
		using PlanClock = std::chrono::steady_clock;

		struct PlanActor
		{
			std::uint32_t id;
			float         x, y, z;
			bool          ally;  // another caster
		};

		struct PlanCaster
		{
			std::uint32_t id;
			std::uint32_t target;
			float         x, y, z;
			float         tx, ty, tz;
		};

		struct PlanDecision
		{
			std::uint32_t caster;
			std::uint32_t target;
			bool          cast;
			float         intervalScale;
		};

		struct PlanBatch : SFCF::BusPlan::BatchBase
		{
			std::vector<PlanCaster>   casters;
			std::vector<PlanActor>    actors;
			std::vector<PlanDecision> out;  // written by the worker only
		};

		struct Plan
		{
			std::uint32_t         target;
			std::uint64_t         era;
			bool                  cast{ true };
			float                 intervalScale{ 1.0f };
			PlanClock::time_point at{};
		};

		constexpr float kPlanInterval = 0.4f;   // seconds between snapshots
		constexpr float kPlanFresh = 1.5f;      // a decision older than this is ignored
		constexpr float kBlast = 6.0f;          // metres: what one cast is assumed to catch
		constexpr float kMaxRange = 70.0f;      // metres: beyond this a cast is wasted
		constexpr float kMaxHoldFactor = 2.5f;  // never hold longer than this x XenoInterval
		constexpr auto  kPlanTopic = "AI.Caster.Plan.Result";

		std::unordered_map<std::uint32_t, Plan>                      g_plans;    // tick thread
		std::unordered_map<std::uint32_t, float>                     g_held;     // tick thread
		float            g_planTimer{ 0.0f };
		std::uint64_t    g_planBatches{ 0 };
		std::uint64_t    g_planCast{ 0 };
		std::uint64_t    g_planHold{ 0 };
		std::uint64_t    g_planLogged{ 0 };

		// Worker thread. Pure function of the snapshot.
		void PlanOnWorker(PlanBatch& a_batch)
		{
			const float blast2 = kBlast * kBlast;
			a_batch.out.reserve(a_batch.casters.size());
			for (const auto& c : a_batch.casters) {
				const float dx = c.tx - c.x;
				const float dy = c.ty - c.y;
				const float dz = c.tz - c.z;
				const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

				int crowd = 0;    // non-allies the cast would catch, target included
				int friendly = 0; // other casters inside the blast
				for (const auto& a : a_batch.actors) {
					if (a.id == c.id) {
						continue;
					}
					const float ax = a.x - c.tx;
					const float ay = a.y - c.ty;
					const float az = a.z - c.tz;
					if (ax * ax + ay * ay + az * az > blast2) {
						continue;
					}
					a.ally ? ++friendly : ++crowd;
				}
				crowd = (std::max)(crowd, 1);

				float score = 1.0f + 0.35f * static_cast<float>(crowd - 1) - 0.6f * static_cast<float>(friendly);
				if (dist < kBlast * 0.6f) {
					score -= 0.8f;  // the caster stands in its own blast
				}
				if (dist > kMaxRange) {
					score -= 1.0f;
				}
				PlanDecision d;
				d.caster = c.id;
				d.target = c.target;
				d.cast = score >= 0.75f;
				// A crowd is worth pressing; a lone, awkward shot can wait a little.
				d.intervalScale = std::clamp(1.15f - 0.15f * static_cast<float>(crowd), 0.6f, 1.3f);
				a_batch.out.push_back(d);
			}
		}

		void ApplyPlan(PlanBatch& batch)
		{
			const auto now = PlanClock::now();
			std::erase_if(g_plans, [&](const auto& kv) { return now - kv.second.at > std::chrono::seconds(30); });
			for (const auto& d : batch.out) {
				g_plans[d.caster] = Plan{ d.target, batch.era, d.cast, d.intervalScale, batch.made };
				d.cast ? ++g_planCast : ++g_planHold;
			}
			++g_planBatches;
			if (g_planBatches == 1 || g_planBatches - g_planLogged >= 250) {
				g_planLogged = g_planBatches;
				const auto ms = std::chrono::duration<float, std::milli>(now - batch.made).count();
				REX::INFO("[CasterPlan] {} plan batch(es) computed on worker threads ({} cast, {} hold decisions); "
						  "last: {} caster(s), {} actor(s), {:.1f} ms from snapshot to decision.",
					g_planBatches, g_planCast, g_planHold, batch.casters.size(), batch.actors.size(), ms);
			}
		}

		SFCF::BusPlan::Planner<PlanBatch> g_planner{ kPlanTopic, &PlanOnWorker, &ApplyPlan };

		[[nodiscard]] const Plan* FreshPlan(std::uint32_t a_id, std::uint32_t a_target)
		{
			const auto it = g_plans.find(a_id);
			if (it == g_plans.end() || it->second.target != a_target || it->second.era != SFCF::Bus::Era()) {
				return nullptr;
			}
			const auto age = std::chrono::duration<float>(PlanClock::now() - it->second.at).count();
			return age <= kPlanFresh ? &it->second : nullptr;
		}

		void PollXeno(RE::Actor* a_actor, float a_seconds)
		{
			if (HoldsConduit(a_actor)) {
				return;
			}
			if (!a_actor->IsInCombat()) {
				return;
			}
			auto* target = Targeting::CombatTarget(a_actor);
			if (!target || target->IsDead()) {
				return;
			}

			const auto id = IdOf(a_actor);
			auto&      cool = g_xenoCool[id];
			cool -= a_seconds;
			if (cool > 0.0f) {
				return;
			}
			// The worker's verdict on this shot. Holding is bounded so a caster
			// can never be planned into silence.
			float      scale = 1.0f;
			const auto interval = Config::Get().XenoInterval();
			if (const auto* plan = FreshPlan(id, IdOf(target))) {
				scale = plan->intervalScale;
				auto& held = g_held[id];
				if (!plan->cast && held < interval * kMaxHoldFactor) {
					held += a_seconds;
					return;
				}
				held = 0.0f;
			}
			if (Spells::Cast(a_actor)) {
				cool = interval * scale;
			} else {
				cool = std::min(0.75f, Config::Get().XenoInterval() * 0.35f);
			}
		}
	}

	void Init()
	{
		g_guns.clear();
		g_xenoCool.clear();
		g_planner.Reset();
		g_plans.clear();
		g_held.clear();
		g_compileKey.clear();
		g_compiled.clear();
		g_warned.clear();
		Restore();
		SFCF::RefrSidecar::RegisterInvalidate([]() {
			g_planner.Reset();
			g_plans.clear();
			g_held.clear();
			g_guns.clear();
			g_xenoCool.clear();
			g_compileKey.clear();
			g_compiled.clear();
			g_warned.clear();
		});
		SFCF::RefrSidecar::RegisterRebind([]() { Restore(); });
		REX::INFO("[Casters] NPC / companion / xeno casters ready.");
	}

	void Flush()
	{
		if (!g_dirty) {
			return;
		}
		const auto path = KitsPath();
		if (path.empty()) {
			return;
		}
		json kits = json::object();
		for (const auto& [id, kit] : g_given) {
			if (!kit.empty()) {
				kits[SFCF::RefrSidecar::ToHex(id)] = kit;
			}
		}
		json doc{
			{ "schema", "arcane-conduit-casters" },
			{ "version", 1 },
			{ "kits", kits },
		};
		std::error_code ec;
		fs::create_directories(path.parent_path(), ec);
		std::ofstream out(path);
		if (!out) {
			REX::WARN("[Casters] could not write {}", path.string());
			return;
		}
		out << doc.dump(2);
		g_dirty = false;
	}

	void Restore()
	{
		g_given.clear();
		g_compileKey.clear();
		g_compiled.clear();
		const auto path = KitsPath();
		if (path.empty()) {
			return;
		}
		std::ifstream in(path);
		if (!in) {
			return;
		}
		try {
			auto doc = json::parse(in);
			if (!doc.contains("kits") || !doc["kits"].is_object()) {
				return;
			}
			for (auto it = doc["kits"].begin(); it != doc["kits"].end(); ++it) {
				if (!it.value().is_string()) {
					continue;
				}
				const auto id = SFCF::RefrSidecar::Parse(it.key());
				if (id) {
					g_given[id] = it.value().get<std::string>();
				}
			}
			REX::INFO("[Casters] loaded {} given kit(s).", g_given.size());
		} catch (const std::exception& ex) {
			REX::WARN("[Casters] casters.json rejected: {}", ex.what());
		}
	}

	void Clear()
	{
		Flush();
		g_guns.clear();
		g_xenoCool.clear();
		g_compileKey.clear();
		g_compiled.clear();
		g_warned.clear();
	}

	bool HoldsConduit(RE::Actor* a_actor)
	{
		auto* weapon = ConduitWeapon();
		if (!a_actor || !weapon) {
			return false;
		}
		bool held = false;
		const auto id = weapon->GetFormID();
		a_actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& a_item) {
			if (a_item.object && a_item.object->GetFormID() == id && a_item.IsEquipped()) {
				held = true;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		return held;
	}

	bool IsXeno(RE::Actor* a_actor)
	{
		if (!a_actor || IsPlayer(a_actor)) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (HasKeyword(a_actor, cfg.XenoKeyword())) {
			return true;
		}
		for (const auto& keyword : cfg.XenoKeywords()) {
			if (HasKeyword(a_actor, keyword)) {
				return true;
			}
		}
		if (auto* npc = a_actor->GetNPC()) {
			if (const auto* edid = EditorID(npc); edid && !MappedKit(edid).empty()) {
				return true;
			}
			if (auto* race = npc->GetRace()) {
				if (const auto* edid = EditorID(race); edid && !MappedKit(edid).empty()) {
					return true;
				}
			}
		}
		return false;
	}

	bool IsCaster(RE::Actor* a_actor)
	{
		if (!a_actor || IsPlayer(a_actor) || a_actor->IsDead()) {
			return false;
		}
		if (!Config::Get().CastersEnabled()) {
			return false;
		}
		const auto id = IdOf(a_actor);
		if (id && g_given.contains(id)) {
			return true;
		}
		if (HoldsConduit(a_actor)) {
			return true;
		}
		if (HasKeyword(a_actor, Config::Get().CasterKeyword())) {
			return true;
		}
		return IsXeno(a_actor);
	}

	std::string EncodeCurrent()
	{
		return Templates::EncodeCurrent();
	}

	bool Give(RE::Actor* a_actor, std::string_view a_kit)
	{
		if (!a_actor || IsPlayer(a_actor) || a_kit.empty()) {
			return false;
		}
		Grid::LayoutSnapshot layout;
		auto parsed = Templates::DecodeKit(a_kit, layout);
		if (!parsed.ok) {
			REX::WARN("[Casters] give rejected: {}", parsed.error);
			return false;
		}
		std::string stored{ a_kit };
		if (!stored.empty() && stored.front() == '{') {
			stored = Templates::EncodeLayout(layout, "given");
		}
		const auto id = IdOf(a_actor);
		g_given[id] = stored;
		g_compileKey.erase(id);
		g_compiled.erase(id);
		g_dirty = true;
		Flush();
		if (Config::Get().Verbose()) {
			REX::INFO("[Casters] gave kit to {:08X} ({} chars).", id, stored.size());
		}
		return true;
	}

	bool GiveCurrent(RE::Actor* a_actor)
	{
		return Give(a_actor, EncodeCurrent());
	}

	bool ClearKit(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return false;
		}
		const auto id = IdOf(a_actor);
		const auto erased = g_given.erase(id) > 0;
		g_compileKey.erase(id);
		g_compiled.erase(id);
		if (erased) {
			g_dirty = true;
			Flush();
		}
		return erased;
	}

	std::string Kit(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return {};
		}
		const auto id = IdOf(a_actor);
		if (auto it = g_given.find(id); it != g_given.end()) {
			return it->second;
		}
		return DefaultKit(a_actor, IsXeno(a_actor));
	}

	Grid::CompiledSpell Compile(RE::Actor* a_actor)
	{
		Grid::CompiledSpell empty;
		if (!a_actor) {
			empty.error = "no caster";
			return empty;
		}
		const auto kit = Kit(a_actor);
		if (kit.empty()) {
			empty.error = "no caster kit";
			return empty;
		}
		const auto id = IdOf(a_actor);
		if (auto it = g_compiled.find(id); it != g_compiled.end()) {
			if (g_compileKey[id] == kit) {
				return it->second;
			}
		}

		Grid::LayoutSnapshot layout;
		auto parsed = Templates::DecodeKit(kit, layout);
		if (!parsed.ok) {
			empty.error = parsed.error;
			if (g_warned.insert(id).second) {
				REX::WARN("[Casters] {:08X} kit failed: {}", id, parsed.error);
			}
			return empty;
		}

		auto compiled = Grid::CompileLayoutBank(layout, layout.activeBank);
		g_compileKey[id] = kit;
		g_compiled[id] = compiled;
		return compiled;
	}

	void Update(float a_seconds)
	{
		const auto& cfg = Config::Get();
		if (!cfg.Enabled() || !cfg.CastersEnabled()) {
			return;
		}

		// Snapshot for the worker-thread planner, a few times a second.
		std::shared_ptr<PlanBatch> snap;
		g_planTimer -= a_seconds;
		if (g_planTimer <= 0.0f && SFCF::Jobs::Enabled()) {
			g_planTimer = kPlanInterval;
			snap = std::make_shared<PlanBatch>();
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const auto pos = player->GetPosition();
				snap->actors.push_back({ IdOf(player), pos.x, pos.y, pos.z, false });
			}
		}

		std::uint32_t live = 0;
		const auto    cap = std::max<std::uint32_t>(1, cfg.MaxLiveCasters());
		VisitHigh([&](RE::Actor* actor) {
			const bool caster = IsCaster(actor);
			if (snap) {
				const auto pos = actor->GetPosition();
				snap->actors.push_back({ IdOf(actor), pos.x, pos.y, pos.z, caster });
			}
			if (live >= cap || !caster) {
				return;
			}
			++live;
			TickEssence(actor, a_seconds);
			if (HoldsConduit(actor)) {
				PollGun(actor);
			} else {
				if (snap && actor->IsInCombat()) {
					if (auto* target = Targeting::CombatTarget(actor)) {
						const auto pos = actor->GetPosition();
						const auto tpos = target->GetPosition();
						snap->casters.push_back({ IdOf(actor), IdOf(target), pos.x, pos.y, pos.z, tpos.x, tpos.y, tpos.z });
					}
				}
				PollXeno(actor, a_seconds);
			}
		});
		if (snap && !snap->casters.empty()) {
			g_planner.Submit(std::move(snap));
		}
	}
}
