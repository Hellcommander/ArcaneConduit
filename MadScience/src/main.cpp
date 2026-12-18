#include "EngineJobScale.h"
#include "EngineJobSpill.h"
#include "EngineJobShare.h"
#include "RecordInflate.h"
#include "Util/Dred.h"
#include "ChangeFormSidecar.h"
#include "DynamicForms.h"
#include "DynamicAV.h"
#include "Conflicts.h"
#include "CreatedIdSpace.h"
#include "SaveIdTableGuard.h"
#include "FileChangeNotify.h"
#include "HighFPS.h"
#include "Fixes.h"
#include "Gameplay.h"
#include "LightPromote.h"
#include "VirtualSlots.h"
#include "LoadHealth.h"
#include "MappedChain.h"
#include "ModAssembly.h"
#include "RecordDiagnostics.h"
#include "StdioLimit.h"
#include "Util/Ini.h"
#include "Util/HangWatch.h"
#include "Util/TaskUnlock.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"
#include "Util/Bus.h"
#include "Util/EditorIDIndex.h"
#include "Util/TickProfile.h"
#include "Util/WorldGate.h"
#include "Util/Memory.h"
#include "Util/RefrSidecar.h"
#include "Util/SigScan.h"

#include "REX/LOG.h"
#include "SFSE/API.h"
#include "SFSE/Interfaces.h"
#include "SFSE/SFSE.h"

// FriendlyFire module (plugins/FriendlyFire): enemy friendly fire, hit tolerance, careful aim.
namespace FFR
{
	void OnDataLoaded();
}

// DualWield module (plugins/DualWield): off-hand melee weapon on the power key.
namespace DW
{
	void OnDataLoaded();
	void RegisterPapyrus();
}

#include <cctype>
#include <cstring>

namespace SFCF::WeaponsOfFate { void Apply(); }

namespace
{
	constexpr auto kIniName = "MadScience.ini"sv;

	[[nodiscard]] std::vector<std::string> SplitTokens(std::string_view a_csv)
	{
		std::vector<std::string> out;
		std::size_t              start = 0;
		while (start <= a_csv.size()) {
			auto end = a_csv.find(',', start);
			if (end == std::string_view::npos) {
				end = a_csv.size();
			}
			auto token = a_csv.substr(start, end - start);
			const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
			std::string t{ token };
			t.erase(t.begin(), std::find_if(t.begin(), t.end(), notSpace));
			t.erase(std::find_if(t.rbegin(), t.rend(), notSpace).base(), t.end());
			std::ranges::transform(t, t.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (!t.empty()) {
				out.push_back(std::move(t));
			}
			if (end == a_csv.size()) {
				break;
			}
			start = end + 1;
		}
		return out;
	}

	[[nodiscard]] SFCF::Conflicts DetectEngineFixes(const SFCF::Ini& a_ini)
	{
		const auto tokensCsv = a_ini.GetString("General", "EngineFixesModuleNames", "enginefix,starfieldenginefixes");
		return SFCF::Conflicts::Detect(SplitTokens(tokensCsv));
	}

	void RaiseFileChangesCap()
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		if (!ini.GetBool("FileChanges", "Enabled", true)) {
			REX::INFO("[FileChanges] disabled in config.");
			return;
		}

		const auto requested = static_cast<unsigned>(ini.GetUInt("FileChanges", "MaxStdio", SFCF::StdioLimit::kEngineFixesTarget));
		const auto before = SFCF::StdioLimit::Current();
		const auto conflicts = DetectEngineFixes(ini);

		if (conflicts.EngineFixesPresent()) {
			if (before >= requested) {
				REX::INFO(
					"[FileChanges] Engine Fixes present; CRT already {} (>= {}). Leaving their Increase File Handle Limit.",
					before,
					requested);
				return;
			}
			if (before > SFCF::StdioLimit::kVanilla) {
				REX::INFO(
					"[FileChanges] Engine Fixes present but CRT is {} < {}; raising. Never lowers a higher Engine Fixes cap.",
					before,
					requested);
			} else {
				REX::INFO(
					"[FileChanges] Engine Fixes present but CRT still {} (Increase File Handle Limit looks off). Raising.",
					before);
			}
		}

		SFCF::StdioLimit::Raise(requested);
	}

	void RunEnginePatches()
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);

		REX::INFO("engine patches on game version {}", SFCF::Memory::ModuleVersionString());
		const auto conflicts = DetectEngineFixes(ini);
		if (conflicts.Ba2LimitFixPresent()) {
			std::string joined;
			for (const auto& m : conflicts.Ba2LimitFixModules()) {
				joined += (joined.empty() ? "" : ", ") + m;
			}
			REX::INFO(
				"[BA2] BA2 Limit Fix (Nexus 17936) present ({}) — GNRL/DX10 archive indices stay in that plugin. "
				"If Engine Fixes is also loaded, keep bBA2Counter=0.",
				joined);
		}
		if (!ini.Exists()) {
			REX::INFO(
				"config '{}' not found; AOB engine patches stay OFF (Starfield Engine Fixes covers those).",
				ini.Path());
			return;
		}

		// Default false: Engine Fixes already owns file-handle AOBs, Papyrus
		// array caps, etc. This table stays in the tree so someone can still
		// point signatures at a build Engine Fixes has not caught up to.
		// BA2 caps are not in that table: Nexus 17936 owns them.
		if (!ini.GetBool("General", "Enabled", false)) {
			REX::INFO("General.Enabled=false -> AOB engine patches skipped.");
			return;
		}

		const auto respectEngineFixes = ini.GetBool("General", "RespectEngineFixes", true);
		if (conflicts.EngineFixesPresent()) {
			std::string joined;
			for (const auto& m : conflicts.MatchedModules()) {
				joined += (joined.empty() ? "" : ", ") + m;
			}
			REX::INFO("detected potentially overlapping plugin(s): {}", joined);
		}

		const auto installed = SFCF::InstallAll(ini, conflicts, respectEngineFixes);
		REX::INFO("AOB engine patches finished: {} feature(s) applied.", installed);
	}

	void OnPostDataLoad()
	{
		// Before any module registers a tick: every PostPermanent tick checks it.
		// First: every EditorID bind below needs it (the engine dropped most EditorIDs).
		{
			const auto           ini = SFCF::Ini::FromPluginModule(kIniName);
			SFCF::EditorIDIndex::Settings eid;
			eid.enabled = ini.GetBool("EditorIDIndex", "bEnabled", true);
			eid.maxPluginMB = static_cast<std::uint32_t>(ini.GetUInt("EditorIDIndex", "iMaxPluginMB", eid.maxPluginMB));
			eid.largePlugins = ini.GetBool("EditorIDIndex", "bLargePlugins", true);
			SFCF::EditorIDIndex::Install(eid);
			SFCF::TickProfile::Configure(
				ini.GetBool("TickProfile", "bEnabled", true),
				ini.GetFloat("TickProfile", "fLogAboveMs", 0.5f),
				ini.GetBool("TickProfile", "bAlwaysLog", false));
		}
		SFCF::WorldGate::Install();
		SFCF::Bus::Install();
		// The API-init attempt runs before the Papyrus VM exists; Fluid and
		// CreatureMount had no retry, so flp_fluid / cmt_mount natives were
		// never bound (2026-12-03). ARC/SWP retry on their own.
		FLP::RegisterPapyrus();
		CMT::RegisterPapyrus();
		SFCF::WeaponsOfFate::Apply();
		ARC::OnDataLoaded();
		EI::OnDataLoaded();
		SWP::OnDataLoaded();
		FLP::OnDataLoaded();
		MKO::OnDataLoaded();
		FFR::OnDataLoaded();
		CMT::OnDataLoaded();
		DW::OnDataLoaded();
		SFCF::RefrSidecar::Install();
		SFCF::DynamicForms::Install();
		SFCF::DynamicAV::Install();
		SFCF::ModAssembly::Install();
		SFCF::ChangeFormSidecar::BindPool();
		SFCF::MappedChain::Sweep();
		SFCF::MappedChain::Dump();
		SFCF::RecordDiagnostics::Scan();
		SFCF::LoadHealth::OnDataLoaded();
		SFCF::VirtualSlots::OnDataLoaded();
	}

	void MessageHandler(SFSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}
		if (a_msg->type == SFSE::MessagingInterface::kPostLoad) {
			SFCF::FileChangeNotify::Install();
			SFCF::LightPromote::Install();
			SFCF::VirtualSlots::Install();
			SFCF::ChangeFormSidecar::Install();
			SFCF::MappedChain::Install();
			SFCF::RefrSidecar::Install();
			RunEnginePatches();
		} else if (a_msg->type == SFSE::MessagingInterface::kPostPostLoad) {
			// After every plugin's kPostLoad, so Engine Fixes has already had a
			// chance to raise CRT. We never lower a higher cap.
			RaiseFileChangesCap();
		} else if (a_msg->type == SFSE::MessagingInterface::kPostDataLoad) {
			OnPostDataLoad();
		} else if (a_msg->type == SFSE::MessagingInterface::kPreLoadGame) {
			SFCF::RefrSidecar::Invalidate("PreLoadGame");
			if (a_msg->data && a_msg->dataLen > 0) {
				SFCF::DynamicForms::PreLoad(std::string_view{ static_cast<const char*>(a_msg->data), std::strlen(static_cast<const char*>(a_msg->data)) });
				SFCF::DynamicAV::OnPreLoadGame(static_cast<const char*>(a_msg->data));
			}
			SFCF::ChangeFormSidecar::Revert();
			SFCF::MappedChain::Revert();
			ARC::HandleSFSEMessage(a_msg->type, a_msg->data);
			FLP::HandleSFSEMessage(a_msg->type, a_msg->data);
			CMT::HandleSFSEMessage(a_msg->type, a_msg->data);
			SWP::HandleSFSEMessage(a_msg->type, a_msg->data);
		} else if (a_msg->type == SFSE::MessagingInterface::kPostLoadGame) {
			SFCF::RefrSidecar::NotifyRebind("PostLoadGame");
			SFCF::ChangeFormSidecar::Restore();
			SFCF::DynamicAV::OnPostLoadGame();
			SFCF::MappedChain::Sweep();
			SFCF::LoadHealth::OnPostLoadGame();
			ARC::HandleSFSEMessage(a_msg->type, a_msg->data);
			FLP::HandleSFSEMessage(a_msg->type, a_msg->data);
			CMT::HandleSFSEMessage(a_msg->type, a_msg->data);
			SWP::HandleSFSEMessage(a_msg->type, a_msg->data);
		} else if (a_msg->type == SFSE::MessagingInterface::kPreSaveGame) {
			SFCF::MappedChain::Sweep();
			SFCF::ChangeFormSidecar::Flush();
			SFCF::DynamicAV::OnPreSaveGame(a_msg->data && a_msg->dataLen > 0 ? static_cast<const char*>(a_msg->data) : "");
			SFCF::LoadHealth::OnPreSaveGame();
			ARC::HandleSFSEMessage(a_msg->type, a_msg->data);
			FLP::HandleSFSEMessage(a_msg->type, a_msg->data);
			CMT::HandleSFSEMessage(a_msg->type, a_msg->data);
			SWP::HandleSFSEMessage(a_msg->type, a_msg->data);
		} else if (a_msg->type == SFSE::MessagingInterface::kPostSaveGame) {
			ARC::HandleSFSEMessage(a_msg->type, a_msg->data);
			FLP::HandleSFSEMessage(a_msg->type, a_msg->data);
			CMT::HandleSFSEMessage(a_msg->type, a_msg->data);
			SWP::HandleSFSEMessage(a_msg->type, a_msg->data);
		}
	}

	[[nodiscard]] SFCF::Jobs::Settings ThreadingSettings()
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		SFCF::Jobs::Settings settings;
		settings.enabled = ini.GetBool("Threading", "Enabled", true);
		settings.workerCount = static_cast<std::size_t>(ini.GetUInt("Threading", "WorkerThreadCount", 0));
		settings.maxQueued = static_cast<std::size_t>(ini.GetUInt("Threading", "MaxQueuedJobs", 4096));
		settings.maxResultsPerTick = static_cast<std::size_t>(ini.GetUInt("Threading", "MaxResultsPerTick", 32));
		settings.pumpBudgetMs = static_cast<double>(ini.GetFloat("Threading", "PumpBudgetMs", 2.0f));
		settings.engineLane = static_cast<int>(ini.GetInt("Threading", "iEngineLane", 0));
		settings.engineOverflow = ini.GetBool("Threading", "bEngineJobListOverflow", false);
		settings.testWorkerCount = ini.GetBool("Threading", "bTestWorkerCount", false);
		// The worker test saves its answer and turns itself off; 0 = no verdict, keep the count.
		settings.onWorkerTest = [](std::size_t a_best) {
			const auto out = SFCF::Ini::FromPluginModule(kIniName);
			out.SetString("Threading", "bTestWorkerCount", "false");
			if (a_best) {
				out.SetString("Threading", "WorkerThreadCount", std::to_string(a_best));
			}
		};
		return settings;
	}
}

SFSE_PLUGIN_LOAD(const SFSE::LoadInterface* a_sfse)
{
	SFSE::Init(a_sfse, { .logName = "MadScience", .trampoline = true, .trampolineSize = 16384 });
	SFCF::Jobs::Init(a_sfse, ThreadingSettings());
	// Before the engine creates its job threads (right after plugins load).
	SFCF::EngineJobScale::Install();
	SFCF::EngineJobShare::Install();
	// Before data load: plugin records are inflated from the first file read on.
	SFCF::RecordInflate::Install();
	if (ThreadingSettings().engineOverflow) {
		SFCF::EngineJobSpill::Install();
	}
	// From the start, so a freeze on a loading screen is caught too.
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		if (ini.GetBool("HangWatch", "bEnabled", true)) {
			SFCF::HangWatch::Install(ini.GetFloat("HangWatch", "fHungSeconds", 20.0f));
		}
		if (ini.GetBool("TaskQueue", "bUnlockedRun", true)) {
			SFCF::TaskUnlock::Install();
		}
	}
	// Frame-time precision for high frame rates; patches the main tick before it first runs.
	SFCF::HighFPS::Install();
	// Before the game creates its D3D12 device, or the GPU trail cannot be switched on.
	SFCF::Dred::Enable(SFCF::Ini::FromPluginModule(kIniName).GetBool("Debug", "bDeviceRemovedData", false));
	// A full save form-id table drops the reference and says so, instead of pointing at a wrong form.
	// First: CreatedIdSpace encodes through its hook.
	SFCF::SaveIdTableGuard::Install();
	// Before any save is read: raises the ceiling on created (0xFF) form ids.
	SFCF::CreatedIdSpace::Install();

	SFSE::RegisterForAPIInitEvent([]() {
		ARC::RegisterPapyrus();
		SWP::RegisterPapyrus();
		FLP::RegisterPapyrus();
		CMT::RegisterPapyrus();
		SFCF::DynamicAV::RegisterPapyrus();
		SFCF::ModAssembly::RegisterPapyrus();
		DW::RegisterPapyrus();
	});

	REX::INFO("MadScience {} loaded (ArcaneConduit + EchoIntercept + ShipWeaponPowers + Fluid + MeleeKnockout + CreatureMount).", SFSE::GetPluginVersion().string());
	REX::INFO(
		"engine hooks use unique byte-pattern scans (address shifts follow the code; "
		"mismatch skips the hook). Signature approach after igromanru/SF-LongerNames "
		"and DKUtil search_pattern (gottyduke). Address Library present: {}.",
		SFCF::Sig::AddressLibraryPresent());

	const auto* messaging = SFSE::GetMessagingInterface();
	if (messaging && messaging->RegisterListener(MessageHandler)) {
		REX::INFO("registered for kPostLoad / kPostPostLoad / kPostDataLoad / save-load.");
	} else {
		REX::WARN("messaging interface unavailable; initialising immediately.");
		RaiseFileChangesCap();
		SFCF::FileChangeNotify::Install();
		SFCF::LightPromote::Install();
		SFCF::VirtualSlots::Install();
		SFCF::ChangeFormSidecar::Install();
		SFCF::MappedChain::Install();
		SFCF::RefrSidecar::Install();
		RunEnginePatches();
		OnPostDataLoad();
	}

	return true;
}
