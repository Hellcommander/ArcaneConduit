#include "DynamicFormsRefs.h"

#include "DynamicFormsEngine.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"

#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/I/IStackCallbackSaveInterface.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

// Runtime-placed references for SFCF::DynamicForms. See the header.
//
// What the engine does on its own (tools/re/out/dynforms-gc-*.txt,
// dynforms-load-*.txt): a placed reference is a created (0xFF) REFR with a
// change record, so the save keeps it with its base, cell, position and
// enable state. Its id is listed in the save's FormIDMap with a 12-byte key;
// on load an id whose key this session does not know is moved to a fresh
// id. We register our fixed key (Engine::RegisterKey) when the reference is
// made and again before every load, so the id in the sidecar stays valid
// after a relaunch.
//
// Removal goes through the script VM (Disable, Delete). SetDelete from C++
// on a reference that is still in a cell leaves the cell listing freed
// memory (Gravity Well crash, 2026-12-07).

namespace SFCF::DynamicForms::Refs
{
	namespace
	{
		using json = nlohmann::json;
		using Var = RE::BSScript::Variable;

		enum class State : std::uint8_t
		{
			kPlacing = 0,  // made, not yet moved/enabled
			kLive = 1,
			kParked = 2,  // disabled, reusable
		};

		struct Record
		{
			std::uint32_t id{ 0 };
			std::string   owner;
			std::string   baseEdid;
			std::uint32_t baseID{ 0 };
			json          data;
			State         state{ State::kPlacing };
			bool          persistent{ false };
			bool          hasPos{ false };
			float         x{ 0 }, y{ 0 }, z{ 0 };
			float         rx{ 0 }, ry{ 0 }, rz{ 0 };
			float         scale{ 1.0f };
			std::uint32_t saves{ 0 };    // saves that began while it existed
			std::uint32_t missing{ 0 };  // consecutive saves that did not list it
		};

		std::recursive_mutex                       g_lock;
		std::unordered_map<std::uint32_t, Record>  g_records;
		std::unordered_map<std::string, ApplyFn>   g_owners;
		std::unordered_set<std::string>           g_transient;
		std::uint32_t                              g_epoch{ 0 };    // bumped on every load
		std::uint32_t                              g_pending{ 0 };  // PlaceAtMe calls not answered yet
		std::string                                g_testBase;      // MadScience.ini TestPlaceRef
		bool                                       g_testPersistent{ false };

		struct VmNone
		{};

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		// The reference with this id, if it is in memory and usable.
		[[nodiscard]] RE::TESObjectREFR* Lookup(std::uint32_t a_id)
		{
			auto* form = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
			if (!form || form->IsDeleted()) {
				return nullptr;
			}
			const auto type = form->GetFormType();
			if (type != RE::FormType::kREFR && type != RE::FormType::kACHR) {
				return nullptr;
			}
			return static_cast<RE::TESObjectREFR*>(form);
		}

		[[nodiscard]] RE::TESForm* ResolveBase(const Record& a_rec)
		{
			RE::TESForm* base = a_rec.baseEdid.empty() ? nullptr : Forms::ByEditorID(a_rec.baseEdid);
			if (!base && a_rec.baseID != 0) {
				base = RE::TESForm::LookupByID(a_rec.baseID);
			}
			return base;
		}

		// ---- script VM calls with a completion callback ----
		// a_then runs on the main thread: (result reference id or 0, call ran).
		using Then = std::function<void(std::uint32_t, bool)>;

		class Callback final : public RE::BSScript::IStackCallbackFunctor
		{
		public:
			Callback(Then a_then, Var a_self) :
				_then(std::move(a_then)), _self(std::move(a_self))
			{}

			// Dropped without an answer (stack discarded): report it.
			~Callback() override { Finish(0, false); }

			void CallQueued() override {}
			void CallCanceled() override { Finish(0, false); }
			void StartMultiDispatch() override {}
			void EndMultiDispatch() override {}

			void operator()(Var a_result) override
			{
				std::uint32_t id = 0;
				if (a_result.is<RE::BSScript::Object>()) {
					if (RE::BSScript::get<RE::BSScript::Object>(a_result) != nullptr) {
						id = IdOf(RE::BSScript::UnpackVariable<RE::TESObjectREFR>(a_result));
					}
				}
				Finish(id, true);
			}

			bool CanSave() override { return false; }

			// The call was never queued: the caller reports that itself.
			void Disarm() { _then = {}; }

		private:
			void Finish(std::uint32_t a_id, bool a_ran)
			{
				if (auto then = std::exchange(_then, {})) {
					MainThread::Post([then = std::move(then), a_id, a_ran]() { then(a_id, a_ran); });
				}
			}

			Then _then;
			Var  _self;  // keeps the reference's script object alive until the call is done
		};

		template <class... Args>
		bool Call(RE::TESObjectREFR* a_ref, const char* a_function, Then a_then, Args... a_args)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_ref) {
				REX::WARN("[DynamicForms] refs: {} not sent: {}.", a_function, vm ? "no reference" : "no script VM");
				return false;
			}
			auto&      policy = vm->GetObjectHandlePolicy();
			const auto handle = policy.GetHandleForObject(RE::BSScript::GetVMTypeID<RE::TESObjectREFR>(), a_ref);
			if (handle == policy.EmptyHandle()) {
				REX::WARN("[DynamicForms] refs: {} not sent: no script handle for {:08X}.", a_function, IdOf(a_ref));
				return false;
			}
			// A call by handle is refused when the VM holds no script object
			// for the reference (a plain placed item, once the object that
			// PlaceAtMe returned is dropped; seen 2026-12-11). Packing the
			// reference makes and binds one; the callback keeps it alive
			// until the call has run. The call itself still goes by handle:
			// the by-object overload accepted calls that then never ran.
			Var selfVar;
			RE::BSScript::PackVariable(selfVar, a_ref);
			if (!selfVar.is<RE::BSScript::Object>() || !RE::BSScript::get<RE::BSScript::Object>(selfVar)) {
				REX::WARN("[DynamicForms] refs: {} not sent: no script object for {:08X}.", a_function, IdOf(a_ref));
				return false;
			}
			RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
			auto* answer = new Callback(std::move(a_then), std::move(selfVar));
			callback.reset(answer);
			const RE::BSFixedString typeName{ "ObjectReference" };
			const RE::BSFixedString funcName{ a_function };
			const bool sent = vm->DispatchMethodCall(
				handle,
				typeName,
				funcName,
				[&](RE::BSScrapArray<Var>& a_out) {
					a_out.clear();
					const auto push = [&]<class T>(T a_value) {
						Var var;
						if constexpr (!std::is_same_v<T, VmNone>) {
							RE::BSScript::PackVariable(var, a_value);
						}
						a_out.push_back(var);
					};
					(push(a_args), ...);
					return true;
				},
				callback,
				0);
			if (!sent) {
				answer->Disarm();
				REX::WARN("[DynamicForms] refs: {} on {:08X} refused by the script VM.", a_function, IdOf(a_ref));
			}
			return sent;
		}

		// One VM call on the reference; false when it could not be queued.
		using Step = std::function<bool(RE::TESObjectREFR*, Then)>;
		using Steps = std::shared_ptr<std::vector<Step>>;

		// A step the VM would not take (it refuses calls while a save or a
		// load is in progress) is tried again a few times.
		constexpr int kStepTries = 40;
		constexpr auto kStepRetryDelay = std::chrono::milliseconds(250);

		void Run(std::uint32_t a_id, Steps a_steps, std::size_t a_index, std::function<void(bool)> a_done, int a_try = 0)
		{
			if (a_index >= a_steps->size()) {
				a_done(true);
				return;
			}
			auto* ref = Lookup(a_id);
			if (!ref) {
				a_done(false);
				return;
			}
			const bool queued = (*a_steps)[a_index](ref, [=](std::uint32_t, bool a_ran) {
				if (!a_ran) {
					a_done(false);
					return;
				}
				Run(a_id, a_steps, a_index + 1, a_done);
			});
			if (!queued) {
				if (a_try + 1 >= kStepTries) {
					a_done(false);
					return;
				}
				const auto epoch = g_epoch;
				Jobs::Submit(
					[]() { std::this_thread::sleep_for(kStepRetryDelay); },
					[=]() {
						if (epoch != g_epoch) {
							a_done(false);  // a load came in between; Restore resumes it
							return;
						}
						Run(a_id, a_steps, a_index, a_done, a_try + 1);
					});
			}
		}

		void AddTransform(std::vector<Step>& a_steps, const Record& a_rec)
		{
			if (a_rec.hasPos) {
				a_steps.push_back([x = a_rec.x, y = a_rec.y, z = a_rec.z](RE::TESObjectREFR* a_ref, Then a_then) {
					return Call(a_ref, "SetPosition", std::move(a_then), x, y, z);
				});
				a_steps.push_back([x = a_rec.rx, y = a_rec.ry, z = a_rec.rz](RE::TESObjectREFR* a_ref, Then a_then) {
					return Call(a_ref, "SetAngle", std::move(a_then), x, y, z);
				});
			}
			if (a_rec.scale != 1.0f) {
				a_steps.push_back([s = a_rec.scale](RE::TESObjectREFR* a_ref, Then a_then) {
					return Call(a_ref, "SetScale", std::move(a_then), s);
				});
			}
		}

		void AddEnable(std::vector<Step>& a_steps)
		{
			a_steps.push_back([](RE::TESObjectREFR* a_ref, Then a_then) {
				return Call(a_ref, "EnableNoWait", std::move(a_then), false);
			});
		}

		void AddMoveTo(std::vector<Step>& a_steps, std::uint32_t a_targetID)
		{
			a_steps.push_back([a_targetID](RE::TESObjectREFR* a_ref, Then a_then) {
				auto* target = Lookup(a_targetID);
				// MoveTo(akTarget, afXOffset, afYOffset, afZOffset, abMatchRotation, abRotateOffset)
				return target && Call(a_ref, "MoveTo", std::move(a_then), target, 0.0f, 0.0f, 0.0f, false, false);
			});
		}

		void CopySpot(Record& a_rec, const Spot& a_spot)
		{
			a_rec.hasPos = a_spot.usePosition;
			a_rec.x = a_spot.x;
			a_rec.y = a_spot.y;
			a_rec.z = a_spot.z;
			a_rec.rx = a_spot.rx;
			a_rec.ry = a_spot.ry;
			a_rec.rz = a_spot.rz;
			a_rec.scale = a_spot.scale > 0.0f ? a_spot.scale : 1.0f;
		}

		// Moves/enables a reference that exists, then marks it live.
		bool Park(Record& a_rec);

		void Finish(std::uint32_t a_id, Steps a_steps, PlacedFn a_done)
		{
			const auto epoch = g_epoch;
			Run(a_id, std::move(a_steps), 0, [a_id, epoch, a_done = std::move(a_done)](bool a_ok) {
				std::scoped_lock lock(g_lock);
				auto*            ref = Lookup(a_id);
				const auto       it = g_records.find(a_id);
				if (epoch != g_epoch || it == g_records.end()) {
					// A load happened in between; the loaded save decides.
					if (a_done) {
						a_done(nullptr);
					}
					return;
				}
				if (a_ok && ref) {
					it->second.state = State::kLive;
					REX::INFO("[DynamicForms] refs: {:08X} {} '{}' placed.", a_id, it->second.owner, it->second.baseEdid);
				} else {
					REX::WARN("[DynamicForms] refs: {:08X} {} '{}' could not be moved/enabled; it stays as it is.",
						a_id, it->second.owner, it->second.baseEdid);
				}
				if (!a_ok && ref && g_transient.contains(it->second.owner)) {
					(void)Park(it->second);
				}
				if (a_done) {
					a_done(a_ok ? ref : nullptr);
				}
			});
		}

		void DeleteThroughVM(RE::TESObjectREFR* a_ref)
		{
			const auto id = IdOf(a_ref);
			(void)Call(a_ref, "DisableNoWait", [id](std::uint32_t, bool) {
				if (auto* ref = Lookup(id)) {
					(void)Call(ref, "Delete", {});
				}
			}, false);
		}

		bool Park(Record& a_rec)
		{
			auto* ref = Lookup(a_rec.id);
			if (!ref) {
				return false;
			}
			a_rec.state = State::kParked;
			return Call(ref, "DisableNoWait", {}, false);
		}

		[[nodiscard]] json ToJson(const Record& a_rec)
		{
			return {
				{ "id", std::format("{:08X}", a_rec.id) },
				{ "owner", a_rec.owner },
				{ "base", a_rec.baseEdid },
				{ "baseID", std::format("{:08X}", a_rec.baseID) },
				{ "data", a_rec.data },
				{ "state", static_cast<int>(a_rec.state) },
				{ "persistent", a_rec.persistent },
				{ "hasPos", a_rec.hasPos },
				{ "pos", { a_rec.x, a_rec.y, a_rec.z } },
				{ "rot", { a_rec.rx, a_rec.ry, a_rec.rz } },
				{ "scale", a_rec.scale },
				{ "saves", a_rec.saves },
				{ "missing", a_rec.missing },
			};
		}

		[[nodiscard]] std::uint32_t Hex(const json& a_node, const char* a_key)
		{
			const auto s = a_node.value(a_key, std::string{});
			try {
				return s.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
			} catch (...) {
				return 0u;
			}
		}

		[[nodiscard]] bool FromJson(const json& a_node, Record& r)
		{
			if (!a_node.is_object()) {
				return false;
			}
			try {
				r.id = Hex(a_node, "id");
				r.owner = a_node.value("owner", std::string{});
				r.baseEdid = a_node.value("base", std::string{});
				r.baseID = Hex(a_node, "baseID");
				r.data = a_node.value("data", json{});
				r.state = static_cast<State>(std::clamp(a_node.value("state", 1), 0, 2));
				r.persistent = a_node.value("persistent", false);
				r.hasPos = a_node.value("hasPos", false);
				const auto pos = a_node.value("pos", std::vector<float>{});
				const auto rot = a_node.value("rot", std::vector<float>{});
				if (pos.size() == 3) {
					r.x = pos[0], r.y = pos[1], r.z = pos[2];
				}
				if (rot.size() == 3) {
					r.rx = rot[0], r.ry = rot[1], r.rz = rot[2];
				}
				r.scale = a_node.value("scale", 1.0f);
				r.saves = a_node.value("saves", 0u);
				r.missing = a_node.value("missing", 0u);
			} catch (const std::exception&) {
				return false;
			}
			return (r.id >> 24) == 0xFF && !r.owner.empty();
		}

		bool ApplyOwner(RE::TESObjectREFR* a_ref, const Record& a_rec)
		{
			const auto it = g_owners.find(a_rec.owner);
			if (it == g_owners.end() || !it->second) {
				return true;  // owner not loaded: leave the reference alone
			}
			try {
				return it->second(a_ref, a_rec.data);
			} catch (const std::exception& e) {
				REX::WARN("[DynamicForms] refs: {} apply on {:08X} threw: {}", a_rec.owner, a_rec.id, e.what());
				return true;
			}
		}

		// MadScience.ini [DynamicForms] TestPlaceRef=<EditorID>: on every
		// save, place one reference near the player, then park it, then
		// place again (which must reuse the parked one). Test only.
		void TestTick()
		{
			std::scoped_lock lock(g_lock);
			if (g_testBase.empty() || g_pending != 0) {
				return;
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !player->parentCell) {
				return;
			}
			Record* mine = nullptr;
			for (auto& [id, rec] : g_records) {
				if (rec.owner == "Test") {
					mine = &rec;
					break;
				}
			}
			if (mine && mine->state == State::kPlacing) {
				return;
			}
			if (mine && mine->state == State::kLive) {
				if (mine->saves >= 2) {
					auto* ref = Lookup(mine->id);
					REX::INFO("[DynamicForms] refs: TEST parking {:08X} ({}).", mine->id, ref ? "in memory" : "not in memory");
					if (ref) {
						(void)Remove(ref, false);
					}
				}
				return;
			}
			auto* base = Forms::ByEditorID(g_testBase);
			if (!base) {
				REX::WARN("[DynamicForms] refs: TEST base '{}' not found.", g_testBase);
				return;
			}
			const auto pos = player->GetPosition();
			Spot       spot;
			spot.at = player;
			spot.usePosition = true;
			spot.x = pos.x + (mine ? 3.0f : 2.0f);
			spot.y = pos.y;
			spot.z = pos.z;
			spot.rz = 45.0f;
			spot.persistent = g_testPersistent;
			const bool queued = Place("Test", base, spot, json{ { "note", "test" } }, [](RE::TESObjectREFR* a_ref) {
				if (a_ref) {
					const auto p = a_ref->GetPosition();
					REX::INFO("[DynamicForms] refs: TEST placed {:08X} at {:.2f} {:.2f} {:.2f}, disabled {}, cell {}.",
						IdOf(a_ref), p.x, p.y, p.z, a_ref->IsDisabled(), a_ref->parentCell ? "yes" : "none");
				} else {
					REX::WARN("[DynamicForms] refs: TEST place failed.");
				}
			});
			REX::INFO("[DynamicForms] refs: TEST place '{}' {}.", g_testBase, queued ? "queued" : "refused");
		}
	}

	void RegisterOwner(std::string_view a_owner, ApplyFn a_apply)
	{
		std::scoped_lock lock(g_lock);
		g_transient.erase(std::string{ a_owner });
		g_owners[std::string{ a_owner }] = std::move(a_apply);
	}

	void RegisterTransientOwner(std::string_view owner)
	{
		std::scoped_lock lock(g_lock);
		g_owners.erase(std::string{owner});
		g_transient.emplace(owner);
	}

	bool Place(std::string_view a_owner, RE::TESForm* a_base, const Spot& a_spot, json a_data, PlacedFn a_done)
	{
		std::scoped_lock lock(g_lock);
		if (a_owner.empty() || !a_base || !a_spot.at || !Forms::IsBoundType(a_base->GetFormType())) {
			return false;
		}
		std::string edid{ EditorIDIndex::EditorIDOf(IdOf(a_base)) };
		if (edid.empty()) {
			if (const char* raw = a_base->GetFormEditorID(); raw && raw[0]) {
				edid = raw;
			}
		}
		const auto atID = IdOf(a_spot.at);

		// A parked reference of the same base first: no new created id.
		for (auto& [id, rec] : g_records) {
			if (rec.state != State::kParked || rec.persistent != a_spot.persistent) {
				continue;
			}
			auto* ref = Lookup(id);
			if (!ref || ref->GetBaseObject().get() != a_base) {
				continue;
			}
			rec.owner = std::string{ a_owner };
			rec.data = std::move(a_data);
			rec.state = State::kPlacing;
			rec.saves = 0;  // a new life: loss detection starts over
			CopySpot(rec, a_spot);
			auto steps = std::make_shared<std::vector<Step>>();
			AddMoveTo(*steps, atID);
			AddTransform(*steps, rec);
			AddEnable(*steps);
			REX::INFO("[DynamicForms] refs: {} reuses parked {:08X} '{}'.", rec.owner, id, rec.baseEdid);
			Finish(id, std::move(steps), std::move(a_done));
			return true;
		}

		Record rec;
		rec.owner = std::string{ a_owner };
		rec.baseEdid = std::move(edid);
		rec.baseID = IdOf(a_base);
		rec.data = std::move(a_data);
		rec.persistent = a_spot.persistent;
		CopySpot(rec, a_spot);
		const auto epoch = g_epoch;
		// PlaceAtMe(akFormToPlace, aiCount, abForcePersist, abInitiallyDisabled,
		//           abDeleteWhenAble, akOffsetValues, akAliasToFill, abSnapOffsetToNavmesh)
		const bool queued = Call(
			a_spot.at, "PlaceAtMe",
			[rec = std::move(rec), epoch, a_done](std::uint32_t a_id, bool a_ran) mutable {
				std::scoped_lock lock(g_lock);
				if (g_pending > 0) {
					--g_pending;
				}
				auto* ref = Lookup(a_id);
				if (!a_ran || !ref || (a_id >> 24) != 0xFF) {
					REX::WARN("[DynamicForms] refs: {} PlaceAtMe of '{}' gave no reference (ran {}, id {:08X}).",
						rec.owner, rec.baseEdid, a_ran, a_id);
					if (a_done) {
						a_done(nullptr);
					}
					return;
				}
				if (epoch != g_epoch) {
					// Asked before a load, answered after it: not part of
					// the loaded game's records.
					REX::INFO("[DynamicForms] refs: {:08X} was requested before a load; deleting it.", a_id);
					DeleteThroughVM(ref);
					if (a_done) {
						a_done(nullptr);
					}
					return;
				}
				rec.id = a_id;
				(void)Engine::RegisterKey(a_id);
				if (const auto hi = Engine::DataLoadHighID(); hi != 0 && a_id <= hi) {
					REX::WARN("[DynamicForms] refs: {:08X} is inside the data-load id range (up to {:08X}); its id may change on load.", a_id, hi);
				}
				auto steps = std::make_shared<std::vector<Step>>();
				AddTransform(*steps, rec);
				AddEnable(*steps);
				REX::INFO("[DynamicForms] refs: {}: {:08X} from '{}'.", rec.owner, a_id, rec.baseEdid);
				g_records[a_id] = std::move(rec);
				Finish(a_id, std::move(steps), std::move(a_done));
			},
			a_base, std::int32_t{ 1 }, a_spot.persistent, true, false, VmNone{}, VmNone{}, false);
		if (queued) {
			++g_pending;
		}
		return queued;
	}

	bool Move(RE::TESObjectREFR* a_ref, const Spot& a_spot)
	{
		std::scoped_lock lock(g_lock);
		const auto       id = IdOf(a_ref);
		const auto       it = g_records.find(id);
		if (it == g_records.end() || !Lookup(id)) {
			return false;
		}
		CopySpot(it->second, a_spot);
		auto steps = std::make_shared<std::vector<Step>>();
		if (a_spot.at && a_spot.at->parentCell != a_ref->parentCell) {
			AddMoveTo(*steps, IdOf(a_spot.at));
		}
		AddTransform(*steps, it->second);
		Run(id, std::move(steps), 0, [id](bool a_ok) {
			if (!a_ok) {
				REX::WARN("[DynamicForms] refs: move of {:08X} did not finish.", id);
			}
		});
		return true;
	}

	bool Remove(RE::TESObjectREFR* a_ref, bool a_delete)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_records.find(IdOf(a_ref));
		if (it == g_records.end()) {
			return false;
		}
		if (a_delete) {
			REX::INFO("[DynamicForms] refs: deleting {:08X} ({} '{}').", it->first, it->second.owner, it->second.baseEdid);
			g_records.erase(it);
			DeleteThroughVM(a_ref);
			return true;
		}
		return Park(it->second);
	}

	void SetData(RE::TESObjectREFR* a_ref, json a_data)
	{
		std::scoped_lock lock(g_lock);
		if (const auto it = g_records.find(IdOf(a_ref)); it != g_records.end()) {
			it->second.data = std::move(a_data);
		}
	}

	json Data(const RE::TESObjectREFR* a_ref)
	{
		std::scoped_lock lock(g_lock);
		const auto       it = g_records.find(IdOf(a_ref));
		return it == g_records.end() ? json{} : it->second.data;
	}

	bool IsDynamic(const RE::TESObjectREFR* a_ref)
	{
		std::scoped_lock lock(g_lock);
		return g_records.contains(IdOf(a_ref));
	}

	std::vector<RE::TESObjectREFR*> Owned(std::string_view a_owner)
	{
		std::scoped_lock                lock(g_lock);
		std::vector<RE::TESObjectREFR*> out;
		for (const auto& [id, rec] : g_records) {
			if (rec.owner == a_owner && rec.state == State::kLive) {
				if (auto* ref = Lookup(id)) {
					out.push_back(ref);
				}
			}
		}
		return out;
	}

	void Configure(const Ini& a_ini)
	{
		std::scoped_lock lock(g_lock);
		g_testBase = a_ini.GetString("DynamicForms", "TestPlaceRef", "");
		g_testPersistent = a_ini.GetBool("DynamicForms", "TestPlaceRefPersistent", false);
		if (!g_testBase.empty()) {
			REX::INFO("[DynamicForms] refs: TEST mode, places '{}' on saves (persistent {}).", g_testBase, g_testPersistent);
			RegisterOwner("Test", [](RE::TESObjectREFR* a_ref, const json& a_data) {
				if (a_ref) {
					const auto p = a_ref->GetPosition();
					REX::INFO("[DynamicForms] refs: TEST apply {:08X} at {:.2f} {:.2f} {:.2f}, disabled {}, data {}.",
						IdOf(a_ref), p.x, p.y, p.z, a_ref->IsDisabled(), a_data.dump());
				} else {
					REX::INFO("[DynamicForms] refs: TEST apply: reference lost, data {}.", a_data.dump());
				}
				return true;
			});
		}
	}

	json StateJson()
	{
		std::scoped_lock lock(g_lock);
		json             rows = json::array();
		for (const auto& [id, rec] : g_records) {
			rows.push_back(ToJson(rec));
		}
		return rows;
	}

	void RestoreFrom(const json& a_doc, bool a_early)
	{
		std::scoped_lock    lock(g_lock);
		std::vector<Record> wanted;
		for (const auto& row : a_doc.value("refs", json::array())) {
			if (Record rec; FromJson(row, rec)) {
				wanted.push_back(std::move(rec));
			}
		}
		if (a_early) {
			// Before the save is read: only make the saved ids known, so the
			// loader keeps them. Nothing here allocates through the engine
			// beyond the key table.
			for (const auto& rec : wanted) {
				(void)Engine::RegisterKey(rec.id);
			}
			if (!wanted.empty()) {
				REX::INFO("[DynamicForms] refs: {} saved id(s) registered before load.", wanted.size());
			}
			return;
		}

		++g_epoch;
		g_pending = 0;
		g_records.clear();
		std::size_t live = 0, parked = 0, away = 0, dropped = 0, resumed = 0;
		for (auto& rec : wanted) {
			(void)Engine::RegisterKey(rec.id);
			auto* ref = Lookup(rec.id);
			if (!ref) {
				if (RE::TESForm::LookupByID(rec.id)) {
					REX::WARN("[DynamicForms] refs: {:08X} is no longer a usable reference; dropping {} record.", rec.id, rec.owner);
					++dropped;
					continue;
				}
				// Not in memory: its cell is not loaded (or it is gone;
				// the next saves tell, see OnSaveScanned).
				++away;
				g_records.emplace(rec.id, std::move(rec));
				continue;
			}
			if (auto* base = ResolveBase(rec); base && ref->GetBaseObject().get() != base) {
				REX::WARN("[DynamicForms] refs: {:08X} is now a reference of another object; dropping {} record.", rec.id, rec.owner);
				++dropped;
				continue;
			}
			const auto id = rec.id;
			const auto state = rec.state;
			auto&      kept = g_records.emplace(id, std::move(rec)).first->second;
			if (g_transient.contains(kept.owner)) {
				(void)Park(kept);
				++parked;
			} else if (state == State::kPlacing) {
				// Saved between PlaceAtMe and the move/enable: finish it.
				auto steps = std::make_shared<std::vector<Step>>();
				AddTransform(*steps, kept);
				AddEnable(*steps);
				Finish(id, std::move(steps), {});
				++resumed;
			} else if (state == State::kParked) {
				++parked;
			} else {
				++live;
				if (!ApplyOwner(ref, kept)) {
					(void)Park(kept);
				}
			}
		}
		if (!wanted.empty()) {
			REX::INFO("[DynamicForms] refs: restored {} record(s): live {}, parked {}, resumed {}, cell not loaded {}, dropped {}.",
				g_records.size(), live, parked, resumed, away, dropped);
		}
	}

	void Reset()
	{
		std::scoped_lock lock(g_lock);
		++g_epoch;
		g_pending = 0;
		g_records.clear();
	}

	void OnSaveBegin()
	{
		{
			std::scoped_lock lock(g_lock);
			for (auto& [id, rec] : g_records) {
				if (rec.state != State::kPlacing && rec.saves < 1000000) {
					++rec.saves;
				}
			}
			if (g_testBase.empty()) {
				return;
			}
		}
		if (MainThread::Available()) {
			MainThread::Post([]() { TestTick(); });
		}
	}

	void ProtectTracked(std::unordered_set<std::uint32_t>& ids)
	{
		std::scoped_lock lock(g_lock);
		for (const auto& [id, rec] : g_records) {
			ids.insert(id);
			if (rec.baseID) ids.insert(rec.baseID);
		}
	}

	void OnSaveScanned(const std::vector<std::uint32_t>& a_listed)
	{
		std::scoped_lock lock(g_lock);
		if (g_records.empty()) {
			return;
		}
		const std::unordered_set<std::uint32_t> listed(a_listed.begin(), a_listed.end());
		std::size_t                             kept = 0, lost = 0;
		for (auto it = g_records.begin(); it != g_records.end();) {
			auto& rec = it->second;
			if (listed.contains(rec.id)) {
				rec.missing = 0;
				++kept;
				++it;
				continue;
			}
			// Two saves must have begun while it existed: the scan of one
			// save can arrive after a later reference was made.
			if (rec.saves < 2) {
				++it;
				continue;
			}
			++rec.missing;
			if (rec.missing < 2 || Lookup(rec.id)) {
				if (rec.missing == 1) {
					REX::WARN("[DynamicForms] refs: {:08X} ({} '{}') is not in the save just written.", rec.id, rec.owner, rec.baseEdid);
				}
				++it;
				continue;
			}
			REX::WARN("[DynamicForms] refs: {:08X} ({} '{}') is gone from the last two saves; record dropped.",
				rec.id, rec.owner, rec.baseEdid);
			(void)ApplyOwner(nullptr, rec);
			it = g_records.erase(it);
			++lost;
		}
		REX::INFO("[DynamicForms] refs: save keeps {} of {} tracked reference(s){}.", kept, g_records.size() + lost,
			lost ? std::format(", {} lost", lost) : std::string{});
	}

	void Dump()
	{
		std::scoped_lock lock(g_lock);
		REX::INFO("[DynamicForms] refs: {} record(s), {} owner(s), {} pending.", g_records.size(), g_owners.size(), g_pending);
		for (const auto& [id, rec] : g_records) {
			REX::INFO("[DynamicForms] refs:   {:08X} {} base='{}' state={} persistent={} saves={} {}", id, rec.owner, rec.baseEdid,
				static_cast<int>(rec.state), rec.persistent, rec.saves, Lookup(id) ? "in memory" : "not in memory");
		}
	}
}
