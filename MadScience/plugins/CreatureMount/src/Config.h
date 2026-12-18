#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace CMT
{
	struct Settings
	{
		bool enabled{ false };
		bool verbose{ false };

		bool requireTag{ false };
		bool allowKeywords{ true };
		bool allowActorFlag{ true };
		bool allowFormList{ true };
		bool allowEditorIDs{ true };
		bool allowUntaggedBones{ false };

		struct SeatBinding
		{
			std::string keyword;
			std::string node;
			float       offsetZ{ 0.0f };
			float       speed{ 0.0f };
		};

		std::vector<std::string> keywords;
		std::vector<std::string> skipKeywords;
		std::vector<std::string> formLists;
		std::vector<std::string> editorIDs;
		std::vector<std::string> raceEditorIDs;
		std::vector<SeatBinding> seats;

		// Metres and metres/second (world units are metres; the old values were legacy units, 70 per metre:
		// 2026-12-12 SeatOffsetZ=12 put the rider 12 m above the seat and DismountOffset=48 threw them 48 m).
		float range{ 2.6f };
		float seatOffsetZ{ 0.17f };
		float dismountOffset{ 0.7f };
		float maxSpeed{ 4.6f };
		bool  steerFromPlayer{ true };
		bool  pacifyMount{ true };
		bool  dismountOnJump{ true };
		bool  dismountOnActivate{ true };
		bool  dismountOnDeath{ true };
		bool  dismountOnTeleport{ true };
		float teleportDelta{ 14.6f };
		bool  hostileOk{ false };
		bool  deadOk{ false };
		bool  teammateOnly{ false };
		bool  hudNotify{ true };
		std::uint32_t hotkeyVK{ 0x48 };
		std::uint32_t activateVK{ 0x45 };
		std::uint32_t jumpVK{ 0x20 };
		bool          gamepadY{ true };
		bool          gamepadA{ true };
		bool          forceThirdPerson{ true };
		float lookDot{ 0.35f };
	};

	class Config
	{
	public:
		static Config& Get();

		void Load();

		[[nodiscard]] const Settings& GetSettings() const noexcept { return _settings; }

	private:
		Settings _settings;
	};
}
