#include "Util/DynamicAVApi.h"

#include "DynamicAV.h"

#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

namespace
{
	using namespace SFCF;

	[[nodiscard]] RE::TESObjectREFR* Ref(std::uint32_t a_id)
	{
		auto* form = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
		return form ? form->As<RE::TESObjectREFR>() : nullptr;
	}

	[[nodiscard]] std::string_view Text(const char* a_text)
	{
		return a_text ? std::string_view{ a_text } : std::string_view{};
	}

	std::uint32_t Find(const char* a_name) noexcept
	{
		try {
			return DynamicAV::Find(Text(a_name));
		} catch (...) {
			return 0;
		}
	}

	const char* NameOf(std::uint32_t a_handle) noexcept
	{
		// Slot names live in a deque that never shrinks; data() stays valid.
		const auto name = DynamicAV::NameOf(a_handle);
		return name.empty() ? "" : name.data();
	}

	template <class Fn>
	auto Guard(Fn&& a_fn, decltype(a_fn()) a_fallback) noexcept
	{
		try {
			return a_fn();
		} catch (...) {
			return a_fallback;
		}
	}

	float Get(std::uint32_t a_ref, std::uint32_t a_handle) noexcept
	{
		return Guard([&] { return DynamicAV::Get(Ref(a_ref), a_handle); }, 0.0f);
	}

	float GetBase(std::uint32_t a_ref, std::uint32_t a_handle) noexcept
	{
		return Guard([&] { return DynamicAV::GetBase(Ref(a_ref), a_handle); }, 0.0f);
	}

	std::uint32_t Set(std::uint32_t a_ref, std::uint32_t a_handle, float a_value) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::Set(Ref(a_ref), a_handle, a_value) }; }, 0u);
	}

	std::uint32_t Mod(std::uint32_t a_ref, std::uint32_t a_handle, float a_delta) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::Mod(Ref(a_ref), a_handle, a_delta) }; }, 0u);
	}

	std::uint32_t Damage(std::uint32_t a_ref, std::uint32_t a_handle, float a_amount) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::Damage(Ref(a_ref), a_handle, a_amount) }; }, 0u);
	}

	std::uint32_t Restore(std::uint32_t a_ref, std::uint32_t a_handle, float a_amount) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::Restore(Ref(a_ref), a_handle, a_amount) }; }, 0u);
	}

	std::uint32_t DeclareJson(const char* a_json, const char* a_source) noexcept
	{
		return Guard([&] {
			std::string error;
			const auto  src = a_source && *a_source ? std::string{ a_source } : std::string{ "external DLL" };
			return static_cast<std::uint32_t>(DynamicAV::DeclareJson(Text(a_json), src, &error));
		}, 0u);
	}

	std::uint32_t RegisterEvaluator(const char* a_name, DynamicAVAPI::Evaluator a_fn, void* a_user) noexcept
	{
		if (!a_name || !*a_name) {
			return 0;
		}
		return Guard([&] {
			if (!a_fn) {
				DynamicAV::RegisterEvaluator(a_name, nullptr);
				return 1u;
			}
			DynamicAV::RegisterEvaluator(a_name, [a_fn, a_user](RE::TESObjectREFR* a_subject, std::span<const float> a_args) {
				const auto id = a_subject ? static_cast<std::uint32_t>(a_subject->GetFormID()) : 0u;
				return a_fn(id, a_args.data(), static_cast<std::uint32_t>(a_args.size()), a_user);
			});
			return 1u;
		}, 0u);
	}

	std::uint32_t ListAdd(const char* a_list, std::uint32_t a_id) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::ListAdd(Text(a_list), a_id) }; }, 0u);
	}

	std::uint32_t ListRemove(const char* a_list, std::uint32_t a_id) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::ListRemove(Text(a_list), a_id) }; }, 0u);
	}

	std::uint32_t ListHas(const char* a_list, std::uint32_t a_id) noexcept
	{
		return Guard([&] { return std::uint32_t{ DynamicAV::ListHas(Text(a_list), a_id) }; }, 0u);
	}

	std::uint32_t ListCount(const char* a_list) noexcept
	{
		return Guard([&] { return static_cast<std::uint32_t>(DynamicAV::ListCount(Text(a_list))); }, 0u);
	}

	std::uint32_t ListAt(const char* a_list, std::uint32_t a_index) noexcept
	{
		return Guard([&] { return DynamicAV::ListAt(Text(a_list), a_index); }, 0u);
	}

	const DynamicAVAPI::V1 api{
		sizeof(DynamicAVAPI::V1),
		Find, NameOf,
		Get, GetBase, Set, Mod, Damage, Restore,
		DeclareJson, RegisterEvaluator,
		ListAdd, ListRemove, ListHas, ListCount, ListAt,
	};
}

extern "C" __declspec(dllexport) const SFCF::DynamicAVAPI::V1* MS_GetDynamicAVV1() noexcept
{
	return &api;
}
