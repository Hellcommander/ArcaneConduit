#include "PlanetContext.h"
#include "BoltThermalCore.h"

#include "Config.h"
#include "Essence.h"
#include "Templates.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSLocation.h"
#include "RE/B/BGSPlanetData.h"
#include "RE/F/FormTypes.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::PlanetContext
{
	namespace
	{
		enum class Air : std::uint8_t
		{
			kUnknown = 0,
			kOxygen,
			kVacuum,
			kOther,
		};

		float       g_localG{ 1.0f };
		float       g_planetG{ 1.0f };
		float       g_pressure{ 1.0f };
		float       g_tempC{ 15.0f };
		std::string g_atmo;
		std::string g_planetEditor;
		Air         g_air{ Air::kUnknown };
		bool        g_shirtSleeve{ false };
		bool        g_haveClimate{ false };
		float       g_floraAbundance{ 0.0f };
		float       g_resourceSpeed{ 0.0f };

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out(a_text);
			for (char& ch : out) {
				if (ch >= 'A' && ch <= 'Z') {
					ch = static_cast<char>(ch - 'A' + 'a');
				}
			}
			return out;
		}

		[[nodiscard]] Air ClassifyAir(std::string_view a_editor)
		{
			const auto id = Lower(a_editor);
			if (id.empty()) {
				return Air::kUnknown;
			}
			if (id.find("vacuum") != std::string::npos ||
				id.find("none") != std::string::npos ||
				id.find("noatmo") != std::string::npos ||
				id.find("empty") != std::string::npos) {
				return Air::kVacuum;
			}
			if (id.find("o2") != std::string::npos ||
				id.find("oxygen") != std::string::npos) {
				return Air::kOxygen;
			}
			return Air::kOther;
		}

		// Papyrus pressure is usually atmospheres. A 0-100 percentage has
		// shown up in a few records; fold that down so 100 → 1.0.
		[[nodiscard]] float NormalizePressure(float a_raw)
		{
			if (!std::isfinite(a_raw) || a_raw < 0.0f) {
				return 0.0f;
			}
			if (a_raw > 5.0f) {
				return a_raw / 100.0f;
			}
			return a_raw;
		}

		// PNDT stores Celsius. A Kelvin leftover would be > 200.
		[[nodiscard]] float NormalizeTemp(float a_raw)
		{
			if (!std::isfinite(a_raw)) {
				return Config::Get().PlanetTempRef();
			}
			if (a_raw > 200.0f) {
				return a_raw - 273.15f;
			}
			return a_raw;
		}

		[[nodiscard]] float ClampScale(float a_scale)
		{
			const auto& cfg = Config::Get();
			return std::clamp(a_scale, cfg.PlanetScaleMin(), cfg.PlanetScaleMax());
		}

		[[nodiscard]] float Lerp(float a_a, float a_b, float a_t)
		{
			return a_a + ((a_b - a_a) * std::clamp(a_t, 0.0f, 1.0f));
		}

		// 0 at vacuum, 1 at Earth ref, >1 in thick air.
		[[nodiscard]] float PressureNorm()
		{
			const float ref = std::max(Config::Get().PlanetPressureRef(), 0.01f);
			const float p = g_shirtSleeve ? ref : g_pressure;
			return p / ref;
		}

		[[nodiscard]] Air EffectiveAir()
		{
			if (g_shirtSleeve) {
				return Air::kOxygen;
			}
			if (g_air == Air::kVacuum) {
				return Air::kVacuum;
			}
			if (PressureNorm() <= 0.08f) {
				return Air::kVacuum;
			}
			return g_air;
		}

		[[nodiscard]] bool InteriorCabin(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return false;
			}
			auto* cell = a_ref->parentCell;
			if (!cell || !cell->IsInterior()) {
				return false;
			}
			const float local = a_ref->GetGravityScale();
			// A ship in orbit is 1g inside a 0g world. A cave matches the
			// planet. The 0.25 gap is wider than weather jitter and tighter
			// than Jemison (1.0) vs a moon (~0.16).
			return std::abs(local - g_planetG) > 0.25f;
		}

		void SampleGravity()
		{
			auto* player = Essence::PlayerActor();
			if (!player) {
				g_localG = 1.0f;
				g_shirtSleeve = false;
				return;
			}
			if (player->IsInZeroGravity()) {
				g_localG = 0.0f;
			} else {
				const float g = player->GetGravityScale();
				g_localG = (g > 0.001f) ? g : (g_haveClimate ? g_planetG : 1.0f);
			}
			g_shirtSleeve = InteriorCabin(player);
		}
	}

	void Init()
	{
		g_localG = 1.0f;
		g_planetG = 1.0f;
		g_pressure = Config::Get().PlanetPressureRef();
		g_tempC = Config::Get().PlanetTempRef();
		g_atmo.clear();
		g_planetEditor.clear();
		g_air = Air::kUnknown;
		g_shirtSleeve = false;
		g_haveClimate = false;
		g_floraAbundance = 0.0f;
		g_resourceSpeed = 0.0f;
		if (Config::Get().PlanetEnabled()) {
			REX::INFO(
				"ArcaneConduit planet scaling on (g ref {:.2f}, p ref {:.2f}, "
				"T ref {:.0f} C, clamp {:.2f}..{:.2f}).",
				Config::Get().PlanetGravityRef(),
				Config::Get().PlanetPressureRef(),
				Config::Get().PlanetTempRef(),
				Config::Get().PlanetScaleMin(),
				Config::Get().PlanetScaleMax());
		}
	}

	namespace
	{
		// The planet EditorID normally arrives from Papyrus (SetFlora, fed by
		// GetCurrentPlanet). That callback never came on 2026-12-05: standing on
		// Foldwake for a minute, PlanetEditorID() stayed empty, so nothing keyed
		// on the planet (terrain shape, land segments) ran. For the mod's own
		// planets the answer is in the records: the player's location, or one of
		// its parents, is Arc_Lctn_<Stem>, and the planet is Arc_Pndt_<Stem>.
		struct OwnPlanet
		{
			std::uint32_t location{ 0 };
			std::string   planet;
		};
		std::vector<OwnPlanet> g_ownPlanets;
		bool                   g_ownPlanetsBuilt{ false };
		bool                   g_planetFromLocation{ false };

		void BuildOwnPlanets()
		{
			g_ownPlanetsBuilt = true;
			const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
			auto       list = ini.GetString(
				"PlanetTerrain", "sOwnPlanets",
				"VeilNursery,Pyrezero,Foldwake,Fluxmere,Hollowmere,Patchwork,Alkahest,Shattercrust");
			std::size_t start = 0;
			while (start <= list.size()) {
				const auto end = list.find(',', start);
				auto       stem = list.substr(start, end == std::string::npos ? std::string::npos : end - start);
				while (!stem.empty() && stem.front() == ' ') {
					stem.erase(stem.begin());
				}
				while (!stem.empty() && stem.back() == ' ') {
					stem.pop_back();
				}
				if (!stem.empty()) {
					auto* location = SFCF::Forms::ByEditorID("Arc_Lctn_" + stem);
					auto* planet = SFCF::Forms::ByEditorID("Arc_Pndt_" + stem);
					if (location && planet) {
						g_ownPlanets.push_back({ location->GetFormID(), "Arc_Pndt_" + stem });
					} else {
						REX::WARN("[Planet] own planet '{}': location or planet record not found.", stem);
					}
				}
				if (end == std::string::npos) {
					break;
				}
				start = end + 1;
			}
			REX::INFO("[Planet] {} own planet(s) resolved from the player's location.", g_ownPlanets.size());
		}

		void ResolveFromLocation()
		{
			if (!g_ownPlanetsBuilt) {
				BuildOwnPlanets();
			}
			if (g_ownPlanets.empty()) {
				return;
			}
			const std::string* found = nullptr;
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				// Raw pointers only: copying the smart pointer calls an unmapped function on 1.16.244.
				auto* location = player->GetCurrentLocation();
				for (int depth = 0; location && depth < 8 && !found; ++depth) {
					const auto id = location->GetFormID();
					for (const auto& own : g_ownPlanets) {
						if (own.location == id) {
							found = &own.planet;
							break;
						}
					}
					location = location->parentLocation.get();
				}
			}
			if (found) {
				if (g_planetEditor != *found) {
					g_planetEditor = *found;
					REX::INFO("[Planet] player is on {} (from location).", g_planetEditor);
				}
				g_planetFromLocation = true;
			} else if (g_planetFromLocation) {
				// Left the planet. A Papyrus-fed value is not ours to clear.
				g_planetFromLocation = false;
				g_planetEditor.clear();
				REX::INFO("[Planet] player left the mod's planets.");
			}
		}
	}

	void Update(float)
	{
		ResolveFromLocation();
		if (!Config::Get().PlanetEnabled()) {
			return;
		}
		SampleGravity();
	}

	void SetClimate(
		float        a_planetGravity,
		float        a_pressure,
		float        a_temperature,
		RE::TESForm* a_atmosphere)
	{
		g_haveClimate = true;
		g_planetG = std::isfinite(a_planetGravity) && a_planetGravity >= 0.0f ?
			a_planetGravity :
			1.0f;
		g_pressure = NormalizePressure(a_pressure);
		g_tempC = NormalizeTemp(a_temperature);
		g_atmo.clear();
		g_air = Air::kUnknown;
		if (a_atmosphere) {
			if (const char* id = a_atmosphere->GetFormEditorID(); id && id[0]) {
				g_atmo = id;
				g_air = ClassifyAir(g_atmo);
			}
		}
		if (g_pressure <= 0.02f && g_planetG <= 0.02f && g_air == Air::kUnknown) {
			g_air = Air::kVacuum;
		}
		SampleGravity();
		if (Config::Get().Verbose()) {
			REX::DEBUG("[Planet] {}", Describe());
		}
	}

	void SetFlora(float a_abundance, RE::TESForm* a_planet)
	{
		g_floraAbundance = std::isfinite(a_abundance) && a_abundance > 0.0f ? a_abundance : 0.0f;
		g_resourceSpeed = 0.0f;
		g_planetEditor.clear();
		if (a_planet) {
			if (const char* id = a_planet->GetFormEditorID(); id && id[0]) {
				g_planetEditor = id;
			}
			if (a_planet->GetFormType() == RE::FormType::kPNDT) {
				auto* pndt = static_cast<RE::BGSPlanet::PlanetData*>(a_planet);
				g_resourceSpeed = static_cast<float>(pndt->resourceCreationSpeed);
			}
		}
		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Planet] flora abundance={:.1f} resourceSpeed={:.0f} scale={:.2f}",
				g_floraAbundance,
				g_resourceSpeed,
				FloraScale());
		}
	}

	bool Enabled()
	{
		return Config::Get().PlanetEnabled();
	}

	float LocalGravity()
	{
		return g_localG;
	}

	float PlanetGravity()
	{
		return g_planetG;
	}

	float Pressure()
	{
		return g_shirtSleeve ? Config::Get().PlanetPressureRef() : g_pressure;
	}

	float AirDensity()
	{
		if (!g_shirtSleeve && g_air == Air::kVacuum) {
			return 0.0f;
		}
		return BoltThermal::AirDensity(Pressure(), TemperatureC());
	}

	float TemperatureC()
	{
		return g_shirtSleeve ? Config::Get().PlanetTempRef() : g_tempC;
	}

	const std::string& Atmosphere()
	{
		return g_atmo;
	}

	const std::string& PlanetEditorID()
	{
		return g_planetEditor;
	}

	bool ShirtSleeve()
	{
		return g_shirtSleeve;
	}

	float Impulse(float a_authored)
	{
		if (!Enabled()) {
			return a_authored;
		}
		const auto& cfg = Config::Get();
		const float ref = std::max(cfg.PlanetGravityRef(), 0.01f);
		const float g = g_localG / ref;
		const float scale = 1.0f + ((g - 1.0f) * cfg.PlanetWellGravityWeight());
		return a_authored * ClampScale(scale);
	}

	float Radius(float a_authored)
	{
		if (!Enabled()) {
			return a_authored;
		}
		const auto& cfg = Config::Get();
		const float p = PressureNorm();
		const float scale = (p <= 1.0f) ?
			Lerp(cfg.PlanetBlastVacuum(), 1.0f, p) :
			Lerp(1.0f, cfg.PlanetBlastHigh(), std::min((p - 1.0f) / 1.5f, 1.0f));
		return a_authored * ClampScale(scale);
	}

	float Range(float a_authored)
	{
		if (!Enabled()) {
			return a_authored;
		}
		const auto& cfg = Config::Get();
		const float p = PressureNorm();
		const float scale = (p <= 1.0f) ?
			Lerp(cfg.PlanetBeamVacuum(), 1.0f, p) :
			Lerp(1.0f, cfg.PlanetBeamHigh(), std::min((p - 1.0f) / 1.5f, 1.0f));
		return a_authored * ClampScale(scale);
	}

	float Drag(float a_authored)
	{
		if (!Enabled()) {
			return a_authored;
		}
		const auto& cfg = Config::Get();
		const float p = PressureNorm();
		const float scale = (p <= 1.0f) ?
			Lerp(cfg.PlanetDragVacuum(), 1.0f, p) :
			Lerp(1.0f, cfg.PlanetDragHigh(), std::min((p - 1.0f) / 1.5f, 1.0f));
		return a_authored * ClampScale(scale);
	}

	float Damage(float a_authored)
	{
		return DamageFor(Templates::DominantSchool(), a_authored);
	}

	float DamageFor(std::string_view a_school, float a_authored)
	{
		if (!Enabled() || a_authored <= 0.0f) {
			return a_authored;
		}
		const auto& cfg = Config::Get();
		const auto  school = Lower(a_school);
		const auto  air = EffectiveAir();
		const float temp = TemperatureC();
		float       scale = 1.0f;

		const auto heat = [&]() {
			float s = 1.0f;
			if (air == Air::kOxygen) {
				s *= cfg.PlanetHeatO2();
			} else if (air == Air::kVacuum) {
				s *= cfg.PlanetHeatVacuum();
			}
			if (temp >= cfg.PlanetTempHotC()) {
				s *= cfg.PlanetHeatHot();
			} else if (temp <= cfg.PlanetTempColdC()) {
				s *= cfg.PlanetHeatCold();
			}
			return s;
		};
		const auto frost = [&]() {
			float s = 1.0f;
			if (temp <= cfg.PlanetTempColdC()) {
				s *= cfg.PlanetFrostCold();
			} else if (temp >= cfg.PlanetTempHotC()) {
				s *= cfg.PlanetFrostHot();
			}
			if (air == Air::kVacuum) {
				s *= 0.92f;
			}
			return s;
		};
		const auto shock = [&]() {
			const float p = PressureNorm();
			if (p <= 1.0f) {
				return Lerp(cfg.PlanetShockVacuum(), 1.0f, p);
			}
			return Lerp(1.0f, cfg.PlanetShockThick(), std::min((p - 1.0f) / 1.5f, 1.0f));
		};

		if (school == "pyrolysis" || school == "photonics") {
			scale = heat();
		} else if (school == "cryonics") {
			scale = frost();
		} else if (school == "voltaics") {
			scale = shock();
		} else if (school == "gravitics" || school == "kinetics" || school == "bindings") {
			const float ref = std::max(cfg.PlanetGravityRef(), 0.01f);
			scale = 1.0f + (((g_localG / ref) - 1.0f) * cfg.PlanetWellGravityWeight());
		} else if (school == "atmospherics") {
			scale = PressureNorm();
			if (scale < 0.55f) {
				scale = 0.55f;
			}
		} else if (school == "phasics") {
			scale = (EffectiveAir() == Air::kVacuum || PressureNorm() < 0.2f) ? 1.18f : 1.0f;
		}

		return a_authored * ClampScale(scale);
	}

	float GravityAccel(float a_authored)
	{
		if (!Enabled()) {
			return a_authored;
		}
		const float ref = std::max(Config::Get().PlanetGravityRef(), 0.01f);
		return a_authored * (g_localG / ref);
	}

	float LocalGravityOf(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return g_localG;
		}
		if (a_ref->IsInZeroGravity()) {
			return 0.0f;
		}
		const float g = a_ref->GetGravityScale();
		return g > 0.001f ? g : g_localG;
	}

	float FloraAbundance()
	{
		return g_floraAbundance;
	}

	float ResourceSpeed()
	{
		return g_resourceSpeed;
	}

	float FloraScale()
	{
		if (!Enabled()) {
			return 1.0f;
		}
		const auto& cfg = Config::Get();
		float       scale = 1.0f + (g_floraAbundance * cfg.FloraAbundanceWeight());
		if (g_resourceSpeed > 0.0f) {
			scale *= g_resourceSpeed / std::max(cfg.FloraResourceSpeedRef(), 1.0f);
		}
		return ClampScale(scale);
	}

	std::string Describe()
	{
		std::string air = "unknown";
		switch (EffectiveAir()) {
		case Air::kOxygen:
			air = "o2";
			break;
		case Air::kVacuum:
			air = "vacuum";
			break;
		case Air::kOther:
			air = "other";
			break;
		case Air::kUnknown:
			break;
		}
		char buf[192];
		std::snprintf(
			buf,
			sizeof(buf),
			"local g=%.2f planet g=%.2f p=%.2f T=%.0fC air=%s atmo='%s'%s",
			g_localG,
			g_planetG,
			Pressure(),
			TemperatureC(),
			air.c_str(),
			g_atmo.c_str(),
			g_shirtSleeve ? " cabin" : "");
		return buf;
	}
}
