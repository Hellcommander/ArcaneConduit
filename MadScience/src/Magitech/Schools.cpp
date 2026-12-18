#include "Magitech/Schools.h"

#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace Magitech
{
	namespace
	{
		[[nodiscard]] std::string Fold(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] std::string_view StripSpellPrefix(std::string_view a_editorID)
		{
			constexpr std::string_view kPrefix{ "arcspell" };
			const auto folded = Fold(a_editorID);
			if (folded.size() > kPrefix.size() && folded.compare(0, kPrefix.size(), kPrefix) == 0) {
				// Return the original with the Arc_Spell_ prefix skipped by
				// counting how many raw characters that prefix occupied.
				std::size_t kept = 0;
				std::size_t i = 0;
				while (i < a_editorID.size() && kept < kPrefix.size()) {
					const auto c = static_cast<unsigned char>(a_editorID[i]);
					++i;
					if (std::isspace(c) != 0 || c == '_' || c == '-') {
						continue;
					}
					++kept;
				}
				return a_editorID.substr(i);
			}
			return a_editorID;
		}
	}

	School ParseSchool(std::string_view a_name) noexcept
	{
		const auto key = Fold(a_name);
		if (key == "atmospherics" || key == "atmo") {
			return School::Atmospherics;
		}
		if (key == "bindings" || key == "bind") {
			return School::Bindings;
		}
		if (key == "cryonics" || key == "cryo") {
			return School::Cryonics;
		}
		if (key == "entropy") {
			return School::Entropy;
		}
		if (key == "gravitics" || key == "grav") {
			return School::Gravitics;
		}
		if (key == "kinetics" || key == "kinet") {
			return School::Kinetics;
		}
		if (key == "osmotics" || key == "osmo") {
			return School::Osmotics;
		}
		if (key == "phasics" || key == "phasic") {
			return School::Phasics;
		}
		if (key == "photonics" || key == "photo") {
			return School::Photonics;
		}
		if (key == "pyrolysis" || key == "pyro") {
			return School::Pyrolysis;
		}
		if (key == "synthetics" || key == "synth") {
			return School::Synthetics;
		}
		if (key == "vitalics" || key == "vital") {
			return School::Vitalics;
		}
		if (key == "voltaics" || key == "volt" || key == "arc") {
			return School::Voltaics;
		}
		if (key == "abyssal" || key == "abyss") {
			return School::Abyssal;
		}
		if (key == "celestial" || key == "cele") {
			return School::Celestial;
		}
		return School::Unknown;
	}

	School SchoolOfEditorID(std::string_view a_editorID) noexcept
	{
		static const std::unordered_map<std::string, School> kCatalog{
			// Atmospherics
			{ "vortex", School::Atmospherics },
			{ "pressurejet", School::Atmospherics },
			{ "shearwind", School::Atmospherics },
			{ "gustbloom", School::Atmospherics },
			{ "shearwell", School::Atmospherics },
			{ "razordisk", School::Atmospherics },
			// Bindings
			{ "anchorchain", School::Bindings },
			{ "ballandchain", School::Bindings },
			{ "lockframe", School::Bindings },
			{ "lashwire", School::Bindings },
			{ "manacle", School::Bindings },
			{ "flytrap", School::Bindings },
			// Cryonics
			{ "rimeshard", School::Cryonics },
			{ "glacialsnare", School::Cryonics },
			{ "rimeburst", School::Cryonics },
			{ "hardlock", School::Cryonics },
			{ "absolutezero", School::Cryonics },
			{ "cryostorm", School::Cryonics },
			{ "cryobloom", School::Cryonics },
			{ "shardcluster", School::Cryonics },
			// Entropy
			{ "rotbrand", School::Entropy },
			{ "halflife", School::Entropy },
			{ "unmake", School::Entropy },
			{ "miasma", School::Entropy },
			{ "deathknell", School::Entropy },
			{ "latticebolt", School::Entropy },
			{ "exoticpod", School::Entropy },
			// Gravitics
			{ "gravlance", School::Gravitics },
			{ "singularity", School::Gravitics },
			{ "foldwell", School::Gravitics },
			{ "tremorshear", School::Gravitics },
			{ "aegis", School::Gravitics },
			{ "gravitywell", School::Gravitics },
			{ "vacuumcollapse", School::Gravitics },
			{ "nullfield", School::Gravitics },
			{ "quantumspindle", School::Gravitics },
			{ "inertialshock", School::Gravitics },
			{ "chaoticrift", School::Gravitics },
			// Kinetics
			{ "kineticdump", School::Kinetics },
			{ "stutterstep", School::Kinetics },
			{ "needleswarm", School::Kinetics },
			{ "impactram", School::Kinetics },
			{ "massbloom", School::Kinetics },
			{ "quakefield", School::Kinetics },
			{ "massdriver", School::Kinetics },
			// Osmotics
			{ "siphonlash", School::Osmotics },
			{ "drainfield", School::Osmotics },
			// Phasics
			{ "phaseveil", School::Phasics },
			{ "darkwell", School::Phasics },
			{ "foldstep", School::Phasics },
			{ "decoherence", School::Phasics },
			{ "darkphoton", School::Phasics },
			{ "voidbloom", School::Phasics },
			{ "abysswell", School::Phasics },
			{ "chronofield", School::Phasics },
			{ "ribbonlash", School::Phasics },
			{ "voidneedle", School::Phasics },
			{ "voidmaw", School::Phasics },
			{ "temporalfraction", School::Phasics },
			// Photonics
			{ "photonicedge", School::Photonics },
			{ "flashblind", School::Photonics },
			{ "tracerflare", School::Photonics },
			{ "whiteout", School::Photonics },
			{ "solarlance", School::Photonics },
			// Pyrolysis
			{ "emberlance", School::Pyrolysis },
			{ "cinderburst", School::Pyrolysis },
			{ "pyrebrand", School::Pyrolysis },
			{ "heliospike", School::Pyrolysis },
			{ "burnfence", School::Pyrolysis },
			{ "emberbloom", School::Pyrolysis },
			{ "cinderwell", School::Pyrolysis },
			{ "plasmabreach", School::Pyrolysis },
			// Synthetics
			{ "overclock", School::Synthetics },
			{ "ablative", School::Synthetics },
			{ "hardlight", School::Synthetics },
			{ "nanitecloud", School::Synthetics },
			{ "sentinelmotes", School::Synthetics },
			{ "nanitegate", School::Synthetics },
			// Vitalics
			{ "mendfield", School::Vitalics },
			{ "bulwark", School::Vitalics },
			{ "patchkit", School::Vitalics },
			{ "chorusmend", School::Vitalics },
			{ "repairsphere", School::Vitalics },
			{ "menderbolt", School::Vitalics },
			{ "repairdrone", School::Vitalics },
			// Voltaics
			{ "arcbolt", School::Voltaics },
			{ "ionsquall", School::Voltaics },
			{ "stormfork", School::Voltaics },
			{ "linearc", School::Voltaics },
			{ "sustainedarc", School::Voltaics },
			{ "staticveil", School::Voltaics },
			{ "zeropoint", School::Voltaics },
			{ "stormweb", School::Voltaics },
			{ "thunderfield", School::Voltaics },
			{ "ricochetarc", School::Voltaics },
			{ "thunderclap", School::Voltaics },
			// Abyssal
			{ "tendrilchoir", School::Abyssal },
			{ "mawofthedeep", School::Abyssal },
			{ "watchereye", School::Abyssal },
			{ "crawlingmass", School::Abyssal },
			{ "bloodweave", School::Abyssal },
			{ "graveecho", School::Abyssal },
			{ "eldritchseed", School::Abyssal },
			{ "fleshchain", School::Abyssal },
			{ "whisperrift", School::Abyssal },
			{ "parasitebloom", School::Abyssal },
			// Celestial
			{ "seraphim", School::Celestial },
			{ "cherubim", School::Celestial },
			{ "ophanim", School::Celestial },
			// Liquid catalog runes
			{ "arcanesludge", School::Osmotics },
			{ "voidgel", School::Entropy },
			{ "plasmastream", School::Voltaics },
		};

		const auto key = Fold(StripSpellPrefix(a_editorID));
		if (const auto it = kCatalog.find(key); it != kCatalog.end()) {
			return it->second;
		}
		return School::Unknown;
	}
}
