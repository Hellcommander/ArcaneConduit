#include "ModAssembly.h"

#include "RE/B/BSFixedString.h"
#include "RE/G/GameVM.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <format>
#include <mutex>
#include <string>

// Papyrus side of SFCF::ModAssembly: script sfcf_modassembly (all Global Native).
// Lists are read by count + index, ids are strings. From the console:
//   cgf "sfcf_modassembly.Dump"
//   cgf "sfcf_modassembly.Create" "Stormbreaker" "enchantment"

namespace SFCF::ModAssembly
{
	namespace
	{
		constexpr auto kScript = "sfcf_modassembly";

		[[nodiscard]] std::string_view Text(const RE::BSFixedString& a_text)
		{
			const char* c = a_text.c_str();
			return c ? std::string_view{ c } : std::string_view{};
		}

		[[nodiscard]] RE::BSFixedString Str(const std::string& a_text)
		{
			return RE::BSFixedString{ a_text.c_str() };
		}

		std::int32_t NativeLearnFromMod(std::monostate, RE::TESForm* a_mod)
		{
			return static_cast<std::int32_t>(LearnFromMod(a_mod));
		}

		std::int32_t NativeLearnFromItem(std::monostate, RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
		{
			return static_cast<std::int32_t>(LearnFromItem(a_holder, a_item));
		}

		std::int32_t NativeEffectCount(std::monostate)
		{
			return static_cast<std::int32_t>(LearnedEffects().size());
		}

		RE::BSFixedString NativeEffectAt(std::monostate, std::int32_t a_index)
		{
			const auto all = LearnedEffects();
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? Str(all[static_cast<std::size_t>(a_index)].id) : RE::BSFixedString{};
		}

		RE::BSFixedString NativeEffectLabel(std::monostate, RE::BSFixedString a_effect)
		{
			return Str(Effect(Text(a_effect)).label);
		}

		RE::BSFixedString NativeEffectCategory(std::monostate, RE::BSFixedString a_effect)
		{
			return Str(Effect(Text(a_effect)).category);
		}

		// 0 active, 1 locked (not learned), 2 missing (source mod not loaded).
		std::int32_t NativeEffectState(std::monostate, RE::BSFixedString a_effect)
		{
			return static_cast<std::int32_t>(Effect(Text(a_effect)).state);
		}

		// 1 weapon, 2 armor, 3 other, 0 unknown.
		std::int32_t NativeEffectTarget(std::monostate, RE::BSFixedString a_effect)
		{
			return static_cast<std::int32_t>(Effect(Text(a_effect)).target);
		}

		RE::BSFixedString NativeCreate(std::monostate, RE::BSFixedString a_name, RE::BSFixedString a_slot)
		{
			return Str(Create(Text(a_name), Text(a_slot)));
		}

		bool NativeRename(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_name)
		{
			return Rename(Text(a_assembly), Text(a_name));
		}

		bool NativeDelete(std::monostate, RE::BSFixedString a_assembly)
		{
			return Delete(Text(a_assembly));
		}

		RE::BSFixedString NativeDuplicate(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_name)
		{
			return Str(Duplicate(Text(a_assembly), Text(a_name)));
		}

		bool NativeAddEffect(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_effect)
		{
			return AddEffect(Text(a_assembly), Text(a_effect));
		}

		bool NativeRemoveEffect(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_effect)
		{
			return RemoveEffect(Text(a_assembly), Text(a_effect));
		}

		bool NativeSetSlot(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_slot, std::int32_t a_index)
		{
			return SetSlot(Text(a_assembly), Text(a_slot), a_index);
		}

		bool NativeLearnEffect(std::monostate, RE::BSFixedString a_effect)
		{
			return LearnEffect(Text(a_effect));
		}

		std::int32_t NativeAssemblyCount(std::monostate)
		{
			return static_cast<std::int32_t>(Assemblies().size());
		}

		RE::BSFixedString NativeAssemblyAt(std::monostate, std::int32_t a_index)
		{
			const auto all = Assemblies();
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? Str(all[static_cast<std::size_t>(a_index)]) : RE::BSFixedString{};
		}

		RE::BSFixedString NativeAssemblyName(std::monostate, RE::BSFixedString a_assembly)
		{
			return Str(NameOf(Text(a_assembly)));
		}

		RE::BSFixedString NativeAssemblyStatus(std::monostate, RE::BSFixedString a_assembly)
		{
			return Str(StatusOf(Text(a_assembly)));
		}

		std::int32_t NativeAssemblyEffectCount(std::monostate, RE::BSFixedString a_assembly)
		{
			return static_cast<std::int32_t>(EffectsOf(Text(a_assembly)).size());
		}

		RE::BSFixedString NativeAssemblyEffectAt(std::monostate, RE::BSFixedString a_assembly, std::int32_t a_index)
		{
			const auto all = EffectsOf(Text(a_assembly));
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? Str(all[static_cast<std::size_t>(a_index)].id) : RE::BSFixedString{};
		}

		bool NativeExport(std::monostate, RE::BSFixedString a_assembly, RE::BSFixedString a_file)
		{
			return Export(Text(a_assembly), Text(a_file));
		}

		RE::BSFixedString NativeImport(std::monostate, RE::BSFixedString a_file)
		{
			return Str(Import(Text(a_file)));
		}

		RE::TESForm* NativeBind(std::monostate, RE::BSFixedString a_assembly)
		{
			return Bind(Text(a_assembly));
		}

		void NativeNoteApplied(std::monostate, RE::BSFixedString a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
		{
			NoteApplied(Text(a_assembly), a_holder, a_item);
		}

		void NativeNoteRemoved(std::monostate, RE::BSFixedString a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item)
		{
			NoteRemoved(Text(a_assembly), a_holder, a_item);
		}

		RE::BSFixedString NativeAssemblyOfMod(std::monostate, RE::TESForm* a_mod)
		{
			return Str(AssemblyOfMod(a_mod));
		}

		std::int32_t NativeInstanceCount(std::monostate)
		{
			return static_cast<std::int32_t>(Instances().size());
		}

		RE::BSFixedString NativeInstanceAssembly(std::monostate, std::int32_t a_index)
		{
			const auto all = Instances();
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? Str(all[static_cast<std::size_t>(a_index)].assembly) : RE::BSFixedString{};
		}

		RE::TESForm* NativeInstanceItem(std::monostate, std::int32_t a_index)
		{
			const auto all = Instances();
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= all.size()) {
				return nullptr;
			}
			const auto id = all[static_cast<std::size_t>(a_index)].item;
			return id ? RE::TESForm::LookupByID(id) : nullptr;
		}

		// The holder as a Form (cast to ObjectReference in the script).
		RE::TESForm* NativeInstanceHolder(std::monostate, std::int32_t a_index)
		{
			const auto all = Instances();
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= all.size()) {
				return nullptr;
			}
			const auto id = all[static_cast<std::size_t>(a_index)].holder;
			return id ? RE::TESForm::LookupByID(id) : nullptr;
		}

		bool NativeNeedsRefresh(std::monostate)
		{
			return NeedsRefresh();
		}

		void NativeClearRefresh(std::monostate)
		{
			ClearRefresh();
		}

		std::int32_t NativeCostCount(std::monostate, RE::BSFixedString a_assembly)
		{
			return static_cast<std::int32_t>(CostOf(Text(a_assembly)).size());
		}

		RE::TESForm* NativeCostItem(std::monostate, RE::BSFixedString a_assembly, std::int32_t a_index)
		{
			const auto all = CostOf(Text(a_assembly));
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? all[static_cast<std::size_t>(a_index)].item : nullptr;
		}

		std::int32_t NativeCostAmount(std::monostate, RE::BSFixedString a_assembly, std::int32_t a_index)
		{
			const auto all = CostOf(Text(a_assembly));
			return a_index >= 0 && static_cast<std::size_t>(a_index) < all.size() ? static_cast<std::int32_t>(all[static_cast<std::size_t>(a_index)].count) : 0;
		}

		float NativeEffectStrength(std::monostate, RE::BSFixedString a_effect)
		{
			return EffectStrength(Text(a_effect));
		}

		float NativeAssemblyPower(std::monostate, RE::BSFixedString a_assembly)
		{
			return AssemblyPower(Text(a_assembly));
		}

		float NativePowerBudget(std::monostate)
		{
			return PowerBudget();
		}

		std::int32_t NativeRank(std::monostate)
		{
			return static_cast<std::int32_t>(Rank());
		}

		float NativeExperience(std::monostate)
		{
			return Experience();
		}

		void NativeAddExperience(std::monostate, float a_amount)
		{
			AddExperience(a_amount);
		}

		RE::BSFixedString NativeLastError(std::monostate)
		{
			return Str(LastError());
		}

		void NativeDump(std::monostate)
		{
			Dump();
		}

		// The screen state goes to the script in pieces (count, then each piece):
		// one long script string per view value is not something to rely on.
		constexpr std::size_t kUiChunk = 1024;
		std::mutex            g_uiLock;
		std::string           g_uiText;

		std::int32_t NativeUiRefresh(std::monostate)
		{
			auto            text = UiState();
			std::lock_guard lock(g_uiLock);
			g_uiText = std::move(text);
			return static_cast<std::int32_t>((g_uiText.size() + kUiChunk - 1) / kUiChunk);
		}

		RE::BSFixedString NativeUiChunk(std::monostate, std::int32_t a_index)
		{
			std::lock_guard lock(g_uiLock);
			const auto      at = static_cast<std::size_t>(a_index < 0 ? 0 : a_index) * kUiChunk;
			if (a_index < 0 || at >= g_uiText.size()) {
				return {};
			}
			// Script strings are pooled without regard to case; the index in
			// front keeps a piece from being swapped for an equal one in other case.
			return Str(std::format("{:03d}:{}", a_index, g_uiText.substr(at, kUiChunk)));
		}

		RE::TESForm* NativeUiItem(std::monostate, RE::BSFixedString a_key)
		{
			return UiItem(Text(a_key));
		}

		void NativeUiSetResult(std::monostate, RE::BSFixedString a_text)
		{
			UiSetResult(Text(a_text));
		}
	}

	void RegisterPapyrus()
	{
		// API init (VM usually missing) and again from Install at data load.
		static bool registered = false;
		if (registered) {
			return;
		}
		auto* game = RE::GameVM::GetSingleton();
		auto* vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			return;
		}
		registered = true;

		vm->BindNativeMethod(kScript, "LearnFromMod", &NativeLearnFromMod, std::nullopt, false);
		vm->BindNativeMethod(kScript, "LearnFromItem", &NativeLearnFromItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "LearnEffect", &NativeLearnEffect, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectCount", &NativeEffectCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectAt", &NativeEffectAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectLabel", &NativeEffectLabel, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectCategory", &NativeEffectCategory, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectState", &NativeEffectState, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectTarget", &NativeEffectTarget, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Create", &NativeCreate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Rename", &NativeRename, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Delete", &NativeDelete, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Duplicate", &NativeDuplicate, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AddEffect", &NativeAddEffect, std::nullopt, false);
		vm->BindNativeMethod(kScript, "RemoveEffect", &NativeRemoveEffect, std::nullopt, false);
		vm->BindNativeMethod(kScript, "SetSlot", &NativeSetSlot, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyCount", &NativeAssemblyCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyAt", &NativeAssemblyAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyName", &NativeAssemblyName, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyStatus", &NativeAssemblyStatus, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyEffectCount", &NativeAssemblyEffectCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyEffectAt", &NativeAssemblyEffectAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ExportBlueprint", &NativeExport, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ImportBlueprint", &NativeImport, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Bind", &NativeBind, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NoteApplied", &NativeNoteApplied, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NoteRemoved", &NativeNoteRemoved, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyOfMod", &NativeAssemblyOfMod, std::nullopt, false);
		vm->BindNativeMethod(kScript, "InstanceCount", &NativeInstanceCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "InstanceAssembly", &NativeInstanceAssembly, std::nullopt, false);
		vm->BindNativeMethod(kScript, "InstanceItem", &NativeInstanceItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "InstanceHolder", &NativeInstanceHolder, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NeedsRefresh", &NativeNeedsRefresh, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ClearRefresh", &NativeClearRefresh, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CostCount", &NativeCostCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CostItem", &NativeCostItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "CostAmount", &NativeCostAmount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Rank", &NativeRank, std::nullopt, false);
		vm->BindNativeMethod(kScript, "EffectStrength", &NativeEffectStrength, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AssemblyPower", &NativeAssemblyPower, std::nullopt, false);
		vm->BindNativeMethod(kScript, "PowerBudget", &NativePowerBudget, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Experience", &NativeExperience, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AddExperience", &NativeAddExperience, std::nullopt, false);
		vm->BindNativeMethod(kScript, "LastError", &NativeLastError, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Dump", &NativeDump, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UiRefresh", &NativeUiRefresh, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UiChunk", &NativeUiChunk, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UiItem", &NativeUiItem, std::nullopt, false);
		vm->BindNativeMethod(kScript, "UiSetResult", &NativeUiSetResult, std::nullopt, false);

		REX::INFO("[ModAssembly] registered sfcf_modassembly natives.");
	}
}
