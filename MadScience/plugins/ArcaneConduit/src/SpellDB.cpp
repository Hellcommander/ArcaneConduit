#include "SpellDB.h"
#include "SpellComponents.h"
#include "SpellCraft.h"

#include <Windows.h>

#include "REX/LOG.h"

#include <nlohmann/json.hpp>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>

namespace ARC::SpellDB
{
	namespace
	{
		using json = nlohmann::json;
		namespace fs = std::filesystem;

		constexpr std::uint32_t kVersion = 1;
		constexpr std::size_t   kHeaderBytes = 32;  // magic, version, count, dirBytes, 16-byte hash

		struct State
		{
			std::unordered_map<std::string, std::string> dynamicPresets;
			bool                                   active{ false };
			std::unordered_map<std::string, Pairs>    rows;  // by INI section name
			std::vector<std::string>                  legacyForms;
			std::unordered_map<std::string, FormSpec> forms;  // by rune id
		};

		std::mutex g_lock;
		State      g_state;

		[[nodiscard]] fs::path PluginDir()
		{
			HMODULE    mod{ nullptr };
			wchar_t    buffer[MAX_PATH]{};
			static int anchor = 0;
			const auto flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
			if (::GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&anchor), &mod) && mod) {
				const auto len = ::GetModuleFileNameW(mod, buffer, static_cast<DWORD>(std::size(buffer)));
				if (len > 0 && len < std::size(buffer)) {
					return fs::path(std::wstring(buffer, len)).parent_path();
				}
			}
			return {};
		}

		[[nodiscard]] fs::path DbDir() { return PluginDir() / "ArcaneConduit" / "SpellDB"; }

		[[nodiscard]] std::optional<std::vector<std::uint8_t>> ReadFile(const fs::path& a_path)
		{
			std::ifstream in(a_path, std::ios::binary);
			if (!in) {
				return std::nullopt;
			}
			return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
		}

		template <class T>
		[[nodiscard]] T Get(const std::vector<std::uint8_t>& a_b, std::size_t a_pos)
		{
			T v{};
			std::memcpy(&v, a_b.data() + a_pos, sizeof(T));
			return v;
		}

		struct Chunk
		{
			std::string   name;
			std::uint8_t  codec{ 0 };
			std::uint32_t rows{ 0 };
			std::uint64_t offset{ 0 };
			std::uint32_t stored{ 0 };
			std::uint32_t raw{ 0 };
			std::uint32_t crc{ 0 };
			json          value;
			std::string   error;
		};

		// The whole DB as one JSON document, the shape spells.db.json has.
		[[nodiscard]] std::optional<json> ReadPack(const fs::path& a_path, int a_threads, std::string& digest)
		{
			const auto t0 = std::chrono::steady_clock::now();
			auto       file = ReadFile(a_path);
			if (!file) {
				return std::nullopt;
			}
			const auto& b = *file;
			if (b.size() < kHeaderBytes || std::memcmp(b.data(), "ACDB", 4) != 0) {
				REX::WARN("[SpellDB] {}: not a spell pack.", a_path.string());
				return std::nullopt;
			}
			const auto version = Get<std::uint32_t>(b, 4);
			const auto count = Get<std::uint32_t>(b, 8);
			const auto dirBytes = Get<std::uint32_t>(b, 12);
			if (version != kVersion) {
				REX::WARN("[SpellDB] {}: pack version {}, this build reads {}.", a_path.string(), version, kVersion);
				return std::nullopt;
			}
			if (kHeaderBytes + static_cast<std::size_t>(dirBytes) > b.size()) {
				REX::WARN("[SpellDB] {}: directory runs past the end of the file.", a_path.string());
				return std::nullopt;
			}

			std::vector<Chunk> chunks;
			chunks.reserve(count);
			std::size_t pos = kHeaderBytes;
			const auto  dirEnd = kHeaderBytes + dirBytes;
			for (std::uint32_t i = 0; i < count; ++i) {
				if (pos + 2 > dirEnd) {
					return std::nullopt;
				}
				const auto n = Get<std::uint16_t>(b, pos);
				pos += 2;
				if (pos + n + 25 > dirEnd) {
					return std::nullopt;
				}
				Chunk c;
				c.name.assign(reinterpret_cast<const char*>(b.data() + pos), n);
				pos += n;
				c.codec = b[pos];
				c.rows = Get<std::uint32_t>(b, pos + 1);
				c.offset = Get<std::uint64_t>(b, pos + 5);
				c.stored = Get<std::uint32_t>(b, pos + 13);
				c.raw = Get<std::uint32_t>(b, pos + 17);
				c.crc = Get<std::uint32_t>(b, pos + 21);
				pos += 25;
				if (c.offset + c.stored > b.size()) {
					REX::WARN("[SpellDB] {}: chunk '{}' runs past the end of the file.", a_path.string(), c.name);
					return std::nullopt;
				}
				chunks.push_back(std::move(c));
			}
			if (pos != dirEnd) {
				REX::WARN("[SpellDB] {}: directory size mismatch.", a_path.string());
				return std::nullopt;
			}

			// Each chunk inflates and decodes on its own: no shared state but
			// the chunk it owns.
			auto decode = [&b](Chunk& a_c) {
				try {
					std::vector<std::uint8_t> raw;
					const std::uint8_t*       src = b.data() + a_c.offset;
					if (a_c.codec == 1) {
						raw.resize(a_c.raw);
						uLongf outLen = a_c.raw;
						const auto rc = ::uncompress(raw.data(), &outLen, src, a_c.stored);
						if (rc != Z_OK || outLen != a_c.raw) {
							a_c.error = std::format("inflate failed ({})", rc);
							return;
						}
					} else if (a_c.codec == 0) {
						raw.assign(src, src + a_c.stored);
					} else {
						a_c.error = std::format("unknown codec {}", a_c.codec);
						return;
					}
					const auto crc = ::crc32(0L, raw.data(), static_cast<uInt>(raw.size()));
					if (raw.size() != a_c.raw || crc != a_c.crc) {
						a_c.error = "size/CRC mismatch";
						return;
					}
					a_c.value = json::from_msgpack(raw);
				} catch (const std::exception& e) {
					a_c.error = e.what();
				}
			};

			const auto hw = (std::max)(1u, std::thread::hardware_concurrency());
			auto       threads = a_threads > 0 ? static_cast<std::size_t>(a_threads) : (std::min<std::size_t>)(hw, 8);
			threads = std::clamp<std::size_t>(threads, 1, (std::max<std::size_t>)(1, chunks.size()));

			const auto t1 = std::chrono::steady_clock::now();
			if (threads == 1) {
				for (auto& c : chunks) {
					decode(c);
				}
			} else {
				std::atomic<std::size_t> next{ 0 };
				std::vector<std::jthread> pool;
				pool.reserve(threads);
				for (std::size_t t = 0; t < threads; ++t) {
					pool.emplace_back([&] {
						for (std::size_t i = next++; i < chunks.size(); i = next++) {
							decode(chunks[i]);
						}
					});
				}
			}  // jthreads join here
			const auto t2 = std::chrono::steady_clock::now();

			json        db = json::object();
			json        forms = json::array();
			std::size_t rawTotal = 0;
			for (auto& c : chunks) {
				if (!c.error.empty()) {
					REX::WARN("[SpellDB] {}: chunk '{}': {}.", a_path.string(), c.name, c.error);
					return std::nullopt;
				}
				rawTotal += c.raw;
				if (c.name == "meta") {
					for (auto& [k, v] : c.value.items()) {
						db[k] = std::move(v);
					}
				} else if (c.name.starts_with("forms/")) {
					for (auto& row : c.value["rows"]) {
						forms.push_back(std::move(row));
					}
				} else if (c.value.is_object() && c.value.contains("table") && c.value.contains("rows")) {
					db[c.name] = std::move(c.value["rows"]);
				} else {
					db[c.name] = std::move(c.value);
				}
			}
			std::stable_sort(forms.begin(), forms.end(), [](const json& a, const json& b) {
				return a.value("order", 0) < b.value("order", 0);
			});
			db["forms"] = std::move(forms);
			for (std::size_t i = 16; i < 32; ++i) digest += std::format("{:02x}", b[i]);

			const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
			REX::INFO(
				"[SpellDB] pack {}: {} chunk(s), {} KB -> {} KB; read {:.1f} ms, decode {:.1f} ms on {} thread(s), total {:.1f} ms.",
				a_path.filename().string(), chunks.size(), b.size() / 1024, rawTotal / 1024,
				ms(t0, t1), ms(t1, t2), threads, ms(t0, std::chrono::steady_clock::now()));
			return db;
		}

		[[nodiscard]] std::optional<json> ReadJson(const fs::path& a_path)
		{
			std::ifstream in(a_path, std::ios::binary);
			if (!in) {
				return std::nullopt;
			}
			try {
				const auto t0 = std::chrono::steady_clock::now();
				auto       db = json::parse(in);
				REX::INFO("[SpellDB] read {} in {:.1f} ms.", a_path.filename().string(),
					std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
				return db;
			} catch (const std::exception& e) {
				REX::WARN("[SpellDB] {}: {}", a_path.string(), e.what());
				return std::nullopt;
			}
		}

		// One field in the INI's text form: null/missing -> blank, so Config
		// applies its own default exactly as for a blank INI field.
		[[nodiscard]] std::string Text(const json& a_row, const char* a_key)
		{
			const auto it = a_row.find(a_key);
			if (it == a_row.end() || it->is_null()) {
				return {};
			}
			if (it->is_string()) {
				return it->get<std::string>();
			}
			if (it->is_boolean()) {
				return it->get<bool>() ? "1" : "0";
			}
			if (it->is_number_integer()) {
				return std::to_string(it->get<std::int64_t>());
			}
			if (it->is_number()) {
				return std::format("{}", it->get<double>());
			}
			return {};
		}

		[[nodiscard]] std::string Join(const json& a_row, std::initializer_list<const char*> a_keys)
		{
			std::string out;
			bool        first = true;
			for (const auto* k : a_keys) {
				if (!first) {
					out += '|';
				}
				first = false;
				out += Text(a_row, k);
			}
			return out;
		}

		void AddRows(State& a_s, const json& a_db, const char* a_table, const char* a_section,
			std::initializer_list<const char*> a_keys)
		{
			const auto it = a_db.find(a_table);
			if (it == a_db.end() || !it->is_array()) {
				return;
			}
			auto& out = a_s.rows[a_section];
			out.reserve(it->size());
			for (const auto& row : *it) {
				out.emplace_back(Text(row, "name"), Join(row, a_keys));
			}
		}

		[[nodiscard]] State Build(const json& a_db)
		{
			State s;
			if (auto presets = a_db.find("dynamicPresets"); presets != a_db.end() && presets->is_object()) {
				for (const auto& [id, recipe] : presets->items()) {
					if (recipe.is_array() && recipe.size() == 3 && recipe[1] == json::array() && recipe[2].is_object())
						s.dynamicPresets.emplace(id, recipe.dump());
				}
			}
			AddRows(s, a_db, "forms", "Spells", { "spellEditorID", "cost", "hazard", "material", "school", "life" });
			AddRows(s, a_db, "elements", "Elements", { "payloadSpell", "costMult", "capacity" });
			AddRows(s, a_db, "modifiers", "Modifiers",
				{ "costMult", "addSpell", "overrideSpell", "extraProjectiles", "capacity", "heatMult", "essenceMult",
					"instability", "rank" });
			AddRows(s, a_db, "triggers", "Triggers",
				{ "kind", "costMult", "delay", "repeats", "threshold", "capacity", "consume", "rank" });
			AddRows(s, a_db, "shotpatch", "ShotPatch",
				{ "material", "collisionLayer", "damageAV", "effect", "damage", "speedMult", "range", "ricochet",
					"damageMult", "lifeScale", "bounceAdd", "knockBounce", "homingBlend", "condBounce", "damageMultLo",
					"damageMultHi", "hollowBurstFrac" });
			if (const auto it = a_db.find("forms"); it != a_db.end() && it->is_array()) {
				for (const auto& row : *it) {
					FormSpec f;
					f.rune = Text(row, "rune");
					f.name = Text(row, "name");
					f.desc = Text(row, "desc");
					f.spellEditorID = Text(row, "spellEditorID");
					f.delivery = Text(row, "delivery");
					f.castType = Text(row, "castType");
					f.projectile = Text(row, "projectile");
					if (const auto ex = row.find("explosion"); ex != row.end()) {
						f.explosion = ex->is_string() ? ex->get<std::string>() : ex->dump();
					}
					f.range = row.value("range", 0.0f);
					// Arc_Rune + the behaviour keywords: what a generic template lacks.
					f.keywords.emplace_back("Arc_Rune");
					if (const auto kw = row.find("behaviorKeywords"); kw != row.end() && kw->is_array()) {
						for (const auto& k : *kw) {
							if (k.is_string() && !k.get<std::string>().empty()) {
								f.keywords.push_back(k.get<std::string>());
							}
						}
					}
					if (const auto fx = row.find("effects"); fx != row.end() && fx->is_array()) {
						for (const auto& e : *fx) {
							EffectSpec spec;
							spec.mgef = Text(e, "mgef");
							spec.magnitude = e.value("magnitude", 0.0f);
							spec.area = e.value("area", 0.0f);
							spec.duration = static_cast<std::int32_t>(e.value("duration", 0.0));
							f.effects.push_back(std::move(spec));
						}
					}
					if (!f.rune.empty()) {
						s.forms.emplace(f.rune, std::move(f));
					}
				}
			}
			if (const auto it = a_db.find("legacyForms"); it != a_db.end() && it->is_array()) {
				for (const auto& r : *it) {
					s.legacyForms.push_back(r.is_string() ? r.get<std::string>() : std::string{});
				}
			}
			s.active = !s.rows["Spells"].empty();
			return s;
		}

		[[nodiscard]] std::string_view Trim(std::string_view a_t)
		{
			constexpr std::string_view kSpace = " \t\r\n";
			const auto                 first = a_t.find_first_not_of(kSpace);
			if (first == std::string_view::npos) {
				return {};
			}
			return a_t.substr(first, a_t.find_last_not_of(kSpace) - first + 1);
		}

		[[nodiscard]] std::vector<std::string_view> Split(std::string_view a_v)
		{
			std::vector<std::string_view> out;
			std::size_t                   start = 0;
			for (;;) {
				const auto bar = a_v.find('|', start);
				out.push_back(Trim(a_v.substr(start, bar == std::string_view::npos ? std::string_view::npos : bar - start)));
				if (bar == std::string_view::npos) {
					return out;
				}
				start = bar + 1;
			}
		}

		[[nodiscard]] std::optional<float> Number(std::string_view a_t)
		{
			if (a_t.empty()) {
				return std::nullopt;
			}
			float v{};
			const auto [p, ec] = std::from_chars(a_t.data(), a_t.data() + a_t.size(), v);
			if (ec != std::errc{} || p != a_t.data() + a_t.size()) {
				return std::nullopt;
			}
			return v;
		}

		[[nodiscard]] bool SameField(std::string_view a, std::string_view b)
		{
			if (a == b) {
				return true;
			}
			const auto x = Number(a);
			const auto y = Number(b);
			return x && y && *x == *y;
		}
	}

	bool Load(bool a_enabled, int a_threads)
	{
		State next;
		SpellCraft::LoadComponents("");
		if (a_enabled) {
			const auto dir = DbDir();
			std::string digest;
			std::optional<json> db = ReadPack(dir / "spells.acdb", a_threads, digest);
			if (db) {
				if (const auto parts = ReadJson(dir / "spell_parts.json")) {
					if (SpellComponents::Apply(*db, *parts, digest))
						REX::INFO("[SpellDB] assembled {} presets from shared components.", db->at("forms").size());
					else
						REX::WARN("[SpellDB] stale or invalid spell_parts.json. Using original packed presets.");
				}
			}
			if (!db) {
				db = ReadJson(dir / "spells.db.json");
			}
			if (db) {
				try {
					next = Build(*db);
				} catch (const std::exception& e) {
					REX::WARN("[SpellDB] unusable DB: {}", e.what());
					next = {};
				}
			}
			if (next.active) {
				auto components = ReadJson(dir / "components.json");
				if (!components || !SpellCraft::LoadComponents(components->dump()))
					REX::WARN("[SpellDB] no usable component catalog; native projectile recipes disabled.");
				REX::INFO("[SpellDB] in use: {} form(s), {} element(s), {} modifier(s), {} trigger(s), {} shot patch(es), {} legacy row(s).",
					next.rows["Spells"].size(), next.rows["Elements"].size(), next.rows["Modifiers"].size(),
					next.rows["Triggers"].size(), next.rows["ShotPatch"].size(), next.legacyForms.size());
			} else {
				REX::INFO("[SpellDB] no spell DB in {}; rune tables come from ArcaneConduit.ini.", dir.string());
			}
		} else {
			REX::INFO("[SpellDB] off ([SpellDB] bEnabled=0); rune tables come from ArcaneConduit.ini.");
		}

		const std::scoped_lock lock(g_lock);
		g_state = std::move(next);
		return g_state.active;
	}

	bool Active() noexcept
	{
		return g_state.active;
	}

	const Pairs* Rows(std::string_view a_section) noexcept
	{
		if (!g_state.active) {
			return nullptr;
		}
		const auto it = g_state.rows.find(std::string(a_section));
		return it == g_state.rows.end() ? nullptr : &it->second;
	}

	std::size_t CompareWithIni(std::string_view a_section, const Pairs& a_ini)
	{
		const auto* db = Rows(a_section);
		if (!db) {
			return 0;
		}
		std::size_t diffs = 0;
		auto        note = [&](const std::string& a_text) {
			if (++diffs <= 8) {
				REX::WARN("[SpellDB] [{}] differs from the INI: {}", a_section, a_text);
			}
		};
		if (db->size() != a_ini.size()) {
			note(std::format("{} DB row(s), {} INI row(s)", db->size(), a_ini.size()));
		}
		const auto n = (std::min)(db->size(), a_ini.size());
		for (std::size_t i = 0; i < n; ++i) {
			const auto& [dk, dv] = (*db)[i];
			const auto& [ik, iv] = a_ini[i];
			if (dk != ik) {
				note(std::format("row {}: DB '{}', INI '{}'", i, dk, ik));
				continue;
			}
			const auto df = Split(dv);
			const auto inf = Split(iv);
			const auto fields = (std::max)(df.size(), inf.size());
			for (std::size_t f = 0; f < fields; ++f) {
				const auto a = f < df.size() ? df[f] : std::string_view{};
				const auto b = f < inf.size() ? inf[f] : std::string_view{};
				if (!SameField(a, b)) {
					note(std::format("'{}' field {}: DB '{}', INI '{}'", dk, f, a, b));
					break;
				}
			}
		}
		if (diffs) {
			REX::WARN("[SpellDB] [{}]: {} difference(s) from the INI.", a_section, diffs);
		} else {
			REX::INFO("[SpellDB] [{}]: {} row(s), same as the INI.", a_section, n);
		}
		return diffs;
	}

	std::string DynamicPreset(std::string_view id)
	{
		const auto it = g_state.dynamicPresets.find(std::string(id));
		return it == g_state.dynamicPresets.end() ? std::string{} : it->second;
	}

	const FormSpec* Form(std::string_view a_rune)
	{
		if (!g_state.active) {
			return nullptr;
		}
		const auto it = g_state.forms.find(std::string(a_rune));
		return it == g_state.forms.end() ? nullptr : &it->second;
	}

	std::string LegacyFormRune(std::size_t a_row)
	{
		return g_state.active && a_row < g_state.legacyForms.size() ? g_state.legacyForms[a_row] : std::string{};
	}

	std::string FormRune(std::string_view a_spellEditorID)
	{
		constexpr std::string_view kPrefix = "Arc_Spell_";
		if (a_spellEditorID.starts_with(kPrefix)) {
			a_spellEditorID.remove_prefix(kPrefix.size());
		}
		return std::format("form:{}", a_spellEditorID);
	}

	std::string ElementRune(std::string_view a_name) { return std::format("elem:{}", a_name); }
	std::string ModifierRune(std::string_view a_name) { return std::format("mod:{}", a_name); }
	std::string TriggerRune(std::string_view a_name) { return std::format("trig:{}", a_name); }
}
