#include "AimTune.h"

#include "Input.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

namespace ARC::AimTune
{
	namespace
	{
		constexpr const char* kIni = "Data\\SFSE\\Plugins\\ArcaneConduit_AimTune.ini";
		constexpr const char* kOurs = "ZM_Arc_Conduit_IronSights";
		constexpr std::size_t kScan = 0x100;      // bytes of each form searched for the fields
		constexpr std::uint32_t kDefaultKey = 0x57;  // DIK_F11

		bool          g_ready = false;
		std::uint32_t g_key = kDefaultKey;
		// Offsets of the four floats in the form; found one by one (they need not sit in ZNAM order).
		std::size_t   g_off[4]{};  // a, b, c, zoom
		RE::TESForm*  g_form = nullptr;

		// Copies a_size bytes or returns false; the size of a ZOOM form is unknown,
		// so a read past its end must not crash.
		bool SafeRead(const void* a_from, void* a_to, std::size_t a_size) noexcept
		{
			__try {
				std::memcpy(a_to, a_from, a_size);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		bool SafeWrite(void* a_to, const void* a_from, std::size_t a_size) noexcept
		{
			__try {
				std::memcpy(a_to, a_from, a_size);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		struct Snapshot
		{
			bool          ok = false;
			unsigned char bytes[kScan]{};

			[[nodiscard]] float F(std::size_t a_at) const noexcept
			{
				float v;
				std::memcpy(&v, bytes + a_at, sizeof v);
				return v;
			}
		};

		Snapshot Read(const char* a_edid)
		{
			Snapshot s;
			if (auto* form = SFCF::Forms::ByEditorID(a_edid)) {
				s.ok = SafeRead(form, s.bytes, kScan);
			}
			if (!s.ok) {
				REX::WARN("[AimTune] {} not found or not readable.", a_edid);
			}
			return s;
		}

		bool Near(float a_v, float a_want) noexcept { return std::fabs(a_v - a_want) < 1e-4f; }

		bool Locate()
		{
			const auto pacifier = Read("ZM_Pacifier_IronSights");
			const auto scope10 = Read("ZM_Standard_Scope_x10");
			const auto nova = Read("ZM_Novablast_ReflexSight");
			const auto pump = Read("ZM_PumpShotgun");
			if (!pacifier.ok || !scope10.ok || !nova.ok || !pump.ok) {
				return false;
			}
			// Each field: the offset where every reference record holds its known value.
			struct Probe
			{
				const char* name;
				float pacifier, scope10, nova, pump;  // NAN = do not check
			};
			const float any = NAN;
			const Probe probes[4] = {
				{ "a", -0.18f, -5.0f, 0.0f, 0.0f },
				{ "b", 0.0535f, 0.0f, 0.0265f, 0.054f },
				{ "c", 0.0f, 10.0f, 0.0f, 0.0f },
				{ "zoom", 0.0f, 0.0f, -28.0f, -22.0f },
			};
			auto match = [](const Snapshot& s, std::size_t o, float want) { return std::isnan(want) || Near(s.F(o), want); };
			bool all = true;
			std::string where;
			for (int i = 0; i < 4; ++i) {
				const auto& p = probes[i];
				bool found = false;
				for (std::size_t o = 0x10; o + 4 <= kScan && !found; ++o) {
					found = match(pacifier, o, p.pacifier) && match(scope10, o, p.scope10) && match(nova, o, p.nova) && match(pump, o, p.pump) &&
					        // a zero is everywhere: anchor each field on a reference where it is not zero
					        (Near(pacifier.F(o), p.pacifier) && p.pacifier != 0.0f || Near(scope10.F(o), p.scope10) && p.scope10 != 0.0f ||
								Near(nova.F(o), p.nova) && p.nova != 0.0f);
					if (found) {
						g_off[i] = o;
					}
				}
				where += found ? std::format(" {}@+0x{:X}", p.name, g_off[i]) : std::format(" {}?", p.name);
				all = all && found;
			}
			(void)any;
			if (!all) {
				REX::WARN("[AimTune] could not map the ZOOM layout ({}); tuning off.", where);
				for (std::size_t o = 0x10; o + 4 <= 0x80; o += 4) {
					REX::INFO("[AimTune]   +0x{:02X}  pacifier {:9.4f}  x10 {:9.4f}  nova {:9.4f}  pump {:9.4f}", o,
						pacifier.F(o), scope10.F(o), nova.F(o), pump.F(o));
				}
				return false;
			}
			REX::INFO("[AimTune] ZOOM layout:{}.", where);
			return true;
		}

		float IniFloat(const char* a_key, float a_default)
		{
			char buf[64]{};
			GetPrivateProfileStringA("AimTune", a_key, "", buf, sizeof buf, kIni);
			if (!buf[0]) {
				return a_default;
			}
			char* end = nullptr;
			const float v = std::strtof(buf, &end);
			return end != buf && std::isfinite(v) ? v : a_default;
		}

		void Apply(bool a_announce)
		{
			Snapshot cur;
			cur.ok = SafeRead(g_form, cur.bytes, kScan);
			if (!cur.ok) {
				REX::WARN("[AimTune] {} became unreadable.", kOurs);
				return;
			}
			const float old[4] = { cur.F(g_off[0]), cur.F(g_off[1]), cur.F(g_off[2]), cur.F(g_off[3]) };
			const float now[4] = { IniFloat("fA", old[0]), IniFloat("fB", old[1]), IniFloat("fC", old[2]), IniFloat("fZoom", old[3]) };
			auto* base = reinterpret_cast<unsigned char*>(g_form);
			bool ok = true;
			for (int i = 0; i < 4; ++i) {
				ok = SafeWrite(base + g_off[i], &now[i], sizeof(float)) && ok;
			}
			const auto text = std::format("Conduit aim a {:.4f} b {:.4f} c {:.4f} zoom {:.1f}", now[0], now[1], now[2], now[3]);
			REX::INFO("[AimTune] {} (was {:.4f} {:.4f} {:.4f} {:.1f}){}.", text, old[0], old[1], old[2], old[3], ok ? "" : " WRITE FAILED");
			if (a_announce) {
				VmBridge::NotifyHud(ok ? text.c_str() : "Conduit aim: write failed, see MadScience.log");
			}
		}
	}

	void Init()
	{
		g_ready = false;
		if (GetPrivateProfileIntA("AimTune", "bEnabled", 1, kIni) == 0) {
			REX::INFO("[AimTune] disabled in {}.", kIni);
			return;
		}
		g_key = static_cast<std::uint32_t>(GetPrivateProfileIntA("AimTune", "iKey", kDefaultKey, kIni));
		g_form = SFCF::Forms::ByEditorID(kOurs);
		if (!g_form) {
			REX::WARN("[AimTune] {} not loaded; tuning off.", kOurs);
			return;
		}
		if (!Locate()) {
			return;
		}
		Input::Watch(g_key);
		g_ready = true;
		REX::INFO("[AimTune] ready: {} re-reads {} and applies it.", Input::Name(g_key), kIni);
		if (GetPrivateProfileIntA("AimTune", "bApplyOnLoad", 1, kIni) != 0) {
			Apply(false);
		}
	}

	void Update(float)
	{
		if (g_ready && Input::ConsumeTap(g_key, 1.0f)) {
			Apply(true);
		}
	}
}
