#include "SummonTames.h"

#include "DynamicFormsEngine.h"
#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"
#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <Windows.h>

namespace ARC::SummonTames
{
	namespace
	{
		namespace fs = std::filesystem;

		// TESNPC layout, 1.16.244 (tools/re/out/flux-npc-copy.txt, flux-acbs-copy.txt):
		// TESActorBaseData at +0xE8, ACBS flags u32 at +0xF0, level u16 at +0xF6.
		constexpr std::size_t   kFlags = 0xF0;
		constexpr std::size_t   kLevel = 0xF6;
		constexpr std::uint32_t kUnique = 1u << 5;

		struct Tier
		{
			float level{ 10.f }, health{ 120.f }, damage{ 1.f }, armor{ 0.f }, essence{ 0.f };
		};
		struct Creature
		{
			int  tier{ 1 };
			bool clone{ true };
		};
		struct Table
		{
			std::vector<std::uint16_t>                classes{ 5, 10, 20, 30, 40, 60, 80, 100 };
			float                                     lo{ .25f }, hi{ 3.f }, exponent{ 1.5f };
			std::map<int, Tier>                       tiers;
			std::unordered_map<std::string, float>    spells;
			std::unordered_map<std::string, Creature> creatures;
		};

		std::mutex g_lock;
		bool       g_loaded{ false };
		Table      g_table;
		// (source form id << 16 | level) -> copy id; copy id -> source form id.
		std::unordered_map<std::uint64_t, std::uint32_t> g_copies;
		std::unordered_map<std::uint32_t, std::uint32_t> g_source;

		fs::path Here()
		{
			HMODULE self = nullptr;
			if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&Here), &self) || !self)
				return {};
			wchar_t buf[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(self, buf, MAX_PATH);
			return n > 0 && n < MAX_PATH ? fs::path(std::wstring(buf, n)).parent_path() : fs::path{};
		}

		fs::path GameRoot()
		{
			wchar_t buf[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, buf, MAX_PATH);
			return n > 0 && n < MAX_PATH ? fs::path(std::wstring(buf, n)).parent_path() : fs::path{};
		}

		void Load()
		{
			g_loaded = true;
			g_table = {};
			fs::path path = Here() / "MadScience" / "SummonTames.json";
			if (!fs::exists(path))
				path = GameRoot() / "ArcaneConduit" / "spells" / "SummonTames.json";
			std::ifstream in(path);
			if (!in) {
				REX::WARN("[FluxTames] SummonTames.json missing; summons keep their own records and stats.");
				return;
			}
			try {
				nlohmann::json doc;
				in >> doc;
				if (doc.contains("levelClasses")) {
					g_table.classes.clear();
					for (const auto& v : doc["levelClasses"]) g_table.classes.push_back(v.get<std::uint16_t>());
					std::ranges::sort(g_table.classes);
				}
				if (const auto& r = doc.value("powerRange", nlohmann::json::array()); r.size() == 2) {
					g_table.lo = r[0].get<float>();
					g_table.hi = r[1].get<float>();
				}
				g_table.exponent = doc.value("essenceExponent", g_table.exponent);
				for (const auto& [k, v] : doc.value("tiers", nlohmann::json::object()).items()) {
					Tier t;
					t.level = v.value("level", t.level);
					t.health = v.value("health", t.health);
					t.damage = v.value("damage", t.damage);
					t.armor = v.value("armor", t.armor);
					t.essence = v.value("essence", t.essence);
					g_table.tiers[std::stoi(k)] = t;
				}
				for (const auto& [k, v] : doc.value("spells", nlohmann::json::object()).items())
					g_table.spells[k] = v.get<float>();
				for (const auto& [k, v] : doc.value("creatures", nlohmann::json::object()).items())
					g_table.creatures[k] = Creature{ v.value("tier", 1), v.value("clone", true) };
				REX::INFO("[FluxTames] {}: {} creatures, {} tiers, {} spell powers.", path.string(), g_table.creatures.size(),
					g_table.tiers.size(), g_table.spells.size());
			} catch (const std::exception& e) {
				REX::WARN("[FluxTames] {}: {}", path.string(), e.what());
				g_table = {};
			}
		}

		std::uint16_t ReadLevel(const RE::TESNPC* a_npc)
		{
			std::uint16_t v{};
			std::memcpy(&v, reinterpret_cast<const std::byte*>(a_npc) + kLevel, sizeof v);
			return v;
		}
	}

	Plan For(std::string_view a_key, std::string_view a_npc, float a_castMult)
	{
		std::scoped_lock guard(g_lock);
		if (!g_loaded) Load();
		Plan p;
		const auto c = g_table.creatures.find(std::string(a_npc));
		if (c == g_table.creatures.end()) return p;
		const auto t = g_table.tiers.find(c->second.tier);
		if (t == g_table.tiers.end()) return p;
		const auto s = g_table.spells.find(std::string(a_key));
		const float spell = s == g_table.spells.end() ? 1.f : s->second;
		const float mult = std::isfinite(a_castMult) && a_castMult > 0.f ? a_castMult : 1.f;
		p.power = std::clamp(spell * mult, g_table.lo, g_table.hi);
		const float want = t->second.level * p.power;
		p.level = g_table.classes.empty() ? static_cast<std::uint16_t>(want) : g_table.classes.front();
		for (const auto cls : g_table.classes)
			if (cls <= want) p.level = cls;
		p.health = t->second.health * p.power;
		p.damage = t->second.damage * p.power;
		p.armor = t->second.armor * p.power;
		p.essence = t->second.essence * std::pow(p.power, g_table.exponent);
		p.clone = c->second.clone;
		p.valid = true;
		return p;
	}

	RE::TESNPC* BaseFor(RE::TESNPC* a_source, const Plan& a_plan)
	{
		if (!a_source || !a_plan.valid || !a_plan.clone || !a_plan.level) return a_source;
		std::scoped_lock guard(g_lock);
		const auto src = static_cast<std::uint32_t>(a_source->GetFormID());
		const auto key = (static_cast<std::uint64_t>(src) << 16) | a_plan.level;
		if (const auto it = g_copies.find(key); it != g_copies.end()) {
			if (auto* known = RE::TESForm::LookupByID<RE::TESNPC>(it->second); known && ReadLevel(known) == a_plan.level)
				return known;
			g_source.erase(it->second);
			g_copies.erase(it);
		}
		// Layout guard: the level read from the source must look like an ACBS level.
		const auto own = ReadLevel(a_source);
		if (own == 0 || own > 255) {
			REX::WARN("[FluxTames] {:08X} reads level {} at +{:X}; layout unexpected, no copies made.", src, own, kLevel);
			return a_source;
		}
		std::string why;
		if (!SFCF::DynamicForms::Engine::Probe(why)) {
			REX::WARN("[FluxTames] dynamic forms unavailable ({}); summon keeps its record.", why);
			return a_source;
		}
		auto* copy = static_cast<RE::TESNPC*>(SFCF::DynamicForms::Engine::CloneTemporary(a_source));
		if (!copy || ReadLevel(copy) != own) {
			REX::WARN("[FluxTames] copy of {:08X} failed; summon keeps its record.", src);
			return a_source;
		}
		auto* bytes = reinterpret_cast<std::byte*>(copy);
		std::memcpy(bytes + kLevel, &a_plan.level, sizeof a_plan.level);
		std::uint32_t flags{};
		std::memcpy(&flags, bytes + kFlags, sizeof flags);
		flags &= ~kUnique;  // Xeno Master refuses unique bases
		std::memcpy(bytes + kFlags, &flags, sizeof flags);
		const auto id = static_cast<std::uint32_t>(copy->GetFormID());
		g_copies[key] = id;
		g_source[id] = src;
		REX::INFO("[FluxTames] copy {:08X} of {:08X}: level {} -> {}.", id, src, own, a_plan.level);
		return copy;
	}

	RE::TESNPC* SourceOf(RE::TESNPC* a_npc)
	{
		if (!a_npc) return nullptr;
		std::scoped_lock guard(g_lock);
		const auto it = g_source.find(static_cast<std::uint32_t>(a_npc->GetFormID()));
		if (it == g_source.end()) return a_npc;
		auto* src = RE::TESForm::LookupByID<RE::TESNPC>(it->second);
		return src ? src : a_npc;
	}

	void Apply(RE::Actor* a_body, const Plan& a_plan)
	{
		if (!a_body || !a_plan.valid) return;
		// By EditorID: CommonLibSF's ActorValue singleton offsets are not verified on 1.16.244.
		static auto* health = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("Health");
		static auto* damage = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("AttackDamageMult");
		static auto* resist = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("DamageResist");
		if (health && a_plan.health > 0.f) {
			a_body->SetBaseActorValue(*health, a_plan.health);
			a_body->RestoreActorValue(*health, a_plan.health * 4.f);
		}
		if (damage) a_body->SetBaseActorValue(*damage, a_plan.damage);
		if (resist && a_plan.armor > 0.f) a_body->ModBaseActorValue(*resist, a_plan.armor);
		const auto* npc = a_body->GetNPC();
		REX::INFO("[FluxTames] {:08X} base {:08X} (level {}): power {:.2f}, class {}, health {:.0f} (now {:.0f}), damage x{:.2f} ({}), armour +{:.0f} ({}).",
			static_cast<std::uint32_t>(a_body->GetFormID()), npc ? static_cast<std::uint32_t>(npc->GetFormID()) : 0u,
			npc ? ReadLevel(npc) : 0, a_plan.power, a_plan.level, a_plan.health,
			health ? a_body->GetActorValue(*health) : -1.f, a_plan.damage, damage ? "set" : "no AV", a_plan.armor,
			resist ? "set" : "no AV");
	}

	void Reload()
	{
		std::scoped_lock guard(g_lock);
		g_loaded = false;
	}
}
