#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace EI::VmBridge
{
	namespace
	{
		constexpr auto kScriptName = "ei_interceptbridge";
		constexpr auto kConjureFn = "ConjureOrb";

		[[nodiscard]] RE::BSScript::IVirtualMachine* GetVM()
		{
			auto* game = RE::GameVM::GetSingleton();
			return game ? game->GetVM() : nullptr;
		}

		bool g_warnedMissing = false;
	}

	bool Available()
	{
		return GetVM() != nullptr;
	}

	bool ConjureOrb(RE::SpellItem* a_orbSpell, RE::TESObjectREFR* a_source, RE::Actor* a_blame, RE::TESObjectREFR* a_target)
	{
		if (!a_orbSpell || !a_source) {
			return false;
		}

		auto* vm = GetVM();
		if (!vm) {
			if (!g_warnedMissing) {
				REX::WARN("[VmBridge] Papyrus VM unavailable; no orbs can be conjured.");
				g_warnedMissing = true;
			}
			return false;
		}

		const RE::BSFixedString scriptName{ kScriptName };
		const RE::BSFixedString functionName{ kConjureFn };

		const bool dispatched = vm->DispatchStaticCall(
			scriptName,
			functionName,
			[&](RE::BSScrapArray<RE::BSScript::Variable>& a_args) {
				a_args.clear();

				RE::BSScript::Variable spellVar;
				RE::BSScript::Variable sourceVar;
				RE::BSScript::Variable blameVar;
				RE::BSScript::Variable targetVar;
				RE::BSScript::PackVariable(spellVar, a_orbSpell);
				RE::BSScript::PackVariable(sourceVar, a_source);
				RE::BSScript::PackVariable(blameVar, a_blame);
				RE::BSScript::PackVariable(targetVar, a_target);

				a_args.push_back(spellVar);
				a_args.push_back(sourceVar);
				a_args.push_back(blameVar);
				a_args.push_back(targetVar);
				return true;
			},
			nullptr,
			0);

		if (!dispatched && !g_warnedMissing) {
			REX::WARN("[VmBridge] '{}.{}' did not dispatch — is {}.pex installed in Data\\Scripts?", kScriptName, kConjureFn, kScriptName);
			g_warnedMissing = true;
		}

		return dispatched;
	}
}
