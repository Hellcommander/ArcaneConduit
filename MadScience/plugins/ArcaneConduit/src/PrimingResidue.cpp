#include "PrimingResidue.h"

#include "Config.h"
#include "SpellForms.h"
#include "SpellGrid.h"
#include "VmBridge.h"
#include "WorldRay.h"

#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace ARC::PrimingResidue
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Settings
		{
			bool          enabled{ true };
			float         scale{ 0.45f };
			float         hitFactor{ 0.75f };
			float         window{ 4.0f };
			std::uint32_t maxPerCaster{ 3 };
			float         residueLife{ 8.0f };
		};

		struct Pending
		{
			RE::TESFormID                     caster{ 0 };
			RE::TESFormID                     hazard{ 0 };
			std::vector<const RE::SpellItem*> spells;  // the fused shot's spells
			RE::NiPoint3                      aimed{};
			bool                              haveAim{ false };
			Clock::time_point                 until{};
		};

		std::mutex                                                g_lock;
		Settings                                                  g_cfg;
		bool                                                      g_loaded{ false };
		std::vector<Pending>                                      g_pending;
		std::unordered_map<RE::TESFormID, std::deque<Clock::time_point>> g_placed;
		std::uint32_t                                             g_logged{ 0 };

		void LoadLocked()
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			Settings   s;
			s.enabled = ini.GetBool("PrimingResidue", "bEnabled", s.enabled);
			s.scale = std::clamp(ini.GetFloat("PrimingResidue", "fScale", s.scale), 0.05f, 1.0f);
			s.hitFactor = std::clamp(ini.GetFloat("PrimingResidue", "fHitFactor", s.hitFactor), 0.05f, 1.0f);
			s.window = std::clamp(ini.GetFloat("PrimingResidue", "fWindow", s.window), 0.5f, 30.0f);
			s.maxPerCaster = static_cast<std::uint32_t>(std::clamp<std::uint64_t>(ini.GetUInt("PrimingResidue", "uMaxPerCaster", s.maxPerCaster), 1, 16));
			s.residueLife = std::clamp(ini.GetFloat("PrimingResidue", "fResidueLife", s.residueLife), 1.0f, 60.0f);
			g_cfg = s;
			g_loaded = true;
		}

		// The secondary form's own hazard and life, from its [Spells] row.
		[[nodiscard]] const FormDef* RowOf(const RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return nullptr;
			}
			const auto edid = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_spell->GetFormID()));
			if (edid.empty()) {
				return nullptr;
			}
			for (const auto& f : Config::Get().Forms()) {
				if (f.spellEditorID == edid) {
					return &f;
				}
			}
			return nullptr;
		}

		// Caller holds g_lock. False when the caster is at its cap.
		[[nodiscard]] bool Room(RE::TESFormID a_caster)
		{
			auto&      q = g_placed[a_caster];
			const auto now = Clock::now();
			while (!q.empty() && now - q.front() > std::chrono::milliseconds(static_cast<int>(g_cfg.residueLife * 1000.0f))) {
				q.pop_front();
			}
			return q.size() < g_cfg.maxPerCaster;
		}

		void Place(RE::TESFormID a_caster, RE::TESFormID a_hazard, const RE::NiPoint3& a_at, float a_scale, const char* a_why)
		{
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(a_caster);
			auto* base = RE::TESForm::LookupByID(a_hazard);
			if (!caster || !base) {
				return;
			}
			auto* weak = SpellForms::HazardVariant(base, a_scale);
			const auto id = weak ? weak->GetFormID() : a_hazard;  // no copy: the full hazard is still the right look
			(void)VmBridge::PlaceHazardAt(id, caster, a_at);
			if (g_logged++ < 8) {
				REX::INFO("[PrimingResidue] {} residue {:08X} (x{:.2f} of {:08X}) at ({:.0f}, {:.0f}, {:.0f}).", a_why, id, a_scale,
					a_hazard, a_at.x, a_at.y, a_at.z);
			}
		}

		void Tick()
		{
			std::vector<Pending> expired;
			{
				std::scoped_lock lock(g_lock);
				const auto now = Clock::now();
				for (auto it = g_pending.begin(); it != g_pending.end();) {
					if (now > it->until) {
						expired.push_back(std::move(*it));
						it = g_pending.erase(it);
					} else {
						++it;
					}
				}
			}
			for (auto& p : expired) {
				if (!p.haveAim) {
					continue;
				}
				bool ok = false;
				{
					std::scoped_lock lock(g_lock);
					ok = Room(p.caster);
					if (ok) {
						g_placed[p.caster].push_back(Clock::now());
					}
				}
				if (ok) {
					Place(p.caster, p.hazard, p.aimed, g_cfg.scale, "expired:");
				}
			}
		}
	}

	void Init()
	{
		{
			std::scoped_lock lock(g_lock);
			LoadLocked();
			g_pending.clear();
		}
		static bool ticking = false;
		if (!ticking) {
			ticking = true;
			SFCF::MainThread::PostPermanent([] { Tick(); }, "PrimingResidue");
		}
		REX::INFO("[PrimingResidue] {} (x{:.2f}, hit x{:.2f}, cap {} per caster).", g_cfg.enabled ? "on" : "off", g_cfg.scale,
			g_cfg.hitFactor, g_cfg.maxPerCaster);
	}

	void Arm(const Grid::CompiledSpell& a_compiled, bool a_fused, RE::Actor* a_caster)
	{
		if (!a_fused || !a_caster || !a_compiled.valid || a_compiled.branches.empty()) {
			return;
		}
		const auto& root = a_compiled.branches.front();
		if (!root.primeSecondary || root.spells.empty()) {
			return;
		}
		const auto* row = RowOf(root.primeSecondary);
		if (!row || row->hazardEditorID.empty()) {
			return;  // the secondary has no priming effect of its own
		}
		const auto* hazard = SFCF::Forms::ByEditorID(row->hazardEditorID);
		if (!hazard) {
			return;
		}
		std::scoped_lock lock(g_lock);
		if (!g_loaded) {
			LoadLocked();
		}
		if (!g_cfg.enabled) {
			return;
		}
		Pending p;
		p.caster = a_caster->GetFormID();
		p.hazard = hazard->GetFormID();
		for (const auto& branch : a_compiled.branches) {
			for (auto* s : branch.spells) {
				if (s) {
					p.spells.push_back(s);
				}
			}
		}
		const auto* deliveryRow = RowOf(root.spells.front());
		const float life = deliveryRow && deliveryRow->lifeSeconds > 0.25f ? deliveryRow->lifeSeconds : g_cfg.window;
		p.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(life * 1000.0f));
		p.haveAim = WorldRay::AimPoint(a_caster, 200.0f, p.aimed);
		g_pending.push_back(std::move(p));
		if (g_pending.size() > 8) {
			g_pending.erase(g_pending.begin());
		}
	}

	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_caster || !a_spell || !a_target || a_target == a_caster) {
			return;
		}
		RE::TESFormID hazard = 0;
		{
			std::scoped_lock lock(g_lock);
			const auto now = Clock::now();
			for (auto it = g_pending.begin(); it != g_pending.end(); ++it) {
				if (it->caster != a_caster->GetFormID() || now > it->until ||
					std::ranges::find(it->spells, a_spell) == it->spells.end()) {
					continue;
				}
				// The fused shot was "destroyed" on this hit: residue here, weaker.
				hazard = it->hazard;
				g_pending.erase(it);
				if (!Room(a_caster->GetFormID())) {
					return;
				}
				g_placed[a_caster->GetFormID()].push_back(now);
				break;
			}
		}
		if (hazard) {
			Place(a_caster->GetFormID(), hazard, a_target->GetPosition(), g_cfg.scale * g_cfg.hitFactor, "hit:");
		}
	}
}
