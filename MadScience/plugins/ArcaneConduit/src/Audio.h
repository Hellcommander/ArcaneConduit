#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace ARC::Audio
{
	// Plugin-side mix beside vanilla Wwise. Files live under
	// Data/Sound/ArcaneConduit/<event>.{wav,flac,mp3,ogg,m4a,wma,aac}.
	//
	// Playback keeps the file's own sample rate (8 kHz–192 kHz) and bit
	// depth, including packed 24-bit PCM. Starfield's Wwise path is
	// unchanged; this only feeds XAudio2.
	//
	// Spell mods do not swap events. Play always starts from the delivery
	// wav (dry). Payload tags, MaterialID, Overheat, dual-cast fusion, and
	// Host/Amalgam Count re-process that clip: cents pitch, one XAudio2
	// biquad, cutoff LFO (phaser/storm), drive (saturation stand-in), and
	// an optional reverb send. No second bank.
	//
	// PlayImpact is the same rule with a small layer set (transient / body /
	// splash / overhead tail). Contact, energy, wetness, height, occupancy
	// occlusion, and corruption retint those dries — they do not pick a
	// unique wav per variant.

	void Init();
	void Shutdown();
	void Update();

	// Returns a playing-id (0 on invalid input, disabled audio or playback failure).
	// Missing clips use an alternate mix, a field sound or a generated cue.
	// Looping voices stay alive until Stop/Release/StopAll.
	std::uint32_t Play(const char* a_event, const RE::NiPoint3& a_pos, bool a_loop = false);

	enum class Contact : std::uint8_t
	{
		Direct = 0,
		Glance,
		Splash,
		Projectile,
		Cut,
		Column
	};

	struct Impact
	{
		RE::NiPoint3  pos{};
		std::uint32_t material{ 0 };
		float         energy{ 1.0f };
		Contact       contact{ Contact::Direct };
		float         height{ 0.0f };
		float         wetness{ -1.0f };
		std::uint32_t seed{ 0 };
		RE::NiPoint3  velocity{};
		bool          leftover{ false };
		bool          fractured{ false };
		bool          parasitic{ false };
		bool          chaotic{ false };
		bool          voidTouched{ false };
	};

	// Layered one-shots. Missing hydro_* clips fall back to field_burst.
	// Returns the first layer's playing-id (0 if every layer failed).
	std::uint32_t PlayImpact(const Impact& a_hit);

	void Stop(std::uint32_t a_id);
	void Release(std::uint32_t& a_id);
	void Move(std::uint32_t a_id, const RE::NiPoint3& a_pos);
	void StopAll();
}
