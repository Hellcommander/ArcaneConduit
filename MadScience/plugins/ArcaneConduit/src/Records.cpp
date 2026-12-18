#include "Records.h"

#include "Config.h"

#include "RE/B/BGSHazard.h"
#include "RE/B/BGSProjectile.h"
#include "RE/T/TESForm.h"

#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Records
{
	namespace
	{
		// Original field values, keyed by FormID and field name.
		//
		// Snapshotting per field rather than copying the whole data struct
		// keeps this honest about what was actually changed: a field the INI
		// never named has no entry here and is therefore never written back.
		std::unordered_map<RE::TESFormID, std::vector<std::pair<std::string, float>>> g_original;
		std::size_t                                                                  g_applied{ 0 };

		[[nodiscard]] bool NamedByPrefix(const RE::TESForm* a_form)
		{
			// Many record types return "" from GetFormEditorID on 1.16.244; the
			// plugin's EditorID index has them (2026-12-15: every Arc_Hazd_* row
			// in [HazardTuning] was refused as "not ours" and never applied).
			const char*      raw = a_form->GetFormEditorID();
			std::string_view id = raw ? raw : "";
			if (id.empty()) {
				id = SFCF::EditorIDIndex::EditorIDOf(static_cast<std::uint32_t>(a_form->GetFormID()));
			}
			if (id.empty()) {
				return false;
			}
			const auto& prefix = Config::Get().RecordsPrefix();
			return id.starts_with(prefix);
		}

		// A writable float on a record, resolved by name.
		//
		// Hazard radius and lifetime are stored as integers, so they are
		// exposed through a float that rounds on write. That keeps the INI
		// uniform -- every tunable is a number -- without pretending the
		// underlying field holds fractions it cannot.
		struct Slot
		{
			float* real{ nullptr };
			std::uint32_t* integral{ nullptr };
			// A distance the INI may give in legacy units (70 per metre): values
			// above 40 are converted to metres on write.
			bool legacyDistance{ false };

			[[nodiscard]] bool Valid() const noexcept { return real || integral; }

			// The field holds a sane float now (a guard against a wrong layout:
			// an integer read as a float is denormal, garbage is huge or NaN).
			[[nodiscard]] bool Plausible() const
			{
				if (!real) {
					return true;
				}
				const float v = *real;
				return std::isfinite(v) && v >= 0.0f && v < 1.0e6f && (v == 0.0f || v > 1.0e-4f);
			}

			[[nodiscard]] float Read() const
			{
				return real ? *real : static_cast<float>(*integral);
			}

			void Write(float a_value) const
			{
				if (legacyDistance && a_value > 40.0f) {
					a_value /= 70.0f;
				}
				if (real) {
					if (!Plausible()) {
						return;  // layout does not look like what we expect: leave the record alone
					}
					*real = a_value;
					return;
				}
				*integral = static_cast<std::uint32_t>(std::lround(std::max(0.0f, a_value)));
			}
		};

		[[nodiscard]] Slot ProjectileSlot(RE::BGSProjectile* a_proj, std::string_view a_field)
		{
			auto& data = a_proj->data;
			if (a_field == "speed") {
				return { &data.speed, nullptr };
			}
			if (a_field == "range") {
				return { &data.range, nullptr };
			}
			if (a_field == "gravity") {
				return { &data.gravity, nullptr };
			}
			if (a_field == "force") {
				return { &data.force, nullptr };
			}
			if (a_field == "coneSpread") {
				return { &data.coneSpread, nullptr };
			}
			if (a_field == "collisionRadius") {
				return { &data.collisionRadius, nullptr };
			}
			if (a_field == "lifetime") {
				return { &data.lifetime, nullptr };
			}
			if (a_field == "explosionProximity") {
				return { &data.explosionProximity, nullptr };
			}
			if (a_field == "explosionTimer") {
				return { &data.explosionTimer, nullptr };
			}
			if (a_field == "fadeOutTime") {
				return { &data.fadeOutTime, nullptr };
			}
			if (a_field == "relaunchInterval") {
				return { &data.relaunchInterval, nullptr };
			}
			return {};
		}

		[[nodiscard]] Slot HazardSlot(RE::BGSHazard* a_hazard, std::string_view a_field)
		{
			// The record stores radius / lifetime / imageSpaceRadius as floats
			// (HAZD DNAM: Waterfall 10.0 m / 10.0 s, BioSpore 5.0 / 8.0), although
			// CommonLibSF declares them uint32. Writing an integer there made a
			// near-zero radius (2026-12-15). Treated as floats in metres/seconds.
			auto& data = a_hazard->data;
			if (a_field == "radius") {
				return { reinterpret_cast<float*>(&data.radius), nullptr, true };
			}
			if (a_field == "lifetime") {
				return { reinterpret_cast<float*>(&data.lifetime), nullptr };
			}
			if (a_field == "imageSpaceRadius") {
				return { reinterpret_cast<float*>(&data.imageSpaceRadius), nullptr, true };
			}
			if (a_field == "targetInterval") {
				return { &data.targetInterval, nullptr };
			}
			return {};
		}

		// Puts a_form's snapshotted fields back, so an Apply() after an Apply()
		// starts from what the ESM said rather than from the last edit.
		template <class T>
		void Rewind(T* a_typed, Slot (*a_resolve)(T*, std::string_view))
		{
			const auto it = g_original.find(a_typed->GetFormID());
			if (it == g_original.end()) {
				return;
			}
			for (const auto& [field, value] : it->second) {
				const auto slot = a_resolve(a_typed, field);
				if (slot.Valid()) {
					slot.Write(value);
				}
			}
			g_original.erase(it);
		}

		template <class T>
		void ApplyTo(
			const std::vector<RecordTweak>& a_tweaks,
			Slot (*a_resolve)(T*, std::string_view),
			const char* a_what)
		{
			for (const auto& tweak : a_tweaks) {
				auto* typed = SFCF::Forms::ByEditorID<T>(tweak.editorID);
				if (!typed) {
					REX::WARN(
						"[Records] no {} named '{}'; is ArcaneConduit.esm loaded?",
						a_what,
						tweak.editorID);
					continue;
				}

				if (!typed->template Is<T>()) {
					// ByEditorID does not check the form type, so a name that
					// happens to belong to a different record would otherwise
					// be reinterpreted as this one and written through.
					REX::WARN(
						"[Records] '{}' is not a {}; refusing to write to it.",
						tweak.editorID,
						a_what);
					continue;
				}

				if (!NamedByPrefix(typed)) {
					REX::WARN(
						"[Records] '{}' does not start with '{}'; refusing to retune a "
						"record this mod does not own.",
						tweak.editorID,
						Config::Get().RecordsPrefix());
					continue;
				}

				Rewind<T>(typed, a_resolve);

				auto& snapshot = g_original[typed->GetFormID()];
				bool  wrote = false;

				for (const auto& [field, value] : tweak.fields) {
					const auto slot = a_resolve(typed, field);
					if (!slot.Valid()) {
						REX::WARN(
							"[Records] {} '{}' has no tunable field '{}'; ignored.",
							a_what,
							tweak.editorID,
							field);
						continue;
					}

					snapshot.emplace_back(field, slot.Read());
					slot.Write(value);
					wrote = true;

					if (Config::Get().Verbose()) {
						REX::DEBUG(
							"[Records] {} '{}' {} {} -> {}.",
							a_what,
							tweak.editorID,
							field,
							snapshot.back().second,
							value);
					}
				}

				if (!wrote) {
					g_original.erase(typed->GetFormID());
					continue;
				}
				++g_applied;
			}
		}
	}

	void Apply()
	{
		g_applied = 0;

		const auto& cfg = Config::Get();
		if (!cfg.RecordsEnabled()) {
			return;
		}
		if (cfg.ProjectileTweaks().empty() && cfg.HazardTweaks().empty()) {
			return;
		}

		ApplyTo<RE::BGSProjectile>(cfg.ProjectileTweaks(), &ProjectileSlot, "projectile");
		ApplyTo<RE::BGSHazard>(cfg.HazardTweaks(), &HazardSlot, "hazard");

		if (g_applied > 0) {
			REX::INFO("ArcaneConduit retuned {} record(s) natively.", g_applied);
		}
	}

	std::size_t Count()
	{
		return g_applied;
	}

	void Restore()
	{
		for (const auto& [id, fields] : g_original) {
			auto* form = RE::TESForm::LookupByID(id);
			if (!form) {
				continue;
			}

			for (const auto& [field, value] : fields) {
				Slot slot;
				if (form->Is<RE::BGSProjectile>()) {
					slot = ProjectileSlot(static_cast<RE::BGSProjectile*>(form), field);
				} else if (form->Is<RE::BGSHazard>()) {
					slot = HazardSlot(static_cast<RE::BGSHazard*>(form), field);
				}
				if (slot.Valid()) {
					slot.Write(value);
				}
			}
		}
		g_original.clear();
		g_applied = 0;
	}
}
