#pragma once

#include <cstdint>
#include <string>

namespace ARC::Input
{
	// Raw key and mouse-button state for the Conduit's own bindings.
	//
	// Getting this at all takes some explaining, because Starfield does not
	// hand it out. Papyrus has no RegisterForKey, no OnKeyDown and no
	// IsKeyPressed -- Bethesda's own ScanTempleScript carries the comment
	// "we'll need a way to check if you have the scanner up or not", which is
	// about as clear a statement as you could ask for. On the C++ side
	// CommonLibSF does define InputEvent and ButtonEvent properly, but every
	// road to them is closed: BSInputDeviceManager and ControlMap have no class
	// headers at all, and the PlayerControls event sources (jump, iron sights,
	// sprint) are REL::ID{0} placeholders in this build, so subscribing would
	// call through a null offset.
	//
	// What is reachable is BSInputEventReceiver::PerformInputProcessing. It is
	// a virtual, it takes the head of the frame's event queue, and two objects
	// that implement it -- UI and PlayerCamera -- have mapped singleton
	// addresses. Install() patches that one vtable slot on both and reads the
	// queue as it goes past, then hands it on untouched. Nothing is subscribed,
	// no address is guessed, and the events themselves are parsed against
	// layouts CommonLibSF already asserts the size of.
	//
	// Both are hooked rather than picking one, because which of them the engine
	// pumps during normal gameplay is not something the headers answer. Feeding
	// both into the same table makes that question moot: state here is absolute
	// (held / not held, and for how long), never incremental, so seeing the
	// same event twice changes nothing. Live() reports whether anything is
	// actually arriving, which is the difference between "no key is down" and
	// "the hook is installed but dead" -- indistinguishable to every other
	// query here, and worth knowing.

	// Codes use SFSE::InputMap's unified space, so one number covers every
	// device:
	//
	//   0-255    keyboard, DirectInput scancodes (Z is 0x2C)
	//   256-263  mouse buttons (256 left, 257 right, 258 middle)
	//   264-265  wheel up, wheel down
	//   266-281  gamepad buttons
	//
	// Config stores bindings in this space, which is why a binding can be
	// moved from a key to a mouse button without any special case.
	inline constexpr std::uint32_t kInvalid = static_cast<std::uint32_t>(-1);
	inline constexpr std::uint32_t kMouseLeft = 256;
	inline constexpr std::uint32_t kMouseMiddle = 258;
	inline constexpr std::uint32_t kMouseWheelUp = 264;
	inline constexpr std::uint32_t kMouseWheelDown = 265;
	inline constexpr std::uint32_t kGamepadRT = 281;
	inline constexpr std::uint32_t kKeyZ = 0x2C;

	// Patches the vtable slot on every receiver it can reach. Safe to call more
	// than once; a receiver already hooked is skipped. Returns false only if it
	// could not hook anything at all, in which case bindings are dead and the
	// Papyrus override is the only way in.
	bool Install();

	[[nodiscard]] bool Installed();

	// True once a button event has actually come through. False here with
	// Installed() true means the hook is in place but the engine is not pumping
	// those receivers, which is the one failure mode that would otherwise look
	// exactly like the player never pressing anything.
	[[nodiscard]] bool Live();

	// A batch marker only. UI and camera may both see the same mouse event.
	[[nodiscard]] std::uint32_t MouseMotionSerial();
	[[nodiscard]] bool GestureHeld(std::uint32_t code);

	// Starts tracking a code. Only watched codes are recorded, so the hook
	// stays a couple of integer comparisons per event on the game's own thread.
	void Watch(std::uint32_t a_code);

	// Marks a_code as belonging to a_modifier: while the modifier is held,
	// a_code is flagged disabled on its way past so its normal binding does not
	// also fire.
	//
	// This is what keeps the switch key from fighting the game. Z opens the hand
	// scanner, and a mod that quietly stole Z would be worse than one that never
	// worked -- so Z is only ours while the modifier is down, and is the scanner
	// the rest of the time. The suppression uses IDEvent::disabled, which is the
	// engine's own mechanism for a masked event rather than something invented
	// here.
	void Chord(std::uint32_t a_modifier, std::uint32_t a_code);
	void ClearChords();

	// Always mask a_code from the game while a_on is true. Used so favorite
	// keys 1-8 reload the emitter instead of swapping weapons, but only while
	// the Conduit is actually in hand.
	void Steal(std::uint32_t a_code, bool a_on);
	void ClearSteals();
	// Independent of the favorite-key and shapeshift masks.
	void CaptureAetherguard(std::uint32_t code, bool active);
	void FormKey(std::uint32_t code, bool active);
	bool FormHeld(std::uint32_t code);
	std::uint32_t PressSerial(std::uint32_t code);
	std::uint32_t UnclaimedPressSerial(std::uint32_t code);

	// Holds a_code back from the game while a_on, like Steal, but the press
	// that is being held can still be handed over with ReleaseAsPress. For
	// "a tap is ours, a hold is the game's" (DualWield: tap the power key to
	// swing the off-hand weapon, hold it to cast the power).
	void Defer(std::uint32_t a_code, bool a_on);

	// a_code is down and deferred: from its next event on the game sees it,
	// the first event rewritten as a fresh press (heldDownSecs 0), until the
	// key goes up. Then Defer holds it back again.
	void ReleaseAsPress(std::uint32_t a_code);

	// The game's own action name (strUserEvent) last seen on a watched code,
	// e.g. "Reload". Empty until the key has been pressed once.
	[[nodiscard]] std::string UserEvent(std::uint32_t a_code);

	[[nodiscard]] bool Held(std::uint32_t a_code);

	// How long a_code has been down, from the engine's own accumulator rather
	// than a timer kept here. Zero when it is not held.
	[[nodiscard]] float HeldSeconds(std::uint32_t a_code);

	// Consumes one completed short press: true at most once per press, and only
	// if the key went back up inside a_maxSeconds. Reading it clears it, so a
	// tap cannot be acted on twice.
	[[nodiscard]] bool ConsumeTap(std::uint32_t a_code, float a_maxSeconds);

	// Display name for logs and the loadout readout, e.g. "Middle Mouse Button".
	[[nodiscard]] std::string Name(std::uint32_t a_code);

	// Forgets all key state, keeping the hooks and the watch list. For a load,
	// where a key held before the save is not held now.
	void Reset();
	void ConfigureShieldMoves(std::uint32_t modifier, std::uint32_t charge, std::uint32_t sweep, std::uint32_t rise);
	unsigned PollShieldMoves(bool active, unsigned& observed, unsigned weapon);
	[[nodiscard]] bool ConsumeReload();
	void BeginCastFrame();
	[[nodiscard]] bool ReloadThisFrame();
	void CancelAttack();
	[[nodiscard]] bool AttackBlocked();
}
