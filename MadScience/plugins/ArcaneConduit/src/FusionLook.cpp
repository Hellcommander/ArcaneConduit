#include "FusionLook.h"

#include "Config.h"
#include "DualCast.h"
#include "Essence.h"
#include "SpellGrid.h"
#include "VisualFx.h"
#include "VmBridge.h"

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
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::FusionLook
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Settings
		{
			bool  enabled{ true };
			float window{ 6.0f };
			float hitShader{ 3.0f };
			float hitInterval{ 0.4f };
			// material (lower case, after GradeAlias) -> EditorID
			std::unordered_map<std::string, std::string> shaders;
			std::unordered_map<std::string, std::string> explosions;
			std::string testPair;
		};

		struct Armed
		{
			const RE::SpellItem*              delivery{ nullptr };
			RE::SpellItem*                    donor{ nullptr };
			std::vector<const RE::SpellItem*> spells;
			std::uint32_t                     shader{ 0 };
			std::uint32_t                     explosion{ 0 };
			std::string                       material;
			Clock::time_point                 until{};
			std::uint32_t                     hits{ 0 };
		};

		std::mutex                                        g_lock;
		Settings                                          g_cfg;
		bool                                              g_init{ false };
		Armed                                             g_armed;
		bool                                              g_isArmed{ false };
		std::unordered_map<std::uint32_t, Clock::time_point> g_lastHit;

		std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		std::string EditorIDOf(const RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			if (const char* edid = a_form->GetFormEditorID(); edid && *edid) {
				return edid;
			}
			return std::string(SFCF::EditorIDIndex::EditorIDOf(a_form->GetFormID()));
		}

		std::uint32_t Resolve(const std::string& a_edid)
		{
			if (a_edid.empty()) {
				return 0;
			}
			const auto* form = SFCF::Forms::ByEditorID(a_edid);
			return form ? form->GetFormID() : 0u;
		}

		void LoadSettings()
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			Settings   s;
			s.enabled = ini.GetBool("FusionLook", "bEnabled", s.enabled);
			s.window = std::clamp(ini.GetFloat("FusionLook", "fWindowSeconds", s.window), 0.5f, 60.0f);
			s.hitShader = std::clamp(ini.GetFloat("FusionLook", "fHitShaderSeconds", s.hitShader), 0.25f, 30.0f);
			s.hitInterval = std::clamp(ini.GetFloat("FusionLook", "fHitInterval", s.hitInterval), 0.0f, 10.0f);
			s.testPair = ini.GetString("FusionLook", "sTestPair", "");
			for (const auto& [key, value] : ini.GetSectionPairs("FusionLook")) {
				const auto k = Lower(key);
				if (k.starts_with("shader.")) {
					s.shaders[k.substr(7)] = value;
				} else if (k.starts_with("expl.")) {
					s.explosions[k.substr(5)] = value;
				}
			}
			g_cfg = std::move(s);
		}

		// Shader and explosion for an element material. The [FusionLook] row
		// wins; otherwise the Conduit's own material table ([ConduitVisuals]
		// mat.*), which is read even while the weapon tint itself is off.
		void LookOf(std::string_view a_material, std::uint32_t& a_shader, std::uint32_t& a_explosion)
		{
			const auto grade = Lower(VisualFx::GradeAlias(a_material));
			const auto raw = Lower(std::string(a_material));
			a_shader = 0;
			a_explosion = 0;
			for (const auto& key : { grade, raw }) {
				if (!a_shader) {
					if (const auto it = g_cfg.shaders.find(key); it != g_cfg.shaders.end()) {
						a_shader = Resolve(it->second);
					}
				}
				if (!a_explosion) {
					if (const auto it = g_cfg.explosions.find(key); it != g_cfg.explosions.end()) {
						a_explosion = Resolve(it->second);
					}
				}
			}
			if (!a_shader) {
				a_shader = Config::Get().ConduitVisualShader(grade.empty() ? raw : grade);
			}
		}

		void RunTestPair()
		{
			if (g_cfg.testPair.empty()) {
				return;
			}
			const auto plus = g_cfg.testPair.find('+');
			if (plus == std::string::npos) {
				REX::WARN("[FusionLook] sTestPair '{}' needs '<delivery>+<element>'.", g_cfg.testPair);
				return;
			}
			auto* delivery = SFCF::Forms::ByEditorID<RE::SpellItem>(g_cfg.testPair.substr(0, plus));
			auto* element = SFCF::Forms::ByEditorID<RE::SpellItem>(g_cfg.testPair.substr(plus + 1));
			if (!delivery || !element) {
				REX::WARN("[FusionLook] test pair '{}' did not resolve (delivery {}, element {}).", g_cfg.testPair,
					delivery ? "ok" : "missing", element ? "ok" : "missing");
				return;
			}
			const auto* row = Config::Get().FindFormByEditorID(EditorIDOf(element));
			const std::string material = row ? row->material : std::string{};

			Grid::CompiledSpell fused;
			fused.valid = true;
			Grid::Branch root;
			root.spells = { delivery, element };
			root.lookDonor = element;
			root.elementMaterial = material;
			fused.branches.push_back(std::move(root));
			Arm(fused, true);

			std::uint32_t shader = 0, explosion = 0;
			{
				std::scoped_lock lock(g_lock);
				shader = g_armed.shader;
				explosion = g_armed.explosion;
			}
			const auto* donor = DonorFor(delivery);
			REX::INFO("[FusionLook] test pair: '{}' wears '{}' ({}), material '{}', hit shader {:08X}, explosion {:08X}.",
				EditorIDOf(delivery), EditorIDOf(element), donor == element ? "donor found" : "NO DONOR",
				material, shader, explosion);
			Reset();
		}
	}

	void Init()
	{
		{
			std::scoped_lock lock(g_lock);
			LoadSettings();
			g_init = true;
			g_isArmed = false;
			g_lastHit.clear();
		}
		REX::INFO("[FusionLook] {} (window {:.1f}s, hit shader {:.1f}s, {} shader and {} explosion override(s)).",
			g_cfg.enabled ? "on" : "off", g_cfg.window, g_cfg.hitShader, g_cfg.shaders.size(), g_cfg.explosions.size());
		// Init runs inside the config load; the test reads the finished config,
		// so it waits for the next main-thread frame.
		if (!g_cfg.testPair.empty()) {
			SFCF::MainThread::Post([] { RunTestPair(); });
		}
	}

	void Arm(const Grid::CompiledSpell& a_compiled, bool a_fused)
	{
		std::scoped_lock lock(g_lock);
		if (!g_init) {
			LoadSettings();
			g_init = true;
		}
		g_isArmed = false;
		if (!g_cfg.enabled || !a_fused || !a_compiled.valid || a_compiled.branches.empty()) {
			return;
		}
		const auto& root = a_compiled.branches.front();
		if (!root.lookDonor || root.spells.empty() || !root.spells.front()) {
			return;
		}
		Armed armed;
		armed.delivery = root.spells.front();
		armed.donor = root.lookDonor;
		armed.material = root.elementMaterial;
		for (const auto& branch : a_compiled.branches) {
			for (auto* s : branch.spells) {
				if (s && std::ranges::find(armed.spells, s) == armed.spells.end()) {
					armed.spells.push_back(s);
				}
			}
		}
		LookOf(armed.material, armed.shader, armed.explosion);
		armed.until = Clock::now() + std::chrono::milliseconds(static_cast<int>(g_cfg.window * 1000.0f));
		REX::INFO("[FusionLook] fused '{}' wears '{}' (material '{}', shader {:08X}, explosion {:08X}, {} spell(s)).",
			EditorIDOf(armed.delivery), EditorIDOf(armed.donor), armed.material, armed.shader, armed.explosion,
			armed.spells.size());
		g_armed = std::move(armed);
		g_isArmed = true;
	}

	RE::SpellItem* DonorFor(const RE::SpellItem* a_delivery)
	{
		std::scoped_lock lock(g_lock);
		if (!g_isArmed || !a_delivery || a_delivery != g_armed.delivery || Clock::now() > g_armed.until) {
			return nullptr;
		}
		return g_armed.donor;
	}

	bool Pending(RE::SpellItem*& a_delivery, RE::SpellItem*& a_donor)
	{
		a_delivery = nullptr;
		a_donor = nullptr;
		{
			std::scoped_lock lock(g_lock);
			if (g_init && !g_cfg.enabled) {
				return false;
			}
		}
		if (!DualCast::FusionRequested()) {
			return false;
		}
		const auto fused = DualCast::Mutate();
		if (!fused.valid || fused.branches.empty() || fused.branches.front().spells.empty() ||
			!fused.branches.front().lookDonor) {
			return false;
		}
		a_delivery = fused.branches.front().spells.front();
		a_donor = fused.branches.front().lookDonor;
		return true;
	}

	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target)
	{
		if (!a_caster || !a_spell || !a_target || a_target == a_caster) {
			return;
		}
		std::uint32_t shader = 0, explosion = 0;
		float         seconds = 0.0f;
		bool          first = false;
		{
			std::scoped_lock lock(g_lock);
			if (!g_isArmed) {
				return;
			}
			const auto now = Clock::now();
			if (now > g_armed.until) {
				g_isArmed = false;
				return;
			}
			if (std::ranges::find(g_armed.spells, a_spell) == g_armed.spells.end()) {
				return;
			}
			if (a_caster != Essence::PlayerActor()) {
				return;
			}
			const auto id = a_target->GetFormID();
			if (const auto it = g_lastHit.find(id); it != g_lastHit.end() &&
				now - it->second < std::chrono::milliseconds(static_cast<int>(g_cfg.hitInterval * 1000.0f))) {
				return;
			}
			g_lastHit[id] = now;
			if (g_lastHit.size() > 256) {
				std::erase_if(g_lastHit, [&](const auto& kv) { return now - kv.second > std::chrono::seconds(30); });
			}
			shader = g_armed.shader;
			explosion = g_armed.explosion;
			seconds = g_cfg.hitShader;
			first = g_armed.hits++ < 3;
		}
		const bool shaded = shader && VmBridge::PlayShader(shader, a_target, seconds);
		const bool blasted = explosion && VmBridge::PlaceExplosion(explosion, a_target);
		if (first) {
			REX::INFO("[FusionLook] fused hit on {:08X}: shader {:08X} {}, explosion {:08X} {}.", a_target->GetFormID(),
				shader, shaded ? "queued" : "none", explosion, blasted ? "queued" : "none");
		}
	}

	void Reset()
	{
		std::scoped_lock lock(g_lock);
		g_isArmed = false;
		g_lastHit.clear();
	}
}
