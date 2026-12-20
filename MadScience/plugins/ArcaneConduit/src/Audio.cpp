#include "Audio.h"

#include "ChargedRunes.h"
#include "ClusterBomb.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "DualCast.h"
#include "ElectricOrb.h"
#include "Essence.h"
#include "FrameBudget.h"
#include "Hydra.h"
#include "MiniTwister.h"
#include "CatchProjectile.h"
#include "ReflectEnergy.h"
#include "BurgeoningGrowth.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Twining.h"
#include "SpellPages.h"
#include "Spells.h"
#include "WaveField.h"
#include "Wetness.h"
#include "Wildmagic.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESObjectCELL.h"

#include "REX/LOG.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <windows.h>
#undef min
#undef max
#include <mmreg.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <xaudio2.h>
#include <xaudio2fx.h>

#ifndef WAVE_FORMAT_IEEE_FLOAT
#define WAVE_FORMAT_IEEE_FLOAT 0x0003
#endif
#ifndef WAVE_FORMAT_EXTENSIBLE
#define WAVE_FORMAT_EXTENSIBLE 0xFFFE
#endif

namespace ARC::Audio
{
	namespace
	{
		constexpr std::uint32_t kMinRate = 8'000;
		constexpr std::uint32_t kMaxRate = 192'000;
		constexpr std::size_t   kMaxFile = 80ull * 1024ull * 1024ull;
		constexpr std::size_t   kMaxPcm = 96ull * 1024ull * 1024ull;

		struct Clip
		{
			WAVEFORMATEX           format{};
			std::vector<std::byte> pcm;
		};

		struct VoiceCallback : IXAudio2VoiceCallback
		{
			void STDMETHODCALLTYPE OnBufferEnd(void*) override { finished = true; }
			void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
			void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
			void STDMETHODCALLTYPE OnStreamEnd() override { finished = true; }
			void STDMETHODCALLTYPE OnBufferStart(void*) override {}
			void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
			void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override { finished = true; }

			std::atomic<bool> finished{ false };
		};

		struct Voice
		{
			IXAudio2SourceVoice*           source{ nullptr };
			std::unique_ptr<VoiceCallback> callback;
			RE::NiPoint3                   pos;
			bool                           loop{ false };
			float                          drive{ 1.0f };
			std::uint32_t                  rate{ 44100 };
			std::uint16_t                  channels{ 1 };
			float                          cutoffHz{ 0.0f };
			float                          lfoHz{ 0.0f };
			float                          lfoDepth{ 0.0f };
			float                          lfoPhase{ 0.0f };
			bool                           pulseLpHp{ false };
			bool                           useFilter{ false };
			bool                           chargeRunes{ false };
			XAUDIO2_FILTER_PARAMETERS      filter{};
			float                          baseRatio{ 1.0f };
			float                          doppler{ 1.0f };
			RE::NiPoint3                   lastPos{};
			bool                           haveLastPos{ false };
		};

		IXAudio2*               g_xaudio{ nullptr };
		IXAudio2MasteringVoice* g_master{ nullptr };
		IXAudio2SubmixVoice*    g_reverb{ nullptr };
		IUnknown*               g_reverbApo{ nullptr };
		std::mutex              g_mutex;
		std::unordered_map<std::string, Clip>    g_clips;
		std::unordered_map<std::string, std::chrono::steady_clock::time_point> g_missing;
		std::unordered_map<std::uint32_t, Voice> g_voices;
		std::uint32_t           g_next{ 1 };
		bool                    g_ready{ false };
		bool                    g_mf{ false };
		std::wstring            g_folder;

		[[nodiscard]] std::uint32_t ReadU32(const std::byte* a_p)
		{
			std::uint32_t v = 0;
			std::memcpy(&v, a_p, 4);
			return v;
		}

		[[nodiscard]] std::uint16_t ReadU16(const std::byte* a_p)
		{
			std::uint16_t v = 0;
			std::memcpy(&v, a_p, 2);
			return v;
		}

		[[nodiscard]] std::wstring GameRoot()
		{
			wchar_t path[MAX_PATH]{};
			const auto n = GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			std::wstring s(path, path + n);
			const auto slash = s.find_last_of(L"\\/");
			if (slash != std::wstring::npos) {
				s.resize(slash);
			}
			return s;
		}

		[[nodiscard]] float DistanceVolume(const RE::NiPoint3& a_pos)
		{
			const auto& cfg = Config::Get();
			auto*       player = Essence::PlayerActor();
			if (!player) {
				return cfg.AudioVolume();
			}
			const float dist = player->GetPosition().GetDistance(a_pos);
			const float maxd = (std::max)(200.0f, cfg.AudioMaxDistance());
			const float fall = std::clamp(1.0f - (dist / maxd), 0.0f, 1.0f);
			return cfg.AudioVolume() * fall * fall;
		}

		void ApplyVolume(Voice& a_voice)
		{
			if (!a_voice.source) {
				return;
			}
			const float vol = DistanceVolume(a_voice.pos) * std::clamp(a_voice.drive, 0.70f, 1.45f);
			a_voice.source->SetVolume(std::min(1.30f, vol));
			if (!g_master) {
				return;
			}
			XAUDIO2_VOICE_DETAILS master{};
			g_master->GetVoiceDetails(&master);
			if (master.InputChannels < 2) {
				return;
			}
			float pan = 0.0f;
			if (auto* player = Essence::PlayerActor()) {
				const auto  ear = player->GetPosition();
				const float yaw = player->GetAngleZ();
				const float fx = std::sin(yaw);
				const float fy = std::cos(yaw);
				const float dx = a_voice.pos.x - ear.x;
				const float dy = a_voice.pos.y - ear.y;
				const float dist = std::sqrt(dx * dx + dy * dy) + 1.0f;
				pan = std::clamp((dx * fy - dy * fx) / dist, -1.0f, 1.0f);
			}
			const float left = std::sqrt(std::clamp(0.5f * (1.0f - pan), 0.0f, 1.0f));
			const float right = std::sqrt(std::clamp(0.5f * (1.0f + pan), 0.0f, 1.0f));
			const UINT32 srcCh = std::max<UINT32>(1, a_voice.channels);
			std::array<float, 16> matrix{};
			if (srcCh == 1) {
				matrix[0] = left;
				matrix[1] = right;
			} else {
				matrix[0] = left;
				matrix[1] = 0.0f;
				matrix[2] = 0.0f;
				matrix[3] = right;
			}
			(void)a_voice.source->SetOutputMatrix(
				g_master, srcCh, master.InputChannels, matrix.data());
		}

		void DestroyVoiceLocked(Voice& a_voice)
		{
			if (a_voice.source) {
				a_voice.source->Stop(0);
				a_voice.source->DestroyVoice();
				a_voice.source = nullptr;
			}
			a_voice.callback.reset();
		}

		struct SpellTone
		{
			float                     freqRatio{ 1.0f };
			float                     drive{ 1.0f };
			float                     wet{ 0.0f };
			float                     cutoffHz{ 0.0f };
			float                     lfoHz{ 0.0f };
			float                     lfoDepth{ 0.0f };
			bool                      pulseLpHp{ false };
			bool                      useFilter{ false };
			bool                      chargeRunes{ false };
			XAUDIO2_FILTER_PARAMETERS filter{};
		};

		struct PendingPlay
		{
			std::string  event;
			RE::NiPoint3 pos;
			SpellTone    extra{};
			float        wait{ 0.0f };
			float        skip{ 0.0f };
		};

		std::vector<PendingPlay> g_pending;
		std::uint32_t            g_toneMaterial{ 0xFFFFFFFFu };
		std::mt19937 g_toneRng{ std::random_device{}() };
		LARGE_INTEGER g_lfoQpc{};
		LARGE_INTEGER g_lfoFreq{};
		bool          g_lfoClock{ false };

		[[nodiscard]] float FilterRadians(float a_hz, std::uint32_t a_rate)
		{
			if (a_rate < 1) {
				return XAUDIO2_MAX_FILTER_FREQUENCY;
			}
			const float hz = std::clamp(a_hz, 40.0f, static_cast<float>(a_rate) * 0.45f);
			if (hz * 6.0f >= static_cast<float>(a_rate)) {
				return XAUDIO2_MAX_FILTER_FREQUENCY;
			}
			constexpr float kPi = 3.14159265f;
			return std::clamp(
				2.0f * std::sin(kPi * hz / static_cast<float>(a_rate)),
				0.01f,
				XAUDIO2_MAX_FILTER_FREQUENCY);
		}

		[[nodiscard]] float CentsToRatio(float a_cents)
		{
			return std::pow(2.0f, a_cents / 1200.0f);
		}

		void SetBiquad(
			SpellTone&          a_tone,
			XAUDIO2_FILTER_TYPE a_type,
			float               a_hz,
			std::uint32_t       a_rate,
			float               a_oneOverQ)
		{
			a_tone.useFilter = true;
			a_tone.cutoffHz = a_hz;
			a_tone.filter.Type = a_type;
			a_tone.filter.Frequency = FilterRadians(a_hz, a_rate);
			a_tone.filter.OneOverQ = std::clamp(a_oneOverQ, 0.08f, 1.50f);
		}

		void MixMaterial(SpellTone& a_tone, std::uint32_t a_mat, std::uint32_t a_rate, float& a_cents)
		{
			using M = FLP::Emit::Material;
			const auto id = a_mat;
			if (id == static_cast<std::uint32_t>(M::Metal) ||
			    id == static_cast<std::uint32_t>(M::Iron) ||
			    id == static_cast<std::uint32_t>(M::Alloy) ||
			    id == static_cast<std::uint32_t>(M::Silver) ||
			    id == static_cast<std::uint32_t>(M::Copper) ||
			    id == static_cast<std::uint32_t>(M::Brass) ||
			    id == static_cast<std::uint32_t>(M::Gold) ||
			    id == static_cast<std::uint32_t>(M::Magnetite)) {
				a_cents += 50.0f;
				SetBiquad(a_tone, BandPassFilter, 1800.0f, a_rate, 0.32f);
			} else if (
				id == static_cast<std::uint32_t>(M::Gel) ||
				id == static_cast<std::uint32_t>(M::Slime) ||
				id == static_cast<std::uint32_t>(M::Oil) ||
				id == static_cast<std::uint32_t>(M::Water) ||
				id == static_cast<std::uint32_t>(M::Tar)) {
				a_cents -= (id == static_cast<std::uint32_t>(M::Tar)) ? 140.0f : 25.0f;
				SetBiquad(
					a_tone,
					LowPassFilter,
					(id == static_cast<std::uint32_t>(M::Tar)) ? 380.0f : 720.0f,
					a_rate,
					0.55f);
				if (id == static_cast<std::uint32_t>(M::Tar)) {
					a_tone.wet = std::max(a_tone.wet, 0.32f);
				}
			} else if (
				id == static_cast<std::uint32_t>(M::Slush) ||
				id == static_cast<std::uint32_t>(M::Ice)) {
				a_cents += 45.0f;
				SetBiquad(a_tone, HighPassFilter, 2400.0f, a_rate, 0.50f);
			} else if (
				id == static_cast<std::uint32_t>(M::Plasma) ||
				id == static_cast<std::uint32_t>(M::Ember) ||
				id == static_cast<std::uint32_t>(M::Lava)) {
				a_cents += 35.0f;
				SetBiquad(a_tone, BandPassFilter, 2100.0f, a_rate, 0.40f);
				a_tone.lfoHz = std::max(a_tone.lfoHz, 0.35f);
				a_tone.lfoDepth = std::max(a_tone.lfoDepth, 0.45f);
			} else if (id == static_cast<std::uint32_t>(M::Mist)) {
				a_cents -= 90.0f;
				a_tone.wet = std::max(a_tone.wet, 0.42f);
				SetBiquad(a_tone, LowPassFilter, 850.0f, a_rate, 0.60f);
			} else if (
				id == static_cast<std::uint32_t>(M::Flesh) ||
				id == static_cast<std::uint32_t>(M::Blood)) {
				SetBiquad(a_tone, LowPassFilter, 620.0f, a_rate, 0.58f);
				a_tone.wet = std::max(a_tone.wet, 0.12f);
			} else if (id == static_cast<std::uint32_t>(M::Acid)) {
				a_cents += 20.0f;
				a_tone.drive *= 1.12f;
				SetBiquad(a_tone, HighPassFilter, 1700.0f, a_rate, 0.55f);
			} else if (id == static_cast<std::uint32_t>(M::Volatile)) {
				a_tone.drive *= 1.18f;
				a_cents += 25.0f;
			} else if (id == static_cast<std::uint32_t>(M::Urine)) {
				a_cents -= 18.0f;
				a_tone.wet = std::max(a_tone.wet, 0.22f);
				SetBiquad(a_tone, LowPassFilter, 640.0f, a_rate, 0.58f);
			} else if (id == FLP::Catalog::WorldId::Seawater) {
				a_cents -= 30.0f;
				a_tone.wet = std::max(a_tone.wet, 0.28f);
				SetBiquad(a_tone, LowPassFilter, 700.0f, a_rate, 0.50f);
			} else if (
				id == static_cast<std::uint32_t>(M::Sand) ||
				id == FLP::Catalog::WorldId::Dirt) {
				a_cents -= 40.0f;
				SetBiquad(a_tone, LowPassFilter, 480.0f, a_rate, 0.62f);
			} else if (
				id == static_cast<std::uint32_t>(M::Ceramic) ||
				id == FLP::Catalog::WorldId::Concrete) {
				a_cents += 22.0f;
				SetBiquad(a_tone, HighPassFilter, 900.0f, a_rate, 0.55f);
			} else if (
				id == static_cast<std::uint32_t>(M::Wood) ||
				id == static_cast<std::uint32_t>(M::Paper)) {
				SetBiquad(a_tone, LowPassFilter, 900.0f, a_rate, 0.70f);
			}
		}

		[[nodiscard]] bool IsSummonFormEvent(const char* a_event)
		{
			if (!a_event || !*a_event) {
				return false;
			}
			const std::string_view e{ a_event };
			if (e.starts_with("field_") || e.starts_with("portal_") ||
			    e.starts_with("rift_") || e.starts_with("repair_") ||
			    e.starts_with("orbit_") || e.starts_with("device_") ||
			    e.starts_with("turret_") || e.starts_with("mine_") ||
			    e.starts_with("drone_") || e.starts_with("burgeoning_") ||
			    e.starts_with("hostofchains_") || e.starts_with("ratswarm_")) {
				return false;
			}
			return e.ends_with("_open") || e.ends_with("_summon") ||
				e.ends_with("_hatch") || e.starts_with("host_") ||
				e.starts_with("amalgam_");
		}

        // Dry signal = parent delivery wav. Mods, material, heat, fusion,
        // and summons are an FX chain on that clip (cents, one biquad,
        // cutoff LFO, drive, reverb send). No second bank.
		[[nodiscard]] SpellTone ResolveSpellTone(std::uint32_t a_rate, const char* a_event)
		{
			SpellTone tone;
			if (!Config::Get().AudioSpellModFilter()) {
				return tone;
			}

			const bool triggerProc = Spells::TriggerBranch();
			const bool hydra = Hydra::Active() || (!triggerProc && Hydra::Armed());
			const bool cluster = ClusterBomb::Active() ||
				(!triggerProc && ClusterBomb::Armed());
			const bool piercing = Piercing::Active() ||
				(!triggerProc && Piercing::Armed());
			const bool forking = Forking::Active() ||
				(!triggerProc && Forking::Armed());
			const bool splitter = Splitter::Active() ||
				(!triggerProc && Splitter::Armed());
			const bool devouringChaos = DevouringChaos::Active() ||
				(!triggerProc && DevouringChaos::Armed());
			const bool gravityMatrix = GravityMatrix::Active() ||
				(!triggerProc && GravityMatrix::Armed());
			const bool energyLeach = EnergyLeach::Active() ||
				(!triggerProc && EnergyLeach::Armed());
			const bool storm = Storm::Count() > 0;
			const bool groundburst = Groundburst::Active() ||
				(!triggerProc && Groundburst::Armed());
			const bool shadowphase = Shadowphase::Active() ||
				(!triggerProc && Shadowphase::Armed()) ||
				Shadowphase::Count() > 0;
			const bool seeking = Seeking::Active() ||
				(!triggerProc && Seeking::Armed());
			const bool grenade = LobbingGrenade::Active() ||
				(!triggerProc && LobbingGrenade::Armed());
			const bool spirally = Spirally::Active() ||
				(!triggerProc && Spirally::Armed());
			const bool twining = Twining::Active() ||
				(!triggerProc && Twining::Armed());
			const bool runes = ChargedRunes::Active();
			const bool wild = Wildmagic::Active();
			const bool fused = DualCast::FusionRequested();
			const bool summon = IsSummonFormEvent(a_event);
			const float heat = Overheat::Fraction();
			const bool sear = Overheat::Searing() || heat >= 0.72f;
			float cents = 0.0f;

			MixMaterial(
				tone,
				g_toneMaterial != 0xFFFFFFFFu ? g_toneMaterial : Construct::LastMaterial(),
				a_rate,
				cents);

			if (a_event && std::string_view{ a_event }.starts_with("electricorb_")) {
				cents += 55.0f;
				SetBiquad(tone, HighPassFilter, 1800.0f, a_rate, 0.55f);
				tone.drive *= 1.12f;
			}
			if (a_event && std::string_view{ a_event }.starts_with("burgeoning_")) {
				cents -= 70.0f;
				SetBiquad(tone, LowPassFilter, 780.0f, a_rate, 0.62f);
				tone.wet = std::max(tone.wet, 0.16f);
			}
			if (a_event && std::string_view{ a_event }.starts_with("hostofchains_")) {
				cents -= 85.0f;
				SetBiquad(tone, LowPassFilter, 640.0f, a_rate, 0.55f);
				tone.wet = std::max(tone.wet, 0.14f);
				tone.drive *= 1.08f;
			}
			if (a_event && std::string_view{ a_event }.starts_with("ratswarm_")) {
				cents += 40.0f;
				SetBiquad(tone, HighPassFilter, 1200.0f, a_rate, 0.55f);
				tone.wet = std::max(tone.wet, 0.10f);
				tone.drive *= 1.06f;
			}
			if (a_event && std::string_view{ a_event }.starts_with("hydro_")) {
				const std::string_view e{ a_event };
				tone.wet = std::max(tone.wet, 0.16f);
				if (e == "hydro_cut") {
					cents += 70.0f;
					tone.drive *= 1.14f;
					SetBiquad(tone, HighPassFilter, 2100.0f, a_rate, 0.48f);
				} else if (e == "hydro_column") {
					cents -= 80.0f;
					tone.wet = std::max(tone.wet, 0.28f);
					SetBiquad(tone, LowPassFilter, 520.0f, a_rate, 0.52f);
				} else if (e == "hydro_splash") {
					cents -= 20.0f;
					tone.wet = std::max(tone.wet, 0.30f);
					SetBiquad(tone, LowPassFilter, 780.0f, a_rate, 0.58f);
				} else if (e == "hydro_loop") {
					cents -= 15.0f;
					SetBiquad(tone, LowPassFilter, 900.0f, a_rate, 0.60f);
				} else if (e == "hydro_impact") {
					tone.drive *= 1.08f;
					SetBiquad(tone, LowPassFilter, 1400.0f, a_rate, 0.50f);
				} else {
					SetBiquad(tone, LowPassFilter, 1100.0f, a_rate, 0.55f);
				}
			}

			if (fused) {
				tone.drive *= 1.14f;
				cents += 15.0f;
			}
			if (heat > 0.35f) {
				const float cook = std::clamp((heat - 0.35f) / 0.65f, 0.0f, 1.0f);
				tone.drive *= 1.0f + cook * 0.22f;
				cents += cook * 25.0f;
			}

			if (hydra) {
				cents -= 50.0f;
				SetBiquad(tone, LowPassFilter, 620.0f, a_rate, 0.52f);
				tone.wet = std::max(tone.wet, 0.14f);
			}
			if (cluster) {
				cents -= 80.0f;
				tone.drive *= 1.10f;
				SetBiquad(tone, HighPassFilter, 380.0f, a_rate, 0.75f);
				std::uniform_real_distribution<float> grain(-40.0f, 40.0f);
				cents += grain(g_toneRng);
			}
			if (piercing) {
				cents += 50.0f;
				tone.freqRatio *= 0.92f;
				SetBiquad(tone, HighPassFilter, 2400.0f, a_rate, 0.48f);
			}
			if (forking) {
				cents += 90.0f;
				tone.freqRatio *= 1.08f;
				SetBiquad(tone, HighPassFilter, 2100.0f, a_rate, 0.62f);
				std::uniform_real_distribution<float> snap(-18.0f, 18.0f);
				cents += snap(g_toneRng);
			}
			if (splitter) {
				cents += 160.0f;
				tone.freqRatio *= 1.18f;
				SetBiquad(tone, HighPassFilter, 3200.0f, a_rate, 0.55f);
			}
			if (devouringChaos) {
				cents -= 140.0f;
				tone.freqRatio *= 0.88f;
				SetBiquad(tone, LowPassFilter, 380.0f, a_rate, 0.62f);
				tone.wet = std::max(tone.wet, 0.32f);
				tone.lfoHz = std::max(tone.lfoHz, 0.22f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.40f);
			}
			if (gravityMatrix) {
				cents -= 90.0f;
				tone.freqRatio *= 0.94f;
				SetBiquad(tone, LowPassFilter, 520.0f, a_rate, 0.48f);
				tone.wet = std::max(tone.wet, 0.18f);
				tone.lfoHz = std::max(tone.lfoHz, 0.35f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.28f);
			}
			if (energyLeach) {
				cents -= 55.0f;
				tone.freqRatio *= 0.96f;
				SetBiquad(tone, LowPassFilter, 480.0f, a_rate, 0.52f);
				tone.wet = std::max(tone.wet, 0.22f);
				tone.lfoHz = std::max(tone.lfoHz, 0.18f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.24f);
			}
			if (storm) {
				cents += 28.0f;
				tone.freqRatio *= 1.03f;
				SetBiquad(tone, HighPassFilter, 1400.0f, a_rate, 0.45f);
				tone.wet = std::max(tone.wet, 0.16f);
				tone.lfoHz = std::max(tone.lfoHz, 1.55f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.32f);
			}
			if (groundburst) {
				cents -= 35.0f;
				tone.freqRatio *= 0.92f;
				SetBiquad(tone, LowPassFilter, 220.0f, a_rate, 0.55f);
				tone.wet = std::max(tone.wet, 0.20f);
				tone.drive *= 1.10f;
			}
			if (shadowphase) {
				if (Shadowphase::AnyOut()) {
					cents -= 80.0f;
					tone.freqRatio *= 0.92f;
					SetBiquad(tone, HighPassFilter, 2400.0f, a_rate, 0.48f);
					tone.wet = std::max(tone.wet, 0.22f);
				} else {
					cents -= 40.0f;
					tone.freqRatio *= 0.96f;
					SetBiquad(tone, LowPassFilter, 420.0f, a_rate, 0.55f);
					tone.wet = std::max(tone.wet, 0.18f);
				}
				tone.lfoHz = std::max(tone.lfoHz, 1.0f / std::max(0.08f, Config::Get().ShadowphasePeriod()));
				tone.lfoDepth = std::max(tone.lfoDepth, 0.28f);
			}
			if (MiniTwister::Count() > 0) {
				cents += 40.0f;
				tone.freqRatio *= 1.04f;
				SetBiquad(tone, HighPassFilter, 900.0f, a_rate, 0.42f);
				tone.lfoHz = std::max(tone.lfoHz, 2.8f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.35f);
			}
			if (CatchProjectile::Count() > 0) {
				cents -= 70.0f;
				tone.freqRatio *= 0.94f;
				SetBiquad(tone, LowPassFilter, 560.0f, a_rate, 0.50f);
				tone.wet = std::max(tone.wet, 0.20f);
				tone.lfoHz = std::max(tone.lfoHz, 0.28f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.26f);
			}
			if (ReflectEnergy::Count() > 0) {
				cents += 55.0f;
				tone.freqRatio *= 1.06f;
				SetBiquad(tone, HighPassFilter, 1100.0f, a_rate, 0.45f);
				tone.wet = std::max(tone.wet, 0.16f);
				tone.lfoHz = std::max(tone.lfoHz, 3.2f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.30f);
			}
			if (BurgeoningGrowth::Count() > 0) {
				cents -= 55.0f;
				tone.freqRatio *= 0.92f;
				SetBiquad(tone, LowPassFilter, 720.0f, a_rate, 0.52f);
				tone.wet = std::max(tone.wet, 0.22f);
				tone.lfoHz = std::max(tone.lfoHz, 1.8f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.28f);
			}
			if (HostOfChains::Count() > 0) {
				cents -= 70.0f;
				tone.freqRatio *= 0.94f;
				SetBiquad(tone, LowPassFilter, 640.0f, a_rate, 0.50f);
				tone.wet = std::max(tone.wet, 0.20f);
				tone.lfoHz = std::max(tone.lfoHz, 2.2f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.32f);
			}
			if (ShadowVortex::Count() > 0) {
				cents -= 110.0f;
				tone.freqRatio *= 0.90f;
				SetBiquad(tone, LowPassFilter, 420.0f, a_rate, 0.58f);
				tone.wet = std::max(tone.wet, 0.28f);
				tone.lfoHz = std::max(tone.lfoHz, 0.22f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.30f);
			}
			if (ElectricCharge::Count() > 0) {
				cents += 80.0f;
				tone.freqRatio *= 1.08f;
				SetBiquad(tone, HighPassFilter, 2200.0f, a_rate, 0.48f);
				tone.lfoHz = std::max(tone.lfoHz, 8.5f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.22f);
			}
			if (NeedleShower::Count() > 0) {
				cents += 40.0f;
				tone.freqRatio *= 1.04f;
				SetBiquad(tone, HighPassFilter, 1400.0f, a_rate, 0.52f);
				tone.lfoHz = std::max(tone.lfoHz, 5.5f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.18f);
			}
			if (MagneticTwister::Count() > 0) {
				cents -= 70.0f;
				tone.freqRatio *= 0.94f;
				SetBiquad(tone, LowPassFilter, 680.0f, a_rate, 0.55f);
				tone.wet = std::max(tone.wet, 0.22f);
				tone.lfoHz = std::max(tone.lfoHz, 3.4f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.26f);
			}
			if (Shrinkwarp::Count() > 0) {
				cents += 90.0f;
				tone.freqRatio *= 1.12f;
				SetBiquad(tone, HighPassFilter, 1800.0f, a_rate, 0.50f);
				tone.wet = std::max(tone.wet, 0.18f);
				tone.lfoHz = std::max(tone.lfoHz, 6.2f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.20f);
			}
			if (seeking) {
				cents += 35.0f;
				tone.freqRatio *= 1.05f;
				tone.lfoHz = std::max(tone.lfoHz, 7.5f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.22f);
				SetBiquad(tone, HighPassFilter, 1600.0f, a_rate, 0.55f);
			}
			if (grenade) {
				cents -= 90.0f;
				tone.drive *= 1.08f;
				SetBiquad(tone, LowPassFilter, 720.0f, a_rate, 0.58f);
				tone.wet = std::max(tone.wet, 0.12f);
			}
			if (spirally) {
				cents += 55.0f;
				tone.freqRatio *= 1.08f;
				tone.lfoHz = std::max(tone.lfoHz, std::clamp(
					Config::Get().SpirallySpinRate() * 1.4f, 1.2f, 12.0f));
				tone.lfoDepth = std::max(tone.lfoDepth, 0.30f);
				SetBiquad(tone, HighPassFilter, 1900.0f, a_rate, 0.50f);
			}
			if (twining) {
				cents += 40.0f;
				tone.freqRatio *= 1.06f;
				tone.lfoHz = std::max(tone.lfoHz, std::clamp(
					Config::Get().TwiningRate() * 0.85f, 1.0f, 12.0f));
				tone.lfoDepth = std::max(tone.lfoDepth, 0.28f);
				SetBiquad(tone, HighPassFilter, 1500.0f, a_rate, 0.46f);
			}
			if (runes) {
				const float charge = ChargedRunes::ChargeNorm();
				cents += 20.0f + charge * 30.0f;
				tone.drive *= 1.0f + charge * 0.20f;
				const float lp = 420.0f + (2600.0f - 420.0f) * charge;
				SetBiquad(tone, LowPassFilter, lp, a_rate, 0.28f);
				tone.chargeRunes = true;
			}
			if (summon) {
				cents -= 70.0f;
				tone.freqRatio *= 0.85f;
				tone.wet = std::max(tone.wet, 0.22f);
				SetBiquad(tone, LowPassFilter, 480.0f, a_rate, 0.62f);
			}
			if (wild) {
				std::uniform_real_distribution<float> wobble(-200.0f, 200.0f);
				cents += wobble(g_toneRng);
				SetBiquad(tone, NotchFilter, 1600.0f, a_rate, 0.40f);
				tone.lfoHz = std::max(tone.lfoHz, 0.45f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.70f);
				tone.pulseLpHp = true;
				tone.drive *= 1.08f;
			}
			if (sear) {
				tone.drive *= 1.22f;
				SetBiquad(tone, LowPassFilter, 1500.0f, a_rate, 0.45f);
				std::uniform_real_distribution<float> crackle(-80.0f, 40.0f);
				cents += crackle(g_toneRng);
			}

			const auto breath = SpellPages::Band();
			if (breath == SpellPages::Breath::Strained) {
				cents -= 25.0f;
				tone.wet = std::max(tone.wet, 0.10f);
			} else if (breath == SpellPages::Breath::Hypoxic) {
				cents -= 80.0f;
				tone.freqRatio *= 0.92f;
				SetBiquad(tone, LowPassFilter, 720.0f, a_rate, 0.55f);
				tone.wet = std::max(tone.wet, 0.22f);
			} else if (breath == SpellPages::Breath::Critical) {
				cents -= 160.0f;
				tone.freqRatio *= 0.82f;
				SetBiquad(tone, LowPassFilter, 280.0f, a_rate, 0.70f);
				tone.wet = std::max(tone.wet, 0.38f);
				tone.lfoHz = std::max(tone.lfoHz, 1.15f);
				tone.lfoDepth = std::max(tone.lfoDepth, 0.35f);
			}

			const bool any = hydra || cluster || piercing || runes || wild || fused ||
				summon || sear || devouringChaos || gravityMatrix || energyLeach || storm || groundburst || forking || splitter || seeking || grenade || spirally || twining ||
				MiniTwister::Count() > 0 ||
				CatchProjectile::Count() > 0 ||
				ReflectEnergy::Count() > 0 ||
				BurgeoningGrowth::Count() > 0 ||
				HostOfChains::Count() > 0 ||
				ShadowVortex::Count() > 0 ||
				ElectricCharge::Count() > 0 ||
				NeedleShower::Count() > 0 ||
				MagneticTwister::Count() > 0 ||
				Shrinkwarp::Count() > 0 ||
				breath != SpellPages::Breath::Optimal ||
				tone.useFilter || std::abs(cents) > 1.0f ||
				tone.drive > 1.02f || tone.wet > 0.02f;
			if (!any) {
				return SpellTone{};
			}

			tone.freqRatio *= CentsToRatio(cents);
			tone.freqRatio = std::clamp(tone.freqRatio, 0.50f, 1.50f);
			tone.drive = std::clamp(tone.drive, 0.70f, 1.45f);
			tone.wet = std::clamp(tone.wet, 0.0f, 0.55f);
			if (tone.lfoHz > 0.0f && !tone.useFilter) {
				SetBiquad(tone, BandPassFilter, 1400.0f, a_rate, 0.50f);
			}
			return tone;
		}

		void ApplySpellTone(Voice& a_voice, const SpellTone& a_tone)
		{
			if (!a_voice.source) {
				return;
			}
			a_voice.drive = a_tone.drive;
			a_voice.cutoffHz = a_tone.cutoffHz;
			a_voice.lfoHz = a_tone.lfoHz;
			a_voice.lfoDepth = a_tone.lfoDepth;
			a_voice.pulseLpHp = a_tone.pulseLpHp;
			a_voice.useFilter = a_tone.useFilter;
			a_voice.chargeRunes = a_tone.chargeRunes;
			a_voice.filter = a_tone.filter;
			a_voice.baseRatio = std::clamp(a_tone.freqRatio, 0.50f, 1.50f);
			if (std::abs(a_voice.baseRatio * a_voice.doppler - 1.0f) > 0.001f) {
				(void)a_voice.source->SetFrequencyRatio(
					std::clamp(a_voice.baseRatio * a_voice.doppler, 0.50f, 1.50f));
			}
			if (a_tone.useFilter) {
				(void)a_voice.source->SetFilterParameters(&a_tone.filter);
			}
			ApplyVolume(a_voice);
		}

		void TickFilterLfo(Voice& a_voice, float a_seconds)
		{
			if (!a_voice.source || !a_voice.useFilter || a_voice.cutoffHz <= 0.0f) {
				return;
			}
			if (a_voice.lfoHz <= 0.001f && !a_voice.pulseLpHp) {
				return;
			}
			a_voice.lfoPhase += a_seconds * a_voice.lfoHz * 6.2831853f;
			if (a_voice.lfoPhase > 6.2831853f) {
				a_voice.lfoPhase -= 6.2831853f;
			}
			const float wave = std::sin(a_voice.lfoPhase);
			float hz = a_voice.cutoffHz;
			if (a_voice.lfoDepth > 0.0f) {
				hz *= 1.0f + a_voice.lfoDepth * wave;
			}
			XAUDIO2_FILTER_PARAMETERS fp = a_voice.filter;
			if (a_voice.pulseLpHp) {
				fp.Type = (wave >= 0.0f) ? LowPassFilter : HighPassFilter;
				hz = (wave >= 0.0f) ? 550.0f : 2800.0f;
			}
			fp.Frequency = FilterRadians(hz, a_voice.rate);
			(void)a_voice.source->SetFilterParameters(&fp);
		}

		void TickChargeRunes(Voice& a_voice)
		{
			if (!a_voice.source || !a_voice.chargeRunes) {
				return;
			}
			const float charge = ChargedRunes::ChargeNorm();
			const float lp = 420.0f + (2600.0f - 420.0f) * charge;
			a_voice.cutoffHz = lp;
			a_voice.drive = std::clamp(1.0f + charge * 0.20f, 0.70f, 1.45f);
			a_voice.useFilter = true;
			a_voice.filter.Type = LowPassFilter;
			a_voice.filter.Frequency = FilterRadians(lp, a_voice.rate);
			a_voice.filter.OneOverQ = 0.28f;
			(void)a_voice.source->SetFilterParameters(&a_voice.filter);
			(void)a_voice.source->SetFrequencyRatio(
				std::clamp(CentsToRatio(20.0f + charge * 30.0f), 0.50f, 1.50f));
			ApplyVolume(a_voice);
		}

		[[nodiscard]] bool ReadFileBytes(const std::wstring& a_path, std::vector<std::byte>& a_out)
		{
			HANDLE file = CreateFileW(
				a_path.c_str(),
				GENERIC_READ,
				FILE_SHARE_READ,
				nullptr,
				OPEN_EXISTING,
				FILE_ATTRIBUTE_NORMAL,
				nullptr);
			if (file == INVALID_HANDLE_VALUE) {
				return false;
			}

			LARGE_INTEGER size{};
			if (!GetFileSizeEx(file, &size) || size.QuadPart < 12 ||
			    static_cast<std::uint64_t>(size.QuadPart) > kMaxFile) {
				CloseHandle(file);
				return false;
			}

			a_out.resize(static_cast<std::size_t>(size.QuadPart));
			DWORD read = 0;
			const BOOL ok = ReadFile(
				file,
				a_out.data(),
				static_cast<DWORD>(a_out.size()),
				&read,
				nullptr);
			CloseHandle(file);
			return ok && read == a_out.size();
		}

		void SetPcmFormat(WAVEFORMATEX& a_fmt, std::uint16_t a_channels, std::uint32_t a_rate, std::uint16_t a_bits, bool a_float)
		{
			a_fmt = {};
			a_fmt.wFormatTag = a_float ? WAVE_FORMAT_IEEE_FLOAT : WAVE_FORMAT_PCM;
			a_fmt.nChannels = a_channels;
			a_fmt.nSamplesPerSec = a_rate;
			a_fmt.wBitsPerSample = a_bits;
			a_fmt.nBlockAlign = static_cast<std::uint16_t>(a_channels * (a_bits / 8));
			a_fmt.nAvgBytesPerSec = a_rate * a_fmt.nBlockAlign;
			a_fmt.cbSize = 0;
		}

		[[nodiscard]] bool RateOk(std::uint32_t a_rate)
		{
			return a_rate >= kMinRate && a_rate <= kMaxRate;
		}

		// Pack a signed 32-bit sample into 24-bit little-endian PCM.
		void AppendPacked24(std::vector<std::byte>& a_out, std::int32_t a_sample)
		{
			a_sample = std::clamp(a_sample, -8388608, 8388607);
			a_out.push_back(static_cast<std::byte>(a_sample & 0xFF));
			a_out.push_back(static_cast<std::byte>((a_sample >> 8) & 0xFF));
			a_out.push_back(static_cast<std::byte>((a_sample >> 16) & 0xFF));
		}

		[[nodiscard]] bool DecodeWav(const std::vector<std::byte>& a_blob, Clip& a_out)
		{
			if (a_blob.size() < 12 || ReadU32(a_blob.data()) != 0x46464952 ||
			    ReadU32(a_blob.data() + 8) != 0x45564157) {
				return false;
			}

			std::size_t off = 12;
			bool        haveFmt = false;
			bool        haveData = false;
			std::uint16_t tag = 0;
			std::uint16_t channels = 0;
			std::uint32_t rate = 0;
			std::uint16_t bits = 0;
			std::uint16_t blockAlign = 0;
			std::uint16_t validBits = 0;
			bool          isFloat = false;
			std::vector<std::byte> data;

			while (off + 8 <= a_blob.size()) {
				const auto id = ReadU32(a_blob.data() + off);
				const auto sz = ReadU32(a_blob.data() + off + 4);
				off += 8;
				if (off + sz > a_blob.size()) {
					break;
				}
				if (id == 0x20746D66) {
					if (sz < 16) {
						return false;
					}
					tag = ReadU16(a_blob.data() + off);
					channels = ReadU16(a_blob.data() + off + 2);
					rate = ReadU32(a_blob.data() + off + 4);
					blockAlign = ReadU16(a_blob.data() + off + 12);
					bits = ReadU16(a_blob.data() + off + 14);
					validBits = bits;
					if (tag == WAVE_FORMAT_IEEE_FLOAT) {
						isFloat = true;
					} else if (tag == WAVE_FORMAT_EXTENSIBLE && sz >= 40) {
						validBits = ReadU16(a_blob.data() + off + 18);
						const std::uint32_t sub0 = ReadU32(a_blob.data() + off + 24);
						if (sub0 == 3) {
							isFloat = true;
							tag = WAVE_FORMAT_IEEE_FLOAT;
						} else if (sub0 == 1) {
							tag = WAVE_FORMAT_PCM;
						} else {
							return false;
						}
					} else if (tag != WAVE_FORMAT_PCM) {
						return false;
					}
					haveFmt = channels >= 1 && channels <= 8 && bits >= 8 && RateOk(rate);
				} else if (id == 0x61746164) {
					data.assign(
						a_blob.begin() + static_cast<std::ptrdiff_t>(off),
						a_blob.begin() + static_cast<std::ptrdiff_t>(off + sz));
					haveData = !data.empty();
				}
				off += sz + (sz & 1u);
			}

			if (!haveFmt || !haveData || blockAlign == 0) {
				return false;
			}

			const std::uint16_t srcCh = channels;
			const std::uint16_t dstCh = srcCh >= 2 ? 2 : 1;
			const std::size_t   frames = data.size() / blockAlign;
			if (frames == 0) {
				return false;
			}

			// Already packed 24-bit PCM, mono or stereo: keep every bit.
			if (!isFloat && bits == 24 && validBits == 24 && blockAlign == srcCh * 3 && srcCh <= 2) {
				SetPcmFormat(a_out.format, srcCh, rate, 24, false);
				a_out.pcm = std::move(data);
				if (a_out.pcm.size() > kMaxPcm) {
					a_out.pcm.resize(kMaxPcm - (kMaxPcm % a_out.format.nBlockAlign));
				}
				return true;
			}

			// 16-bit PCM, mono or stereo: keep as-is.
			if (!isFloat && bits == 16 && validBits == 16 && blockAlign == srcCh * 2 && srcCh <= 2) {
				SetPcmFormat(a_out.format, srcCh, rate, 16, false);
				a_out.pcm = std::move(data);
				if (a_out.pcm.size() > kMaxPcm) {
					a_out.pcm.resize(kMaxPcm - (kMaxPcm % a_out.format.nBlockAlign));
				}
				return true;
			}

			// 32-bit float, mono or stereo: XAudio2 plays IEEE float natively.
			if (isFloat && bits == 32 && blockAlign == srcCh * 4 && srcCh <= 2) {
				SetPcmFormat(a_out.format, srcCh, rate, 32, true);
				a_out.pcm = std::move(data);
				if (a_out.pcm.size() > kMaxPcm) {
					a_out.pcm.resize(kMaxPcm - (kMaxPcm % a_out.format.nBlockAlign));
				}
				return true;
			}

			// Everything else becomes packed 24-bit so 20/24/32-int sources
			// keep more resolution than a 16-bit fold.
			std::vector<std::byte> packed;
			packed.reserve(frames * dstCh * 3);
			const std::byte* row = data.data();
			for (std::size_t f = 0; f < frames; ++f, row += blockAlign) {
				for (std::uint16_t ch = 0; ch < dstCh; ++ch) {
					std::int32_t sample = 0;
					const std::byte* s = row + (ch * (blockAlign / srcCh));
					if (isFloat) {
						float v = 0.0f;
						if (bits == 32 && (s + 4) <= row + blockAlign) {
							std::memcpy(&v, s, 4);
						} else if (bits == 64 && (s + 8) <= row + blockAlign) {
							double d = 0.0;
							std::memcpy(&d, s, 8);
							v = static_cast<float>(d);
						}
						v = std::clamp(v, -1.0f, 1.0f);
						sample = static_cast<std::int32_t>(std::lround(v * 8388607.0f));
					} else if (bits == 8) {
						sample = (static_cast<int>(static_cast<unsigned char>(s[0])) - 128) << 16;
					} else if (bits == 16) {
						std::int16_t v = 0;
						std::memcpy(&v, s, 2);
						sample = static_cast<std::int32_t>(v) << 8;
					} else if (bits == 24 && blockAlign == srcCh * 3) {
						sample = static_cast<std::int32_t>(static_cast<unsigned char>(s[0])) |
						         (static_cast<std::int32_t>(static_cast<unsigned char>(s[1])) << 8) |
						         (static_cast<std::int32_t>(static_cast<unsigned char>(s[2])) << 16);
						if (sample & 0x800000) {
							sample |= ~0xFFFFFF;
						}
					} else if (bits == 32) {
						std::int32_t v = 0;
						std::memcpy(&v, s, 4);
						if (validBits > 0 && validBits < 32) {
							v >>= (32 - validBits);
						} else {
							v >>= 8;
						}
						sample = v;
					} else {
						return false;
					}
					AppendPacked24(packed, sample);
				}
			}

			if (packed.size() > kMaxPcm) {
				packed.resize(kMaxPcm - (kMaxPcm % (dstCh * 3)));
			}
			SetPcmFormat(a_out.format, dstCh, rate, 24, false);
			a_out.pcm = std::move(packed);
			return !a_out.pcm.empty();
		}

		[[nodiscard]] bool DecodeMF(const std::wstring& a_path, Clip& a_out)
		{
			if (!g_mf) {
				return false;
			}

			IMFSourceReader* reader = nullptr;
			HRESULT hr = MFCreateSourceReaderFromURL(a_path.c_str(), nullptr, &reader);
			if (FAILED(hr) || !reader) {
				return false;
			}

			auto tryType = [&](const GUID& a_subtype, UINT32 a_bits) -> bool {
				IMFMediaType* type = nullptr;
				if (FAILED(MFCreateMediaType(&type)) || !type) {
					return false;
				}
				(void)type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
				(void)type->SetGUID(MF_MT_SUBTYPE, a_subtype);
				(void)type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, a_bits);
				const HRESULT set = reader->SetCurrentMediaType(
					static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
					nullptr,
					type);
				type->Release();
				return SUCCEEDED(set);
			};

			// Prefer 24-bit PCM so FLAC/WAV 24 and high-rate sources keep
			// their extra bits. Float is the fallback for odd codecs.
			if (!tryType(MFAudioFormat_PCM, 24) &&
			    !tryType(MFAudioFormat_Float, 32) &&
			    !tryType(MFAudioFormat_PCM, 16)) {
				reader->Release();
				return false;
			}

			IMFMediaType* current = nullptr;
			hr = reader->GetCurrentMediaType(
				static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
				&current);
			if (FAILED(hr) || !current) {
				reader->Release();
				return false;
			}

			UINT32 channels = 0;
			UINT32 rate = 0;
			UINT32 bits = 0;
			UINT32 srcAlign = 0;
			GUID   subtype{};
			(void)current->GetGUID(MF_MT_SUBTYPE, &subtype);
			(void)current->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
			(void)current->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
			(void)current->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
			(void)current->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, &srcAlign);
			current->Release();

			if (channels < 1 || channels > 8 || bits < 8 || !RateOk(rate)) {
				reader->Release();
				return false;
			}

			const bool isFloat = InlineIsEqualGUID(subtype, MFAudioFormat_Float);
			if (srcAlign < channels) {
				srcAlign = channels * ((bits + 7u) / 8u);
			}

			std::vector<std::byte> pcm;
			for (;;) {
				DWORD      flags = 0;
				IMFSample* sample = nullptr;
				hr = reader->ReadSample(
					static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM),
					0,
					nullptr,
					&flags,
					nullptr,
					&sample);
				if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
					if (sample) {
						sample->Release();
					}
					break;
				}
				if (!sample) {
					continue;
				}
				IMFMediaBuffer* buffer = nullptr;
				if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer) {
					BYTE* data = nullptr;
					DWORD len = 0;
					if (SUCCEEDED(buffer->Lock(&data, nullptr, &len)) && data && len) {
						if (pcm.size() + len > kMaxPcm) {
							buffer->Unlock();
							buffer->Release();
							sample->Release();
							break;
						}
						const auto* begin = reinterpret_cast<const std::byte*>(data);
						pcm.insert(pcm.end(), begin, begin + len);
						buffer->Unlock();
					}
					buffer->Release();
				}
				sample->Release();
			}
			reader->Release();

			if (pcm.empty()) {
				return false;
			}

			const std::uint16_t dstCh = channels > 2 ? 2 : static_cast<std::uint16_t>(channels);
			const std::uint32_t bytesPer = srcAlign / channels;
			const std::size_t   frames = pcm.size() / srcAlign;
			if (frames == 0 || bytesPer == 0) {
				return false;
			}

			// Keep packed 24-bit (or 16 / float) as-is when the layout already
			// matches XAudio2. Otherwise pack to 24-bit so 24-in-32 containers
			// do not get crushed to 16-bit.
			const bool packed24 = !isFloat && bits == 24 && bytesPer == 3;
			const bool pcm16 = !isFloat && bits == 16 && bytesPer == 2;
			const bool f32 = isFloat && bits == 32 && bytesPer == 4;
			if ((packed24 || pcm16 || f32) && dstCh == channels) {
				SetPcmFormat(
					a_out.format,
					dstCh,
					rate,
					static_cast<std::uint16_t>(bits),
					isFloat);
				a_out.pcm = std::move(pcm);
				return true;
			}

			std::vector<std::byte> packed;
			packed.reserve(frames * dstCh * 3);
			for (std::size_t f = 0; f < frames; ++f) {
				const std::byte* row = pcm.data() + f * srcAlign;
				for (std::uint16_t c = 0; c < dstCh; ++c) {
					const std::byte* s = row + c * bytesPer;
					std::int32_t     sample = 0;
					if (isFloat && bytesPer >= 4) {
						float v = 0.0f;
						std::memcpy(&v, s, 4);
						v = std::clamp(v, -1.0f, 1.0f);
						sample = static_cast<std::int32_t>(std::lround(v * 8388607.0f));
					} else if (bytesPer == 2) {
						std::int16_t v = 0;
						std::memcpy(&v, s, 2);
						sample = static_cast<std::int32_t>(v) << 8;
					} else if (bytesPer == 3) {
						sample = static_cast<std::int32_t>(static_cast<unsigned char>(s[0])) |
						         (static_cast<std::int32_t>(static_cast<unsigned char>(s[1])) << 8) |
						         (static_cast<std::int32_t>(static_cast<unsigned char>(s[2])) << 16);
						if (sample & 0x800000) {
							sample |= ~0xFFFFFF;
						}
					} else if (bytesPer >= 4) {
						std::int32_t v = 0;
						std::memcpy(&v, s, 4);
						sample = bits == 24 ? (v >> 8) : (v >> 8);
					}
					AppendPacked24(packed, sample);
				}
			}
			SetPcmFormat(a_out.format, dstCh, rate, 24, false);
			a_out.pcm = std::move(packed);
			return !a_out.pcm.empty();
		}

		[[nodiscard]] bool DecodePath(const std::wstring& a_path, Clip& a_out)
		{
			std::vector<std::byte> blob;
			const bool onDisk = ReadFileBytes(a_path, blob);
			if (onDisk && blob.size() >= 12 &&
			    ReadU32(blob.data()) == 0x46464952 &&
			    ReadU32(blob.data() + 8) == 0x45564157) {
				if (DecodeWav(blob, a_out)) {
					return true;
				}
			}
			if (DecodeMF(a_path, a_out)) {
				return true;
			}
			return onDisk && DecodeWav(blob, a_out);
		}

		[[nodiscard]] std::wstring Utf16(const char* a_text)
		{
			std::wstring out;
			if (!a_text) {
				return out;
			}
			for (const char* p = a_text; *p; ++p) {
				out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*p)));
			}
			return out;
		}

		void Promote24ToFloat(Clip& a_clip)
		{
			if (a_clip.format.wFormatTag != WAVE_FORMAT_PCM || a_clip.format.wBitsPerSample != 24) {
				return;
			}
			const auto ch = a_clip.format.nChannels;
			const auto align = a_clip.format.nBlockAlign;
			if (ch == 0 || align != ch * 3) {
				return;
			}
			const std::size_t frames = a_clip.pcm.size() / align;
			std::vector<std::byte> f32(frames * ch * 4);
			for (std::size_t f = 0; f < frames; ++f) {
				for (std::uint16_t c = 0; c < ch; ++c) {
					const std::byte* s = a_clip.pcm.data() + f * align + c * 3;
					std::int32_t sample =
						static_cast<std::int32_t>(static_cast<unsigned char>(s[0])) |
						(static_cast<std::int32_t>(static_cast<unsigned char>(s[1])) << 8) |
						(static_cast<std::int32_t>(static_cast<unsigned char>(s[2])) << 16);
					if (sample & 0x800000) {
						sample |= ~0xFFFFFF;
					}
					const float v = static_cast<float>(sample) / 8388608.0f;
					std::memcpy(f32.data() + (f * ch + c) * 4, &v, 4);
				}
			}
			SetPcmFormat(a_clip.format, ch, a_clip.format.nSamplesPerSec, 32, true);
			a_clip.pcm = std::move(f32);
		}

		[[nodiscard]] Clip* LoadClip(const char* a_event, bool a_warn = true)
		{
			if (!a_event || !*a_event) {
				return nullptr;
			}
			std::string key = a_event;
			if (auto it = g_clips.find(key); it != g_clips.end()) {
				return &it->second;
			}
			if (g_folder.empty()) {
				return nullptr;
			}

			static constexpr std::array kExt{
				L".wav", L".wave", L".flac", L".mp3", L".ogg", L".m4a", L".wma", L".aac"
			};

			const std::wstring stem = Utf16(a_event);
			Clip               clip;
			bool               ok = false;
			const bool hasDot = stem.find(L'.') != std::wstring::npos;
			if (hasDot) {
				ok = DecodePath(g_folder + L"\\" + stem, clip);
			} else {
				for (const wchar_t* ext : kExt) {
					if (DecodePath(g_folder + L"\\" + stem + ext, clip)) {
						ok = true;
						break;
					}
				}
			}
			if (!ok) {
				if (a_warn) {
					REX::WARN("[Audio] missing or unreadable '{}'.", a_event);
				}
				return nullptr;
			}

			REX::INFO(
				"[Audio] loaded '{}' {} Hz {}-bit {} ch ({} bytes).",
				a_event,
				clip.format.nSamplesPerSec,
				clip.format.wBitsPerSample,
				clip.format.nChannels,
				clip.pcm.size());
			auto [it, _] = g_clips.emplace(std::move(key), std::move(clip));
			return &it->second;
		}

		// Use the normal decoder first so both loose overrides and virtual bank files work.
		// Cache failed probes briefly to avoid eight codec attempts per repeated effect.
		Clip* TryEvent(const char* name)
		{
			const auto now = std::chrono::steady_clock::now();
			auto miss = g_missing.find(name);
			if (miss != g_missing.end() && now < miss->second) {
				return nullptr;
			}
			if (auto* clip = LoadClip(name, false)) {
				g_missing.erase(name);
				return clip;
			}
			if (g_missing.size() >= 2048) {
				g_missing.clear();
			}
			g_missing[name] = now + std::chrono::seconds(10);
			return nullptr;
		}

		// Last resort when even the base bank is absent. One low, seamless
		// hum and one short damped pulse, shared by all voices.
		Clip MakeCue(bool loop)
		{
			Clip clip;
			constexpr unsigned rate = 24000;
			constexpr double tau = 6.283185307179586;
			const unsigned frames = loop ? rate : rate / 5;
			SetPcmFormat(clip.format, 1, rate, 16, false);
			clip.pcm.resize(frames * sizeof(std::int16_t));
			for (unsigned i = 0; i < frames; ++i) {
				const double t = double(i) / rate;
				const double x = double(i) / frames;
				const double wave = loop ?
					(0.7 + 0.2 * std::sin(tau * t)) * std::sin(tau * 110 * t) :
					std::min(1.0, x * 40) * (1 - x) * (1 - x) * std::sin(tau * (320 - 110 * x) * t);
				const auto sample = static_cast<std::int16_t>(wave * (loop ? 1600 : 4400));
				std::memcpy(clip.pcm.data() + i * sizeof(sample), &sample, sizeof(sample));
			}
			return clip;
		}

		Clip* EventOrFallback(const char* name, bool loop)
		{
			if (auto* exact = TryEvent(name)) {
				return exact;
			}
			const std::string_view event{ name };
			if (event.starts_with("d2_")) {
				std::string alternate{ event };
				if (event.ends_with("_mono")) {
					alternate.resize(alternate.size() - 5);
				} else {
					alternate += "_mono";
				}
				if (auto* variant = TryEvent(alternate.c_str())) {
					return variant;
				}
			}
			if (auto* base = TryEvent(loop ? "field_loop" : "field_burst")) {
				return base;
			}
			static Clip hum = MakeCue(true);
			static Clip pulse = MakeCue(false);
			return loop ? &hum : &pulse;
		}

		void MergeTone(SpellTone& a_tone, const SpellTone& a_extra, std::uint32_t a_rate)
		{
			a_tone.freqRatio *= a_extra.freqRatio;
			a_tone.drive *= a_extra.drive;
			a_tone.wet = std::max(a_tone.wet, a_extra.wet);
			a_tone.lfoHz = std::max(a_tone.lfoHz, a_extra.lfoHz);
			a_tone.lfoDepth = std::max(a_tone.lfoDepth, a_extra.lfoDepth);
			a_tone.pulseLpHp = a_tone.pulseLpHp || a_extra.pulseLpHp;
			if (a_extra.useFilter) {
				if (!a_tone.useFilter ||
				    (a_extra.filter.Type == LowPassFilter &&
				     a_extra.cutoffHz > 0.0f &&
				     (a_tone.cutoffHz <= 0.0f || a_extra.cutoffHz < a_tone.cutoffHz))) {
					a_tone.useFilter = true;
					a_tone.cutoffHz = a_extra.cutoffHz;
					a_tone.filter = a_extra.filter;
				}
			}
			a_tone.freqRatio = std::clamp(a_tone.freqRatio, 0.50f, 1.50f);
			a_tone.drive = std::clamp(a_tone.drive, 0.70f, 1.45f);
			a_tone.wet = std::clamp(a_tone.wet, 0.0f, 0.55f);
			if (a_tone.useFilter && a_tone.cutoffHz > 0.0f) {
				a_tone.filter.Frequency = FilterRadians(a_tone.cutoffHz, a_rate);
			}
		}

		[[nodiscard]] std::uint32_t PlayLocked(
			const char*         a_event,
			const RE::NiPoint3& a_pos,
			bool                a_loop,
			const SpellTone*    a_extra,
			float               a_skipFrac)
		{
			if (!g_ready || !g_xaudio || !a_event || !*a_event) {
				return 0;
			}
			auto* clip = EventOrFallback(a_event, a_loop);
			if (!clip) {
				return 0;
			}

			if (!a_loop && g_voices.size() >= FrameBudget::AudioVoiceCap()) {
				for (auto it = g_voices.begin(); it != g_voices.end(); ++it) {
					if (!it->second.loop) {
						DestroyVoiceLocked(it->second);
						g_voices.erase(it);
						break;
					}
				}
			}

			if (!a_loop && FrameBudget::SkipCosmetic()) {
			auto* player = Essence::PlayerActor();
			if (player) {
				const float dist = player->GetPosition().GetDistance(a_pos);
				const float maxd = (std::max)(200.0f, Config::Get().AudioMaxDistance());
				const float reach = maxd * (0.35f + (0.40f * FrameBudget::Quality()));
				if (dist > reach) {
					return 0;
				}
			}
		}

		auto callback = std::make_unique<VoiceCallback>();
			IXAudio2SourceVoice* source = nullptr;
			auto                 tone = ResolveSpellTone(clip->format.nSamplesPerSec, a_event);
			if (a_extra) {
				MergeTone(tone, *a_extra, clip->format.nSamplesPerSec);
			}
			const UINT32 flags = tone.useFilter ? XAUDIO2_VOICE_USEFILTER : 0;
			XAUDIO2_SEND_DESCRIPTOR sendDesc[2]{};
			XAUDIO2_VOICE_SENDS     sendList{};
			const XAUDIO2_VOICE_SENDS* pSends = nullptr;
			if (tone.wet > 0.02f && g_reverb && g_master && FrameBudget::Quality() >= 0.55f) {
				sendDesc[0].pOutputVoice = g_master;
				sendDesc[1].pOutputVoice = g_reverb;
				sendList.SendCount = 2;
				sendList.pSends = sendDesc;
				pSends = &sendList;
			}
			HRESULT hr = g_xaudio->CreateSourceVoice(
				&source,
				&clip->format,
				flags,
				XAUDIO2_DEFAULT_FREQ_RATIO,
				callback.get(),
				pSends);
			if ((FAILED(hr) || !source) &&
			    clip->format.wFormatTag == WAVE_FORMAT_PCM &&
			    clip->format.wBitsPerSample == 24) {
				Promote24ToFloat(*clip);
				source = nullptr;
				hr = g_xaudio->CreateSourceVoice(
					&source,
					&clip->format,
					flags,
					XAUDIO2_DEFAULT_FREQ_RATIO,
					callback.get(),
					pSends);
			}
			if (FAILED(hr) || !source) {
				return 0;
			}

			if (pSends && g_reverb) {
				const UINT32 srcCh = std::max<UINT32>(1, clip->format.nChannels);
				std::array<float, 8> wet{};
				const float level = tone.wet / static_cast<float>(srcCh);
				for (UINT32 i = 0; i < srcCh && i < wet.size(); ++i) {
					wet[i] = level;
				}
				(void)source->SetOutputMatrix(g_reverb, srcCh, 1, wet.data());
			}

			XAUDIO2_BUFFER buffer{};
			buffer.AudioBytes = static_cast<UINT32>(clip->pcm.size());
			buffer.pAudioData = reinterpret_cast<const BYTE*>(clip->pcm.data());
			buffer.LoopCount = a_loop ? XAUDIO2_LOOP_INFINITE : 0;
			if (!a_loop) {
				buffer.Flags = XAUDIO2_END_OF_STREAM;
				const UINT32 block = std::max<UINT32>(1, clip->format.nBlockAlign);
				const UINT32 frames = static_cast<UINT32>(clip->pcm.size() / block);
				if (a_skipFrac > 0.001f && frames > 24) {
					const float skip = std::clamp(a_skipFrac, 0.0f, 0.10f);
					buffer.PlayBegin = static_cast<UINT32>(skip * static_cast<float>(frames));
				}
			}
			if (FAILED(source->SubmitSourceBuffer(&buffer))) {
				source->DestroyVoice();
				return 0;
			}

			Voice voice;
			voice.source = source;
			voice.callback = std::move(callback);
			voice.pos = a_pos;
			voice.loop = a_loop;
			voice.rate = clip->format.nSamplesPerSec;
			voice.channels = clip->format.nChannels;
			voice.lastPos = a_pos;
			voice.haveLastPos = true;
			ApplySpellTone(voice, tone);
			source->Start(0);

			const auto id = g_next++;
			if (g_next == 0) {
				g_next = 1;
			}
			g_voices.emplace(id, std::move(voice));
			return id;
		}

		[[nodiscard]] float SampleWetness(const RE::NiPoint3& a_pos, float a_hint)
		{
			if (a_hint >= 0.0f) {
				return std::clamp(a_hint, 0.0f, 1.0f);
			}
			float wet = 0.0f;
			if (WaveField::Active() && WaveField::Contains(a_pos.x, a_pos.y)) {
				const float h = WaveField::HeightAt(a_pos.x, a_pos.y);
				const auto  flow = WaveField::FlowAt(a_pos.x, a_pos.y);
				const float flowMag = std::sqrt(flow.x * flow.x + flow.y * flow.y + flow.z * flow.z);
				wet = std::max(wet, std::clamp(0.35f + h * 0.012f + flowMag * 0.04f, 0.20f, 1.0f));
				if (WaveField::GrainAt(a_pos.x, a_pos.y) != 0) {
					wet = std::max(wet, 0.55f);
				}
			}
			const auto sample = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z);
			if (sample.count > 0 && sample.material >= 0 &&
			    FLP::Catalog::IsLiquid(static_cast<std::uint32_t>(sample.material))) {
				wet = std::max(wet, std::clamp(static_cast<float>(sample.count) / 12.0f, 0.25f, 1.0f));
			}
			if (auto* player = Essence::PlayerActor()) {
				wet = std::max(wet, Wetness::Of(player) * 0.35f);
			}
			return std::clamp(wet, 0.0f, 1.0f);
		}

		[[nodiscard]] float SampleOcclusion(const RE::NiPoint3& a_pos)
		{
			auto* player = Essence::PlayerActor();
			if (!player) {
				return 0.0f;
			}
			auto ear = player->GetPosition();
			ear.z += 90.0f;
			float blocked = 0.0f;
			constexpr int kSteps = 6;
			for (int i = 1; i < kSteps; ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(kSteps);
				const RE::NiPoint3 p{
					ear.x + (a_pos.x - ear.x) * t,
					ear.y + (a_pos.y - ear.y) * t,
					ear.z + (a_pos.z - ear.z) * t
				};
				const auto s = FLP::Particles::At(p.x, p.y, p.z);
				if (s.count >= 4 && s.material >= 0 &&
				    FLP::Catalog::IsSolid(static_cast<std::uint32_t>(s.material))) {
					blocked += 1.0f;
				}
			}
			float occ = blocked / static_cast<float>(kSteps - 1);
			if (player->parentCell && player->parentCell->IsInterior()) {
				occ = std::min(1.0f, occ + 0.22f);
			}
			return occ;
		}

		[[nodiscard]] float SampleDistance(const RE::NiPoint3& a_pos)
		{
			auto* player = Essence::PlayerActor();
			if (!player) {
				return 0.0f;
			}
			return player->GetPosition().GetDistance(a_pos);
		}

		void QueuePlay(
			const char*         a_event,
			const RE::NiPoint3& a_pos,
			const SpellTone&    a_extra,
			float               a_wait,
			float               a_skip)
		{
			if (a_wait <= 0.001f) {
				(void)PlayLocked(a_event, a_pos, false, &a_extra, a_skip);
				return;
			}
			PendingPlay p;
			p.event = a_event ? a_event : "";
			p.pos = a_pos;
			p.extra = a_extra;
			p.wait = a_wait;
			p.skip = a_skip;
			g_pending.push_back(std::move(p));
		}
	}

	void Init()
	{
		std::lock_guard lock(g_mutex);
		if (g_ready) {
			return;
		}

		g_folder = GameRoot();
		if (!g_folder.empty()) {
			g_folder += L"\\Data\\Sound\\ArcaneConduit";
		}

		if (SUCCEEDED(MFStartup(MF_VERSION))) {
			g_mf = true;
		} else {
			REX::WARN("[Audio] MFStartup failed; MP3/FLAC/M4A off, WAV still works.");
		}

		HRESULT hr = XAudio2Create(&g_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
		if (FAILED(hr) || !g_xaudio) {
			REX::WARN("[Audio] XAudio2Create failed ({:#x}); custom sounds off.", static_cast<unsigned>(hr));
			if (g_mf) {
				MFShutdown();
				g_mf = false;
			}
			return;
		}
		hr = g_xaudio->CreateMasteringVoice(&g_master);
		if (FAILED(hr) || !g_master) {
			REX::WARN("[Audio] CreateMasteringVoice failed ({:#x}); custom sounds off.", static_cast<unsigned>(hr));
			g_xaudio->Release();
			g_xaudio = nullptr;
			if (g_mf) {
				MFShutdown();
				g_mf = false;
			}
			return;
		}

		XAUDIO2_VOICE_DETAILS details{};
		g_master->GetVoiceDetails(&details);
		UINT32 reverbRate = details.InputSampleRate ? details.InputSampleRate : 48000;
		reverbRate = std::clamp(reverbRate, 20'000u, 48'000u);
		if (SUCCEEDED(XAudio2CreateReverb(&g_reverbApo, 0)) && g_reverbApo) {
			XAUDIO2_EFFECT_DESCRIPTOR fx{};
			fx.pEffect = g_reverbApo;
			fx.InitialState = TRUE;
			fx.OutputChannels = 1;
			XAUDIO2_EFFECT_CHAIN chain{};
			chain.EffectCount = 1;
			chain.pEffectDescriptors = &fx;
			hr = g_xaudio->CreateSubmixVoice(&g_reverb, 1, reverbRate, 0, 0, nullptr, &chain);
			if (FAILED(hr) || !g_reverb) {
				g_reverb = nullptr;
				g_reverbApo->Release();
				g_reverbApo = nullptr;
				REX::WARN("[Audio] reverb submix failed ({:#x}); wet send off.", static_cast<unsigned>(hr));
			} else {
				XAUDIO2FX_REVERB_PARAMETERS rv{};
				rv.WetDryMix = 100.0f;
				rv.ReflectionsDelay = 70;
				rv.ReverbDelay = 30;
				rv.RearDelay = 5;
				rv.PositionLeft = 6;
				rv.PositionRight = 6;
				rv.PositionMatrixLeft = 27;
				rv.PositionMatrixRight = 27;
				rv.EarlyDiffusion = 8;
				rv.LateDiffusion = 8;
				rv.LowEQGain = 8;
				rv.LowEQCutoff = 4;
				rv.HighEQGain = 8;
				rv.HighEQCutoff = 6;
				rv.RoomFilterFreq = 5000.0f;
				rv.RoomFilterMain = -10.0f;
				rv.RoomFilterHF = -8.0f;
				rv.ReflectionsGain = -12.0f;
				rv.ReverbGain = -8.0f;
				rv.DecayTime = 2.8f;
				rv.Density = 45.0f;
				rv.RoomSize = 40.0f;
				rv.DisableLateField = FALSE;
				(void)g_reverb->SetEffectParameters(0, &rv, sizeof(rv));
			}
		}

		g_ready = true;
		REX::INFO(
			"[Audio] XAudio2 ready (24-bit, 8–192 kHz, wav/flac/mp3/m4a/wma{}).",
			g_mf ? "" : ", compressed off");
	}

	void Shutdown()
	{
		StopAll();
		std::lock_guard lock(g_mutex);
		g_pending.clear();
		g_clips.clear();
		g_missing.clear();
		if (g_reverb) {
			g_reverb->DestroyVoice();
			g_reverb = nullptr;
		}
		if (g_reverbApo) {
			g_reverbApo->Release();
			g_reverbApo = nullptr;
		}
		if (g_master) {
			g_master->DestroyVoice();
			g_master = nullptr;
		}
		if (g_xaudio) {
			g_xaudio->Release();
			g_xaudio = nullptr;
		}
		if (g_mf) {
			MFShutdown();
			g_mf = false;
		}
		g_ready = false;
	}

	void Update()
	{
		std::lock_guard lock(g_mutex);
		if (!g_ready) {
			return;
		}
		float dt = 1.0f / 60.0f;
		LARGE_INTEGER now{};
		QueryPerformanceCounter(&now);
		if (!g_lfoClock) {
			QueryPerformanceFrequency(&g_lfoFreq);
			g_lfoQpc = now;
			g_lfoClock = g_lfoFreq.QuadPart > 0;
		} else if (g_lfoFreq.QuadPart > 0) {
			dt = std::clamp(
				static_cast<float>(now.QuadPart - g_lfoQpc.QuadPart) /
					static_cast<float>(g_lfoFreq.QuadPart),
				0.001f,
				0.08f);
			g_lfoQpc = now;
		}
		for (auto it = g_pending.begin(); it != g_pending.end();) {
			it->wait -= dt;
			if (it->wait <= 0.0f) {
				(void)PlayLocked(it->event.c_str(), it->pos, false, &it->extra, it->skip);
				it = g_pending.erase(it);
			} else {
				++it;
			}
		}
		for (auto it = g_voices.begin(); it != g_voices.end();) {
			auto& voice = it->second;
			if (!voice.source || (voice.callback && voice.callback->finished.load())) {
				DestroyVoiceLocked(voice);
				it = g_voices.erase(it);
				continue;
			}
			ApplyVolume(voice);
			TickChargeRunes(voice);
			TickFilterLfo(voice, dt);
			++it;
		}
	}

	std::uint32_t Play(const char* a_event, const RE::NiPoint3& a_pos, bool a_loop)
	{
		if (!Config::Get().AudioEnabled()) {
			return 0;
		}
		std::lock_guard lock(g_mutex);
		return PlayLocked(a_event, a_pos, a_loop, nullptr, 0.0f);
	}

	std::uint32_t PlayImpact(const Impact& a_hit)
	{
		const auto& cfg = Config::Get();
		if (!cfg.AudioEnabled() || !cfg.AudioImpactEnabled()) {
			return 0;
		}

		std::lock_guard lock(g_mutex);
		if (!g_ready || !g_xaudio) {
			return 0;
		}

		const float energy = std::clamp(a_hit.energy, 0.08f, 1.60f);
		const float wet = SampleWetness(a_hit.pos, a_hit.wetness);
		const float occ = SampleOcclusion(a_hit.pos);
		const float dist = SampleDistance(a_hit.pos);
		const float maxd = std::max(200.0f, cfg.AudioMaxDistance());
		const float farness = std::clamp(dist / maxd, 0.0f, 1.0f);
		const bool  farLod = farness >= cfg.AudioImpactDistanceLod();
		const std::uint32_t seed = a_hit.seed ? a_hit.seed :
			(static_cast<std::uint32_t>(a_hit.pos.x * 17.0f) ^
			 static_cast<std::uint32_t>(a_hit.pos.z * 31.0f) ^
			 (a_hit.material * 2654435761u));
		std::mt19937 rng{ seed };
		std::uniform_real_distribution<float> jitter(-1.0f, 1.0f);

		const bool fractured = a_hit.fractured || ClusterBomb::Active();
		const bool parasitic = a_hit.parasitic || EnergyLeach::Active();
		const bool chaotic = a_hit.chaotic || Wildmagic::Active();
		const bool voidTouched = a_hit.voidTouched || DimRift::Count() > 0;
		const bool furnace = GravityMatrix::Active();

		SpellTone extra;
		extra.drive = std::clamp(
			0.78f + energy * 0.42f * cfg.AudioImpactEnergyToGain(), 0.70f, 1.45f);
		const float cents =
			(energy - 0.55f) * 140.0f * cfg.AudioImpactEnergyToPitch() +
			jitter(rng) * (chaotic ? 28.0f : 8.0f);
		extra.freqRatio = CentsToRatio(cents);
		if (wet > 0.12f) {
			extra.wet = std::max(extra.wet, 0.12f + wet * 0.32f);
			SetBiquad(
				extra,
				LowPassFilter,
				std::lerp(1800.0f, cfg.AudioImpactWetLowpass(), wet),
				44100,
				0.55f);
		}
		if (occ > 0.05f) {
			extra.drive *= 1.0f - occ * 0.40f * cfg.AudioImpactOcclusion();
			extra.wet = std::max(extra.wet, occ * 0.18f);
			SetBiquad(
				extra,
				LowPassFilter,
				std::lerp(1600.0f, 380.0f, occ * cfg.AudioImpactOcclusion()),
				44100,
				0.52f);
		}
		if (a_hit.height > 80.0f) {
			extra.wet = std::max(extra.wet, std::min(0.22f, a_hit.height / 3500.0f));
			extra.freqRatio *= CentsToRatio(-std::min(70.0f, a_hit.height * 0.04f));
		}
		if (a_hit.leftover) {
			extra.wet = std::max(extra.wet, 0.20f);
			extra.drive *= 0.88f;
			SetBiquad(extra, LowPassFilter, 640.0f, 44100, 0.58f);
		}
		if (a_hit.contact == Contact::Cut) {
			extra.drive *= 1.10f;
			extra.freqRatio *= CentsToRatio(35.0f);
		} else if (a_hit.contact == Contact::Glance) {
			extra.drive *= 0.86f;
			extra.freqRatio *= CentsToRatio(50.0f);
		} else if (a_hit.contact == Contact::Column) {
			extra.wet = std::max(extra.wet, 0.24f);
			extra.drive *= 1.06f;
		}
		if (fractured) {
			extra.lfoHz = std::max(extra.lfoHz, 6.5f);
			extra.lfoDepth = std::max(extra.lfoDepth, 0.18f);
		}
		if (parasitic) {
			extra.wet = std::max(extra.wet, 0.20f);
			extra.freqRatio *= CentsToRatio(-40.0f);
		}
		if (voidTouched) {
			extra.wet = std::max(extra.wet, 0.30f);
			extra.freqRatio *= CentsToRatio(-90.0f);
			SetBiquad(extra, LowPassFilter, 420.0f, 44100, 0.60f);
		}
		if (furnace) {
			extra.wet = std::max(extra.wet, 0.16f);
			extra.drive *= 1.08f;
			SetBiquad(extra, LowPassFilter, 480.0f, 44100, 0.50f);
		}

		const char* transient = "hydro_impact";
		const char* body = "hydro_cast";
		const char* splash = "hydro_splash";
		const char* tail = "hydro_column";
		switch (a_hit.contact) {
		case Contact::Cut:
			transient = "hydro_cut";
			body = "hydro_impact";
			break;
		case Contact::Splash:
			transient = "hydro_splash";
			body = "hydro_impact";
			break;
		case Contact::Projectile:
			transient = "hydro_cast";
			body = "hydro_impact";
			break;
		case Contact::Column:
			transient = "hydro_impact";
			body = "hydro_column";
			break;
		case Contact::Glance:
			transient = "hydro_cut";
			body = "hydro_cast";
			break;
		default:
			break;
		}

		struct Layer
		{
			const char* event;
			float       delay;
			float       skip;
			float       driveMul;
		};
		Layer layers[6]{};
		std::uint32_t n = 0;
		auto push = [&](const char* ev, float delay, float skip, float driveMul) {
			if (n >= cfg.AudioImpactMaxLayers() || n >= 6) {
				return;
			}
			layers[n++] = Layer{ ev, delay, skip, driveMul };
		};

		push(transient, 0.0f, std::abs(jitter(rng)) * 0.04f, 1.0f);
		if (!farLod) {
			push(body, 0.012f + std::abs(jitter(rng)) * 0.01f, 0.0f, 0.88f);
		}
		if (!farLod && wet > 0.15f && a_hit.contact != Contact::Splash) {
			push(splash, 0.018f, 0.0f, 0.70f + wet * 0.25f);
		}
		if (!farLod &&
		    (a_hit.contact == Contact::Column || a_hit.height > 200.0f || a_hit.leftover)) {
			const float delay =
				std::min(0.22f, 0.018f + a_hit.height * cfg.AudioImpactHeightDelay());
			push(tail, delay, 0.0f, 0.82f);
		}
		if (!farLod && fractured && n + 1 < cfg.AudioImpactMaxLayers()) {
			push(transient, 0.042f, 0.02f, 0.55f);
			if (n < cfg.AudioImpactMaxLayers()) {
				push(transient, 0.090f, 0.03f, 0.42f);
			}
		}

		g_toneMaterial = a_hit.material;
		std::uint32_t first = 0;
		for (std::uint32_t i = 0; i < n; ++i) {
			SpellTone layer = extra;
			layer.drive = std::clamp(extra.drive * layers[i].driveMul, 0.70f, 1.45f);
			if (i == 0) {
				first = PlayLocked(layers[i].event, a_hit.pos, false, &layer, layers[i].skip);
			} else {
				QueuePlay(layers[i].event, a_hit.pos, layer, layers[i].delay, layers[i].skip);
			}
		}
		g_toneMaterial = 0xFFFFFFFFu;

		if (cfg.AudioImpactDebug()) {
			REX::INFO(
				"[AudioImpact] mat={} e={:.2f} wet={:.2f} occ={:.2f} h={:.0f} "
				"dist={:.0f} layers={} contact={} frac={} void={}",
				a_hit.material,
				energy,
				wet,
				occ,
				a_hit.height,
				dist,
				n,
				static_cast<int>(a_hit.contact),
				fractured ? 1 : 0,
				voidTouched ? 1 : 0);
		}
		return first;
	}

	void Stop(std::uint32_t a_id)
	{
		if (a_id == 0) {
			return;
		}
		std::lock_guard lock(g_mutex);
		auto            it = g_voices.find(a_id);
		if (it == g_voices.end()) {
			return;
		}
		DestroyVoiceLocked(it->second);
		g_voices.erase(it);
	}

	void Release(std::uint32_t& a_id)
	{
		Stop(a_id);
		a_id = 0;
	}

	void Move(std::uint32_t a_id, const RE::NiPoint3& a_pos)
	{
		if (a_id == 0) {
			return;
		}
		std::lock_guard lock(g_mutex);
		auto            it = g_voices.find(a_id);
		if (it == g_voices.end()) {
			return;
		}
		it->second.pos = a_pos;
		auto& voice = it->second;
		if (voice.haveLastPos && voice.source) {
			const float dx = a_pos.x - voice.lastPos.x;
			const float dy = a_pos.y - voice.lastPos.y;
			const float dz = a_pos.z - voice.lastPos.z;
			const float speed = std::sqrt(dx * dx + dy * dy + dz * dz);
			float closing = 0.0f;
			if (auto* player = Essence::PlayerActor()) {
				const auto ear = player->GetPosition();
				RE::NiPoint3 toEar{ ear.x - a_pos.x, ear.y - a_pos.y, ear.z - a_pos.z };
				if (toEar.Unitize() > 0.0f && speed > 0.01f) {
					closing = (dx * toEar.x + dy * toEar.y + dz * toEar.z);
				}
			}
			const float scale = Config::Get().AudioImpactDoppler();
			voice.doppler = std::clamp(1.0f + closing * 0.00035f * scale * 12.5f, 0.88f, 1.12f);
			(void)voice.source->SetFrequencyRatio(
				std::clamp(voice.baseRatio * voice.doppler, 0.50f, 1.50f));
		}
		voice.lastPos = a_pos;
		voice.haveLastPos = true;
		ApplyVolume(voice);
	}

	void StopAll()
	{
		std::lock_guard lock(g_mutex);
		for (auto& [_, voice] : g_voices) {
			DestroyVoiceLocked(voice);
		}
		g_voices.clear();
		g_pending.clear();
	}
}
