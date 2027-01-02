#include "DualCast.h"
#include "Behaviour.h"
#include "CraftPayload.h"

#include "Air.h"
#include "Bloom.h"
#include "Sway.h"
#include "Amalgam.h"
#include "Boost.h"
#include "Conduit.h"
#include "ConduitHudSettings.h"
#include "ConduitVisuals.h"
#include "Config.h"
#include "Construct.h"
#include "Device.h"
#include "Essence.h"
#include "Field.h"
#include "Flail.h"
#include "Flight.h"
#include "Flora.h"
#include "Gravity.h"
#include "Horror.h"
#include "Input.h"
#include "DimRift.h"
#include "Meteorite.h"
#include "Orbit.h"
#include "SpiralCold.h"
#include "Portal.h"
#include "Repair.h"
#include "Spells.h"
#include "SpellPages.h"
#include "Targeting.h"
#include "Telekinesis.h"
#include "Tether.h"
#include "Ward.h"
#include "Cloak.h"
#include "SlowTime.h"
#include "ConductorStream.h"
#include "Voltspike.h"
#include "ArcingBolt.h"
#include "Wave.h"
#include "VmBridge.h"

#include "MaterialCatalog.h"
#include "EmitQueue.h"

#include "RE/B/BSFixedString.h"
#include "RE/S/SpellItem.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include "Util/Jobs.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace ARC::DualCast
{
	namespace
	{
		bool        g_initialised{ false };
		bool        g_previewHeld{ false };
		std::size_t g_previewCursor{ 0 };
		std::size_t g_partner{ 1 };

		// DirectInput 1-8. Same numbering the favorites bar uses, which is why
		// they have to be stolen while the Conduit is in hand.
		constexpr std::uint32_t kFavoriteFirst = 0x02;
		constexpr std::size_t   kFavoriteKeys = 8;

		struct FavoriteBind
		{
			std::int32_t live{ 0 };
			std::int32_t stored{ -1 };
		};

		std::array<FavoriteBind, kFavoriteKeys> g_favorites{};

		[[nodiscard]] std::filesystem::path FavoritesPath()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return std::filesystem::path(local) / "ArcaneConduit" / "favorites.json";
			}
			return {};
		}

		void ResetFavoriteDefaults()
		{
			for (std::size_t i = 0; i < kFavoriteKeys; ++i) {
				g_favorites[i].live = static_cast<std::int32_t>(i);
				g_favorites[i].stored = -1;
			}
		}

		void SaveFavorites()
		{
			const auto path = FavoritesPath();
			if (path.empty()) {
				return;
			}
			nlohmann::json doc;
			doc["slots"] = nlohmann::json::array();
			for (std::size_t i = 0; i < kFavoriteKeys; ++i) {
				doc["slots"].push_back({
					{ "live", g_favorites[i].live },
					{ "stored", g_favorites[i].stored },
				});
			}
			SFCF::Jobs::WriteText(path.string(), doc.dump(2));
		}

		void LoadFavorites()
		{
			ResetFavoriteDefaults();
			const auto path = FavoritesPath();
			if (path.empty()) {
				return;
			}
			std::ifstream in(path);
			if (!in) {
				return;
			}
			nlohmann::json doc;
			try {
				in >> doc;
			} catch (const nlohmann::json::exception&) {
				return;
			}
			if (!doc.contains("slots") || !doc["slots"].is_array()) {
				return;
			}
			const auto& slots = doc["slots"];
			for (std::size_t i = 0; i < kFavoriteKeys && i < slots.size(); ++i) {
				const auto& row = slots[i];
				if (!row.is_object()) {
					continue;
				}
				g_favorites[i].live = row.value("live", g_favorites[i].live);
				g_favorites[i].stored = row.value("stored", g_favorites[i].stored);
			}
		}

		[[nodiscard]] std::size_t BankCount()
		{
			return std::min<std::size_t>(
				Config::Get().LoadoutSlots(),
				Grid::kBankCount);
		}

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<unsigned char>(a_hay[i + j]);
					const auto b = static_cast<unsigned char>(a_needle[j]);
					if (std::tolower(a) != std::tolower(b)) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool WaterFamilyID(std::uint32_t a_id) noexcept
		{
			using M = FLP::Emit::Material;
			if (a_id == static_cast<std::uint32_t>(M::Water) ||
			    a_id == static_cast<std::uint32_t>(M::Acid) ||
			    a_id == static_cast<std::uint32_t>(M::Urine) ||
			    a_id == static_cast<std::uint32_t>(M::Ice) ||
			    a_id == static_cast<std::uint32_t>(M::Blood) ||
			    a_id == static_cast<std::uint32_t>(M::Slush) ||
			    a_id == static_cast<std::uint32_t>(M::Mist) ||
			    a_id == FLP::Catalog::WorldId::Seawater) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool Waterish(std::string_view a_name, RE::SpellItem* a_primary)
		{
			if (Targeting::IsHydroSpell(a_primary)) {
				return true;
			}
			if (a_name.empty()) {
				return false;
			}
			if (const auto id = FLP::Catalog::Lookup(a_name)) {
				return WaterFamilyID(*id);
			}
			return ContainsI(a_name, "water") || ContainsI(a_name, "ice") ||
			       ContainsI(a_name, "mist") || ContainsI(a_name, "blood") ||
			       ContainsI(a_name, "acid") || ContainsI(a_name, "seawater") ||
			       ContainsI(a_name, "brine");
		}

		[[nodiscard]] std::string WaterNameOf(std::string_view a_name, RE::SpellItem* a_primary)
		{
			if (!a_name.empty()) {
				if (const auto id = FLP::Catalog::Lookup(a_name); id && WaterFamilyID(*id)) {
					const auto& n = FLP::Catalog::Get(*id).name;
					return n.empty() ? std::string{ a_name } : std::string{ n };
				}
				if (Waterish(a_name, nullptr)) {
					return std::string{ a_name };
				}
			}
			if (Targeting::IsHydroSpell(a_primary)) {
				return "water";
			}
			return {};
		}

		[[nodiscard]] std::string MixMaterialName(std::string_view a_elem, std::string_view a_shape)
		{
			const auto elem = FLP::Catalog::Lookup(a_elem);
			const auto shape = FLP::Catalog::Lookup(a_shape);
			if (!elem || !shape) {
				return {};
			}
			const auto mix = FLP::Catalog::MixOf(*elem, *shape);
			if (!mix) {
				return {};
			}
			const auto& n = FLP::Catalog::Get(*mix).name;
			return n.empty() ? std::string{} : std::string{ n };
		}

		[[nodiscard]] std::size_t Other(std::size_t a_bank)
		{
			const auto n = BankCount();
			return n ? (a_bank + 1) % n : 0;
		}

		[[nodiscard]] bool BlockingMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}
			static constexpr const char* kMenus[] = {
				"PauseMenu",
				"DialogueMenu",
				"ContainerMenu",
				"DataMenu",
				"LoadingMenu",
				"MessageBoxMenu",
				"WorkshopMenu",
				"MainMenu",
				"SpaceshipEditorMenu",
				"PhotoModeMenu"
			};
			for (const auto* name : kMenus) {
				if (ui->IsMenuOpen(RE::BSFixedString{ name })) {
					return true;
				}
			}
			return false;
		}

		// Session-only onboarding: no save changes, no repeated equip spam.
		// Check at most twice a second, and retry if the Papyrus VM is not ready.
		void PollControlsHint(float a_seconds)
		{
			static bool shown = false;
			static float untilCheck = 0.0f;
			if (shown) {
				return;
			}
			untilCheck -= a_seconds;
			if (untilCheck > 0.0f) {
				return;
			}
			untilCheck = 0.5f;
			if (!RE::UI::GetSingleton() || BlockingMenu() || !Conduit::Equipped()) {
				return;
			}
			const auto& cfg = Config::Get();
			// OSF menu bindings are user-configurable; label these as defaults.
			std::string hint = "Conduit: F7 Spell Grid / End Templates (default keys)";
			if (cfg.DualCastEnabled() && Input::Installed()) {
				const auto modifier = Input::Name(cfg.ModifierKey());
				hint += "; " + modifier + "+" + Input::Name(cfg.SwitchKey()) + " swap";
				hint += "; hold " + modifier + " and fire to fuse (rank " +
					std::to_string(cfg.MinFusionRank()) + "+)";
			}
			if (VmBridge::NotifyHud(hint.c_str())) {
				shown = true;
				REX::INFO("[DualCast] first-equip controls hint: {}", hint);
			} else {
				untilCheck = 2.0f;
			}
		}

		void PollFavorites()
		{
			const auto& cfg = Config::Get();
			const auto  slots = BankCount();
			const bool  steal = cfg.FavoriteHotkeys() &&
			                   cfg.StealFavoriteKeys() &&
			                   Conduit::Equipped() &&
			                   !BlockingMenu();

			for (std::size_t i = 0; i < kFavoriteKeys; ++i) {
				const auto code = kFavoriteFirst + static_cast<std::uint32_t>(i);
				Input::Steal(code, steal && i < slots);
			}

			if (!cfg.FavoriteHotkeys() || !Conduit::Equipped() || BlockingMenu()) {
				return;
			}

			for (std::size_t i = 0; i < slots; ++i) {
				const auto code = kFavoriteFirst + static_cast<std::uint32_t>(i);
				if (Input::ConsumeTap(code, cfg.TapSeconds())) {
					const auto now = ApplyFavorite(i);
					REX::INFO(
						"[DualCast] favorite {} -> live {} / stored {}: {}",
						i + 1,
						Live() + 1,
						Stored() + 1,
						Grid::DescribeBank(now));
				}
			}
		}
	}

	void Init()
	{
		const auto& cfg = Config::Get();

		Input::ClearChords();
		Input::Watch(cfg.ModifierKey());
		Input::Watch(cfg.SwitchKey());

		if (cfg.FavoriteHotkeys()) {
			for (std::size_t i = 0; i < kFavoriteKeys; ++i) {
				Input::Watch(kFavoriteFirst + static_cast<std::uint32_t>(i));
			}
		}

		// The switch key is chorded, not owned. Z is the hand scanner, and a
		// mod that took it outright would be trading one feature for another;
		// this way it is ours only while the modifier is down.
		if (cfg.SuppressSwitchKey()) {
			Input::Chord(cfg.ModifierKey(), cfg.SwitchKey());
		}

		SpellPages::Init();

		g_initialised = true;
		LoadFavorites();
		REX::INFO("[DualCast] {}", DescribeBindings());
	}

	void Update(float a_seconds)
	{
		if (!g_initialised) {
			return;
		}

		PollFavorites();
		if (ConduitHudSettings::Get().controlsHint) PollControlsHint(a_seconds);

		const auto& cfg = Config::Get();
		if (cfg.DualCastEnabled()) {
			const bool modifier = Input::Held(cfg.ModifierKey());
			// Preview on the modifier edge, before the swap key is released.
			// Holding for fusion must never enqueue a notice every frame.
			if (modifier && !g_previewHeld && ConduitHudSettings::Get().modifierPreview &&
			    RE::UI::GetSingleton() && !BlockingMenu() && Conduit::Equipped()) {
				const auto line = Construct::SwapPreview(g_previewCursor, Spells::PendingCount());
				if (!line.empty() && VmBridge::NotifyHud(line.c_str())) {
					++g_previewCursor;
				}
			}
			g_previewHeld = modifier;
			const bool tapped = Input::ConsumeTap(cfg.SwitchKey(), cfg.TapSeconds());
			if (modifier && tapped) {
				const auto now = Switch();
				REX::INFO(
					"[DualCast] swapped to loadout {} (2nd is {}): {}",
					now + 1,
					Stored() + 1,
					Grid::DescribeBank(now));
			}
		}

		SpellPages::Update(a_seconds);
	}

	bool FusionRequested()
	{
		const auto& cfg = Config::Get();
		if (!cfg.DualCastEnabled() || !Conduit::FusionUnlocked()) {
			return false;
		}
		if (SpellPages::SuppressFusion()) {
			return false;
		}
		// Measured against the engine's own hold accumulator, so a deliberate
		// hold fuses and a stray middle click does not.
		return Input::HeldSeconds(cfg.ModifierKey()) >= cfg.FusionHoldSeconds();
	}

	bool FusionDenied()
	{
		const auto& cfg = Config::Get();
		if (!cfg.DualCastEnabled() || Conduit::FusionUnlocked()) {
			return false;
		}
		if (SpellPages::SuppressFusion()) {
			return false;
		}
		return Input::HeldSeconds(cfg.ModifierKey()) >= cfg.FusionHoldSeconds();
	}

	std::size_t Live()
	{
		return Grid::ActiveBank();
	}

	std::size_t Stored()
	{
		const auto n = BankCount();
		if (n && g_partner < n && g_partner != Grid::ActiveBank()) {
			return g_partner;
		}
		return Other(Grid::ActiveBank());
	}

	std::size_t Select(std::size_t a_bank)
	{
		const auto count = BankCount();
		if (a_bank >= count) {
			return Grid::ActiveBank();
		}

		const auto live = Grid::ActiveBank();
		if (a_bank == live) {
			return live;
		}

		g_partner = live;
		Grid::SetActiveBank(a_bank);
		ConduitVisuals::Pulse(0.45f, "", "module");
		if (auto* player = Essence::PlayerActor()) {
			const std::size_t liveSpells =
				Tether::Count() + Bloom::Count() + Field::Count() + Repair::Count() + Flail::Count() +
				Flight::Count() + Voltspike::Count() + ArcingBolt::Count() + Wave::Count() + ConductorStream::Count() + Horror::Count() + Telekinesis::Count() +
				Ward::Count() + Cloak::Count() + SlowTime::Count() + Boost::Count() + Gravity::Count() + Air::Count() + Sway::Count() + Flora::Count() + Device::Count() + Portal::Count() + Spells::PendingCount() +
				Meteorite::Count() + SpiralCold::Count() + Orbit::Count() + DimRift::Count() + Amalgam::Count();
			if (liveSpells > 0) {
				REX::INFO(
					"[DualCast] swapping loadout releases leftover energy from {} live instance(s).",
					liveSpells);
			}
			Construct::CollapseWorld(player);
			Repair::Collapse();
		}
		Spells::ClearPending();
		SpellPages::NotifySwap(false);
		return a_bank;
	}

	std::size_t Address(std::size_t a_bank)
	{
		const auto count = BankCount();
		if (a_bank >= count) {
			return Grid::ActiveBank();
		}

		const auto live = Grid::ActiveBank();
		if (a_bank == live) {
			return live;
		}

		g_partner = live;
		Grid::SetActiveBank(a_bank);
		ConduitVisuals::Pulse(0.28f, "", "module");
		return a_bank;
	}

	void SetStored(std::size_t a_bank)
	{
		const auto count = BankCount();
		if (a_bank >= count || a_bank == Grid::ActiveBank()) {
			return;
		}
		g_partner = a_bank;
	}

	std::size_t FavoriteCount()
	{
		return kFavoriteKeys;
	}

	std::int32_t FavoriteLive(std::size_t a_slot)
	{
		if (a_slot >= kFavoriteKeys) {
			return -1;
		}
		return g_favorites[a_slot].live;
	}

	std::int32_t FavoriteStored(std::size_t a_slot)
	{
		if (a_slot >= kFavoriteKeys) {
			return -1;
		}
		return g_favorites[a_slot].stored;
	}

	bool SetFavorite(std::size_t a_slot, std::int32_t a_live, std::int32_t a_stored)
	{
		if (a_slot >= kFavoriteKeys) {
			return false;
		}
		const auto count = static_cast<std::int32_t>(Grid::kBankCount);
		if (a_live < 0 || a_live >= count) {
			return false;
		}
		if (a_stored == a_live) {
			a_stored = -1;
		}
		if (a_stored < -1 || a_stored >= count) {
			return false;
		}
		g_favorites[a_slot].live = a_live;
		g_favorites[a_slot].stored = a_stored;
		SaveFavorites();
		return true;
	}

	bool ClearFavorite(std::size_t a_slot)
	{
		if (a_slot >= kFavoriteKeys) {
			return false;
		}
		g_favorites[a_slot].live = static_cast<std::int32_t>(a_slot);
		g_favorites[a_slot].stored = -1;
		SaveFavorites();
		return true;
	}

	std::string DescribeFavorite(std::size_t a_slot)
	{
		if (a_slot >= kFavoriteKeys) {
			return {};
		}
		std::string out = std::to_string(a_slot + 1);
		out += ": ";
		const auto live = g_favorites[a_slot].live;
		if (live >= 0) {
			out += Grid::DescribeBank(static_cast<std::size_t>(live));
		}
		const auto stored = g_favorites[a_slot].stored;
		if (stored >= 0) {
			out += " + ";
			out += Grid::DescribeBank(static_cast<std::size_t>(stored));
		} else {
			out += " + last live";
		}
		return out;
	}

	std::size_t ApplyFavorite(std::size_t a_slot)
	{
		const auto count = BankCount();
		if (a_slot >= count) {
			return Grid::ActiveBank();
		}

		auto live = g_favorites[a_slot].live;
		if (live < 0 || static_cast<std::size_t>(live) >= count) {
			live = static_cast<std::int32_t>(a_slot);
		}

		(void)Select(static_cast<std::size_t>(live));

		const auto stored = g_favorites[a_slot].stored;
		if (stored >= 0 &&
			static_cast<std::size_t>(stored) < count &&
			stored != static_cast<std::int32_t>(Grid::ActiveBank())) {
			g_partner = static_cast<std::size_t>(stored);
		}
		return Grid::ActiveBank();
	}

	std::size_t Switch()
	{
		// Combat pair, not a library walk: current <-> whatever is set as 2nd.
		return Select(Stored());
	}

	Grid::CompiledSpell Mutate()
	{
		const auto live = Live();
		const auto stored = Stored();
		const auto snap = Grid::ExportLayout();
		static const std::vector<Grid::Cell> kEmpty;
		const auto& liveCells = live < Grid::kBankCount ? snap.banks[live] : kEmpty;
		const auto& storedCells = stored < Grid::kBankCount ? snap.banks[stored] : kEmpty;
		return Mutate(Grid::CompileBank(live), Grid::CompileBank(stored), liveCells, storedCells);
	}

	Grid::CompiledSpell Mutate(
		const Grid::CompiledSpell&     a_element,
		const Grid::CompiledSpell&     a_shape,
		const std::vector<Grid::Cell>& a_elementCells,
		const std::vector<Grid::Cell>& a_shapeCells)
	{
		Grid::CompiledSpell fused;

		if (!a_element.valid || a_element.branches.empty()) {
			fused.error = a_element.error;
            fused.invalidRecipe = a_element.invalidRecipe;
			return fused;
		}
		if (!a_shape.valid || a_shape.branches.empty()) {
			// Refused rather than quietly casting the live loadout alone: a
			// fusion that costs heat and delivers one loadout's worth of spell
			// would look like the mechanic is broken.
			fused.invalidRecipe = a_shape.invalidRecipe;
            fused.error = a_shape.invalidRecipe ? a_shape.error : "the other loadout has nothing to fuse with";
			return fused;
		}

		const auto hasAstral = [](const auto& bank) {
			return std::ranges::any_of(bank.branches, [](const auto& branch) {
				return std::ranges::any_of(branch.crafted, [](const auto& item) {
					return item.delivery == "astral";
				});
			});
		};
		const bool astral = hasAstral(a_element) || hasAstral(a_shape);
		if (astral) {
			const auto compatible = [](const auto& bank) {
				const auto& b = bank.branches.front();
				return bank.branches.size()==1 && b.children.empty() && b.projectiles==1 &&
					b.spells.size()==1 && b.crafted.size()==1 && b.crafted.front().delivery=="astral" &&
					Grid::CraftPayload::Valid(b);
			};
			if (!compatible(a_element) || !compatible(a_shape)) {
				fused.invalidRecipe = true;
				fused.error = "Astral Fire fusion requires a standalone Astral Fire recipe in each bank.";
				return fused;
			}
		}

		if (const auto uniqueErr = Grid::UniquenessError(a_elementCells, a_shapeCells);
		    !uniqueErr.empty()) {
			fused.invalidRecipe = astral;
			fused.error = uniqueErr;
			return fused;
		}

		fused = a_element;

		auto&       root = fused.branches[0];
		const auto& shapeRoot = a_shape.branches[0];

		// The graft. The stored loadout's delivery replaces the live one's, so
		// the element is carried by the other loadout's shape -- fire becoming
		// burning chains rather than a fireball next to a chain.
		//
		// If the stored loadout has no delivery of its own there is nothing to
		// graft, and the fusion degrades to stacking its elements onto the live
		// delivery. That is still a mutation, just an elemental one.
		RE::SpellItem* delivery = shapeRoot.spells.empty() ? nullptr : shapeRoot.spells.front();
		const bool     grafted = Targeting::IsDeliverySpell(delivery);

        // Keep recipes attached to their own positions through the graft.
        // The old pointer-only merge could collapse two paid recipes that
        // happened to share a source SPEL (or the same scratch sentinel).
        using namespace Grid::CraftPayload;
        if (!Valid(root) || !Valid(shapeRoot)) {
            fused.valid = false;
            fused.invalidRecipe = true;
            fused.error = "invalid crafted payload mapping";
            return fused;
        }
        auto entries = Entries(root);
        const auto shapes = Entries(shapeRoot);
        bool shapeLeading = false;
        if (grafted) {
            auto* livePrimary = entries.empty() ? nullptr : entries.front().spell;
            const bool hang = Behaviour::AuraOf(livePrimary) != Behaviour::Aura::None ||
                Targeting::HangsAsPayload(livePrimary, delivery);
            shapeLeading = Graft(entries, shapes.front(), hang);
        }
        for (std::size_t i = grafted ? 1 : 0; i < shapes.size(); ++i) Append(entries, shapes[i]);
        LeadScratchContact(entries);
        Assign(root, entries);

		// The element's look goes with it (FusionLook): the delivery flies and
		// hooks as itself, but wears what the live loadout was going to fire.
		{
			const auto& elemRoot = a_element.branches[0];
			auto*       elemPrimary = elemRoot.spells.empty() ? nullptr : elemRoot.spells.front();
			if (grafted && elemPrimary && elemPrimary != delivery) {
				root.lookDonor = elemPrimary;
				root.elementMaterial = elemRoot.material;
			} else if (!grafted && delivery && !elemRoot.spells.empty() && delivery != elemRoot.spells.front()) {
				// No shape to graft: the stored loadout's element stacks onto the
				// live delivery, so it is the stored one whose look shows.
				root.lookDonor = delivery;
				root.elementMaterial = shapeRoot.material;
			}
		}

		// Water as the element is mixed into the shape, not swapped over it.
		// Catalog MixOf (ember+water→mist, …) becomes the delivery material
		// when authored; otherwise the shape keeps its identity and water
		// rides as reagent SPH + soak.
		{
			const auto& elemRoot = a_element.branches[0];
			auto* elemPrimary = elemRoot.spells.empty() ? nullptr : elemRoot.spells.front();
			if (Waterish(elemRoot.material, elemPrimary)) {
				root.reagent = WaterNameOf(elemRoot.material, elemPrimary);
			}
			// Mix in either order, including a pair of plain payloads and a ward's return.
			if (!root.spells.empty()) {
				if (auto mix = MixMaterialName(elemRoot.material, shapeRoot.material); !mix.empty()) {
					root.material = std::move(mix);
				} else if (grafted && root.spells.front() == delivery && !shapeRoot.material.empty()) {
					root.material = shapeRoot.material;
				}
			}
		}

        // Suppress duplicate *static* head entries after grafting, never recipes.
        if (shapeLeading && !entries.empty() && !entries.front().recipe &&
            !a_element.branches.front().spells.empty() && a_element.branches.front().spells.front() != delivery) {
            const auto head = entries.front().spell;
            entries.erase(std::remove_if(entries.begin() + 1, entries.end(), [&](const auto& e) {
                return !e.recipe && e.spell == head;
            }), entries.end());
            Assign(root, entries);
        }
        root.cost += shapeRoot.cost;
		root.capacity += shapeRoot.capacity;

		// Projectiles superpose. Both behaviours already read the count as a
		// physical quantity -- parallel tethers for the chain, packed fuel for
		// the bloom -- so a fused cast is measurably harder rather than
		// nominally stronger.
		if (astral) {
			// Two ordered recipes feed one physical shot and one contact ledger.
			root.label += " + " + shapeRoot.label;
			root.projectiles = 1;
		} else root.projectiles += shapeRoot.projectiles;
		// Merge() alone lets the last bank overwrite every shared modifier.
		// Keep the shape's single-valued geometry fields and the element's effect.
		// Both fixed contributions and bounce counts add. Shared multipliers
		// interpolate so stacking two large modifiers stays inside authored bounds.
		const auto& left = a_element.branches.front().shot;
		const auto& right = shapeRoot.shot;
		root.shot.Merge(right);
		if (!left.effect.empty()) root.shot.effect = left.effect;
		if (!left.damageAV.empty()) root.shot.damageAV = left.damageAV;
		for (auto field : { &ShotPatchDef::damage, &ShotPatchDef::bounceAdd, &ShotPatchDef::condBounce }) {
			if (left.*field >= 0 && right.*field >= 0) root.shot.*field = left.*field + right.*field;
		}
		for (auto field : { &ShotPatchDef::damageMult, &ShotPatchDef::speedMult, &ShotPatchDef::scale,
				&ShotPatchDef::lifeScale, &ShotPatchDef::healthMult, &ShotPatchDef::pierceMult,
				&ShotPatchDef::damageMultLo, &ShotPatchDef::damageMultHi }) {
			if (left.*field >= 0 && right.*field >= 0) root.shot.*field = 0.5f * (left.*field + right.*field);
		}
		root.shot.homingBlend = std::max(left.homingBlend, right.homingBlend);
		root.shot.range = std::max(left.range, right.range);
		root.shot.ricochet = root.shot.ricochet || left.ricochet || right.ricochet;
		root.recallAutomate = root.recallAutomate || shapeRoot.recallAutomate;
		root.chargedFrostshard = root.chargedFrostshard || shapeRoot.chargedFrostshard;
		root.familiarCarrier = root.familiarCarrier || shapeRoot.familiarCarrier;
		root.familiarPounce = root.familiarPounce || shapeRoot.familiarPounce;
		root.volatileCorpse = root.volatileCorpse || shapeRoot.volatileCorpse;
		root.surfaceRide = root.surfaceRide || shapeRoot.surfaceRide;
		root.spikeWave = root.spikeWave || shapeRoot.spikeWave;
		root.emberTorrent = root.emberTorrent || shapeRoot.emberTorrent;
		root.livingVines = root.livingVines || shapeRoot.livingVines;
		// Priming residue: the secondary (stored) form leaves a weaker version
		// of its own hazard where the fused shot ends -- unless it *is* the
		// fused delivery, whose full behaviour is already running.
		if (!shapeRoot.spells.empty()) {
			auto* secondary = shapeRoot.spells.front();
			root.primeSecondary = (grafted && secondary == delivery) ? nullptr : secondary;
		}
		// The anchor belongs to whichever form ended up as the primary.
		if (!root.spells.empty()) {
			root.anchorSwing = shapeLeading ? shapeRoot.anchorSwing :
			                                                                  a_element.branches[0].anchorSwing;
		}
		if (delivery && delivery->HasKeywordString(Targeting::kBounceKeyword)) {
			root.shot.ricochet = true;
		}

		// Both loadouts are installed at once, so the array holds both.
		fused.capacity += a_shape.capacity;
		fused.totalCost += a_shape.totalCost;
		fused.heatMultiplier *= a_shape.heatMultiplier;
		fused.essenceMultiplier *= a_shape.essenceMultiplier;
		fused.instability = std::clamp(fused.instability + a_shape.instability, 0.0f, 1.0f);

		// The stored loadout's trigger branches come along, reindexed onto the
		// fused tree and hung off the fused root. Its own root is not appended:
		// it was merged into the fused root above.
		const auto offset = fused.branches.size();
		for (std::size_t i = 1; i < a_shape.branches.size(); ++i) {
			auto branch = a_shape.branches[i];
			for (auto& child : branch.children) {
				child += offset - 1;
			}
			fused.branches.push_back(std::move(branch));
		}
		for (const auto child : shapeRoot.children) {
			if (child >= 1) {
				fused.branches[0].children.push_back(child + offset - 1);
			}
		}

		// Reaction spells have native Fire handlers which reject a root tap.
		// The partner supplies the event. Never send a trigger marker to the
		// VM as an ordinary damage effect or charge a second root cast.
        auto list = Entries(fused.branches.front());
        const auto reaction = [](const auto& e) { return Targeting::IsTriggerSpell(e.spell); };
        if (list.size() > 1 && std::ranges::any_of(list, reaction) &&
            !std::ranges::any_of(list, [](const auto& e) {
                return e.spell && e.spell->HasKeywordString(Targeting::kLobbingGrenadeKeyword);
            })) {
            auto lead = std::ranges::find_if_not(list, reaction);
            if (lead != list.end()) {
                std::rotate(list.begin(), lead, lead + 1);
                const auto& primary = list.front();
                const bool self = primary.recipe ? primary.recipe->delivery == "self" : Targeting::IsSelfSpell(primary.spell);
                const auto kind = Behaviour::AuraOf(primary.spell) != Behaviour::Aura::None ?
                    TriggerKind::kOnDamaged : (self ? TriggerKind::kOnCast : TriggerKind::kImpact);
                const auto& triggers = Config::Get().Triggers();
                const auto event = std::ranges::find_if(triggers, [kind](const auto& t) {
                    return t.kind == kind && !t.nova;
                });
                if (event == triggers.end()) {
                    fused.valid = false;
                    fused.error = "no event registered for composite reaction";
                    return fused;
                }
                std::vector<Entry> reactions;
                for (const auto& e : list) if (reaction(e)) Append(reactions, e);
                std::erase_if(list, reaction);
                Assign(fused.branches.front(), list);
                for (const auto& e : reactions) {
                    Grid::Branch child;
                    Assign(child, {e});
                    child.triggerIndex = static_cast<std::int32_t>(event - triggers.begin());
                    const auto& origin = e.spell == delivery ? shapeRoot : a_element.branches.front();
                    child.school = origin.school;
                    child.label = origin.label;
                    child.material = origin.material;
                    child.shot = origin.shot;
                    child.projectiles = origin.projectiles;
                    fused.branches.front().children.push_back(fused.branches.size());
                    fused.branches.push_back(std::move(child));
                }
            }
        }

		// Combined capacity drives fusion load and essence scaling.

		return fused;
	}

	std::string DescribeMutation()
	{
		const auto fused = Mutate();
		if (!fused.valid) {
			return fused.error;
		}
		return Grid::Describe(fused);
	}

	std::string DescribeBindings()
	{
		const auto& cfg = Config::Get();
		std::string out = "hold ";
		out += Input::Name(cfg.ModifierKey());
		out += " to fuse, +";
		out += Input::Name(cfg.SwitchKey());
		out += " to swap with the 2nd loadout";
		if (cfg.SpellPagesEnabled()) {
			out += ", hold modifier + ";
			out += Input::Name(cfg.PageKeyUp());
			out += "/";
			out += Input::Name(cfg.PageKeyLeft());
			out += "/";
			out += Input::Name(cfg.PageKeyRight());
			out += " to address offense/utility/chaos pages (in-flight stays up)";
		}
		if (cfg.FavoriteHotkeys()) {
			out += ", keys 1-";
			out += std::to_string(BankCount());
			out += " load bound A+B pairs while the Conduit is equipped";
		}
		if (cfg.TemplateHotkeysEnabled()) {
			out += ", F-keys apply bound templates";
		}
		if (!Input::Installed()) {
			out += " (input hook failed; bindings are dead)";
		}
		return out;
	}

	void Reset()
	{
		g_previewHeld = false;
		g_previewCursor = 0;
		Input::Reset();
		Input::ClearSteals();
		SpellPages::Reset();
		Spells::ResetCadence();
	}
}
