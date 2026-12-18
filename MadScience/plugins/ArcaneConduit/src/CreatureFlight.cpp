#include "CreatureFlight.h"

#include "Essence.h"
#include "Targeting.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <unordered_map>

namespace ARC::CreatureFlight
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		struct Settings
		{
			bool  enabled{ true };
			float scanSeconds{ 0.5f };
			float scanRange{ 150.0f };
			// lower-case race EditorID -> height (m)
			std::unordered_map<std::string, float> heights;
		};

		struct Lifted
		{
			const RE::NiAVObject* root{ nullptr };  // the loaded model the node belongs to
			RE::NiAVObject*       node{ nullptr };
			float                 written{ -1.0f };
		};

		Settings                                  g_cfg;
		std::unordered_map<RE::TESFormID, Lifted> g_lifted;
		std::uint32_t                             g_logged{ 0 };
		std::uint32_t                             g_missing{ 0 };

		std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return a_text;
		}

		void Load()
		{
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			Settings   s;
			s.enabled = ini.GetBool("CreatureFlight", "bEnabled", s.enabled);
			s.scanSeconds = std::clamp(ini.GetFloat("CreatureFlight", "fScanSeconds", s.scanSeconds), 0.1f, 5.0f);
			s.scanRange = std::clamp(ini.GetFloat("CreatureFlight", "fScanRange", s.scanRange), 10.0f, 1000.0f);
			for (const auto& [key, value] : ini.GetSectionPairs("CreatureFlight")) {
				if (key.empty() || key[0] == 'b' || key[0] == 'f') {
					continue;  // settings, not races
				}
				const float h = std::strtof(value.c_str(), nullptr);
				if (h > 0.0f) {
					s.heights[Lower(key)] = std::min(h, 50.0f);
				}
			}
			// Step 1 default: the FogWisp Sporeling, the first skeleton with a
			// FlyOffset node. An INI row for the race overrides it.
			s.heights.try_emplace("arc_race_fogwisp", 3.0f);
			g_cfg = std::move(s);
		}

		[[nodiscard]] RE::NiAVObject* ModelOf(RE::Actor* a_actor)
		{
			const auto  lock = a_actor->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		[[nodiscard]] float HeightFor(RE::Actor* a_actor)
		{
			auto* npc = a_actor->GetNPC();
			auto* race = npc ? npc->GetRace() : nullptr;
			const char* edid = race ? race->GetFormEditorID() : nullptr;
			if (!edid || !*edid) {
				return 0.0f;
			}
			const auto it = g_cfg.heights.find(Lower(edid));
			return it == g_cfg.heights.end() ? 0.0f : it->second;
		}

		void Scan()
		{
			auto* player = Essence::PlayerActor();
			if (!player) {
				return;
			}
			static const RE::BSFixedString kNode{ "FlyOffset" };
			const auto actors = Targeting::ActorsNearPoint(player, player->GetPosition(), g_cfg.scanRange, player);
			std::unordered_map<RE::TESFormID, bool> seen;
			for (auto* actor : actors) {
				if (!actor) {
					continue;
				}
				const float height = actor->IsDead() ? 0.0f : HeightFor(actor);
				const auto  id = actor->GetFormID();
				auto        it = g_lifted.find(id);
				if (height <= 0.0f && it == g_lifted.end()) {
					continue;  // not a flyer
				}
				auto* model = ModelOf(actor);
				if (!model) {
					continue;
				}
				auto& lifted = g_lifted[id];
				seen[id] = true;
				if (lifted.root != model) {
					// New or reloaded model: find its node once.
					lifted.root = model;
					lifted.node = model->GetObjectByName(kNode);
					lifted.written = -1.0f;
					if (!lifted.node && g_missing++ < 5) {
						REX::WARN("[CreatureFlight] {:08X}: no FlyOffset node in its skeleton (run tools/fly_offset.py --stage <folder>).", id);
					}
				}
				if (!lifted.node) {
					continue;
				}
				// The node sits under the model root, which carries the actor's
				// scale: write the local offset so the world lift is `height` m.
				const float scale = model->world.scale > 0.01f ? model->world.scale : 1.0f;
				const float local = height / scale;
				if (std::abs(local - lifted.written) > 0.01f) {
					lifted.node->local.translate.z = local;
					lifted.written = local;
					if (g_logged++ < 8) {
						REX::INFO("[CreatureFlight] {:08X} lifted {:.2f} m (FlyOffset local z {:.2f}, scale {:.2f}).", id, height, local, scale);
					}
				}
			}
			// Forget actors that left the scan (their model unloads or reloads).
			std::erase_if(g_lifted, [&](const auto& kv) { return !seen.contains(kv.first); });
		}
	}

	void Init()
	{
		Load();
		static bool ticking = false;
		if (!g_cfg.enabled || ticking) {
			return;
		}
		ticking = true;
		SFCF::MainThread::PostPermanent([] {
			static auto next = Clock::now();
			const auto  now = Clock::now();
			if (now < next) {
				return;
			}
			next = now + std::chrono::milliseconds(static_cast<int>(g_cfg.scanSeconds * 1000.0f));
			Scan();
		}, "CreatureFlight");
		REX::INFO("[CreatureFlight] on: {} flying race(s), scan every {:.1f}s within {:.0f} m.", g_cfg.heights.size(),
			g_cfg.scanSeconds, g_cfg.scanRange);
	}

	std::size_t Count()
	{
		return g_lifted.size();
	}
}
