#include "VolatileCorpse.h"

#include "Audio.h"
#include "Config.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/E/EffectItem.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace ARC::VolatileCorpse
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Settings
		{
			bool          enabled{ true };
			float         primeSeconds{ 8.0f };
			float         fuse{ 0.6f };
			float         baseDamage{ 25.0f };
			float         energyShare{ 0.5f };
			float         humanMass{ 0.0f };  // 0 = [Chain] default mass
			float         maxSize{ 4.0f };
			float         baseRadius{ 3.0f };  // m
			std::uint32_t maxChain{ 2 };
			std::string   explosion{ "Arc_Expl_Fireburst" };
			std::unordered_map<std::string, std::string> byMaterial;
		};

		// The spells a rune-carrying branch just fired: what they hit gets primed.
		struct Armed
		{
			std::vector<const RE::SpellItem*> spells;
			RE::TESFormID                     caster{ 0 };
			std::string                       material;
			float                             energy{ 0.0f };
			std::uint32_t                     generation{ 0 };
			Clock::time_point                 until{};
		};

		struct Primed
		{
			RE::TESFormID     caster{ 0 };
			std::string       material;
			float             energy{ 0.0f };
			std::uint32_t     generation{ 0 };
			Clock::time_point until{};
			float             fuse{ -1.0f };  // < 0 until the body is dead
		};

		std::mutex                                g_lock;
		Settings                                  g_cfg;
		bool                                      g_init{ false };
		std::vector<Armed>                        g_armed;
		std::unordered_map<RE::TESFormID, Primed> g_primed;
		std::uint32_t                             g_blastGeneration{ 0 };  // > 0 while a corpse blast applies damage
		std::uint32_t                             g_logged{ 0 };

		std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		void LoadLocked()
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			Settings   s;
			s.enabled = ini.GetBool("VolatileCorpse", "bEnabled", s.enabled);
			s.primeSeconds = std::clamp(ini.GetFloat("VolatileCorpse", "fPrimeSeconds", s.primeSeconds), 0.5f, 60.0f);
			s.fuse = std::clamp(ini.GetFloat("VolatileCorpse", "fFuse", s.fuse), 0.0f, 10.0f);
			s.baseDamage = std::clamp(ini.GetFloat("VolatileCorpse", "fBaseDamage", s.baseDamage), 0.0f, 2000.0f);
			s.energyShare = std::clamp(ini.GetFloat("VolatileCorpse", "fEnergyShare", s.energyShare), 0.0f, 5.0f);
			s.humanMass = std::max(0.0f, ini.GetFloat("VolatileCorpse", "fHumanMass", s.humanMass));
			s.maxSize = std::clamp(ini.GetFloat("VolatileCorpse", "fMaxSize", s.maxSize), 1.0f, 10.0f);
			s.baseRadius = std::clamp(ini.GetFloat("VolatileCorpse", "fBaseRadius", s.baseRadius), 0.5f, 30.0f);
			s.maxChain = static_cast<std::uint32_t>(std::clamp<std::uint64_t>(ini.GetUInt("VolatileCorpse", "uMaxChain", s.maxChain), 0, 8));
			s.explosion = ini.GetString("VolatileCorpse", "sExplosion", s.explosion);
			for (const auto& [key, value] : ini.GetSectionPairs("VolatileCorpse")) {
				const auto k = Lower(key);
				if (k.starts_with("expl.") && !value.empty()) {
					s.byMaterial[k.substr(5)] = value;
				}
			}
			g_cfg = std::move(s);
			g_init = true;
		}

		void EnsureLocked()
		{
			if (!g_init) {
				LoadLocked();
			}
		}

		[[nodiscard]] float Magnitude(const RE::SpellItem* a_spell)
		{
			float total = 0.0f;
			if (a_spell) {
				for (auto* e : a_spell->listOfEffects) {
					if (e) {
						total += std::max(0.0f, e->data.magnitude);
					}
				}
			}
			return total;
		}

		[[nodiscard]] float SizeFactor(RE::Actor* a_body)
		{
			const float human = g_cfg.humanMass > 0.0f ? g_cfg.humanMass : std::max(1.0f, Config::Get().ChainDefaultMass());
			const float ratio = Kinetics::MassOf(a_body) / human;
			const float band = ratio < 0.5f ? 0.4f : ratio < 1.6f ? 1.0f : ratio < 3.0f ? 2.0f : 3.0f;
			return std::min(band, g_cfg.maxSize);
		}

		[[nodiscard]] std::uint32_t ExplosionFor(const std::string& a_material)
		{
			std::string edid = g_cfg.explosion;
			if (!a_material.empty()) {
				const auto grade = Lower(VisualFx::GradeAlias(a_material));
				for (const auto& key : { grade, Lower(a_material) }) {
					if (const auto it = g_cfg.byMaterial.find(key); it != g_cfg.byMaterial.end()) {
						edid = it->second;
						break;
					}
				}
			}
			const auto* form = edid.empty() ? nullptr : SFCF::Forms::ByEditorID(edid);
			return form ? form->GetFormID() : 0u;
		}

		void Detonate(RE::Actor* a_body, const Primed& a_p)
		{
			auto* caster = a_p.caster ? RE::TESForm::LookupByID<RE::Actor>(a_p.caster) : nullptr;
			const float size = SizeFactor(a_body);
			const float damage = (g_cfg.baseDamage + a_p.energy * g_cfg.energyShare) * size;
			const float radius = g_cfg.baseRadius * std::sqrt(size);
			const auto  at = a_body->GetPosition();

			if (const auto expl = ExplosionFor(a_p.material)) {
				(void)VmBridge::PlaceExplosion(expl, a_body);
			}
			Audio::Play("repair_dump", at, false);

			std::uint32_t hit = 0;
			{
				// Bodies this blast kills may prime in turn (chain), one generation on.
				g_blastGeneration = a_p.generation + 1;
				for (auto* victim : Targeting::ActorsNearPoint(a_body, at, radius, a_body)) {
					if (!victim || victim->IsDead() || victim == caster) {
						continue;
					}
					if (caster && !victim->IsHostileToActor(caster)) {
						continue;  // the blast spares the caster's side
					}
					const float share = 1.0f - std::clamp(at.GetDistance(victim->GetPosition()) / radius, 0.0f, 0.85f);
					Kinetics::ApplyDamage(victim, damage * share);
					if (caster && a_p.generation + 1 <= g_cfg.maxChain) {
						auto& next = g_primed[victim->GetFormID()];
						next.caster = a_p.caster;
						next.material = a_p.material;
						next.energy = a_p.energy * 0.5f;
						next.generation = a_p.generation + 1;
						next.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(g_cfg.primeSeconds * 1000.0f));
					}
					++hit;
				}
				g_blastGeneration = 0;
			}
			if (g_logged++ < 10) {
				REX::INFO("[VolatileCorpse] {:08X} detonated: size x{:.1f}, {:.0f} damage over {:.1f} m, {} body(ies) hit (generation {}).",
					a_body->GetFormID(), size, damage, radius, hit, a_p.generation);
			}
		}

		void Tick()
		{
			static auto last = Clock::now();
			const auto  now = Clock::now();
			const float dt = std::chrono::duration<float>(now - last).count();
			last = now;
			if (dt <= 0.0f || dt > 0.5f) {
				return;
			}
			std::scoped_lock lock(g_lock);
			std::erase_if(g_armed, [&](const Armed& a) { return now > a.until; });
			for (auto it = g_primed.begin(); it != g_primed.end();) {
				auto* body = RE::TESForm::LookupByID<RE::Actor>(it->first);
				auto& p = it->second;
				if (!body) {
					it = g_primed.erase(it);
					continue;
				}
				if (p.fuse < 0.0f) {
					if (body->IsDead()) {
						p.fuse = g_cfg.fuse;  // the corpse swells; the blast follows
					} else if (now > p.until) {
						it = g_primed.erase(it);
						continue;
					}
				}
				if (p.fuse >= 0.0f) {
					p.fuse -= dt;
					if (p.fuse <= 0.0f) {
						const Primed copy = p;
						it = g_primed.erase(it);
						Detonate(body, copy);
						continue;
					}
				}
				++it;
			}
		}
	}

	void Init()
	{
		{
			std::scoped_lock lock(g_lock);
			LoadLocked();
			g_armed.clear();
			g_primed.clear();
		}
		static bool ticking = false;
		if (!ticking) {
			ticking = true;
			SFCF::MainThread::PostPermanent([] { Tick(); }, "VolatileCorpse");
		}
		REX::INFO("[VolatileCorpse] {} ('{}' rune; base {:.0f} + {:.0f}% of the spell, {:.1f} m, fuse {:.1f}s, chain {}).",
			g_cfg.enabled ? "on" : "off", kRuneName, g_cfg.baseDamage, g_cfg.energyShare * 100.0f, g_cfg.baseRadius,
			g_cfg.fuse, g_cfg.maxChain);
	}

	void Arm(const std::vector<RE::SpellItem*>& a_spells, const std::string& a_material, RE::Actor* a_caster)
	{
		std::scoped_lock lock(g_lock);
		EnsureLocked();
		if (!g_cfg.enabled || a_spells.empty() || !a_caster) {
			return;
		}
		Armed a;
		for (auto* s : a_spells) {
			if (s) {
				a.spells.push_back(s);
				a.energy += Magnitude(s);
			}
		}
		a.caster = a_caster->GetFormID();
		a.material = a_material;
		a.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(g_cfg.primeSeconds * 1000.0f));
		g_armed.push_back(std::move(a));
		if (g_armed.size() > 16) {
			g_armed.erase(g_armed.begin());
		}
	}

	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		auto* body = a_target ? a_target->As<RE::Actor>() : nullptr;
		if (!a_caster || !a_spell || !body || body == a_caster || !body->IsHostileToActor(a_caster)) {
			return;
		}
		std::scoped_lock lock(g_lock);
		if (!g_cfg.enabled || g_armed.empty()) {
			return;
		}
		const auto now = Clock::now();
		for (auto it = g_armed.rbegin(); it != g_armed.rend(); ++it) {
			if (now > it->until || it->caster != a_caster->GetFormID() ||
				std::ranges::find(it->spells, a_spell) == it->spells.end()) {
				continue;
			}
			auto& p = g_primed[body->GetFormID()];
			if (p.fuse >= 0.0f) {
				return;  // already a corpse on its fuse
			}
			p.caster = it->caster;
			p.material = it->material;
			p.energy = std::max(p.energy, it->energy);
			p.generation = it->generation;
			p.until = now + std::chrono::milliseconds(static_cast<int>(g_cfg.primeSeconds * 1000.0f));
			return;
		}
	}

	void Reset()
	{
		std::scoped_lock lock(g_lock);
		g_armed.clear();
		g_primed.clear();
	}
}
