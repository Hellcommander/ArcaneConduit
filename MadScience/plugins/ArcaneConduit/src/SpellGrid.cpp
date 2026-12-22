#include "SpellGrid.h"

#include "SpellCraft.h"
#include "BombCarrier.h"
#include "CraftPayload.h"
#include "Conduit.h"
#include "Config.h"
#include "DualCast.h"
#include "Targeting.h"
#include "TriggerPower.h"
#include "VolatileCorpse.h"
#include "AnchorSwing.h"
#include "SurfaceRide.h"

#include "Util/Bus.h"
#include "Util/FormLookup.h"

#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

namespace ARC::Grid
{
	namespace
	{
		// Guard rails, not balance knobs. Fun is the goal, so nothing here caps
		// how strong a spell can get -- these only stop a pathological grid from
		// hanging the game or overflowing a dispatch loop.
		constexpr std::size_t kMaxBranchDepth = 8;
		constexpr std::size_t kMaxBranches = 32;

		// Resolved rune tables, parallel to the Config vectors.
		struct ResolvedForm
		{
			RE::SpellItem* spell{ nullptr };
		};

		struct ResolvedElement
		{
			RE::SpellItem* payload{ nullptr };
		};

		struct ResolvedModifier
		{
			RE::SpellItem* addSpell{ nullptr };
			RE::SpellItem* overrideSpell{ nullptr };
		};

		std::vector<ResolvedForm>     g_forms;
		std::vector<ResolvedElement>  g_elements;
		std::vector<ResolvedModifier> g_mods;

		// One cell vector per loadout. Dimensions are shared: the Conduit has
		// one emitter array, and switching loadouts reconfigures it rather than
		// swapping it for a different-sized one.
		std::array<std::vector<Cell>, kBankCount> g_banks;
		// Relay nodes on the links between cells, kRelayDirs slots per cell
		// (see RelaySlotOf). Same lifetime and banking as g_banks.
		std::array<std::vector<Cell>, kBankCount> g_relays;
		std::size_t                               g_active{ 0 };
		std::uint32_t                             g_width{ 0 };
		std::uint32_t                             g_height{ 0 };
		bool                                      g_dirty{ false };

		// Marks the layout dirty for auto-save and tells the event bus, so
		// readers such as ConduitVisuals recompile once per change instead of
		// every frame.
		void Touched()
		{
			g_dirty = true;
			SFCF::Bus::Event e;
			e.topic = kChangedTopic;
			e.coalesce = true;
			(void)SFCF::Bus::Publish(std::move(e));
		}

		struct BankLinkage
		{
			std::uint32_t seed{ 0 };
			LinkageMode   mode{ LinkageMode::kHex };
			std::uint32_t weightSalt{ 0 };
		};

		std::array<BankLinkage, kBankCount> g_links{};

		[[nodiscard]] std::vector<Cell>& Bank()
		{
			return g_banks[g_active];
		}

		[[nodiscard]] bool InBounds(std::int32_t a_x, std::int32_t a_y)
		{
			return a_x >= 0 && a_y >= 0 &&
			       static_cast<std::uint32_t>(a_x) < g_width &&
			       static_cast<std::uint32_t>(a_y) < g_height;
		}

		[[nodiscard]] std::size_t Idx(std::int32_t a_x, std::int32_t a_y)
		{
			return static_cast<std::size_t>(a_y) * g_width + static_cast<std::size_t>(a_x);
		}

		// Pointy-top odd-r hex. Same 5x5 cells the Papyrus API already uses;
		// only which six neighbors count as connected changes.
		void HexNeighbors(std::int32_t a_x, std::int32_t a_y, std::pair<std::int32_t, std::int32_t> (&a_out)[6])
		{
			// redblobgames.com/grids/hexagons/#neighbors-offset
			if ((a_y & 1) == 0) {
				a_out[0] = { a_x + 1, a_y };
				a_out[1] = { a_x, a_y - 1 };
				a_out[2] = { a_x - 1, a_y - 1 };
				a_out[3] = { a_x - 1, a_y };
				a_out[4] = { a_x - 1, a_y + 1 };
				a_out[5] = { a_x, a_y + 1 };
			} else {
				a_out[0] = { a_x + 1, a_y };
				a_out[1] = { a_x + 1, a_y - 1 };
				a_out[2] = { a_x, a_y - 1 };
				a_out[3] = { a_x - 1, a_y };
				a_out[4] = { a_x, a_y + 1 };
				a_out[5] = { a_x + 1, a_y + 1 };
			}
		}

		// Each link is stored once, on its lower-index cell. From any cell the
		// neighbours east (0) and the two on the next row (4, 5) always have
		// a higher index in odd-r layout, so those three directions cover
		// every link exactly once.
		constexpr std::size_t kRelayDirs = 3;
		constexpr int         kForwardDir[kRelayDirs] = { 0, 4, 5 };

		[[nodiscard]] std::int32_t RelaySlotOf(std::size_t a_a, std::size_t a_b)
		{
			if (a_a == a_b || g_width == 0) {
				return -1;
			}
			const auto lo = std::min(a_a, a_b);
			const auto hi = std::max(a_a, a_b);
			const auto x = static_cast<std::int32_t>(lo % g_width);
			const auto y = static_cast<std::int32_t>(lo / g_width);
			std::pair<std::int32_t, std::int32_t> steps[6];
			HexNeighbors(x, y, steps);
			for (std::size_t k = 0; k < kRelayDirs; ++k) {
				const auto [nx, ny] = steps[kForwardDir[k]];
				if (nx < 0 || ny < 0 ||
				    static_cast<std::uint32_t>(nx) >= g_width ||
				    static_cast<std::uint32_t>(ny) >= g_height) {
					continue;
				}
				if (static_cast<std::size_t>(ny) * g_width + static_cast<std::size_t>(nx) == hi) {
					return static_cast<std::int32_t>(lo * kRelayDirs + k);
				}
			}
			return -1;
		}

		[[nodiscard]] const Cell* RelayAt(const std::vector<Cell>* a_relays, std::size_t a_a, std::size_t a_b)
		{
			if (!a_relays || a_relays->empty()) {
				return nullptr;
			}
			const auto slot = RelaySlotOf(a_a, a_b);
			if (slot < 0 || static_cast<std::size_t>(slot) >= a_relays->size()) {
				return nullptr;
			}
			const auto& r = (*a_relays)[static_cast<std::size_t>(slot)];
			return r.type == RuneType::kEmpty ? nullptr : &r;
		}

		// Sockets plus relay runes, for copy limits and the node cap. Seals
		// are left out: they cost nothing.
		[[nodiscard]] std::vector<Cell> WithRelays(const std::vector<Cell>& a_cells, const std::vector<Cell>& a_relays)
		{
			std::vector<Cell> all = a_cells;
			for (const auto& r : a_relays) {
				if (r.type != RuneType::kEmpty && r.type != RuneType::kSeal) {
					all.push_back(r);
				}
			}
			return all;
		}

		// Copies a saved bank's relays in; anything of the wrong size (a layout
		// from before relays, or another grid size) clears them instead.
		void ImportRelays(std::size_t a_bank, const std::vector<Cell>& a_relays)
		{
			const auto slots = static_cast<std::size_t>(g_width) * g_height * kRelayDirs;
			if (a_relays.size() == slots) {
				g_relays[a_bank] = a_relays;
			} else {
				g_relays[a_bank].assign(slots, Cell{});
			}
		}

		// Bounds-checks a rune index against the config table it points into. A
		// stale grid (config edited between sessions) must not index out of range.
		[[nodiscard]] bool ValidRune(RuneType a_type, std::int32_t a_index)
		{
			if (a_index < 0) {
				return false;
			}
			const auto i = static_cast<std::size_t>(a_index);
			switch (a_type) {
			case RuneType::kForm:
				return i < Config::Get().Forms().size();
			case RuneType::kElement:
				return i < Config::Get().Elements().size();
			case RuneType::kModifier:
				return i < Config::Get().Modifiers().size();
			case RuneType::kTrigger:
				return i < Config::Get().Triggers().size();
			default:
				return false;
			}
		}

		[[nodiscard]] std::uint64_t Mix64(std::uint64_t a_x)
		{
			a_x += 0x9e3779b97f4a7c15ull;
			a_x = (a_x ^ (a_x >> 30)) * 0xbf58476d1ce4e5b9ull;
			a_x = (a_x ^ (a_x >> 27)) * 0x94d049bb133111ebull;
			return a_x ^ (a_x >> 31);
		}

		[[nodiscard]] std::uint32_t Mix32(std::uint32_t a_seed, std::uint32_t a_n)
		{
			return static_cast<std::uint32_t>(
				Mix64((static_cast<std::uint64_t>(a_seed) << 32) ^ a_n));
		}

		[[nodiscard]] std::uint32_t FreshSeed()
		{
			const auto ticks = static_cast<std::uint64_t>(
				std::chrono::steady_clock::now().time_since_epoch().count());
			return static_cast<std::uint32_t>(
				Mix64(ticks ^ (static_cast<std::uint64_t>(g_active + 1) << 17)));
		}

		[[nodiscard]] RuneRank RankOf(RuneType a_type, std::int32_t a_index)
		{
			if (a_index < 0) {
				return RuneRank::kCommon;
			}
			const auto i = static_cast<std::size_t>(a_index);
			switch (a_type) {
			case RuneType::kModifier:
				if (i < Config::Get().Modifiers().size()) {
					return Config::Get().Modifiers()[i].rank;
				}
				break;
			case RuneType::kTrigger:
				if (i < Config::Get().Triggers().size()) {
					return Config::Get().Triggers()[i].rank;
				}
				break;
			default:
				break;
			}
			return RuneRank::kCommon;
		}

		[[nodiscard]] const char* RuneLabel(RuneType a_type, std::int32_t a_index)
		{
			if (a_index < 0) {
				return "rune";
			}
			const auto i = static_cast<std::size_t>(a_index);
			switch (a_type) {
			case RuneType::kModifier:
				if (i < Config::Get().Modifiers().size()) {
					return Config::Get().Modifiers()[i].displayName.c_str();
				}
				break;
			case RuneType::kTrigger:
				if (i < Config::Get().Triggers().size()) {
					return Config::Get().Triggers()[i].displayName.c_str();
				}
				break;
			default:
				break;
			}
			return "rune";
		}

		[[nodiscard]] bool IsPatternEcho(std::string_view a_name)
		{
			return a_name == "Pattern Echo";
		}

		// Grid-local Level-1 copy of the cell directly north (same x, y-1).
		// ShotPatch + addSpell graft + extraProjectiles capped. No overrideSpell
		// (that would be a delivery swap / fusion). Unique / Mythic / nested
		// Pattern Echo / forms / elements are refused.
		void ApplyPatternEcho(const std::vector<Cell>& a_cells, std::size_t a_at, Branch& a_branch)
		{
			if (!Config::Get().PatternEchoEnabled() || g_width == 0) {
				return;
			}
			const auto x = static_cast<std::int32_t>(a_at % g_width);
			const auto y = static_cast<std::int32_t>(a_at / g_width);
			if (y <= 0) {
				return;
			}
			const auto above = Idx(x, y - 1);
			if (above >= a_cells.size()) {
				return;
			}
			const auto& src = a_cells[above];
			if (src.type != RuneType::kModifier && src.type != RuneType::kTrigger) {
				return;
			}
			if (!ValidRune(src.type, src.index)) {
				return;
			}
			const auto rank = RankOf(src.type, src.index);
			if (rank == RuneRank::kUnique || rank == RuneRank::kMythic) {
				a_branch.label += " (refused ";
				a_branch.label.append(RankDisplayName(rank));
				a_branch.label += ")";
				return;
			}
			const auto i = static_cast<std::size_t>(src.index);
			if (src.type == RuneType::kModifier) {
				const auto& mod = Config::Get().Modifiers()[i];
				if (IsPatternEcho(mod.displayName)) {
					return;
				}
				if (i < g_mods.size() && g_mods[i].addSpell) {
					a_branch.spells.push_back(g_mods[i].addSpell);
				}
				const auto cap = Config::Get().PatternEchoExtraCap();
				if (mod.extraProjectiles > 0 && cap > 0) {
					a_branch.projectiles += std::min(mod.extraProjectiles, cap);
				}
				if (const auto* patch = Config::Get().FindShotPatch(mod.displayName)) {
					a_branch.shot.Merge(*patch);
				}
				a_branch.label += " ~";
				a_branch.AttachThornModifier(mod, std::min(mod.extraProjectiles, cap));
				a_branch.label += mod.displayName;
				return;
			}
			const auto& trigger = Config::Get().Triggers()[i];
			if (const auto* patch = Config::Get().FindShotPatch(trigger.displayName)) {
				a_branch.shot.Merge(*patch);
			}
			a_branch.label += " ~";
			a_branch.label += trigger.displayName;
		}

		[[nodiscard]] int HubScore(
			const Cell&     a_cell,
			std::size_t     a_idx,
			std::uint32_t   a_seed)
		{
			if (!ValidRune(a_cell.type, a_cell.index)) {
				return 0;
			}
			if (a_cell.type == RuneType::kForm) {
				return 8;
			}
			if (a_cell.type == RuneType::kElement) {
				return 1;
			}
			const auto rank = RankOf(a_cell.type, a_cell.index);
			if (a_cell.type == RuneType::kTrigger) {
				switch (rank) {
				case RuneRank::kMythic:
					return 7;
				case RuneRank::kUnique:
					return 6;
				case RuneRank::kEpic:
					return 4;
				case RuneRank::kRare:
					return 3;
				default:
					return 2;
				}
			}
			if (a_cell.type == RuneType::kModifier) {
				switch (rank) {
				case RuneRank::kMythic:
					return 7;
				case RuneRank::kUnique:
					return 5;
				case RuneRank::kEpic:
					return 3;
				case RuneRank::kRare:
					return (Mix32(a_seed, static_cast<std::uint32_t>(a_idx)) & 1u) ? 4 : 1;
				default:
					return 0;
				}
			}
			return 0;
		}

		struct LinkGraph
		{
			std::vector<std::vector<std::size_t>> adj;
			bool                                  overlay{ false };
		};

		[[nodiscard]] bool HexAdjacent(
			std::int32_t a_x,
			std::int32_t a_y,
			std::int32_t a_nx,
			std::int32_t a_ny)
		{
			std::pair<std::int32_t, std::int32_t> steps[6];
			HexNeighbors(a_x, a_y, steps);
			for (const auto& [nx, ny] : steps) {
				if (nx == a_nx && ny == a_ny) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] LinkGraph MakeGraph(
			const std::vector<Cell>& a_cells,
			std::uint32_t            a_seed,
			LinkageMode              a_mode,
			std::uint32_t            a_salt)
		{
			LinkGraph graph;
			graph.adj.resize(a_cells.size());
			if (a_seed == 0 || a_mode == LinkageMode::kHex) {
				return graph;
			}

			std::vector<std::size_t> occ;
			occ.reserve(a_cells.size());
			for (std::size_t i = 0; i < a_cells.size(); ++i) {
				if (a_cells[i].type != RuneType::kEmpty) {
					occ.push_back(i);
				}
			}
			if (occ.size() < 2) {
				return graph;
			}

			graph.overlay = true;

			struct Edge
			{
				std::size_t a{ 0 };
				std::size_t b{ 0 };
				int         weight{ 0 };
				int         hub{ 0 };
			};
			std::vector<Edge> edges;
			edges.reserve(occ.size() * occ.size() / 2);

			for (std::size_t i = 0; i < occ.size(); ++i) {
				const auto ai = occ[i];
				const auto ax = static_cast<std::int32_t>(ai % g_width);
				const auto ay = static_cast<std::int32_t>(ai / g_width);
				const auto ha = HubScore(a_cells[ai], ai, a_seed);
				for (std::size_t j = i + 1; j < occ.size(); ++j) {
					const auto bi = occ[j];
					const auto bx = static_cast<std::int32_t>(bi % g_width);
					const auto by = static_cast<std::int32_t>(bi / g_width);
					const auto hb = HubScore(a_cells[bi], bi, a_seed);
					const auto hex = HexAdjacent(ax, ay, bx, by);
					const auto jitter = static_cast<int>(
						Mix32(a_seed, static_cast<std::uint32_t>(ai * 31 + bi)) % 16u);
					int w = 200 - ha - hb + jitter;
					if (hex) {
						w -= 40;
					}
					if (a_mode == LinkageMode::kStable) {
						w = hex ? (80 - ha - hb) : (900 - ha - hb + jitter);
					}
					edges.push_back(Edge{ ai, bi, w, ha + hb });
				}
			}

			std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
				if (a.weight != b.weight) {
					return a.weight < b.weight;
				}
				return a.hub > b.hub;
			});

			std::vector<int> parent(static_cast<int>(a_cells.size()), -1);
			const auto find = [&](int x) {
				int root = x;
				while (parent[static_cast<std::size_t>(root)] >= 0) {
					root = parent[static_cast<std::size_t>(root)];
				}
				while (x != root) {
					const int next = parent[static_cast<std::size_t>(x)];
					parent[static_cast<std::size_t>(x)] = root;
					x = next < 0 ? root : next;
				}
				return root;
			};
			const auto unite = [&](std::size_t a, std::size_t b) {
				const int ia = find(static_cast<int>(a));
				const int ib = find(static_cast<int>(b));
				if (ia == ib) {
					return false;
				}
				parent[static_cast<std::size_t>(ia)] = ib;
				return true;
			};

			std::vector<char> used(edges.size(), 0);
			for (std::size_t e = 0; e < edges.size(); ++e) {
				if (unite(edges[e].a, edges[e].b)) {
					used[e] = 1;
					graph.adj[edges[e].a].push_back(edges[e].b);
					graph.adj[edges[e].b].push_back(edges[e].a);
				}
			}

			int extras = 0;
			if (a_mode == LinkageMode::kGuided) {
				extras = 2;
			} else if (a_mode == LinkageMode::kChaos) {
				int mythic = 0;
				for (const auto i : occ) {
					if (RankOf(a_cells[i].type, a_cells[i].index) == RuneRank::kMythic) {
						++mythic;
					}
				}
				extras = 4 + mythic * 2;
			}

			if (extras > 0) {
				std::vector<std::size_t> leftover;
				for (std::size_t e = 0; e < edges.size(); ++e) {
					if (!used[e]) {
						leftover.push_back(e);
					}
				}
				std::sort(leftover.begin(), leftover.end(), [&](std::size_t a, std::size_t b) {
					return edges[a].hub > edges[b].hub;
				});
				for (std::size_t n = 0; n < leftover.size() && extras > 0; ++n, --extras) {
					const auto& edge = edges[leftover[n]];
					graph.adj[edge.a].push_back(edge.b);
					graph.adj[edge.b].push_back(edge.a);
				}
			}

			for (std::size_t i = 0; i < graph.adj.size(); ++i) {
				auto& nbrs = graph.adj[i];
				std::sort(nbrs.begin(), nbrs.end());
				nbrs.erase(std::unique(nbrs.begin(), nbrs.end()), nbrs.end());
				std::sort(nbrs.begin(), nbrs.end(), [&](std::size_t a, std::size_t b) {
					const auto ka = Mix32(a_seed ^ a_salt, static_cast<std::uint32_t>(i * 17 + a));
					const auto kb = Mix32(a_seed ^ a_salt, static_cast<std::uint32_t>(i * 17 + b));
					return ka < kb;
				});
			}

			return graph;
		}

		void CollectNeighbors(
			std::int32_t              a_x,
			std::int32_t              a_y,
			const LinkGraph&          a_graph,
			const std::vector<bool>&  a_visited,
			std::vector<std::size_t>& a_out)
		{
			a_out.clear();
			const auto at = Idx(a_x, a_y);
			if (a_graph.overlay) {
				if (at >= a_graph.adj.size()) {
					return;
				}
				for (const auto ni : a_graph.adj[at]) {
					if (ni < a_visited.size() && !a_visited[ni]) {
						a_out.push_back(ni);
					}
				}
				return;
			}
			std::pair<std::int32_t, std::int32_t> steps[6];
			HexNeighbors(a_x, a_y, steps);
			for (const auto& [nx, ny] : steps) {
				if (InBounds(nx, ny) && !a_visited[Idx(nx, ny)]) {
					a_out.push_back(Idx(nx, ny));
				}
			}
		}

		[[nodiscard]] RE::SpellItem* ResolveOptional(
			const std::string& a_editorID,
			const char*        a_role,
			const std::string& a_owner)
		{
			if (a_editorID.empty()) {
				return nullptr;
			}
			auto* spell = SFCF::Forms::ByEditorID<RE::SpellItem>(a_editorID);
			if (!spell) {
				REX::WARN(
					"[Grid] '{}' {} spell '{}' not found; that part will be ignored.",
					a_owner,
					a_role,
					a_editorID);
			}
			return spell;
		}

		// A unit of work for the flow walk: one branch waiting to be traced.
		struct Segment
		{
			std::vector<std::size_t> starts;
			std::int32_t             triggerIndex{ -1 };
			std::size_t              depth{ 0 };
			std::size_t              parent{ static_cast<std::size_t>(-1) };
		};
	}

	std::uint32_t ResolveRunes()
	{
		g_forms.clear();
		g_elements.clear();
		g_mods.clear();

		std::uint32_t resolved = 0;

		for (const auto& def : Config::Get().Forms()) {
			ResolvedForm entry;
			entry.spell = SFCF::Forms::ByEditorID<RE::SpellItem>(def.spellEditorID);
			if (!entry.spell) {
				// A missing spell is a config problem, not a crash. Keep the slot
				// so grid indices stay stable, and refuse it at compile time.
				REX::WARN(
					"[Grid] form '{}' -> SPEL '{}' not found.",
					def.displayName,
					def.spellEditorID);
			} else {
				++resolved;
			}
			g_forms.push_back(entry);
		}

		for (const auto& def : Config::Get().Elements()) {
			ResolvedElement entry;
			entry.payload = ResolveOptional(def.payloadSpellEditorID, "payload", def.displayName);
			g_elements.push_back(entry);
		}

		for (const auto& def : Config::Get().Modifiers()) {
			ResolvedModifier entry;
			entry.addSpell = ResolveOptional(def.addSpellEditorID, "added", def.displayName);
			entry.overrideSpell = ResolveOptional(def.overrideSpellEditorID, "override", def.displayName);
			g_mods.push_back(entry);
		}

		REX::INFO(
			"[Grid] runes resolved: {}/{} form(s), {} element(s), {} modifier(s), {} trigger(s).",
			resolved,
			g_forms.size(),
			g_elements.size(),
			g_mods.size(),
			Config::Get().Triggers().size());

		return resolved;
	}

	std::uint32_t RuneCount(RuneType a_type)
	{
		switch (a_type) {
		case RuneType::kForm:
			return static_cast<std::uint32_t>(Config::Get().Forms().size());
		case RuneType::kElement:
			return static_cast<std::uint32_t>(Config::Get().Elements().size());
		case RuneType::kModifier:
			return static_cast<std::uint32_t>(Config::Get().Modifiers().size());
		case RuneType::kTrigger:
			return static_cast<std::uint32_t>(Config::Get().Triggers().size());
		default:
			return 0;
		}
	}

	std::string RuneName(RuneType a_type, std::int32_t a_index)
	{
		if (!ValidRune(a_type, a_index)) {
			return {};
		}
		const auto i = static_cast<std::size_t>(a_index);
		switch (a_type) {
		case RuneType::kForm:
			return Config::Get().Forms()[i].displayName;
		case RuneType::kElement:
			return Config::Get().Elements()[i].displayName;
		case RuneType::kModifier:
			return Config::Get().Modifiers()[i].displayName;
		case RuneType::kTrigger:
			return Config::Get().Triggers()[i].displayName;
		default:
			return {};
		}
	}

	RuneRank RuneRankOf(RuneType a_type, std::int32_t a_index)
	{
		return RankOf(a_type, a_index);
	}

	std::uint32_t RuneCopyLimit(RuneType a_type, std::int32_t a_index)
	{
		return RankCopyLimit(RankOf(a_type, a_index));
	}

	std::string UniquenessError(
		const std::vector<Cell>& a_live,
		const std::vector<Cell>& a_stored)
	{
		struct Hit
		{
			RuneType      type{ RuneType::kEmpty };
			std::int32_t  index{ -1 };
			std::uint32_t count{ 0 };
			RuneRank      rank{ RuneRank::kCommon };
		};
		std::vector<Hit> hits;

		const auto add = [&](const Cell& cell) {
			if (cell.type != RuneType::kModifier && cell.type != RuneType::kTrigger) {
				return;
			}
			if (!ValidRune(cell.type, cell.index)) {
				return;
			}
			for (auto& hit : hits) {
				if (hit.type == cell.type && hit.index == cell.index) {
					++hit.count;
					return;
				}
			}
			hits.push_back(Hit{
				cell.type,
				cell.index,
				1,
				RankOf(cell.type, cell.index),
			});
		};

		for (const auto& cell : a_live) {
			add(cell);
		}
		for (const auto& cell : a_stored) {
			add(cell);
		}

		std::uint32_t mythic = 0;
		for (const auto& hit : hits) {
			if (hit.rank == RuneRank::kMythic) {
				mythic += hit.count;
			}
		}
		if (mythic > 1) {
			return "Mythic — only one chaos-tier rune fits this spell";
		}

		for (const auto& hit : hits) {
			const auto limit = RankCopyLimit(hit.rank);
			if (limit == 0 || hit.count <= limit) {
				continue;
			}
			const auto copies = limit == 1 ? "copy" : "copies";
			return std::format(
				"{} is {} — only {} {} fit this spell",
				RuneLabel(hit.type, hit.index),
				RankDisplayName(hit.rank),
				limit,
				copies);
		}
		return {};
	}

	std::string UniquenessError(const std::vector<Cell>& a_cells)
	{
		return UniquenessError(a_cells, {});
	}

	void Reset(std::uint32_t a_width, std::uint32_t a_height)
	{
		g_width = a_width;
		g_height = a_height;
		for (auto& bank : g_banks) {
			bank.assign(static_cast<std::size_t>(a_width) * a_height, Cell{});
		}
		for (auto& relays : g_relays) {
			relays.assign(static_cast<std::size_t>(a_width) * a_height * kRelayDirs, Cell{});
		}
		g_links = {};
		g_active = 0;
		Touched();
	}

	void SetActiveBank(std::size_t a_bank)
	{
		if (a_bank < kBankCount) {
			g_active = a_bank;
			Touched();
		}
	}

	std::size_t ActiveBank()
	{
		return g_active;
	}

	std::uint32_t Width()
	{
		return g_width;
	}

	std::uint32_t Height()
	{
		return g_height;
	}

	bool SetCell(std::int32_t a_x, std::int32_t a_y, RuneType a_type, std::int32_t a_index)
	{
		if (!InBounds(a_x, a_y)) {
			return false;
		}
		if (a_type == RuneType::kEmpty) {
			Bank()[Idx(a_x, a_y)] = Cell{};
			Touched();
			return true;
		}
		if (!ValidRune(a_type, a_index)) {
			return false;
		}
		auto trial = Bank();
		trial[Idx(a_x, a_y)] = Cell{ a_type, a_index };
		trial = WithRelays(trial, g_relays[g_active]);
		if (!UniquenessError(trial).empty()) {
			return false;
		}
		if (Config::Get().EnforceNodeCap() && OccupiedCount(trial) > Conduit::MaxNodes()) {
			return false;
		}
		Bank()[Idx(a_x, a_y)] = Cell{ a_type, a_index };
		Touched();
		return true;
	}

	Cell GetCell(std::int32_t a_x, std::int32_t a_y)
	{
		if (!InBounds(a_x, a_y)) {
			return Cell{};
		}
		return Bank()[Idx(a_x, a_y)];
	}

	std::uint32_t OccupiedCount(const std::vector<Cell>& a_cells)
	{
		std::uint32_t n = 0;
		for (const auto& cell : a_cells) {
			if (cell.type != RuneType::kEmpty) {
				++n;
			}
		}
		return n;
	}

	std::uint32_t OccupiedCount()
	{
		return OccupiedCount(Bank());
	}

	void Clear()
	{
		auto& bank = Bank();
		bank.assign(bank.size(), Cell{});
		auto& relays = g_relays[g_active];
		relays.assign(relays.size(), Cell{});
		Touched();
	}

	std::size_t RelaySlots()
	{
		return static_cast<std::size_t>(g_width) * g_height * kRelayDirs;
	}

	std::int32_t RelaySlot(std::int32_t a_x1, std::int32_t a_y1, std::int32_t a_x2, std::int32_t a_y2)
	{
		if (!InBounds(a_x1, a_y1) || !InBounds(a_x2, a_y2)) {
			return -1;
		}
		return RelaySlotOf(Idx(a_x1, a_y1), Idx(a_x2, a_y2));
	}

	bool SetRelay(
		std::int32_t a_x1,
		std::int32_t a_y1,
		std::int32_t a_x2,
		std::int32_t a_y2,
		RuneType     a_type,
		std::int32_t a_index)
	{
		const auto slot = RelaySlot(a_x1, a_y1, a_x2, a_y2);
		auto&      relays = g_relays[g_active];
		if (slot < 0 || static_cast<std::size_t>(slot) >= relays.size()) {
			return false;
		}
		auto& at = relays[static_cast<std::size_t>(slot)];
		if (a_type == RuneType::kEmpty || a_type == RuneType::kSeal) {
			at = Cell{ a_type, -1 };
			Touched();
			return true;
		}
		if (a_type == RuneType::kForm || !ValidRune(a_type, a_index)) {
			return false;
		}
		auto trial = relays;
		trial[static_cast<std::size_t>(slot)] = Cell{ a_type, a_index };
		const auto all = WithRelays(Bank(), trial);
		if (!UniquenessError(all).empty()) {
			return false;
		}
		if (Config::Get().EnforceNodeCap() && OccupiedCount(all) > Conduit::MaxNodes()) {
			return false;
		}
		at = Cell{ a_type, a_index };
		Touched();
		return true;
	}

	Cell GetRelay(std::int32_t a_x1, std::int32_t a_y1, std::int32_t a_x2, std::int32_t a_y2)
	{
		const auto slot = RelaySlot(a_x1, a_y1, a_x2, a_y2);
		const auto& relays = g_relays[g_active];
		if (slot < 0 || static_cast<std::size_t>(slot) >= relays.size()) {
			return Cell{};
		}
		return relays[static_cast<std::size_t>(slot)];
	}

	bool RelayEnds(std::size_t a_slot, std::int32_t& a_x1, std::int32_t& a_y1, std::int32_t& a_x2, std::int32_t& a_y2)
	{
		if (g_width == 0 || a_slot >= RelaySlots()) {
			return false;
		}
		const auto lo = a_slot / kRelayDirs;
		a_x1 = static_cast<std::int32_t>(lo % g_width);
		a_y1 = static_cast<std::int32_t>(lo / g_width);
		std::pair<std::int32_t, std::int32_t> steps[6];
		HexNeighbors(a_x1, a_y1, steps);
		a_x2 = steps[kForwardDir[a_slot % kRelayDirs]].first;
		a_y2 = steps[kForwardDir[a_slot % kRelayDirs]].second;
		return InBounds(a_x2, a_y2);
	}

	std::string DescribeRelays()
	{
		std::string out;
		const auto& relays = g_relays[g_active];
		for (std::size_t slot = 0; slot < relays.size(); ++slot) {
			const auto& r = relays[slot];
			std::int32_t x1, y1, x2, y2;
			if (r.type == RuneType::kEmpty || !RelayEnds(slot, x1, y1, x2, y2)) {
				continue;
			}
			if (!out.empty()) {
				out += ';';
			}
			out += std::format("{},{},{},{},{},{}", x1, y1, x2, y2, static_cast<int>(r.type), r.index);
		}
		return out;
	}

	bool SetRelayBank(
		std::size_t  a_bank,
		std::int32_t a_x1,
		std::int32_t a_y1,
		std::int32_t a_x2,
		std::int32_t a_y2,
		RuneType     a_type,
		std::int32_t a_index)
	{
		if (a_bank >= kBankCount) {
			return false;
		}
		const auto prev = g_active;
		g_active = a_bank;
		const bool ok = SetRelay(a_x1, a_y1, a_x2, a_y2, a_type, a_index);
		g_active = prev;
		return ok;
	}

	std::string DescribeRelaysBank(std::size_t a_bank)
	{
		if (a_bank >= kBankCount) {
			return {};
		}
		const auto prev = g_active;
		g_active = a_bank;
		auto out = DescribeRelays();
		g_active = prev;
		return out;
	}

	namespace
	{
		// A trigger with nothing behind it: an energy-spending trigger (a
		// consumePercent) re-casts its parent's primary as its own branch,
		// so the condition delivers that share of the parent spell. Charged
		// the trigger's capacity like any trigger branch; no essence of its
		// own (the energy comes out of the parent's reservoir).
		void EchoParent(CompiledSpell& a_out, std::size_t a_parent, std::int32_t a_trigger)
		{
			const auto& triggers = Config::Get().Triggers();
			if (a_trigger < 0 || static_cast<std::size_t>(a_trigger) >= triggers.size() ||
				a_parent >= a_out.branches.size() || a_out.branches[a_parent].spells.empty() ||
				a_out.branches.size() >= kMaxBranches || !TriggerPower::EchoEnabled()) {
				return;
			}
			const auto& trigger = triggers[static_cast<std::size_t>(a_trigger)];
			if (trigger.consumePercent <= 0.0f || trigger.nova) {
				return;
			}
			const auto& parent = a_out.branches[a_parent];
			Branch      echo;
			echo.triggerIndex = a_trigger;
			echo.spells = { parent.spells.front() };
            if (const auto* r = CraftPayload::At(parent, 0)) echo.crafted.push_back(*r);
			echo.school = parent.school;
			echo.material = parent.material;
			echo.label = parent.label + " (echo)";
			echo.shot = parent.shot;
			if (const auto* patch = Config::Get().FindShotPatch(trigger.displayName)) {
				echo.shot.Merge(*patch);
			}
			echo.capacity = trigger.capacity;
			echo.cost = 0.0f;
			a_out.capacity += echo.capacity;
			a_out.branches.push_back(std::move(echo));
			a_out.branches[a_parent].children.push_back(a_out.branches.size() - 1);
		}
	}

	CompiledSpell CompileCells(
		const std::vector<Cell>& a_cells,
		std::uint32_t            a_seed,
		LinkageMode              a_mode,
		std::uint32_t            a_salt,
		const std::vector<Cell>* a_relays = nullptr)
	{
		CompiledSpell out;

		if (a_cells.empty()) {
			out.error = "grid not initialised";
			return out;
		}

		if (const auto uniqueErr = UniquenessError(a_cells); !uniqueErr.empty()) {
			out.error = uniqueErr;
			return out;
		}

		if (Config::Get().EnforceNodeCap()) {
			const auto used = OccupiedCount(a_cells);
			const auto cap = Conduit::MaxNodes();
			if (used > cap) {
				out.error = std::format(
					"{} opens {} nodes; this weave uses {}.",
					Conduit::RankName(),
					cap,
					used);
				return out;
			}
		}

		if (static_cast<std::uint8_t>(a_mode) > static_cast<std::uint8_t>(LinkageMode::kChaos)) {
			a_mode = LinkageMode::kHex;
		}

		const auto& cells = a_cells;

		// The root is a form on the north edge (y = 0), matching the Echoes-style
		// dock. Center is accepted as a fallback for older loadouts. Otherwise
		// the first form in scan order.
		std::size_t root = static_cast<std::size_t>(-1);
		if (g_width > 0 && g_height > 0) {
			for (std::uint32_t x = 0; x < g_width; ++x) {
				const auto north = Idx(static_cast<std::int32_t>(x), 0);
				if (north < cells.size() && cells[north].type == RuneType::kForm) {
					root = north;
					break;
				}
			}
			if (root == static_cast<std::size_t>(-1)) {
				const auto cx = static_cast<std::int32_t>(g_width / 2);
				const auto cy = static_cast<std::int32_t>(g_height / 2);
				const auto center = Idx(cx, cy);
				if (center < cells.size() && cells[center].type == RuneType::kForm) {
					root = center;
				}
			}
		}
		if (root == static_cast<std::size_t>(-1)) {
			for (std::size_t i = 0; i < cells.size(); ++i) {
				if (cells[i].type == RuneType::kForm) {
					root = i;
					break;
				}
			}
		}
		if (root == static_cast<std::size_t>(-1)) {
			out.error = "place a form rune to begin";
			return out;
		}

		const auto graph = MakeGraph(cells, a_seed, a_mode, a_salt);
		std::vector<std::size_t> nbrs;

		std::vector<bool> visited(cells.size(), false);
		// Each relay rune folds into exactly one branch: the first to reach it.
		std::vector<bool> relayUsed(a_relays ? a_relays->size() : 0, false);

		std::deque<Segment> work;
		work.push_back(Segment{ { root }, -1, 0, static_cast<std::size_t>(-1) });

		while (!work.empty()) {
			const auto item = std::move(work.front());
			work.pop_front();

			if (item.depth >= kMaxBranchDepth || out.branches.size() >= kMaxBranches) {
				// Stop expanding rather than fail the whole spell: the player
				// still gets the part of the grid that fits.
				REX::WARN("[Grid] branch limit reached; ignoring deeper runes.");
				continue;
			}

			// Trace this branch: breadth-first over occupied, unvisited cells,
			// treating trigger runes as boundaries rather than members.
			std::vector<std::size_t> segment;
			std::vector<std::size_t> boundaries;
			// Relay runes this branch reached: (slot, the cell it was reached from).
			std::vector<std::pair<std::size_t, std::size_t>> relayMembers;
			// Trigger relays: (slot, far cell where the sub-spell starts).
			std::vector<std::pair<std::size_t, std::size_t>> relayBoundaries;
			std::deque<std::size_t>  frontier(item.starts.begin(), item.starts.end());

			while (!frontier.empty()) {
				const auto at = frontier.front();
				frontier.pop_front();

				if (visited[at] || cells[at].type == RuneType::kEmpty) {
					continue;
				}
				visited[at] = true;

				if (cells[at].type == RuneType::kTrigger) {
					boundaries.push_back(at);
					continue;  // flow does not pass through; it branches
				}

				segment.push_back(at);

				const auto x = static_cast<std::int32_t>(at % g_width);
				const auto y = static_cast<std::int32_t>(at / g_width);

				// Relays on every link of this cell, including links to cells
				// already visited or empty: a rune on a relay belongs to the
				// first branch that reaches either end of its link.
				if (a_relays && !a_relays->empty()) {
					std::vector<bool> none(cells.size(), false);
					std::vector<std::size_t> linked;
					CollectNeighbors(x, y, graph, none, linked);
					for (const auto ni : linked) {
						const auto* relay = RelayAt(a_relays, at, ni);
						if (!relay || relay->type == RuneType::kSeal) {
							continue;
						}
						const auto slot = static_cast<std::size_t>(RelaySlotOf(at, ni));
						if (slot >= relayUsed.size() || relayUsed[slot] || !ValidRune(relay->type, relay->index)) {
							continue;
						}
						if (relay->type == RuneType::kTrigger) {
							// Only a link that leads somewhere new splits the
							// flow; a trigger between two cells of the same
							// branch, or facing an empty socket, does nothing.
							if (!visited[ni] && cells[ni].type != RuneType::kEmpty) {
								relayUsed[slot] = true;
								relayBoundaries.emplace_back(slot, ni);
							}
							continue;
						}
						relayUsed[slot] = true;
						relayMembers.emplace_back(slot, at);
					}
				}

				CollectNeighbors(x, y, graph, visited, nbrs);
				for (const auto ni : nbrs) {
					// A sealed link carries nothing; a trigger relay is a
					// boundary, handled above.
					if (const auto* relay = RelayAt(a_relays, at, ni);
					    relay && (relay->type == RuneType::kSeal || relay->type == RuneType::kTrigger)) {
						continue;
					}
					frontier.push_back(ni);
				}
			}

			// Relay runes fold in with the sockets: same loops, same rules.
			// `at` stays the cell the relay was reached from, for runes that
			// look at their neighbourhood (Pattern Echo).
			struct Member
			{
				Cell        cell;
				std::size_t at;
			};
			std::vector<Member> members;
			members.reserve(segment.size() + relayMembers.size());
			for (const auto at : segment) {
				members.push_back(Member{ cells[at], at });
			}
			for (const auto& [slot, from] : relayMembers) {
				members.push_back(Member{ (*a_relays)[slot], from });
			}

			// Fold the segment's runes into one branch.
			Branch branch;
			branch.triggerIndex = item.triggerIndex;

			RE::SpellItem* primary = nullptr;
			float          cost = 0.0f;
			bool           haveForm = false;
            std::optional<SpellCraft::Recipe> design;
            RE::SpellItem* recipeSource = nullptr;
            std::optional<Branch::CraftedForm> recipeEntry;

			for (const auto at : segment) {
				const auto& cell = cells[at];
                const auto i = static_cast<std::size_t>(cell.index);
                if (!ValidRune(cell.type, cell.index)) {
                    if (cell.type == RuneType::kForm && !cell.recipe.empty()) {
                        out.invalidRecipe = true;
                        out.error = "Crafted spell's preset or components are unavailable. Replace or repair the recipe.";
                        return out;
                    }
                    continue;
                }
				if (cell.type == RuneType::kForm && !haveForm) {
					haveForm = true;
					primary = g_forms[i].spell;
					cost = Config::Get().Forms()[i].essenceCost;
					branch.label = Config::Get().Forms()[i].displayName;
                    if (!cell.recipe.empty()) {
                        design = SpellCraft::Decode(cell.recipe, i);
                        if (!design || (!design->spec.spellEditorID.empty() && !primary)) {
                            out.invalidRecipe = true;
                            out.error = "Crafted spell contains an unavailable recipe or preset.";
                            return out;
                        }
                        if (design->spec.spellEditorID.empty()) primary = nullptr;
                        recipeSource = primary;
                        recipeEntry = Branch::CraftedForm{recipeSource, i, design->encoded, design->spec.delivery, 0};
                        if (design->spec.delivery=="astral" && (item.depth || !boundaries.empty() ||
                            !relayBoundaries.empty() || members.size()!=1 || !out.branches.empty())) {
                            out.invalidRecipe=true;
                            out.error="Astral Fire needs a standalone form. Set its lobes in the spell designer.";
                            return out;
                        }
                        if (!design->bomb.empty()) {
                            if (item.depth || !boundaries.empty() || !relayBoundaries.empty() ||
                                members.size()!=1 || !out.branches.empty()) {
                                out.invalidRecipe=true;
                                out.error="Use the bomb stack as a standalone form without extra runes or triggers.";
                                return out;
                            }
                            const int rank=BombCarrier::Rank(BombCarrier::Tier(design->bomb),design->throwMode);
                            if (Conduit::Rank()<static_cast<unsigned>(rank)) {
                                out.invalidRecipe=true;
                                out.error="Bomb throw requires Conduit rank "+std::to_string(rank);
                                return out;
                            }
                        }
                        cost = design->cost;
                        branch.label = design->spec.name;
                    }
                    branch.material = Config::Get().Forms()[i].material;
					branch.school = Config::Get().Forms()[i].school;
                    if (design && !design->school.empty()) {
                        branch.school = design->school;
                        branch.material = design->material;
                        branch.projectiles = design->count;
                        if (design->bounces) {
                            branch.shot.ricochet = true;
                            branch.shot.bounceAdd = static_cast<float>(design->bounces);
                        }
                        if (design->seeking) branch.shot.homingBlend = design->seeking / 100.0f;
                        if (design->speed != 100) branch.shot.speedMult = design->speed / 100.0f;
                        if (design->scale != 100) branch.shot.scale = design->scale / 100.0f;
                        out.heatMultiplier *= design->heat;
                    }
					branch.anchorSwing = (!design || !design->spec.spellEditorID.empty()) &&
                        Config::Get().Forms()[i].displayName == AnchorSwing::kFormName;
				}
			}

			// Elements stack by design, so every one on the branch contributes a
			// payload and multiplies the cost.
			for (const auto& member : members) {
				const auto& cell = member.cell;
				if (cell.type != RuneType::kElement || !ValidRune(cell.type, cell.index)) {
					continue;
				}
				const auto i = static_cast<std::size_t>(cell.index);
				cost *= Config::Get().Elements()[i].costMultiplier;
				if (g_elements[i].payload) {
					branch.spells.push_back(g_elements[i].payload);
				}
				branch.label += branch.label.empty() ? "" : " ";
				branch.label += Config::Get().Elements()[i].displayName;
			}

			for (const auto& member : members) {
				const auto& cell = member.cell;
				const auto  at = member.at;
				if (cell.type != RuneType::kModifier || !ValidRune(cell.type, cell.index)) {
					continue;
				}
				const auto  i = static_cast<std::size_t>(cell.index);
				const auto& mod = Config::Get().Modifiers()[i];
				cost *= mod.costMultiplier;
				branch.capacity += mod.capacity;
				// Drawbacks are a property of the loadout rather than of one
				// branch: a leaking heat sink cooks the whole weapon, not the
				// half of the grid it happens to sit in. They compound, so two
				// leaky runes are worse than one and the player can feel it.
				out.heatMultiplier *= mod.heatMultiplier;
				out.essenceMultiplier *= mod.essenceMultiplier;
				out.instability += mod.instability;
				if (g_mods[i].overrideSpell) {
					primary = g_mods[i].overrideSpell;
				}
				if (g_mods[i].addSpell) {
					branch.spells.push_back(g_mods[i].addSpell);
				}
				// Projectile counts add across modifiers, so stacking two that
				// each grant one extra gives three in total.
				branch.projectiles += mod.extraProjectiles;
				branch.AttachThornModifier(mod, mod.extraProjectiles);
				if (const auto* patch = Config::Get().FindShotPatch(mod.displayName)) {
					branch.shot.Merge(*patch);
				}
				branch.label += " +";
				branch.label += mod.displayName;
				if (mod.displayName == "Recall Automate") {
					branch.recallAutomate = true;
				}
				if (mod.displayName == "Charged Frostshard") {
					branch.chargedFrostshard = true;
				}
				if (mod.displayName == "Familiar Relay") {
					branch.familiarCarrier = true;
				}
				if (mod.displayName == "Familiar Pounce") {
					branch.familiarPounce = true;
				}
				if (mod.displayName == VolatileCorpse::kRuneName) {
					branch.volatileCorpse = true;
				}
				if (mod.displayName == SurfaceRide::kRuneName) {
					branch.surfaceRide = true;
				}
				if (mod.displayName == SurfaceRide::kSpikeRuneName) {
					branch.spikeWave = true;
				}
				if (mod.displayName == SurfaceRide::kTorrentRuneName) {
					branch.emberTorrent = true;
				}
				if (mod.displayName == SurfaceRide::kVinesRuneName) {
					branch.livingVines = true;
				}
				if (IsPatternEcho(mod.displayName)) {
					ApplyPatternEcho(cells, at, branch);
				}
			}

			if (item.triggerIndex >= 0 &&
				static_cast<std::size_t>(item.triggerIndex) < Config::Get().Triggers().size()) {
				const auto& trigger = Config::Get().Triggers()[static_cast<std::size_t>(item.triggerIndex)];
				cost *= trigger.costMultiplier;
				// Charged to the branch the trigger creates, so a trigger wired
				// to nothing -- which spawns no branch -- costs nothing either.
				branch.capacity += trigger.capacity;
				if (const auto* patch = Config::Get().FindShotPatch(trigger.displayName)) {
					branch.shot.Merge(*patch);
				}
			}

			// The primary goes first so the delivery lands before its payloads.
            if (recipeEntry) {
                // A shape override may supply the leading static delivery, but
                // the crafted effect must remain present as its own payload.
                branch.spells.insert(branch.spells.begin(), recipeSource);
                if (primary && primary != recipeSource) {
                    branch.spells.insert(branch.spells.begin(), primary);
                    recipeEntry->slot = 1;
                }
                branch.crafted.push_back(std::move(*recipeEntry));
            } else if (primary) {
                branch.spells.insert(branch.spells.begin(), primary);
            }

			// Bounce delivery arms the gun PMIS for the grenade bounce path.
			// Flight.cpp still hops simulated rounds between bodies; this flag
			// is what makes the live engine projectile bounce off world geometry.
			for (auto* spell : branch.spells) {
				if (spell && spell->HasKeywordString(Targeting::kBounceKeyword)) {
					branch.shot.ricochet = true;
					break;
				}
			}

			branch.cost = std::max(0.0f, cost);
			out.capacity += branch.capacity;
			out.totalCost += branch.cost;
			out.branches.push_back(std::move(branch));
			const auto self = out.branches.size() - 1;
            if (design && !design->follow.empty()) {
                auto& origin = out.branches[self];
                Branch follow;
                follow.customTrigger = design->trigger;
                follow.capacity = design->trigger.capacity;
                follow.school = origin.school;
                follow.material = origin.material;
                follow.label = "Follow-up";
                follow.crafted = origin.crafted;
                follow.crafted.front().recipe = design->follow;
                follow.crafted.front().delivery = design->followDelivery;
                // The follow-up from scratch is independent of the parent shape.
                follow.crafted.front().source = nullptr;
                follow.crafted.front().slot = 0;
                follow.spells = { nullptr };
                out.capacity += follow.capacity;
                origin.children.push_back(out.branches.size());
                out.branches.push_back(std::move(follow));
            }
			if (item.parent != static_cast<std::size_t>(-1)) {
				out.branches[item.parent].children.push_back(self);
			}

			// Each boundary trigger spawns a child branch from the cells beyond it.
			for (const auto at : boundaries) {
				const auto x = static_cast<std::int32_t>(at % g_width);
				const auto y = static_cast<std::int32_t>(at / g_width);

				CollectNeighbors(x, y, graph, visited, nbrs);
				std::vector<std::size_t> starts = nbrs;
				if (starts.empty()) {
					// Wired to nothing: an energy-spending trigger echoes its
					// parent's primary at the share it takes (Echoes-style
					// "X% of the spell when the condition hits"); anything else
					// does nothing, as before.
					EchoParent(out, self, cells[at].index);
					continue;
				}
				work.push_back(Segment{ std::move(starts), cells[at].index, item.depth + 1, self });
			}
			for (const auto& [slot, far] : relayBoundaries) {
				if (visited[far]) {
					continue;  // the flow reached it another way first
				}
				work.push_back(Segment{ { far }, (*a_relays)[slot].index, item.depth + 1, self });
			}
		}

		// A grid that produces no castable spell is a mistake worth surfacing,
		// not a silent no-op.
		if (out.branches.empty() || out.branches[0].spells.empty()) {
			out.error = "the form rune's spell could not be resolved";
			return out;
		}

		// A drawback stack that reads as more than certain is meaningless, and
		// clamping here keeps every consumer from having to.
		out.instability = std::clamp(out.instability, 0.0f, 1.0f);
		int mythic = 0;
		for (const auto& cell : cells) {
			if (RankOf(cell.type, cell.index) == RuneRank::kMythic) {
				++mythic;
			}
		}
		if (a_relays) {
			for (const auto& cell : *a_relays) {
				if (RankOf(cell.type, cell.index) == RuneRank::kMythic) {
					++mythic;
				}
			}
		}
		if (mythic > 0) {
			out.instability = std::clamp(out.instability + 0.08f * static_cast<float>(mythic), 0.0f, 1.0f);
		}
		if (a_mode == LinkageMode::kChaos) {
			out.instability = std::clamp(out.instability + 0.04f, 0.0f, 1.0f);
		}
		if (a_salt != 0) {
			out.instability = std::clamp(
				out.instability + static_cast<float>(Mix32(a_seed, a_salt) % 31u) / 1000.0f,
				0.0f,
				1.0f);
		}
		// Conservation: a compiled loadout cannot mint essence. Drawback
		// stacking may zero a bill; it must not go negative.
		out.totalCost = std::max(0.0f, out.totalCost);

		out.valid = true;
		return out;
	}

	CompiledSpell CompileBank(std::size_t a_bank)
	{
		if (a_bank >= kBankCount) {
			CompiledSpell out;
			out.error = "no such loadout";
			return out;
		}
		const auto& link = g_links[a_bank];
		return CompileCells(g_banks[a_bank], link.seed, link.mode, link.weightSalt, &g_relays[a_bank]);
	}

	CompiledSpell Compile()
	{
		return CompileBank(g_active);
	}

	SafetyCaps MeasureCaps(const LayoutSnapshot& a_layout)
	{
		SafetyCaps caps;
		if (a_layout.width != g_width || a_layout.height != g_height) {
			return caps;
		}

		const auto& cfg = Config::Get();
		const auto  cells = static_cast<std::size_t>(g_width) * static_cast<std::size_t>(g_height);

		for (std::size_t b = 0; b < kBankCount; ++b) {
			if (a_layout.banks[b].size() != cells) {
				continue;
			}

			float triggerCap = 0.0f;
			for (const auto& cell : a_layout.banks[b]) {
				if (cell.type != RuneType::kTrigger || !ValidRune(cell.type, cell.index)) {
					continue;
				}
				triggerCap += cfg.Triggers()[static_cast<std::size_t>(cell.index)].capacity;
			}
			for (const auto& cell : a_layout.relays[b]) {
				if (cell.type != RuneType::kTrigger || !ValidRune(cell.type, cell.index)) {
					continue;
				}
				triggerCap += cfg.Triggers()[static_cast<std::size_t>(cell.index)].capacity;
			}

			const auto compiled = CompileCells(
				a_layout.banks[b],
				a_layout.linkSeeds[b],
				static_cast<LinkageMode>(a_layout.linkModes[b]),
				a_layout.weightSalts[b],
				a_layout.relays[b].size() == RelaySlots() ? &a_layout.relays[b] : nullptr);
			if (!compiled.valid) {
				caps.triggerCapacity = std::max(caps.triggerCapacity, std::max(0.0f, triggerCap));
				continue;
			}

			const float essence = compiled.totalCost * std::max(0.0f, compiled.essenceMultiplier);
			caps.capacity = std::max(caps.capacity, std::max(0.0f, compiled.capacity));
			caps.essence = std::max(caps.essence, essence);
			caps.instability = std::max(caps.instability, compiled.instability);
			caps.triggerCapacity = std::max(caps.triggerCapacity, std::max(0.0f, triggerCap));
			caps.arcane = std::max(caps.arcane, essence);
		}

		caps.durability = std::max(1.0f, caps.arcane * cfg.ConstructDurabilityPerEssence());
		if (caps.arcane <= 0.0f && caps.capacity <= 0.0f) {
			caps.durability = 0.0f;
		}
		caps.energy = 0.0f;
		return caps;
	}

	SafetyCaps MeasureCaps()
	{
		return MeasureCaps(ExportLayout());
	}

	CompiledSpell CompileLayoutBank(const LayoutSnapshot& a_layout, std::size_t a_bank)
	{
		CompiledSpell out;
		if (a_bank >= kBankCount) {
			out.error = "no such loadout";
			return out;
		}
		if (a_layout.width != g_width || a_layout.height != g_height) {
			out.error = "template grid size does not match the Conduit array";
			return out;
		}
		const auto cells = static_cast<std::size_t>(g_width) * static_cast<std::size_t>(g_height);
		if (a_layout.banks[a_bank].size() != cells) {
			out.error = "bank size mismatch";
			return out;
		}
		const auto& relays = a_layout.relays[a_bank];
		return CompileCells(
			a_layout.banks[a_bank],
			a_layout.linkSeeds[a_bank],
			static_cast<LinkageMode>(a_layout.linkModes[a_bank]),
			a_layout.weightSalts[a_bank],
			relays.size() == RelaySlots() ? &relays : nullptr);
	}

	std::string DescribeCaps(const SafetyCaps& a_caps)
	{
		if (a_caps.capacity <= 0.0f && a_caps.essence <= 0.0f &&
		    a_caps.triggerCapacity <= 0.0f && a_caps.arcane <= 0.0f) {
			return {};
		}
		return std::format(
			"{:.0f} cap · {:.0f} essence · {:.2f} instab · {:.0f} trig cap · {:.0f} dur · {:.0f} arcane",
			a_caps.capacity,
			a_caps.essence,
			a_caps.instability,
			a_caps.triggerCapacity,
			a_caps.durability,
			a_caps.arcane);
	}

	std::string Describe()
	{
		return Describe(Compile());
	}

	std::string DescribeBank(std::size_t a_bank)
	{
		return Describe(CompileBank(a_bank));
	}

	std::string Describe(const CompiledSpell& a_spell)
	{
		const auto& compiled = a_spell;
		if (!compiled.valid) {
			return compiled.error;
		}

		std::string out = compiled.branches[0].label;
		for (std::size_t i = 1; i < compiled.branches.size(); ++i) {
			const auto& branch = compiled.branches[i];
			out += " -> ";
			if (branch.triggerIndex >= 0 &&
				static_cast<std::size_t>(branch.triggerIndex) < Config::Get().Triggers().size()) {
				out += "[";
				out += Config::Get().Triggers()[static_cast<std::size_t>(branch.triggerIndex)].displayName;
				out += "] ";
			}
			out += branch.label.empty() ? "(nothing)" : branch.label;
		}

		out += " (";
		out += std::to_string(static_cast<int>(compiled.totalCost + 0.5f));
		out += " essence, ";
		out += std::to_string(static_cast<int>(compiled.capacity + 0.5f));
		out += " capacity)";
		return out;
	}

	void MarkDirty()
	{
		Touched();
	}

	bool IsDirty()
	{
		return g_dirty;
	}

	void ClearDirty()
	{
		g_dirty = false;
	}

	LayoutSnapshot ExportLayout()
	{
		LayoutSnapshot snap;
		snap.width = g_width;
		snap.height = g_height;
		snap.activeBank = g_active;
		snap.storedBank = DualCast::Stored();
		snap.banks = g_banks;
		snap.relays = g_relays;
		for (std::size_t b = 0; b < kBankCount; ++b) {
			snap.linkSeeds[b] = g_links[b].seed;
			snap.linkModes[b] = static_cast<std::uint8_t>(g_links[b].mode);
			snap.weightSalts[b] = g_links[b].weightSalt;
		}
		return snap;
	}

	bool ImportLayout(const LayoutSnapshot& a_layout, bool a_allBanks)
	{
		if (a_layout.width != g_width || a_layout.height != g_height) {
			return false;
		}
		const auto cells = static_cast<std::size_t>(g_width) * static_cast<std::size_t>(g_height);
		if (a_allBanks) {
			for (std::size_t b = 0; b < kBankCount; ++b) {
				if (a_layout.banks[b].size() != cells) {
					return false;
				}
				g_banks[b] = a_layout.banks[b];
				ImportRelays(b, a_layout.relays[b]);
				g_links[b].seed = a_layout.linkSeeds[b];
				g_links[b].weightSalt = a_layout.weightSalts[b];
				const auto mode = a_layout.linkModes[b];
				g_links[b].mode = mode <= static_cast<std::uint8_t>(LinkageMode::kChaos)
					? static_cast<LinkageMode>(mode)
					: LinkageMode::kHex;
			}
			if (a_layout.activeBank < kBankCount) {
				g_active = a_layout.activeBank;
			}
		} else if (g_active < kBankCount) {
			if (a_layout.banks[g_active].size() != cells) {
				return false;
			}
			g_banks[g_active] = a_layout.banks[g_active];
			ImportRelays(g_active, a_layout.relays[g_active]);
			g_links[g_active].seed = a_layout.linkSeeds[g_active];
			g_links[g_active].weightSalt = a_layout.weightSalts[g_active];
			const auto mode = a_layout.linkModes[g_active];
			g_links[g_active].mode = mode <= static_cast<std::uint8_t>(LinkageMode::kChaos)
				? static_cast<LinkageMode>(mode)
				: LinkageMode::kHex;
		}
		Touched();
		return true;
	}

	std::int32_t RecipeColumn(std::size_t bank)
    {
        if (InBounds(2,0) && GetCellBank(bank,1,0).type == RuneType::kEmpty &&
            !GetCellBank(bank,2,0).recipe.empty()) return 2;
        return 1;
    }

    bool SetRecipe(std::size_t bank, std::size_t form, const std::string& recipe)
    {
        if (bank >= kBankCount || !InBounds(1, 0) || form >= Config::Get().Forms().size()) return false;
        const auto decoded = SpellCraft::Decode(recipe, form);
        if (!decoded) return false;
        const auto at = Idx(RecipeColumn(bank), 0);
        auto trial = g_banks[bank];
        if (at >= trial.size()) return false;
        trial[at] = Cell{ RuneType::kForm, static_cast<std::int32_t>(form), decoded->encoded };
        const auto occupied = WithRelays(trial, g_relays[bank]);
        if (!UniquenessError(occupied).empty()) return false;
        if (Config::Get().EnforceNodeCap() && OccupiedCount(occupied) > Conduit::MaxNodes()) return false;
        g_banks[bank][at] = std::move(trial[at]);
        Touched();
        return true;
    }

    bool SetCellBank(
		std::size_t  a_bank,
		std::int32_t a_x,
		std::int32_t a_y,
		RuneType     a_type,
		std::int32_t a_index)
	{
		if (a_bank >= kBankCount) {
			return false;
		}
		const auto prev = g_active;
		g_active = a_bank;
		const bool ok = SetCell(a_x, a_y, a_type, a_index);
		g_active = prev;
		return ok;
	}

	Cell GetCellBank(std::size_t a_bank, std::int32_t a_x, std::int32_t a_y)
	{
		if (a_bank >= kBankCount || !InBounds(a_x, a_y)) {
			return Cell{};
		}
		return g_banks[a_bank][Idx(a_x, a_y)];
	}

	void ClearBank(std::size_t a_bank)
	{
		if (a_bank >= kBankCount) {
			return;
		}
		const auto cells = static_cast<std::size_t>(g_width) * static_cast<std::size_t>(g_height);
		g_banks[a_bank].assign(cells, Cell{});
		g_relays[a_bank].assign(cells * kRelayDirs, Cell{});
		Touched();
	}

	void RerollLinks()
	{
		auto& link = g_links[g_active];
		link.mode = LinkageMode::kGuided;
		link.seed = FreshSeed();
		link.weightSalt = 0;
		Touched();
	}

	void ShuffleWeights()
	{
		auto& link = g_links[g_active];
		if (link.mode == LinkageMode::kHex || link.seed == 0) {
			link.mode = LinkageMode::kGuided;
			link.seed = FreshSeed();
		}
		link.weightSalt = FreshSeed();
		Touched();
	}

	void RebuildTopology()
	{
		auto& link = g_links[g_active];
		if (link.mode == LinkageMode::kHex) {
			link.mode = LinkageMode::kGuided;
		}
		link.seed = FreshSeed();
		link.weightSalt = 0;
		Touched();
	}

	void ChaosReroll()
	{
		auto& link = g_links[g_active];
		link.mode = LinkageMode::kChaos;
		link.seed = FreshSeed();
		link.weightSalt = 0;
		Touched();
	}

	void StableReroll()
	{
		auto& link = g_links[g_active];
		link.mode = LinkageMode::kStable;
		link.seed = FreshSeed();
		link.weightSalt = 0;
		Touched();
	}

	void ClearLinkage()
	{
		g_links[g_active] = {};
		Touched();
	}

	bool SetLinkMode(LinkageMode a_mode)
	{
		if (static_cast<std::uint8_t>(a_mode) > static_cast<std::uint8_t>(LinkageMode::kChaos)) {
			return false;
		}
		auto& link = g_links[g_active];
		link.mode = a_mode;
		if (a_mode == LinkageMode::kHex) {
			link.seed = 0;
			link.weightSalt = 0;
		} else if (link.seed == 0) {
			link.seed = FreshSeed();
		}
		Touched();
		return true;
	}

	LinkageMode GetLinkMode()
	{
		return g_links[g_active].mode;
	}

	std::uint32_t GetLinkSeed()
	{
		return g_links[g_active].seed;
	}

	std::uint32_t GetWeightSalt()
	{
		return g_links[g_active].weightSalt;
	}
}
