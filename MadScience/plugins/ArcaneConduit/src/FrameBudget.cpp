#include "FrameBudget.h"

#include "Util/Ini.h"
#include "Util/SigScan.h"

#include "RE/B/BSTimer.h"
#include "RE/M/Misc.h"
#include "RE/S/Setting.h"

#include "REL/Relocation.h"
#include "REX/LOG.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <windows.h>
#undef min
#undef max

namespace ARC::FrameBudget
{
	namespace
	{
		struct Sample
		{
			const char* name{ nullptr };
			float       ms{ 0.0f };
			float       peak{ 0.0f };
			std::uint32_t hits{ 0 };
		};

		// versionlib-1-16-244-0.bin — dump_fps_value_xrefs.py / Main ID 99403.
		constexpr REL::ID kBSTimer{ 936957 };
		constexpr REL::ID kGameplayDelta{ 883593 };

		bool  g_enabled{ true };
		bool  g_profile{ false };
		bool  g_useEngine{ true };
		float g_iniTargetHz{ 120.0f };
		float g_targetHz{ 120.0f };
		float g_fixedHz{ 60.0f };
		float g_qMin{ 0.40f };
		float g_qMax{ 1.00f };
		float g_degrade{ 0.05f };
		float g_improve{ 0.02f };
		float g_profileInterval{ 2.0f };
		std::uint32_t g_maxVoices{ 20 };

		float g_delta{ 1.0f / 60.0f };
		float g_sma{ 1.0f / 120.0f };
		float g_quality{ 1.0f };
		float g_profileAcc{ 0.0f };
		std::uint64_t g_frame{ 0 };

		std::array<Sample, 12> g_samples{};
		std::uint32_t          g_sampleN{ 0 };

		LARGE_INTEGER g_freq{};

		[[nodiscard]] float ReadIniFloat(const char* a_key, float a_fallback)
		{
			auto* setting = RE::GetINISetting(a_key);
			if (!setting || setting->GetType() != RE::Setting::Type::kFloat) {
				return a_fallback;
			}
			return setting->GetFloat();
		}

		[[nodiscard]] std::int32_t ReadIniInt(const char* a_key, std::int32_t a_fallback)
		{
			auto* setting = RE::GetINISetting(a_key);
			if (!setting) {
				return a_fallback;
			}
			switch (setting->GetType()) {
			case RE::Setting::Type::kInt:
				return setting->GetInt();
			case RE::Setting::Type::kUInt:
				return static_cast<std::int32_t>(setting->GetUInt());
			default:
				return a_fallback;
			}
		}

		void SyncCapFromEngine()
		{
			g_targetHz = g_iniTargetHz;
			if (!g_useEngine) {
				return;
			}
			const float capMs = ReadIniFloat("fMainFramerateCapMS:General", 0.0f);
			if (capMs > 0.05f) {
				g_targetHz = std::clamp(1000.0f / capMs, 30.0f, 360.0f);
			}
			const auto clamp = ReadIniInt("iFPSClamp:General", 0);
			if (clamp >= 1 && clamp < 200 && capMs <= 0.05f) {
				g_targetHz = std::clamp(static_cast<float>(clamp), 30.0f, 360.0f);
			}
		}

		struct EngineClock
		{
			float gameDt{ 0.0f };
			float realDt{ 0.0f };
			bool  paused{ false };
			bool  valid{ false };
		};

		[[nodiscard]] EngineClock ReadEngineClock()
		{
			EngineClock out{};
			if (!g_useEngine || !SFCF::Sig::AddressLibraryPresent()) {
				return out;
			}
			static REL::Relocation<RE::BSTimer*> timer{ kBSTimer };
			static REL::Relocation<float*>       gameplay{ kGameplayDelta };
			auto*                                t = timer.get();
			if (!t || !gameplay.address()) {
				return out;
			}
			const float scaled = t->delta;
			const float real = t->realTimeDelta;
			const float copy = *gameplay;
			if (!(scaled >= 0.0f && scaled <= 0.25f) && !(real >= 0.0f && real <= 0.25f)) {
				return out;
			}
			out.valid = true;
			out.realDt = (real > 0.0f && real <= 0.25f) ? real : scaled;
			if (copy <= 0.0f && out.realDt > 0.0f) {
				out.paused = true;
				out.gameDt = 0.0f;
				return out;
			}
			out.gameDt = (copy > 0.0f && copy <= 0.25f) ? copy : scaled;
			return out;
		}

		[[nodiscard]] std::uint64_t NowQpc() noexcept
		{
			LARGE_INTEGER now{};
			QueryPerformanceCounter(&now);
			return static_cast<std::uint64_t>(now.QuadPart);
		}

		[[nodiscard]] float MsSince(std::uint64_t a_start) noexcept
		{
			if (g_freq.QuadPart <= 0 || a_start == 0) {
				return 0.0f;
			}
			const auto now = NowQpc();
			return (1000.0f * static_cast<float>(now - a_start)) /
			       static_cast<float>(g_freq.QuadPart);
		}

		Sample* FindOrAdd(const char* a_name)
		{
			if (!a_name) {
				return nullptr;
			}
			for (std::uint32_t i = 0; i < g_sampleN; ++i) {
				if (g_samples[i].name && std::strcmp(g_samples[i].name, a_name) == 0) {
					return &g_samples[i];
				}
			}
			if (g_sampleN >= g_samples.size()) {
				return nullptr;
			}
			auto& s = g_samples[g_sampleN++];
			s.name = a_name;
			s.ms = 0.0f;
			s.peak = 0.0f;
			s.hits = 0;
			return &s;
		}

		void FlushProfile()
		{
			if (!g_profile) {
				g_sampleN = 0;
				return;
			}
			char line[512]{};
			int  n = std::snprintf(
				line,
				sizeof(line),
				"[FrameBudget] dt=%.2fms sma=%.2fms q=%.2f",
				g_delta * 1000.0f,
				g_sma * 1000.0f,
				g_quality);
			for (std::uint32_t i = 0; i < g_sampleN && n > 0 && n < static_cast<int>(sizeof(line) - 1); ++i) {
				const auto& s = g_samples[i];
				n += std::snprintf(
					line + n,
					sizeof(line) - static_cast<std::size_t>(n),
					" %s=%.2f/%.2f",
					s.name ? s.name : "?",
					s.hits > 0 ? s.ms / static_cast<float>(s.hits) : 0.0f,
					s.peak);
			}
			REX::INFO("{}", line);
			for (std::uint32_t i = 0; i < g_sampleN; ++i) {
				g_samples[i].ms = 0.0f;
				g_samples[i].peak = 0.0f;
				g_samples[i].hits = 0;
			}
		}
	}

	void Init()
	{
		QueryPerformanceFrequency(&g_freq);
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("FrameBudget", "bEnabled", true);
		g_profile = ini.GetBool("FrameBudget", "bProfileLog", false);
		g_useEngine = ini.GetBool("FrameBudget", "bUseEngineClock", true);
		g_iniTargetHz = std::clamp(ini.GetFloat("FrameBudget", "fTargetFrameRate", 120.0f), 30.0f, 360.0f);
		g_targetHz = g_iniTargetHz;
		g_fixedHz = std::clamp(ini.GetFloat("FrameBudget", "fFixedStepHz", 60.0f), 20.0f, 240.0f);

		g_qMin = std::clamp(ini.GetFloat("FrameBudget", "fQualityMin", 0.40f), 0.15f, 1.0f);
		g_qMax = std::clamp(ini.GetFloat("FrameBudget", "fQualityMax", 1.00f), g_qMin, 1.0f);
		g_degrade = std::clamp(ini.GetFloat("FrameBudget", "fDegradeRate", 0.05f), 0.005f, 0.50f);
		g_improve = std::clamp(ini.GetFloat("FrameBudget", "fImproveRate", 0.02f), 0.002f, 0.50f);
		g_profileInterval = std::clamp(ini.GetFloat("FrameBudget", "fProfileInterval", 2.0f), 0.25f, 30.0f);
		g_maxVoices = static_cast<std::uint32_t>(
			std::clamp<std::int64_t>(ini.GetInt("FrameBudget", "uMaxAudioVoices", 20), 4, 64));
		g_sma = 1.0f / g_targetHz;
		g_quality = g_qMax;
		SyncCapFromEngine();
		const float capMs = ReadIniFloat("fMainFramerateCapMS:General", 0.0f);
		const auto  clamp = ReadIniInt("iFPSClamp:General", 0);
		const auto  highN = ReadIniInt("uiHighFrameRateFrequency:Actor", 1);
		const auto  medN = ReadIniInt("uiMediumFrameRateFrequency:Actor", 2);
		const auto  lowN = ReadIniInt("uiLowFrameRateFrequency:Actor", 4);
		REX::INFO(
			"[FrameBudget] enabled={} engine={} target={:.0f}Hz step={:.0f}Hz q=[{:.2f}..{:.2f}] voices={} capMs={:.3f} iFPSClamp={} actorFreq={}/{}/{}",
			g_enabled,
			g_useEngine,
			g_targetHz,
			g_fixedHz,
			g_qMin,
			g_qMax,
			g_maxVoices,
			capMs,
			clamp,
			highN,
			medN,
			lowN);
	}

	float BeginFrame(float a_delta)
	{
		const EngineClock clock = ReadEngineClock();
		float             gameDt = a_delta;
		float             realDt = a_delta;
		if (clock.valid) {
			if (clock.paused) {
				g_delta = 0.0f;
				return 0.0f;
			}
			gameDt = clock.gameDt;
			realDt = clock.realDt > 0.0f ? clock.realDt : clock.gameDt;
		} else {
			if (a_delta <= 0.0f || a_delta > 0.25f) {
				g_delta = 0.0f;
				return 0.0f;
			}
			gameDt = std::min(a_delta, 1.0f / 15.0f);
			realDt = gameDt;
		}
		if (gameDt <= 0.0f || gameDt > 0.25f) {
			g_delta = 0.0f;
			return 0.0f;
		}

		g_delta = gameDt;
		++g_frame;
		if (g_frame == 0) {
			g_frame = 1;
		}
		if ((g_frame % 120ull) == 0) {
			SyncCapFromEngine();
		}
		if (!g_enabled) {
			g_quality = g_qMax;
			g_sma = realDt > 0.0f ? realDt : (1.0f / g_targetHz);
			return g_delta;
		}
		g_sma = (g_sma * 0.90f) + (realDt * 0.10f);
		const float target = 1.0f / g_targetHz;
		if (g_sma > target * 1.10f) {
			g_quality = std::max(g_qMin, g_quality - g_degrade);
		} else if (g_sma < target * 0.90f) {
			g_quality = std::min(g_qMax, g_quality + g_improve);
		}
		if (g_profile) {
			g_profileAcc += realDt;
			if (g_profileAcc >= g_profileInterval) {
				g_profileAcc = 0.0f;
				FlushProfile();
			}
		}
		return g_delta;
	}


	std::uint64_t FrameSerial() noexcept
	{
		return g_frame;
	}

	bool Enabled() noexcept
	{
		return g_enabled;
	}

	float Delta() noexcept
	{
		return g_delta;
	}

	float Quality() noexcept
	{
		return g_enabled ? g_quality : 1.0f;
	}

	float FrameTimeSMA() noexcept
	{
		return g_sma;
	}

	float TargetFrameTime() noexcept
	{
		return 1.0f / g_targetHz;
	}

	float FixedStep() noexcept
	{
		// Coarser step when quality is low so the water job does less work
		// per wall-second without changing existing grid resolution.
		const float hz = g_fixedHz * (0.50f + (0.50f * Quality()));
		return 1.0f / std::clamp(hz, 20.0f, 240.0f);
	}

	bool OverBudget() noexcept
	{
		return g_enabled && g_sma > TargetFrameTime() * 1.10f;
	}

	bool SkipCosmetic() noexcept
	{
		return g_enabled && (g_quality < 0.70f || OverBudget());
	}

	bool GrainsEnabled() noexcept
	{
		return !g_enabled || g_quality >= 0.55f;
	}

	float ParticleMul() noexcept
	{
		if (!g_enabled) {
			return 1.0f;
		}
		return std::clamp(0.30f + (g_quality * 0.70f), 0.30f, 1.0f);
	}

	std::uint32_t AudioVoiceCap() noexcept
	{
		const float q = Quality();
		return std::max(4u, static_cast<std::uint32_t>(std::lround(static_cast<float>(g_maxVoices) * q)));
	}

	std::uint32_t ArcCap(std::uint32_t a_base) noexcept
	{
		const auto scaled = ScaleCount(a_base, 1);
		return std::max(1u, scaled);
	}

	std::uint32_t ScaleCount(std::uint32_t a_n, std::uint32_t a_min) noexcept
	{
		if (a_n == 0) {
			return 0;
		}
		const auto out = static_cast<std::uint32_t>(
			std::lround(static_cast<float>(a_n) * ParticleMul()));
		return std::max(a_min, out);
	}

	void AddSample(const char* a_name, float a_ms)
	{
		if (!g_profile || a_ms < 0.0f) {
			return;
		}
		if (auto* s = FindOrAdd(a_name)) {
			s->ms += a_ms;
			s->peak = std::max(s->peak, a_ms);
			++s->hits;
		}
	}

	ScopedTimer::ScopedTimer(const char* a_name) noexcept :
		_name(a_name),
		_start(NowQpc())
	{}

	ScopedTimer::~ScopedTimer()
	{
		AddSample(_name, MsSince(_start));
	}
}
