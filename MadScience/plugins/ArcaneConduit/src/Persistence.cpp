#include "Persistence.h"

#include "Brewing.h"
#include "Casters.h"
#include "Templates.h"

#include "Util/MainThread.h"

#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"

#include "REX/LOG.h"
#include "SFSE/Interfaces.h"

namespace ARC::Persistence
{
	namespace
	{
		bool g_installed{ false };

		[[nodiscard]] bool IsSaveOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			switch (a_op) {
			case Op::kAutosave:
			case Op::kQuicksave:
			case Op::kManualSave:
			case Op::kExitSaveToMainMenu:
			case Op::kExitSaveToDesktop:
				return true;
			default:
				return false;
			}
		}

		[[nodiscard]] bool IsLoadOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			switch (a_op) {
			case Op::kLoadMostRecent:
			case Op::kQuickload:
			case Op::kLoad:
			case Op::kLoadNamedFile:
				return true;
			default:
				return false;
			}
		}

		void QueueRestore()
		{
			if (SFCF::MainThread::Available()) {
				SFCF::MainThread::Post([]() {
					Templates::RestoreSession();
					Casters::Restore();
					Brewing::Restore();
				});
			} else {
				Templates::RestoreSession();
				Casters::Restore();
				Brewing::Restore();
			}
		}

		class LoadGameSink final : public RE::BSTEventSink<RE::TESLoadGameEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESLoadGameEvent&,
				RE::BSTEventSource<RE::TESLoadGameEvent>*) override
			{
				QueueRestore();
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class SaveLoadSink final : public RE::BSTEventSink<RE::SaveLoadEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::SaveLoadEvent& a_event,
				RE::BSTEventSource<RE::SaveLoadEvent>*) override
			{
				using Status = RE::SaveLoadEvent::Status;
				if (a_event.status == Status::kBegin && IsSaveOp(a_event.opType)) {
					Templates::FlushSession();
					Casters::Flush();
					Brewing::Flush();
				} else if (IsSaveOp(a_event.opType) && a_event.status != Status::kBegin && a_event.status != Status::kFailed) {
					// 1.16.244 never sends kSaveCompleted (4) for saves (seen
					// 2026-12-09); any non-failed status after kBegin = written.
					Templates::SnapshotSession();
					Brewing::Snapshot();
				} else if (a_event.status == Status::kLoadSucceeded && IsLoadOp(a_event.opType)) {
					QueueRestore();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		LoadGameSink g_loadSink;
		SaveLoadSink g_saveSink;
	}

	void Install()
	{
		if (g_installed) {
			return;
		}

		if (auto* load = RE::TESLoadGameEvent::GetEventSource()) {
			load->RegisterSink(&g_loadSink);
		} else {
			REX::WARN("[Persistence] TESLoadGameEvent source missing.");
		}

		if (auto* save = RE::SaveLoadEvent::GetEventSource()) {
			save->RegisterSink(&g_saveSink);
		} else {
			REX::WARN("[Persistence] SaveLoadEvent source missing.");
		}

		g_installed = true;
		REX::INFO("[Persistence] save/load sinks registered (sidecar JSON, no SFSE cosave).");
	}

	void HandleSFSEMessage(std::uint32_t a_type, void* a_data)
	{
		using MT = SFSE::MessagingInterface;
		(void)a_data;
		switch (a_type) {
		case MT::kPreSaveGame:
			Templates::FlushSession();
			Casters::Flush();
			Brewing::Flush();
			break;
		case MT::kPostSaveGame:
			Templates::SnapshotSession();
			Brewing::Snapshot();
			break;
		case MT::kPostLoadGame:
			QueueRestore();
			break;
		default:
			break;
		}
	}
}
