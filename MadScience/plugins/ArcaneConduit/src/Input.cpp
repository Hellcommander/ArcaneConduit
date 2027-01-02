#include "Input.h"
#include "AdaptiveWhip.h"
#include "Util/Ini.h"
#include "RE/A/ActorValues.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/N/NiNode.h"
#include "../../CombatShields/MoveInput.h"

#include "RE/B/BSInputEventReceiver.h"
#include "RE/B/BSInputEventUser.h"
#include "RE/P/PlayerCamera.h"
#include "RE/U/UI.h"

#include "REL/Utility.h"
#include "REX/LOG.h"
#include "SFSE/InputMap.h"

#include <array>
#include <string_view>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace ARC::Input
{
	namespace
	{
		// PerformInputProcessing is slot 1 of BSInputEventReceiver: the class
		// declares a virtual destructor and then that one function, so the
		// secondary vtable is [0] destructor, [1] this. Taken from the class
		// definition rather than an address, which is what makes it safe to
		// patch without an Address Library entry for the function itself.
		constexpr std::size_t kProcessSlot = 1;

		using ProcessFn = void (*)(RE::BSInputEventReceiver*, const RE::InputEvent*);

		struct Hooked
		{
			void**    vtable{ nullptr };
			ProcessFn original{ nullptr };
		};

		// Fixed rather than a vector because the hook reads this while the game
		// runs, and a reallocation underneath it would be a crash. Two entries
		// are used; the slack costs nothing.
		std::array<Hooked, 4>    g_hooked{};
		std::atomic<std::size_t> g_hookCount{ 0 };
		std::atomic<bool>        g_live{ false };
		std::atomic<std::uint32_t> g_mouseMotion{};

		bool g_reload = false;
		bool g_frameReload = false;
		bool g_blockAttack = false;
		struct KeyState
		{
			std::uint32_t presses{}, unclaimed{};
			bool  held{ false };
			float heldSecs{ 0.0f };
			// A completed short press waiting to be consumed, and how long it
			// lasted, so the caller decides what counts as a tap.
			bool  tap{ false };
			float tapSecs{ 0.0f };
		};

		// Guarded because queries come from the Papyrus VM thread as well as
		// from the game thread the hook runs on.
		std::mutex                                    g_mutex;
		CombatShields::MoveInput g_moves;
		bool riseDown{}, riseInjected{};
		std::array<std::uint32_t,6> whipKeys{};
		std::uint32_t whipAttack{},whipModifier{},whipGuard{};
		bool selectingWhip{},whipReady{},confirmWhip{},whipDown{};
		AdaptiveWhip::WhipCombo combo{};
		AdaptiveWhip::Move queuedMove{};
		unsigned whipSelection{};
		std::array<bool,6> ownedWhipKeys{};
		void cancelWhipSelection() {
			whipReady=selectingWhip=confirmWhip=whipDown=false;
			whipSelection=0;
			combo={};
			queuedMove=AdaptiveWhip::idle;
		}
		std::unordered_map<std::uint32_t, KeyState>   g_state;
		std::unordered_map<std::uint32_t, std::uint32_t> g_chords;  // key -> modifier
		std::unordered_set<std::uint32_t>                g_steal;
		std::unordered_set<std::uint32_t> g_formKeys;
		std::unordered_set<std::uint32_t> g_aetherguard;

		// Defer / ReleaseAsPress. A code in g_passing has been handed back to
		// the game for the rest of its press: `fresh` is the event rewritten
		// as the new press, `release` the key-up event once it has come by.
		// Both receivers read the same queue, so an event is recognised by
		// its address when the second one sees it again; the entry is dropped
		// on the first queue that no longer holds the key-up.
		struct Passing
		{
			const RE::InputEvent* fresh{ nullptr };
			const RE::InputEvent* release{ nullptr };
		};
		std::unordered_set<std::uint32_t>             g_defer;
		std::unordered_map<std::uint32_t, Passing>    g_passing;
		std::unordered_map<std::uint32_t, std::string> g_userEvent;

		// Collapses the per-device code space into SFSE::InputMap's single one.
		// Mouse wheel arrives as mouse buttons 8 and 9, which land on
		// kMacro_MouseWheelOffset without needing a case of its own.
		[[nodiscard]] std::uint32_t Normalize(const RE::ButtonEvent* a_event)
		{
			const auto id = static_cast<std::uint32_t>(a_event->idCode);
			switch (a_event->deviceType) {
			case RE::InputEvent::DeviceType::kKeyboard:
				return id;
			case RE::InputEvent::DeviceType::kMouse:
				return SFSE::InputMap::kMacro_MouseButtonOffset + id;
			case RE::InputEvent::DeviceType::kGamepad:
				return SFSE::InputMap::GamepadMaskToKeycode(id);
			default:
				return kInvalid;
			}
		}

		// Records state for every watched code, then masks chorded keys.
		//
		// Two passes because the modifier and the key it guards can arrive in
		// the same queue, and the mask has to be decided against the modifier's
		// state after that queue has been read, not before.
		void Consume(const RE::InputEvent* a_head)
		{
			std::scoped_lock lock(g_mutex);
			const auto held = [](std::uint32_t key) {
				const auto it = g_state.find(key);
				return it != g_state.end() && it->second.held && !g_formKeys.contains(key);
			};
			const auto modifier = g_moves.modifier;
			bool modified = g_moves.active && (held(modifier) || (modifier == 0x38 && held(0xB8)));
			// Both receivers can see the same batch. Account for the modifier
			// arriving after the mouse event in the device list.
			if (g_moves.active && modifier && !modified) {
				for (auto* e = a_head; e; e = e->next) {
					if (e->eventType != RE::InputEvent::EventType::kButton) continue;
					const auto* b = static_cast<const RE::ButtonEvent*>(e);
					const auto key = Normalize(b);
					if ((key == modifier || (modifier == 0x38 && key == 0xB8)) &&
					    b->value > 0 && !g_formKeys.contains(key)) {
						modified = true;
						break;
					}
				}
			}

			// A key handed back whose key-up went by in an earlier queue is
			// held back again from here on.
			for (auto it = g_passing.begin(); it != g_passing.end();) {
				bool here = false;
				for (auto* event = a_head; it->second.release && event; event = event->next) {
					here = here || event == it->second.release;
				}
				it = (it->second.release && !here) ? g_passing.erase(it) : std::next(it);
			}

			for (auto* event = a_head; event; event = event->next) {
				if (event->eventType == RE::InputEvent::EventType::kMouseMove &&
				    event->deviceType == RE::InputEvent::DeviceType::kMouse) {
					g_mouseMotion.fetch_add(1, std::memory_order_relaxed);
					continue;
				}
				if (event->eventType != RE::InputEvent::EventType::kButton) {
					continue;
				}
				const auto* button = static_cast<const RE::ButtonEvent*>(event);
				const auto  code = Normalize(button);
				if (code == kInvalid) {
					continue;
				}

				g_live.store(true, std::memory_order_relaxed);
				if (!button->disabled && button->value > 0.f && button->heldDownSecs == 0.f) {
					const std::string_view action = button->strUserEvent;
					if (action == "Reload" || action == "ReloadWeapon" ||
						(action.empty() && (code == 0x13 || code == SFSE::InputMap::kGamepadButtonOffset_X)))
						g_reload = true;
				}

				const auto it = g_state.find(code);
				if (it == g_state.end()) {
					continue;
				}
				auto& state = it->second;
				bool whipOwned=false;
				if(code==whipGuard && button->value>0 && whipReady) cancelWhipSelection();
				if(code==whipAttack && !state.held && button->value>0 && whipReady &&
				    g_aetherguard.contains(code) && whipModifier && !g_formKeys.contains(whipModifier)) {
					bool alt=held(whipModifier);
					if(!alt && whipModifier==0x38) {
						DWORD pid{};
						GetWindowThreadProcessId(GetForegroundWindow(), &pid);
						alt=pid==GetCurrentProcessId() && (GetAsyncKeyState(VK_LMENU)&0x8000);
					}
					if(selectingWhip) confirmWhip=true;
					else if(alt && !queuedMove) selectingWhip=true;
					whipDown=selectingWhip || queuedMove;
				}
				if(code==whipAttack && whipDown) {
					whipOwned=true;
					if(button->value<=0) whipDown=false;
				}
				for(unsigned i=0;i<whipKeys.size();++i) {
					if(!whipKeys[i] || whipKeys[i]!=code) continue;
					if(selectingWhip && !state.held && button->value>0 && !g_formKeys.contains(code)) {
						whipSelection=i+1;
						ownedWhipKeys[i]=true;
					}
					if(ownedWhipKeys[i]) {
						whipOwned=true;
						const_cast<RE::ButtonEvent*>(button)->disabled=true;
						if(button->value<=0) ownedWhipKeys[i]=false;
					}
					break;
				}
				if (g_moves.active && (code == modifier || (modifier == 0x38 && code == 0xB8))) {
					// A release before a new press in this batch ends the chord.
					const bool otherAlt = modifier == 0x38 && held(code == 0x38 ? 0xB8 : 0x38);
					modified = otherAlt || (button->value > 0 && !g_formKeys.contains(code));
				}
				bool ownedMove=whipOwned;
				if (const auto key = g_moves.bit(code)) {
					const bool down = button->value > 0;
					const bool injected=riseInjected && key==CombatShields::MoveInput::rise;
					const bool fresh = down && !state.held && button->heldDownSecs == 0.f && !injected;
					bool chord = modified;
					// Some control maps omit Alt. Only consult the physical modifier
					// for a mapped press delivered to the foreground game.
					if (fresh && g_moves.active && !modified && modifier == 0x38 &&
					    !g_formKeys.contains(0x38) && !g_formKeys.contains(0xB8)) {
						DWORD pid{};
						GetWindowThreadProcessId(GetForegroundWindow(), &pid);
						chord = pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_MENU) & 0x8000);
					}
					ownedMove=g_moves.event(key, down, fresh && !g_formKeys.contains(code) && !whipOwned, chord) || whipOwned;
					if(injected) {
						ownedMove=true;
						if(!down) riseInjected=false;
					}
					if(fresh && g_moves.weapon && key==CombatShields::MoveInput::rise)
						REX::INFO("[ChainRise] code={} chord={} owned={}",code,chord,ownedMove);
					if (ownedMove)
						const_cast<RE::ButtonEvent*>(button)->disabled = true;
				}

				if (button->value > 0.0f) {
					const std::string_view userEvent = button->strUserEvent;
					if (!userEvent.empty() && userEvent != "DISABLED") {
						g_userEvent[code] = std::string(userEvent);
					}
					// heldDownSecs is the engine's own accumulator, so holding
					// is measured against the same clock the game uses rather
					// than a timer of ours that a loading screen would skew.
					if (!state.held) {
						++state.presses;
						if (!ownedMove) ++state.unclaimed;
					}
					state.held = true;
					state.heldSecs = button->heldDownSecs;
					continue;
				}

				// Release. heldDownSecs carries the total press duration here,
				// which is what makes a tap distinguishable from a hold without
				// tracking any time locally.
				if (state.held || button->heldDownSecs > 0.0f) {
					state.tapSecs = button->heldDownSecs > 0.0f ? button->heldDownSecs : state.heldSecs;
					state.tap = true;
				}
				state.held = false;
				state.heldSecs = 0.0f;
			}

			if (g_blockAttack && !g_state[kMouseLeft].held && !g_state[kGamepadRT].held)
				g_blockAttack = false;
			if (g_chords.empty() && g_steal.empty() && g_aetherguard.empty() && g_defer.empty() && g_passing.empty()) {
				return;
			}

			for (auto* event = a_head; event; event = event->next) {
				if (event->eventType != RE::InputEvent::EventType::kButton) {
					continue;
				}
				auto*      button = static_cast<const RE::ButtonEvent*>(event);
				const auto code = Normalize(button);

				if (const auto pass = g_passing.find(code); pass != g_passing.end()) {
					// Handed back: never masked. The first event of it the game
					// sees is made to read as the key going down just now.
					if (button->value > 0.0f) {
						if (!pass->second.fresh) {
							const_cast<RE::ButtonEvent*>(button)->heldDownSecs = 0.0f;
							pass->second.fresh = event;
						}
					} else {
						pass->second.release = event;
					}
					continue;
				}

				if (g_formKeys.contains(code) || g_steal.contains(code) || g_aetherguard.contains(code) || g_defer.contains(code)) {
					const_cast<RE::ButtonEvent*>(button)->disabled = true;
					continue;
				}

				const auto chord = g_chords.find(code);
				if (chord == g_chords.end()) {
					continue;
				}
				const auto chordModifier = g_state.find(chord->second);
				if (chordModifier == g_state.end() || !chordModifier->second.held) {
					continue;  // unmodified: leave it to the game
				}

				// IDEvent::disabled is how the engine itself marks an event the
				// control map should ignore, so this borrows that rather than
				// mangling the queue. QUserEvent() then reports "DISABLED" and
				// whatever Z is bound to never sees it.
				const_cast<RE::ButtonEvent*>(button)->disabled = true;
			}
		}

		// The replacement vtable entry. Reads the queue, then hands it to the
		// implementation it displaced so the engine behaves exactly as before.
		void Process(RE::BSInputEventReceiver* a_this, const RE::InputEvent* a_head)
		{
			ProcessFn original = nullptr;

			// this points at the BSInputEventReceiver subobject, so the vtable
			// at offset 0 is the same one that was patched -- which is what
			// tells the two hooked receivers apart.
			if (a_this) {
				auto** vtable = *reinterpret_cast<void***>(a_this);
				const auto count = g_hookCount.load(std::memory_order_acquire);
				for (std::size_t i = 0; i < count; ++i) {
					if (g_hooked[i].vtable == vtable) {
						original = g_hooked[i].original;
						break;
					}
				}
			}

			if (a_head) {
				Consume(a_head);
			}

			if (original) {
				original(a_this, a_head);
			}
		}

		bool Patch(RE::BSInputEventReceiver* a_receiver, const char* a_label)
		{
			if (!a_receiver) {
				REX::WARN("[Input] {} receiver does not exist yet; not hooked.", a_label);
				return false;
			}

			auto** vtable = *reinterpret_cast<void***>(a_receiver);
			if (!vtable) {
				return false;
			}

			auto count = g_hookCount.load(std::memory_order_acquire);
			for (std::size_t i = 0; i < count; ++i) {
				if (g_hooked[i].vtable == vtable) {
					return true;  // already ours
				}
			}
			if (count >= g_hooked.size()) {
				return false;
			}

			auto* original = reinterpret_cast<ProcessFn>(vtable[kProcessSlot]);
			if (!original || original == &Process) {
				return original == &Process;
			}

			// Published before the slot is redirected, so the very first call
			// through the new pointer can already find what it displaced. The
			// game is running while this happens.
			g_hooked[count] = Hooked{ vtable, original };
			g_hookCount.store(count + 1, std::memory_order_release);

			const auto slot = reinterpret_cast<std::uintptr_t>(&vtable[kProcessSlot]);
			if (!REL::WriteSafeData(slot, reinterpret_cast<std::uintptr_t>(&Process))) {
				g_hookCount.store(count, std::memory_order_release);
				REX::WARN("[Input] could not write {} vtable slot at {:#x}.", a_label, slot);
				return false;
			}

			REX::INFO(
				"[Input] hooked {} input processing (vtable {:#x}, displaced {:#x}).",
				a_label,
				reinterpret_cast<std::uintptr_t>(vtable),
				reinterpret_cast<std::uintptr_t>(original));
			return true;
		}
	}

	bool Install()
	{
		const auto ini=SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		whipAttack=static_cast<unsigned>(ini.GetUInt("Aetherguard","iAttack",256));
		whipGuard=static_cast<unsigned>(ini.GetUInt("Aetherguard","iGuard",257));
		whipModifier=static_cast<unsigned>(ini.GetUInt("Aetherguard","iWhipGestureModifier",56));
		for(unsigned i=0;i<whipKeys.size();++i) {
			const auto code=ini.GetUInt("Aetherguard","iWhipMove"+std::to_string(i+1),i+2);
			if(code>=2 && code<=11 && code!=whipAttack && code!=whipModifier && code!=whipGuard &&
			    std::ranges::find(whipKeys,code)==whipKeys.end()) {
				whipKeys[i]=static_cast<unsigned>(code);
				Watch(whipKeys[i]);
			}
		}
		AdaptiveWhip::Look::selector=[](const AdaptiveWhip::Look& look,AdaptiveWhip::Gesture& g) {
			namespace aw=AdaptiveWhip;
			const auto& w=aw::state;
			static aw::Move previous{};
			if(previous!=w.move && w.rig==&aw::profiles[0]) {
				previous=w.move;
				auto* av=RE::ActorValue::GetSingleton();
				auto* player=RE::PlayerCharacter::GetSingleton();
				if(av && player && av->oxygen && av->carbonDioxide)
					REX::INFO("[WhipMeters] sequence={} move={} O2={:.2f} CO2={:.2f}",w.sequence,
					    aw::ids[w.move],player->GetActorValue(*av->oxygen),player->GetActorValue(*av->carbonDioxide));
			}
			std::scoped_lock lock(g_mutex);
			whipReady=w.bound && w.weapon && w.rig==&aw::profiles[0] && !w.guard && !w.stowed;
			if(!whipReady || (!selectingWhip && !queuedMove)) return false;
			g={};
			if(selectingWhip) {
				auto input=look;
				input.modified=true;
				const bool opening=!combo.active;
				// Third-person actor facing can remain fixed during mouse look.
				if(auto* cam=RE::PlayerCamera::GetSingleton();cam && cam->cameraRoot && cam->IsInThirdPerson()) {
					const auto dir=cam->cameraRoot->world.rotate*RE::NiPoint3{0,1,0};
					input.yaw=std::atan2(dir.x,dir.y);
					input.pitch=-std::asin(std::clamp(dir.z,-1.f,1.f));
				}
				// Some number bindings are handled before the camera input queue.
				// Only sample rising edges during active, focused selection.
				static unsigned lastNumbers{};
				unsigned numbers{};
				DWORD pid{};
				GetWindowThreadProcessId(GetForegroundWindow(), &pid);
				if(pid==GetCurrentProcessId()) for(unsigned i=0;i<whipKeys.size();++i) {
					const auto code=whipKeys[i];
					if(!code || g_formKeys.contains(code)) continue;
					if(GetAsyncKeyState(code==11?'0':'1'+code-2)&0x8000) {
						numbers|=1u<<i;
						if(!opening && !(lastNumbers&(1u<<i))) whipSelection=i+1;
					}
				}
				lastNumbers=numbers;
				if(opening) {
					combo.previous=w.move;
					REX::INFO("[WhipCombo] open sequence={} previous={}",w.sequence,aw::ids[w.move]);
				}
				auto pick=static_cast<aw::Move>(whipSelection);
				whipSelection=0;
				const auto before=combo.selected;
				auto result=combo.update(input,opening || confirmWhip,pick);
				if(opening && confirmWhip) result=combo.update(input,true);
				if(result) {
					queuedMove=result;
					confirmWhip=selectingWhip=false;
					REX::INFO("[WhipCombo] confirm {} sequence={} during={}",aw::ids[result],w.sequence,aw::ids[w.move]);
				} else if(before!=combo.selected) REX::INFO("[WhipCombo] selected {}",aw::ids[combo.selected]);
			}
			if(queuedMove && !w.move) {
				g.tracking=true;
				g.confirmed=queuedMove;
				queuedMove=aw::idle;
			}
			return true;
		};
		// Both, not whichever looks likeliest: the headers do not say which
		// receiver the engine pumps outside a menu, and hooking both removes
		// the need to be right about it.
		const bool ui = Patch(
			static_cast<RE::BSInputEventReceiver*>(RE::UI::GetSingleton()),
			"UI");
		const bool camera = Patch(
			static_cast<RE::BSInputEventReceiver*>(RE::PlayerCamera::GetSingleton()),
			"PlayerCamera");

		if (!ui && !camera) {
			REX::WARN(
				"[Input] no input receiver could be hooked. Key bindings will do "
				"nothing; drive dual casting from Papyrus instead.");
			return false;
		}
		return true;
	}

	bool Installed()
	{
		return g_hookCount.load(std::memory_order_acquire) > 0;
	}

	bool GestureHeld(std::uint32_t code)
	{
		if (!code) return false;
		if (code!=0x38 && code!=0xB8) return Held(code);
		// Some control maps omit Alt events. Respect focus and form bindings.
		DWORD pid{};
		GetWindowThreadProcessId(GetForegroundWindow(), &pid);
		if (pid!=GetCurrentProcessId()) return false;
		std::scoped_lock lock(g_mutex);
		return !g_formKeys.contains(code) && (GetAsyncKeyState(code==0x38 ? VK_LMENU : VK_RMENU)&0x8000)!=0;
	}

	std::uint32_t MouseMotionSerial()
	{
		return g_mouseMotion.load(std::memory_order_relaxed);
	}

	bool Live()
	{
		return g_live.load(std::memory_order_relaxed);
	}

	void Watch(std::uint32_t a_code)
	{
		if (a_code == kInvalid) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		g_state.try_emplace(a_code);
	}

	void Chord(std::uint32_t a_modifier, std::uint32_t a_code)
	{
		if (a_modifier == kInvalid || a_code == kInvalid) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		g_state.try_emplace(a_modifier);
		g_state.try_emplace(a_code);
		g_chords[a_code] = a_modifier;
	}

	void ClearChords()
	{
		std::scoped_lock lock(g_mutex);
		g_chords.clear();
	}

	void Steal(std::uint32_t a_code, bool a_on)
	{
		if (a_code == kInvalid) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		if (a_on) {
			g_state.try_emplace(a_code);
			g_steal.insert(a_code);
			return;
		}
		g_steal.erase(a_code);
	}

	void CaptureAetherguard(std::uint32_t code, bool active)
	{
		std::scoped_lock lock(g_mutex);
		if (active) g_aetherguard.insert(code);
		else {
			g_aetherguard.erase(code);
			if(code==whipAttack) cancelWhipSelection();
		}
	}

	void ClearSteals()
	{
		std::scoped_lock lock(g_mutex);
		g_steal.clear();
	}

	void Defer(std::uint32_t a_code, bool a_on)
	{
		if (a_code == kInvalid) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		if (a_on) {
			g_state.try_emplace(a_code);
			g_defer.insert(a_code);
			return;
		}
		g_defer.erase(a_code);
	}

	void ReleaseAsPress(std::uint32_t a_code)
	{
		std::scoped_lock lock(g_mutex);
		const auto it = g_state.find(a_code);
		if (it != g_state.end() && it->second.held) {
			g_passing.try_emplace(a_code);
		}
	}

	std::string UserEvent(std::uint32_t a_code)
	{
		std::scoped_lock lock(g_mutex);
		const auto it = g_userEvent.find(a_code);
		return it != g_userEvent.end() ? it->second : std::string{};
	}

	// Snapshot once before any staged spell can interpret button-up as release.
	void BeginCastFrame()
	{
		std::scoped_lock lock(g_mutex);
		g_frameReload = g_reload;
		g_reload = false;
	}

	bool ReloadThisFrame() { return g_frameReload; }
	bool ConsumeReload() { return g_frameReload; }

	void CancelAttack()
	{
		std::scoped_lock lock(g_mutex);
		g_blockAttack = g_state[kMouseLeft].held || g_state[kGamepadRT].held;
	}

	bool AttackBlocked()
	{
		std::scoped_lock lock(g_mutex);
		return g_blockAttack;
	}

	void FormKey(std::uint32_t code, bool active)
	{
		std::scoped_lock lock(g_mutex);
		if (active) g_formKeys.insert(code);
		else g_formKeys.erase(code);
		g_state[code].tap = false;
	}

	// A chain/shield chord must not also cycle styles or queue a limb strike.
	std::uint32_t UnclaimedPressSerial(std::uint32_t code)
	{
		std::scoped_lock lock(g_mutex);
		const auto it=g_state.find(code);
		return it==g_state.end()?0:it->second.unclaimed;
	}

	std::uint32_t PressSerial(std::uint32_t code)
	{
		std::scoped_lock lock(g_mutex);
		const auto it = g_state.find(code);
		return it == g_state.end() ? 0 : it->second.presses;
	}

	bool FormHeld(std::uint32_t code)
	{
		std::scoped_lock lock(g_mutex);
		return g_formKeys.contains(code) && g_state[code].held;
	}

	bool Held(std::uint32_t a_code)
	{
		std::scoped_lock lock(g_mutex);
		if (g_formKeys.contains(a_code)) return false;
		const auto it = g_state.find(a_code);
		if (g_blockAttack && (a_code == kMouseLeft || a_code == kGamepadRT)) return false;
		return it != g_state.end() && it->second.held;
	}

	float HeldSeconds(std::uint32_t a_code)
	{
		std::scoped_lock lock(g_mutex);
		if (g_formKeys.contains(a_code)) return 0.f;
		const auto it = g_state.find(a_code);
		if (g_blockAttack && (a_code == kMouseLeft || a_code == kGamepadRT)) return 0.f;
		return (it != g_state.end() && it->second.held) ? it->second.heldSecs : 0.0f;
	}

	bool ConsumeTap(std::uint32_t a_code, float a_maxSeconds)
	{
		std::scoped_lock lock(g_mutex);
		if (g_formKeys.contains(a_code)) return false;
		const auto it = g_state.find(a_code);
		if (it == g_state.end() || !it->second.tap) {
			return false;
		}
		// Cleared either way: a press too long to be a tap is spent, not left
		// queued to be mistaken for one later.
		it->second.tap = false;
		return it->second.tapSecs <= a_maxSeconds;
	}

	std::string Name(std::uint32_t a_code)
	{
		if (a_code == kInvalid) {
			return "unbound";
		}
		auto name = SFSE::InputMap::GetKeyName(a_code);
		return name.empty() ? std::to_string(a_code) : name;
	}

	void ConfigureShieldMoves(std::uint32_t modifier, std::uint32_t charge, std::uint32_t sweep, std::uint32_t rise)
	{
		std::scoped_lock lock(g_mutex);
		g_moves = { {charge, sweep, rise}, modifier };
	}

	unsigned PollShieldMoves(bool active, unsigned& observed, unsigned weapon)
	{
		std::scoped_lock lock(g_mutex);
		// Some control maps route V to the camera before the button queue.
		// Sample only the default chord on an already drawn chain weapon.
		// Share ownership with the queue so a late event cannot cycle style.
		constexpr auto rise=CombatShields::MoveInput::rise;
		if(active && weapon && g_moves.modifier==0x38 && g_moves.keys[2]==0x2F) {
			DWORD pid{};
			GetWindowThreadProcessId(GetForegroundWindow(), &pid);
			const bool down=(GetAsyncKeyState('V')&0x8000)!=0;
			if(!down || weapon!=g_moves.weapon) {
				if(riseInjected) g_moves.owned&=~rise;
				riseInjected=false;
			}
			if(weapon==g_moves.weapon && down && !riseDown && pid==GetCurrentProcessId() &&
			    !((g_moves.observed|g_moves.owned)&rise) && !g_formKeys.contains(0x2F) &&
			    !g_formKeys.contains(0x38) && !g_formKeys.contains(0xB8) &&
			    (GetAsyncKeyState(VK_MENU)&0x8000)) {
				riseInjected=g_moves.event(rise,true,true,true);
				REX::INFO("[ChainRise] foreground Alt+V owned={}",riseInjected);
			}
			riseDown=down;
		} else {
			if(riseInjected) g_moves.owned&=~rise;
			riseDown=riseInjected=false;
		}
		const auto move=g_moves.tick(active, observed, weapon);
		if(whipReady && (!active || !weapon)) cancelWhipSelection();
		if(selectingWhip && move) {
			whipSelection=move==4?AdaptiveWhip::hook:move==2?AdaptiveWhip::wave:AdaptiveWhip::crack;
			return 0;
		}
		return move;
	}

	void Reset()
	{
		std::scoped_lock lock(g_mutex);
		g_moves = { g_moves.keys, g_moves.modifier };
		riseDown=riseInjected=false;
		cancelWhipSelection();
		ownedWhipKeys={};
		g_reload = g_frameReload = g_blockAttack = false;
		g_formKeys.clear();
		for (auto& [code, state] : g_state) {
			auto serial = state.presses;
			state = KeyState{};
			state.presses = serial;
		}
	}
}
