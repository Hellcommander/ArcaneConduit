#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Config.h"

namespace RE
{
	class SpellItem;
}

namespace ARC::Grid
{
	// The spell grid. Inspired by Echoes of Mystralia's rune editor, with
	// relay nodes on the links between sockets (see "relay nodes" below).
	//
	// Runes are placed on a 2D grid and the spell "flows" outward from the root
	// form rune through orthogonally adjacent occupied cells. What a rune does
	// depends on where it sits:
	//
	//   Form     - the root; defines how the spell is delivered.
	//   Element  - payload applied by whichever branch it is connected to.
	//   Modifier - reshapes only the branch it is connected to.
	//   Trigger  - a branch boundary. Everything downstream of it becomes a
	//              separate sub-spell that fires when the trigger condition hits.
	//
	// Adjacency is the whole point: the same three runes produce different spells
	// depending on which side of a trigger they sit on. Flow walks the six
	// hex neighbors of each cell (pointy-top, odd-r). The form sits on the
	// north edge of the hex (Echoes-style); mods and triggers occupy the
	// interior vertices. A cell that is not connected to the root does nothing.

	enum class RuneType : std::uint8_t
	{
		kEmpty = 0,
		kForm,
		kElement,
		kModifier,
		kTrigger,
		// Relays only: cuts the link the relay sits on. Free; no node cost.
		kSeal
	};

	struct Cell
	{
		RuneType     type{ RuneType::kEmpty };
		std::int32_t index{ -1 };  // into the matching Config vector
        std::string recipe{};  // optional SpellDB recipe for a form cell
	};

	// One branch of the compiled spell: a segment of the grid bounded by
	// triggers, plus the sub-spells its triggers chain into.
	struct Branch
	{
		// Spells to apply, primary first.
		std::vector<RE::SpellItem*> spells;
		struct CraftedForm
        {
            RE::SpellItem* source{};
            std::size_t index{};
            std::string recipe;
            std::string delivery;
            // Index in spells, not the source form pointer: two recipes may
            // share a template or have no template at all.
            std::size_t slot{};
        };
        std::vector<CraftedForm> crafted;
        TriggerDef customTrigger{};
        // Essence cost of this branch alone, children excluded.
		float cost{ 0.0f };
		// Trigger that spawned this branch; -1 for the root branch.
		std::int32_t triggerIndex{ -1 };
		// Indices into CompiledSpell::branches.
		std::vector<std::size_t> children;
		// For describing the loadout back to the player.
		std::string label;
		// How many projectiles this branch delivers: 1 plus whatever its
		// modifiers add. A physical behaviour reads this as a count of parallel
		// tethers, so the extra projectiles multiply the force rather than just
		// repeating the visual.
		std::uint32_t projectiles{ 1 };
		// Per-instance projectile patch merged from this branch's modifiers
		// and, for a trigger child, the trigger's own [ShotPatch] entry.
		ShotPatchDef shot;
		// GPU-liquid MaterialID name from the form rune (ARCANE_FLUID_01, ember, …).
		std::string material;
		// Dual-cast water (or ice/mist/blood/acid) mixed into a non-hydro
		// delivery. Empty when the cast is a single substance.
		std::string reagent;
		std::string school;
		// Dual-cast only: the live loadout's own primary (the element) and its
		// material, kept so the fused delivery can wear the element's look
		// (FusionLook). Null / empty on an unfused branch.
		RE::SpellItem* lookDonor{ nullptr };
		std::string    elementMaterial;
		// Capacity this branch occupies. Summed, not multiplied: capacity is a
		// hardware budget, so two runes take the room of two runes.
		float capacity{ 0.0f };
		// Recall Automate: Device intercept drone (4s, tangible shell, dump on
		// swap). Compile flag — not fusion, not a loot SPEL.
		bool recallAutomate{ false };
		// Charged Frostshard: Spiral Cold hold-charge (dmg/range from Chamber
		// Grow01). Chill soak on icicles. Not Unique Spirally.
		bool chargedFrostshard{ false };
		// Familiar Relay (virtual Rare, ArcaneConduit_RoboKitten): this branch leaves from the Robo-Kitten,
		// at the kitten's own target (RoboKitten::RelayCaster). Falls back to the player without a kitten.
		bool familiarCarrier{ false };
		// Familiar Pounce (virtual Epic): the kitten takes this branch's charge, sprints in and discharges it on its
		// strike, point-blank at its target (RoboKitten::HoldCharge). Falls back to the player without a kitten.
		bool familiarPounce{ false };
		// Volatile Corpse (built-in Rare modifier): what this branch hits is
		// primed; a primed body that dies detonates (VolatileCorpse).
		bool volatileCorpse{ false };
		// "Surface Ride" rune: the cast travels along surfaces (SurfaceRide.cpp).
		bool surfaceRide{ false };
		// "Spike Wave" rune: a surface rider that raises spikes under enemies.
		bool spikeWave{ false };
		// "Ember Torrent" rune: the shot splits into surface-riding fire walls.
		bool emberTorrent{ false };
		// "Living Vines" rune: seeking vines that latch, root, tether, bloom.
		bool livingVines{ false };
		// Only attached modifiers, never a crafted donor's intrinsic shot count.
		bool splitQuills{}, barbedHide{}, stampede{};
		std::uint32_t extraMissiles{};
		ShotPatchDef missileModifiers;
		void AttachThornModifier(const ModifierDef& mod, std::uint32_t extra)
		{
			if (const auto* patch = Config::Get().FindShotPatch(mod.displayName)) missileModifiers.Merge(*patch);
			extraMissiles += extra;
			splitQuills |= mod.displayName == "Thornbear Split Quills";
			barbedHide |= mod.displayName == "Thornbear Barbed Hide";
			stampede |= mod.displayName == "Thornbear Stampede";
		}
		// Arcane Anchor Swing form (built-in): FireBranch hands the branch to
		// AnchorSwing (manifest / swing) instead of the normal cast.
		bool anchorSwing{ false };
		// Dual-cast only: the stored (secondary) loadout's primary, whose own
		// hazard the fused shot leaves weaker where it ends (PrimingResidue).
		RE::SpellItem* primeSecondary{ nullptr };
	};

	struct CompiledSpell
	{
		std::vector<Branch> branches;  // branches[0] is the root when valid
		float               totalCost{ 0.0f };
		bool                valid{ false };
        bool                invalidRecipe{ false }; // refuse rather than substitute another bank
		// Why compilation failed, for surfacing in the UI rather than a log.
		std::string error;

		// Capacity the whole loadout occupies. Drawback runes carry negative
		// capacity and subtract here, which is the entire point of them: a
		// spell the array cannot hold gets fitted by accepting that it leaks
		// heat, wastes essence, or misfires.
		float capacity{ 0.0f };

		// What those drawbacks cost, compounded across every one reached from
		// the root. Applied by the caster, not here, because this struct is
		// meant to stay a pure description of the grid.
		float heatMultiplier{ 1.0f };
		float essenceMultiplier{ 1.0f };
		// Added misfire chance, 0..1, before the capacity load's own
		// contribution.
		float instability{ 0.0f };
	};

	// Combat is two hexes, not eight. The live bank is the current loadout
	// (a normal trigger pull). The stored bank is the 2nd loadout: Switch
	// swaps those two, and dual-cast mutates the live compile with the
	// inactive one (heavier essence, overheat). kBankCount is only a library
	// of hexes you can assign into those two slots; favorite keys recall a
	// mapped pair. Fusion uses live as the element and stored as the delivery.
	inline constexpr std::size_t kBankCount = 8;

	// Published on the event bus (SFCF::Bus) whenever a bank, the active bank
	// or a linkage changes. Plain topic, no payload; subscribers recompile.
	inline constexpr const char* kChangedTopic = "Conduit.Grid.Changed";

	// --- rune registry ---------------------------------------------------
	// Resolves every configured rune's SPEL form once and caches it. Call after
	// kPostDataLoad. Compile() reads the cache, so it stays cheap enough to run
	// on every UI edit for a live preview.
	std::uint32_t ResolveRunes();

	// Number of runes available on each axis, for populating a UI list.
	[[nodiscard]] std::uint32_t RuneCount(RuneType a_type);

	// Display name of a rune, or empty when the index is out of range.
	[[nodiscard]] std::string RuneName(RuneType a_type, std::int32_t a_index);

	// Copy-limit rank of a modifier or trigger. Forms and elements are Common.
	[[nodiscard]] RuneRank RuneRankOf(RuneType a_type, std::int32_t a_index);
	// 0 = unlimited.
	[[nodiscard]] std::uint32_t RuneCopyLimit(RuneType a_type, std::int32_t a_index);

	// Why a bank (or a fused pair) breaks uniqueness. Empty when the cells fit.
	[[nodiscard]] std::string UniquenessError(const std::vector<Cell>& a_cells);
	[[nodiscard]] std::string UniquenessError(
		const std::vector<Cell>& a_live,
		const std::vector<Cell>& a_stored);

	// --- grid state ------------------------------------------------------
	// Resizes and clears every bank. Called on config load.
	void Reset(std::uint32_t a_width, std::uint32_t a_height);

	[[nodiscard]] std::uint32_t Width();
	[[nodiscard]] std::uint32_t Height();

	// Which bank the editing and casting functions act on. Out-of-range values
	// are ignored rather than clamped, so a bad call cannot silently rewrite
	// the wrong loadout.
	void                       SetActiveBank(std::size_t a_bank);
	[[nodiscard]] std::size_t  ActiveBank();

	// Places a rune in the active bank. Pass kEmpty to clear. Returns false
	// when the coordinates are outside the grid or the rune index does not
	// exist.
	bool SetCell(std::int32_t a_x, std::int32_t a_y, RuneType a_type, std::int32_t a_index);

	[[nodiscard]] Cell GetCell(std::int32_t a_x, std::int32_t a_y);

	// Occupied cells in the live bank, or in any cell vector. Empty cells
	// are not sockets — they are how a weave forks.
	[[nodiscard]] std::uint32_t OccupiedCount();
	[[nodiscard]] std::uint32_t OccupiedCount(const std::vector<Cell>& a_cells);

	// Clears the active bank only. Reset() wipes the whole library.
	void Clear();

	// --- relay nodes -----------------------------------------------------
	// Every link between two neighbouring sockets has a relay node at its
	// midpoint. Sockets are the hex cells above; relays sit between them.
	//
	//   empty     the link is plain flow, as before relays existed
	//   kSeal     the link is cut: flow does not cross it
	//   kElement  folded into the branch that reaches the link. It applies
	//   kModifier  even when the far socket is empty, so a branch can spur
	//              off between two sockets without spending one
	//   kTrigger  a branch boundary on the link: the far socket and everything
	//             past it become a sub-spell fired by this trigger, without
	//             using a socket for the trigger itself
	//
	// Relays holding a rune count toward the node cap and copy limits like
	// sockets do. Forms cannot sit on a relay.

	// Relay slots per bank (3 per cell: each link stored once).
	[[nodiscard]] std::size_t RelaySlots();
	// Slot of the link between two cells, or -1 when they are not neighbours.
	[[nodiscard]] std::int32_t RelaySlot(std::int32_t a_x1, std::int32_t a_y1, std::int32_t a_x2, std::int32_t a_y2);
	// Places a rune on the relay between two neighbouring cells in the active
	// bank. kEmpty clears it. Same refusals as SetCell (bad index, copy
	// limit, node cap), plus forms are refused.
	bool SetRelay(
		std::int32_t a_x1,
		std::int32_t a_y1,
		std::int32_t a_x2,
		std::int32_t a_y2,
		RuneType     a_type,
		std::int32_t a_index);
	[[nodiscard]] Cell GetRelay(std::int32_t a_x1, std::int32_t a_y1, std::int32_t a_x2, std::int32_t a_y2);
	// The two cells a relay slot links. False for a slot off the grid.
	bool RelayEnds(std::size_t a_slot, std::int32_t& a_x1, std::int32_t& a_y1, std::int32_t& a_x2, std::int32_t& a_y2);
	// Occupied relays of the active bank as "x1,y1,x2,y2,type,index" rows
	// joined by ';' (empty string when there are none). For the UI.
	[[nodiscard]] std::string DescribeRelays();
	// The same two for a bank other than the active one (the UI can show and
	// edit the stored grid).
	bool SetRelayBank(
		std::size_t  a_bank,
		std::int32_t a_x1,
		std::int32_t a_y1,
		std::int32_t a_x2,
		std::int32_t a_y2,
		RuneType     a_type,
		std::int32_t a_index);
	[[nodiscard]] std::string DescribeRelaysBank(std::size_t a_bank);

	// --- compilation -----------------------------------------------------
	// Walks a bank from its root form and produces the branch tree. Pure with
	// respect to game state, so it is safe to call for UI preview on every edit.
	[[nodiscard]] CompiledSpell Compile();
	[[nodiscard]] CompiledSpell CompileBank(std::size_t a_bank);

	// One-line summary of a compiled spell, or the compile error.
	[[nodiscard]] std::string Describe();
	[[nodiscard]] std::string DescribeBank(std::size_t a_bank);

	// Renders any compiled spell, including a fused one that belongs to no
	// bank. The bank-based overloads are this applied to their own Compile.
	[[nodiscard]] std::string Describe(const CompiledSpell& a_spell);

	// Linkage is generated at compile time from a seed, not stored as
	// adjacency lists. Hex is the geometric default. Rerolling writes only
	// seed + mode + weight salt into the layout.
	enum class LinkageMode : std::uint8_t
	{
		kHex = 0,
		kGuided,
		kStable,
		kChaos
	};

	void RerollLinks();
	void ShuffleWeights();
	void RebuildTopology();
	void ChaosReroll();
	void StableReroll();
	void ClearLinkage();
	bool SetLinkMode(LinkageMode a_mode);
	[[nodiscard]] LinkageMode   GetLinkMode();
	[[nodiscard]] std::uint32_t GetLinkSeed();
	[[nodiscard]] std::uint32_t GetWeightSalt();

	// --- layout snapshots (templates / persistence) ----------------------
	struct LayoutSnapshot
	{
		std::uint32_t                             width{ 0 };
		std::uint32_t                             height{ 0 };
		std::size_t                               activeBank{ 0 };
		// Fusion partner (Grid B). Unset is size_t(-1) so older JSON without
		// storedBank does not clobber DualCast on apply.
		std::size_t                               storedBank{ static_cast<std::size_t>(-1) };
		// Optional v1 field. Apply aims both banks; it does not hold the fuse
		// modifier. Session autosaves leave this false.
		bool                                      fusion{ false };
		std::array<std::vector<Cell>, kBankCount> banks{};
		// Per-bank linkage. Seed 0 + Hex is geometric neighbors. Anything
		// else is a generated DAG rebuilt from the occupied cells.
		std::array<std::uint32_t, kBankCount>     linkSeeds{};
		std::array<std::uint8_t, kBankCount>      linkModes{};
		std::array<std::uint32_t, kBankCount>     weightSalts{};
		// Relay nodes per bank, RelaySlots() entries each (see SetRelay).
		// An empty vector means the bank has no relays, so layouts written
		// before relays existed compile exactly as they did.
		std::array<std::vector<Cell>, kBankCount> relays{};
	};

	// Attested resource envelope for a layout. Combat values always come from
	// the local rune table; a shared JSON cannot grant essence, durability, or
	// stored potential. These numbers are what the cells compile to, written
	// so a file cannot pretend to carry infinite energy.
	struct SafetyCaps
	{
		float capacity{ 0.0f };
		float essence{ 0.0f };
		float instability{ 0.0f };
		float triggerCapacity{ 0.0f };
		float durability{ 0.0f };
		float energy{ 0.0f };
		float arcane{ 0.0f };
	};

	[[nodiscard]] SafetyCaps  MeasureCaps();
	[[nodiscard]] SafetyCaps  MeasureCaps(const LayoutSnapshot& a_layout);
	[[nodiscard]] std::string DescribeCaps(const SafetyCaps& a_caps);
	[[nodiscard]] CompiledSpell CompileLayoutBank(const LayoutSnapshot& a_layout, std::size_t a_bank);

	[[nodiscard]] LayoutSnapshot ExportLayout();

	// Replaces grid state. Returns false when dimensions disagree with the
	// current grid or a bank vector is the wrong size.
	bool ImportLayout(const LayoutSnapshot& a_layout, bool a_allBanks = true);

	std::int32_t RecipeColumn(std::size_t bank);
    bool SetRecipe(std::size_t bank, std::size_t form, const std::string& recipe);

    bool SetCellBank(
		std::size_t  a_bank,
		std::int32_t a_x,
		std::int32_t a_y,
		RuneType     a_type,
		std::int32_t a_index);

	[[nodiscard]] Cell GetCellBank(std::size_t a_bank, std::int32_t a_x, std::int32_t a_y);

	void ClearBank(std::size_t a_bank);

	// Marks the layout dirty for auto-save. Called by SetCell internally.
	void MarkDirty();
	[[nodiscard]] bool IsDirty();
	void               ClearDirty();
}
