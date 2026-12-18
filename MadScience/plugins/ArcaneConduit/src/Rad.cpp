#include "Rad.h"

#include "Config.h"
#include "Essence.h"
#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace ARC::Rad
{
	namespace
	{
		int  g_depth{ 0 };
		int  g_radDepth{ 0 };
		bool g_installed{ false };

		RE::ActorValueInfo* g_envDmg{ nullptr };
		RE::ActorValueInfo* g_soak{ nullptr };
		RE::ActorValueInfo* g_capacity{ nullptr };

		RE::TESFormID g_lastTarget{ 0 };
		bool          g_lastIngested{ false };
		float         g_lastEnvDmg{ 0.0f };

		[[nodiscard]] RE::ActorValueInfo* AsAV(const char* a_edid)
		{
			auto* form = SFCF::Forms::ByEditorID(a_edid);
			return form ? form->As<RE::ActorValueInfo>() : nullptr;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().RadEnabled();
		}

		[[nodiscard]] float AvOf(RE::Actor* a_actor, RE::ActorValueInfo* a_info)
		{
			if (!a_actor || !a_info) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*a_info);
		}

		void Drain(RE::Actor* a_actor, RE::ActorValueInfo* a_info, float a_amount)
		{
			if (!a_actor || !a_info || a_amount <= 0.0f) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *a_info, -a_amount);
		}

		class Sink final : public RE::BSTEventSink<RE::BGSRadiationDamageEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::BGSRadiationDamageEvent& a_event,
				RE::BSTEventSource<RE::BGSRadiationDamageEvent>*) override
			{
				auto* refr = a_event.target.get();
				g_lastTarget = refr ? refr->GetFormID() : 0;
				g_lastIngested = a_event.ingested;
				auto* actor = refr ? refr->As<RE::Actor>() : nullptr;
				g_lastEnvDmg = AvOf(actor, g_envDmg);
				if (Config::Get().Verbose()) {
					REX::DEBUG(
						"[Rad] event target={:08X} ingested={} EnvDmg={:.1f} soak={:.1f}",
						g_lastTarget,
						a_event.ingested ? 1 : 0,
						g_lastEnvDmg,
						AvOf(actor, g_soak));
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		Sink g_sink{};
	}

	void Init()
	{
		g_envDmg = AsAV("EnvDmg");
		auto* av = RE::ActorValue::GetSingleton();
		g_soak = av ? av->envDamageSoak : nullptr;
		g_capacity = av ? av->envCapacity : nullptr;
		if (!g_envDmg) {
			REX::WARN("[Rad] AVIF EnvDmg not found; kinetics cannot share the rad meter.");
		} else if (Config::Get().Verbose()) {
			REX::DEBUG("[Rad] EnvDmg={:08X} soak={} capacity={}",
				g_envDmg->GetFormID(),
				g_soak ? "yes" : "no",
				g_capacity ? "yes" : "no");
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		auto* source = RE::BGSRadiationDamageEvent::GetEventSource();
		if (!source) {
			REX::WARN("[Rad] BGSRadiationDamageEvent source missing (ID 64189).");
			return;
		}
		source->RegisterSink(&g_sink);
		g_installed = true;
		REX::INFO("[Rad] BGSRadiationDamageEvent sink registered.");
	}

	bool SpellIrradiates(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kIrradiateKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellIrradiates(spell)) {
					_rad = true;
					break;
				}
			}
		}
		++g_depth;
		if (_rad) {
			++g_radDepth;
		}
	}

	CastScope::~CastScope()
	{
		if (_rad && g_radDepth > 0) {
			--g_radDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_radDepth > 0;
	}

	void Irradiate(RE::Actor* a_victim, float a_damage)
	{
		if (!a_victim || a_damage <= 0.0f || a_victim->IsDead()) {
			return;
		}

		float left = a_damage * std::max(0.0f, Config::Get().RadScale());
		if (left <= 0.0f) {
			return;
		}

		if (g_soak) {
			const float have = std::max(0.0f, a_victim->GetActorValue(*g_soak));
			const float take = std::min(have, left);
			if (take > 0.0f) {
				Drain(a_victim, g_soak, take);
				left -= take;
			}
		}
		if (left > 0.0f && g_envDmg) {
			Drain(a_victim, g_envDmg, left);
		}

		g_lastTarget = a_victim->GetFormID();
		g_lastIngested = false;
		g_lastEnvDmg = AvOf(a_victim, g_envDmg);
	}

	float EnvDamage(RE::Actor* a_actor)
	{
		return AvOf(a_actor, g_envDmg);
	}

	float EnvSoak(RE::Actor* a_actor)
	{
		return AvOf(a_actor, g_soak);
	}

	float EnvCapacity(RE::Actor* a_actor)
	{
		return AvOf(a_actor, g_capacity);
	}

	bool LastIngested()
	{
		return g_lastIngested;
	}

	std::string Describe()
	{
		auto* player = Essence::PlayerActor();
		char  buf[160];
		std::snprintf(
			buf,
			sizeof(buf),
			"EnvDmg=%.1f soak=%.1f cap=%.1f last=%08X ingested=%d",
			EnvDamage(player),
			EnvSoak(player),
			EnvCapacity(player),
			g_lastTarget,
			g_lastIngested ? 1 : 0);
		return buf;
	}
}
