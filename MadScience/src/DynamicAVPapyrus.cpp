#include "DynamicAV.h"

#include "RE/B/BSFixedString.h"
#include "RE/G/GameVM.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

// Papyrus side of SFCF::DynamicAV: script arc_dynav (all Global Native).
// The console reaches the same natives with cgf, e.g.
//   cgf "arc_dynav.Get" player "Arc_DAV_Test"
//   cgf "arc_dynav.Set" player "Arc_DAV_Test" 5
//   cgf "arc_dynav.Dump"

namespace SFCF::DynamicAV
{
	namespace
	{
		constexpr auto kScript = "arc_dynav";

		[[nodiscard]] std::string_view Text(const RE::BSFixedString& a_text)
		{
			const char* c = a_text.c_str();
			return c ? std::string_view{ c } : std::string_view{};
		}

		float NativeGet(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name)
		{
			return Get(a_ref, Find(Text(a_name)));
		}

		float NativeGetBase(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name)
		{
			return GetBase(a_ref, Find(Text(a_name)));
		}

		bool NativeSet(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name, float a_value)
		{
			return Set(a_ref, Find(Text(a_name)), a_value);
		}

		bool NativeMod(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name, float a_delta)
		{
			return Mod(a_ref, Find(Text(a_name)), a_delta);
		}

		bool NativeDamage(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name, float a_amount)
		{
			return Damage(a_ref, Find(Text(a_name)), a_amount);
		}

		bool NativeRestore(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name, float a_amount)
		{
			return Restore(a_ref, Find(Text(a_name)), a_amount);
		}

		bool NativeExists(std::monostate, RE::BSFixedString a_name)
		{
			return Find(Text(a_name)) != kNone;
		}

		bool NativeAppliesTo(std::monostate, RE::TESObjectREFR* a_ref, RE::BSFixedString a_name)
		{
			return AppliesTo(a_ref, Find(Text(a_name)));
		}

		// The name as declared (case fixed), or "" when unknown.
		RE::BSFixedString NativeNameOf(std::monostate, RE::BSFixedString a_name)
		{
			const auto name = NameOf(Find(Text(a_name)));
			return RE::BSFixedString{ std::string{ name }.c_str() };
		}

		bool NativeListAdd(std::monostate, RE::BSFixedString a_list, RE::TESForm* a_form)
		{
			return a_form && ListAdd(Text(a_list), static_cast<std::uint32_t>(a_form->GetFormID()));
		}

		bool NativeListRemove(std::monostate, RE::BSFixedString a_list, RE::TESForm* a_form)
		{
			return a_form && ListRemove(Text(a_list), static_cast<std::uint32_t>(a_form->GetFormID()));
		}

		bool NativeListHas(std::monostate, RE::BSFixedString a_list, RE::TESForm* a_form)
		{
			return a_form && ListHas(Text(a_list), static_cast<std::uint32_t>(a_form->GetFormID()));
		}

		std::int32_t NativeListCount(std::monostate, RE::BSFixedString a_list)
		{
			return static_cast<std::int32_t>(ListCount(Text(a_list)));
		}

		RE::TESForm* NativeListAt(std::monostate, RE::BSFixedString a_list, std::int32_t a_index)
		{
			if (a_index < 0) {
				return nullptr;
			}
			const auto id = ListAt(Text(a_list), static_cast<std::size_t>(a_index));
			return id ? RE::TESForm::LookupByID(id) : nullptr;
		}

		void NativeListClear(std::monostate, RE::BSFixedString a_list)
		{
			ListClear(Text(a_list));
		}

		void NativeDump(std::monostate)
		{
			Dump();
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

		vm->BindNativeMethod(kScript, "Get", &NativeGet, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetBase", &NativeGetBase, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Set", &NativeSet, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Mod", &NativeMod, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Damage", &NativeDamage, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Restore", &NativeRestore, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Exists", &NativeExists, std::nullopt, false);
		vm->BindNativeMethod(kScript, "AppliesTo", &NativeAppliesTo, std::nullopt, false);
		vm->BindNativeMethod(kScript, "NameOf", &NativeNameOf, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListAdd", &NativeListAdd, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListRemove", &NativeListRemove, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListHas", &NativeListHas, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListCount", &NativeListCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListAt", &NativeListAt, std::nullopt, false);
		vm->BindNativeMethod(kScript, "ListClear", &NativeListClear, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Dump", &NativeDump, std::nullopt, false);

		REX::INFO("[DynamicAV] registered arc_dynav natives.");
	}
}
