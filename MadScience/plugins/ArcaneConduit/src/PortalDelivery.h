#pragma once
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ARC::Portal::Delivery
{
	enum class Flavor : std::uint8_t { kRift, kVoid, kTemporal, kPlasma, kNanite };

	[[nodiscard]] inline std::optional<Flavor> Resolve(std::string_view key, std::string_view profile)
	{
		if (!key.empty()) {
			if (key == "Portal" || key == "ChaoticRift") return Flavor::kRift;
			if (key == "VoidMaw") return Flavor::kVoid;
			if (key == "TemporalFracture") return Flavor::kTemporal;
			if (key == "PlasmaBreach") return Flavor::kPlasma;
			if (key == "NaniteGate") return Flavor::kNanite;
			return std::nullopt;
		}
		// Legacy spells and imported profiles predate standalone recipe keys.
		std::string id(profile);
		for (char& c : id) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		if (id.find("void") != std::string::npos) return Flavor::kVoid;
		if (id.find("temporal") != std::string::npos) return Flavor::kTemporal;
		if (id.find("plasma") != std::string::npos) return Flavor::kPlasma;
		if (id.find("nanite") != std::string::npos) return Flavor::kNanite;
		return Flavor::kRift;
	}

	[[nodiscard]] constexpr float Lifetime(Flavor flavor, float seconds, float scale)
	{
		const float duration = seconds * scale;
		switch (flavor) {
		case Flavor::kVoid: return duration * 0.65f;
		case Flavor::kTemporal: return duration * 1.35f;
		case Flavor::kNanite: return duration * 1.25f;
		default: return duration;
		}
	}
}
