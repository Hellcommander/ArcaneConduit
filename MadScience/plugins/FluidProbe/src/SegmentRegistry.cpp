#include "SegmentRegistry.h"
#include "SegmentHardness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/T/TESModel.h"
#include "RE/T/TESObjectREFR.h"
#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <system_error>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace FLP::Seg
{
	namespace
	{
		constexpr std::size_t kMaxSegs = 256;
		constexpr int         kMaxDepth = 16;
		constexpr std::size_t kMaxVisit = 768;

		using json = nlohmann::json;
		namespace fs = std::filesystem;

		std::mutex                                              g_mutex;
		std::unordered_map<std::uint32_t, std::vector<Record>> g_objects;
		std::unordered_map<std::uint32_t, json>                g_overlays;
		std::unordered_set<std::uint32_t>                      g_scanned;
		float                                                  g_defaultHP{ 40.0f };
		bool                                                   g_discoverOnLoad{ true };
		bool                                                   g_discoverActors{ true };
		std::atomic<std::uint64_t>                             g_logged{ 0 };

		[[nodiscard]] std::string LowerCopy(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::string_view NodeName(RE::NiAVObject* a_obj)
		{
			if (!a_obj || !a_obj->name.c_str()) {
				return {};
			}
			return a_obj->name.c_str();
		}

		[[nodiscard]] bool ContainsFold(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			const auto h = LowerCopy(a_hay);
			return h.find(LowerCopy(a_needle)) != std::string::npos;
		}

		[[nodiscard]] bool StartsFold(std::string_view a_name, std::string_view a_prefix)
		{
			if (a_name.size() < a_prefix.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_prefix.size(); ++i) {
				const auto a = static_cast<char>(std::tolower(static_cast<unsigned char>(a_name[i])));
				const auto b = static_cast<char>(std::tolower(static_cast<unsigned char>(a_prefix[i])));
				if (a != b) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] std::string InferGroup(std::string_view a_name, const Tags& a_tags)
		{
			if (!a_tags.group.empty()) {
				return a_tags.group;
			}
			auto take = [&](std::string_view a_prefix) -> std::string {
				if (!StartsFold(a_name, a_prefix)) {
					return {};
				}
				auto rest = a_name.substr(a_prefix.size());
				const auto cut = rest.find_first_of(";:");
				if (cut != std::string_view::npos) {
					rest = rest.substr(0, cut);
				}
				return LowerCopy(rest);
			};
			if (auto g = take("DamageGroup_"); !g.empty()) {
				return g;
			}
			return take("Group_");
		}

		[[nodiscard]] std::string StemOf(std::string path)
		{
			for (auto& c : path) {
				if (c == '/') {
					c = '\\';
				}
			}
			const auto slash = path.find_last_of('\\');
			if (slash != std::string::npos) {
				path.erase(0, slash + 1);
			}
			const auto dot = path.find_last_of('.');
			if (dot != std::string::npos && dot > 0) {
				path.erase(dot);
			}
			return path;
		}

		[[nodiscard]] std::string ModelPath(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return {};
			}
			// Not GetTESModel(): that virtual slot (0xAF) calls a different function on
			// 1.16.244 and wrote through null. RTTI-cast the base form instead.
			const auto base = a_ref->GetBaseObject();
			if (auto* model = base ? starfield_cast<RE::TESModel*>(base.get()) : nullptr; model && model->model.c_str()) {
				return model->model.c_str();
			}
			return {};
		}

		void OverlayJson(Record& a_rec, const json& a_j)
		{
			auto str = [&](const char* a_key) -> std::string {
				if (!a_j.contains(a_key) || !a_j[a_key].is_string()) {
					return {};
				}
				return a_j[a_key].get<std::string>();
			};
			if (const auto id = str("id"); !id.empty()) {
				a_rec.key = LowerCopy(id);
			}
			if (const auto node = str("node"); !node.empty()) {
				a_rec.nodeName = node;
			}
			const auto mat = str("mat").empty() ? str("material") : str("mat");
			if (!mat.empty()) {
				std::uint32_t nid = 0;
				const auto [ptr, ec] = std::from_chars(mat.data(), mat.data() + mat.size(), nid);
				if (ec == std::errc{} && ptr == mat.data() + mat.size()) {
					a_rec.material = nid;
					a_rec.hasMat = true;
				} else {
					a_rec.material = MaterialFromName(LowerCopy(mat));
					a_rec.hasMat = a_rec.material != 0;
				}
			}
			if (a_j.contains("hp") && a_j["hp"].is_number()) {
				a_rec.hp = std::max(0.0f, a_j["hp"].get<float>());
			}
			if (a_j.contains("hardness")) {
				const auto& hardness = a_j["hardness"];
				if (hardness.is_number()) {
					a_rec.hardness = Hardness::Normalize(hardness.get<float>(), a_rec.hardness);
				} else if (hardness.is_null()) {
					// A runtime overlay can explicitly remove authored hardness.
					a_rec.hardness = Hardness::kNeutral;
				}
			}
			const auto threshold = [&](const char* key, std::optional<float>& value, float low, float high) {
				if (!a_j.contains(key)) return;
				const auto& field = a_j[key];
				if (field.is_null()) {
					value.reset();
				} else if (field.is_number()) {
					const float v = field.get<float>();
					if (std::isfinite(v)) value = std::clamp(v, low, high);
				}
			};
			threshold("speed", a_rec.minWearSpeed, 0.f, 5000.f);
			threshold("heatC", a_rec.minWearHeatC, -273.15f, 10000.f);
			if (a_j.contains("impulse") && a_j["impulse"].is_number()) {
				a_rec.impulse = std::max(0.0f, a_j["impulse"].get<float>());
			}
			if (a_j.contains("crack") && a_j["crack"].is_number()) {
				a_rec.crack = std::clamp(a_j["crack"].get<float>(), 0.0f, 1.0f);
			}
			if (a_j.contains("radius") && a_j["radius"].is_number()) {
				a_rec.radius = std::max(0.0f, a_j["radius"].get<float>());
			}
			if (a_j.contains("drip") && a_j["drip"].is_number()) {
				a_rec.drip = std::max(0.0f, a_j["drip"].get<float>());
			}
			if (a_j.contains("chaindmg") && a_j["chaindmg"].is_number()) {
				a_rec.chainDmg = a_j["chaindmg"].get<float>();
			} else if (a_j.contains("chainhp") && a_j["chainhp"].is_number()) {
				a_rec.chainDmg = a_j["chainhp"].get<float>();
			}
			auto parseMatField = [&](const char* a_key, std::uint32_t& a_out, bool& a_has) {
				const auto s = str(a_key);
				if (s.empty()) {
					return;
				}
				std::uint32_t nid = 0;
				const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), nid);
				if (ec == std::errc{} && ptr == s.data() + s.size()) {
					a_out = nid;
					a_has = true;
				} else {
					const auto v = LowerCopy(s);
					a_out = MaterialFromName(v);
					a_has = a_out != 0 || v == "water" || v == "coolant";
				}
			};
			parseMatField("weak", a_rec.weak, a_rec.hasWeak);
			if (!a_rec.hasWeak) {
				parseMatField("vuln", a_rec.weak, a_rec.hasWeak);
			}
			parseMatField("resist", a_rec.resist, a_rec.hasResist);
			if (!a_rec.hasResist) {
				parseMatField("tank", a_rec.resist, a_rec.hasResist);
			}
			if (const auto c = str("chain"); !c.empty()) {
				a_rec.chain = LowerCopy(c);
			} else if (const auto c2 = str("onbreak"); !c2.empty()) {
				a_rec.chain = LowerCopy(c2);
			} else if (const auto c3 = str("then"); !c3.empty()) {
				a_rec.chain = LowerCopy(c3);
			}
			if (a_j.contains("lifetime") && a_j["lifetime"].is_number()) {
				a_rec.lifetime = std::max(0.0f, a_j["lifetime"].get<float>());
			}
			if (const auto g = str("group"); !g.empty()) {
				a_rec.group = LowerCopy(g);
			}
			if (const auto s = str("swap"); !s.empty()) {
				a_rec.swap = s;
			}
			if (const auto r = str("reveal"); !r.empty()) {
				a_rec.reveal = r;
			}
			if (const auto h = str("hazard"); !h.empty()) {
				a_rec.hazard = LowerCopy(h);
			}
			if (const auto a = str("anim"); !a.empty()) {
				a_rec.anim = LowerCopy(a);
			}
			const auto leak = str("leak").empty() ? str("splash") : str("leak");
			if (!leak.empty()) {
				std::uint32_t nid = 0;
				const auto [ptr, ec] = std::from_chars(leak.data(), leak.data() + leak.size(), nid);
				if (ec == std::errc{} && ptr == leak.data() + leak.size()) {
					a_rec.leak = nid;
					a_rec.hasLeak = true;
				} else {
					a_rec.leak = MaterialFromName(LowerCopy(leak));
					a_rec.hasLeak = a_rec.leak != 0 || LowerCopy(leak) == "water" || LowerCopy(leak) == "coolant";
				}
				a_rec.pipe = a_rec.pipe || a_rec.hasLeak;
			}
			if (const auto br = LowerCopy(str("break")); !br.empty()) {
				if (br == "hide" || br == "cull") {
					a_rec.mode = BreakMode::Hide;
				} else if (br == "swap" || br == "replace") {
					a_rec.mode = BreakMode::Swap;
				} else if (br == "disable" || br == "ref") {
					a_rec.mode = BreakMode::Disable;
				} else {
					a_rec.mode = BreakMode::Detach;
				}
			}
			if (a_j.contains("hidden")) {
				if (a_j["hidden"].is_boolean()) {
					a_rec.startHidden = a_j["hidden"].get<bool>();
				} else if (a_j["hidden"].is_number()) {
					a_rec.startHidden = a_j["hidden"].get<int>() != 0;
				}
			}
		}

		void ApplyJsonRoot(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root, std::vector<Record>& a_out, const json& a_doc)
		{
			if (!a_ref || !a_root || !a_doc.is_object() || !a_doc.contains("segments") || !a_doc["segments"].is_array()) {
				return;
			}
			std::size_t extra = 0;
			for (const auto& row : a_doc["segments"]) {
				if (!row.is_object()) {
					continue;
				}
				std::string wantKey;
				std::string wantNode;
				if (row.contains("id") && row["id"].is_string()) {
					wantKey = LowerCopy(row["id"].get<std::string>());
				}
				if (row.contains("node") && row["node"].is_string()) {
					wantNode = row["node"].get<std::string>();
				}
				Record* hit = nullptr;
				for (auto& rec : a_out) {
					if (!wantKey.empty() && rec.key == wantKey) {
						hit = &rec;
						break;
					}
					if (!wantNode.empty() && LowerCopy(rec.nodeName) == LowerCopy(wantNode)) {
						hit = &rec;
						break;
					}
				}
				if (hit) {
					OverlayJson(*hit, row);
					continue;
				}
				if (wantNode.empty() || a_out.size() >= kMaxSegs) {
					continue;
				}
				const RE::BSFixedString exact{ wantNode.c_str() };
				auto* node = a_root->GetObjectByName(exact);
				if (!node) {
					continue;
				}
				Record rec;
				rec.nodeName = wantNode;
				rec.key = wantKey.empty() ? LowerCopy(wantNode) : wantKey;
				rec.bound.cx = node->worldBound.center.x;
				rec.bound.cy = node->worldBound.center.y;
				rec.bound.cz = node->worldBound.center.z;
				rec.bound.radius = node->worldBound.radius;
				OverlayJson(rec, row);
				if (rec.hp <= 0.0f) {
					rec.hp = rec.hasMat ? BehaviorFor(rec.material).hp : 40.0f;
				}
				a_out.push_back(std::move(rec));
				++extra;
			}
			if (extra > 0) {
				REX::INFO("[Seg] overlay added {} segment(s) for form {:08X}", extra, a_ref->GetFormID());
			}
		}

		void ApplySidecar(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root, std::vector<Record>& a_out)
		{
			if (!a_ref || !a_root) {
				return;
			}
			std::vector<fs::path> paths;
			// Resolved once: re-reading FluidProbe.ini on every Discover cost each
			// live bolt's first frame (2026-12-06).
			static const fs::path pluginsDir = fs::path{ SFCF::Ini::FromPluginModule("FluidProbe.ini").Path() }.parent_path();
			static const fs::path dataDir = pluginsDir.parent_path().parent_path();
			const auto model = ModelPath(a_ref);
			const auto stem = StemOf(model);
			if (!stem.empty()) {
				paths.push_back(pluginsDir / "MadScience" / "Segments" / (stem + ".flp.json"));
				if (!model.empty()) {
					paths.push_back(dataDir / fs::path(model).replace_extension(".flp.json"));
				}
			}
			json root;
			bool loaded = false;
			for (const auto& p : paths) {
				std::error_code ec;
				if (!fs::exists(p, ec)) {
					continue;
				}
				std::ifstream in(p);
				if (!in) {
					continue;
				}
				try {
					in >> root;
					loaded = true;
					break;
				} catch (...) {
					REX::WARN("[Seg] sidecar parse failed {}", p.string());
				}
			}
			if (!loaded) {
				return;
			}
			ApplyJsonRoot(a_ref, a_root, a_out, root);
		}

		void ApplyMemoryOverlay(RE::TESObjectREFR* a_ref, RE::NiAVObject* a_root, std::vector<Record>& a_out)
		{
			if (!a_ref || !a_root) {
				return;
			}
			json copy;
			{
				const std::scoped_lock lock{ g_mutex };
				auto it = g_overlays.find(a_ref->GetFormID());
				if (it == g_overlays.end()) {
					return;
				}
				copy = it->second;
			}
			ApplyJsonRoot(a_ref, a_root, a_out, copy);
		}

		[[nodiscard]] Role RoleFromName(std::string_view a_name)
		{
			if (ContainsFold(a_name, "DamageGroup") || ContainsFold(a_name, "group_")) {
				return Role::Group;
			}
			if (ContainsFold(a_name, "Detach_") || ContainsFold(a_name, "FLP_Detach") ||
			    ContainsFold(a_name, "flp_detach")) {
				return Role::Detach;
			}
			if (ContainsFold(a_name, "FLP_Break") || ContainsFold(a_name, "flp_break")) {
				return Role::Break;
			}
			if (ContainsFold(a_name, "Limb_") || ContainsFold(a_name, "Segment_LArm") ||
			    ContainsFold(a_name, "Segment_RArm") || ContainsFold(a_name, "Segment_LLeg") ||
			    ContainsFold(a_name, "Segment_RLeg") || ContainsFold(a_name, "Segment_Tail") ||
			    ContainsFold(a_name, "Segment_Wing") || ContainsFold(a_name, "Segment_Mandible") ||
			    ContainsFold(a_name, "Segment_Claw") || ContainsFold(a_name, "Wing_") ||
			    ContainsFold(a_name, "Tail_") || ContainsFold(a_name, "Mandible_") ||
			    ContainsFold(a_name, "Head_") || ContainsFold(a_name, "Torso_") ||
			    ContainsFold(a_name, "Claw_") || ContainsFold(a_name, "Horn_") ||
			    ContainsFold(a_name, "_LArm") || ContainsFold(a_name, "_RArm") ||
			    ContainsFold(a_name, "_LLeg") || ContainsFold(a_name, "_RLeg")) {
				return Role::Limb;
			}
			return Role::Tile;
		}

		[[nodiscard]] std::uint32_t InferMaterial(std::string_view a_name, const Tags& a_tags)
		{
			if (a_tags.hasMat) {
				return a_tags.material;
			}
			auto tryTok = [](std::string_view tok) {
				while (!tok.empty() && (tok.front() == '_' || tok.front() == '-')) {
					tok.remove_prefix(1);
				}
				const auto cut = tok.find_first_of("_-0123456789");
				if (cut != std::string_view::npos && cut > 0) {
					tok = tok.substr(0, cut);
				}
				return MaterialFromName(tok);
			};
			if (const auto id = tryTok(a_name); id != 0) {
				return id;
			}
			std::size_t start = 0;
			while (start < a_name.size()) {
				const auto sep = a_name.find_first_of("_-:", start);
				const auto tok = a_name.substr(start, sep == std::string_view::npos ? std::string_view::npos : sep - start);
				if (const auto id = MaterialFromName(tok); id != 0) {
					return id;
				}
				if (sep == std::string_view::npos) {
					break;
				}
				start = sep + 1;
			}
			return 0;
		}

		[[nodiscard]] bool IsSegmentNode(RE::NiAVObject* a_obj)
		{
			if (!a_obj) {
				return false;
			}
			const auto name = NodeName(a_obj);
			if (name.empty()) {
				return false;
			}
			if (LooksLikeSegment(name)) {
				return true;
			}
			const auto tags = ParseTags(name);
			return tags.hasHp || tags.hasBreak || tags.hasDetach || tags.hasMat || tags.hasLeak ||
			       tags.startHidden || tags.crack >= 0.0f || !tags.id.empty() ||
			       !tags.reveal.empty() || !tags.group.empty() || !tags.swap.empty() ||
			       !tags.hazard.empty() || !tags.anim.empty() || tags.drip > 0.0f || tags.radius > 0.0f ||
			       !tags.chain.empty() || tags.hasWeak || tags.hasResist;
		}

		void Walk(
			RE::NiAVObject*     a_obj,
			std::vector<Record>& a_out,
			int                  a_depth,
			std::size_t&         a_visited)
		{
			if (!a_obj || a_depth > kMaxDepth || a_visited >= kMaxVisit || a_out.size() >= kMaxSegs) {
				return;
			}
			++a_visited;
			if (IsSegmentNode(a_obj)) {
				const auto name = NodeName(a_obj);
				const auto tags = ParseTags(name);
				Record rec;
				rec.nodeName = std::string{ name };
				rec.key = tags.id.empty() ? LowerCopy(name) : tags.id;
				rec.material = InferMaterial(name, tags);
				rec.hasMat = tags.hasMat || rec.material != 0;
				rec.role = RoleFromName(name);
				rec.bound.cx = a_obj->worldBound.center.x;
				rec.bound.cy = a_obj->worldBound.center.y;
				rec.bound.cz = a_obj->worldBound.center.z;
				rec.bound.radius = a_obj->worldBound.radius;
				rec.swap = tags.swap;
				rec.reveal = tags.reveal;
				rec.group = InferGroup(name, tags);
				rec.lifetime = tags.lifetime;
				rec.detachFill = tags.hasDetach ? tags.detach : -1.0f;
				rec.crack = tags.crack;
				rec.hasLeak = tags.hasLeak;
				rec.leak = tags.leak;
				rec.hazard = tags.hazard;
				rec.anim = tags.anim;
				rec.radius = tags.radius;
				rec.drip = tags.drip;
				rec.chain = tags.chain;
				rec.chainDmg = tags.chainDmg;
				rec.weak = tags.weak;
				rec.resist = tags.resist;
				rec.hasWeak = tags.hasWeak;
				rec.hasResist = tags.hasResist;
				rec.startHidden = tags.startHidden ||
				                  ContainsFold(name, "Internal_") || ContainsFold(name, "Under_") ||
				                  ContainsFold(name, "Reveal_") || ContainsFold(name, "Organs_") ||
				                  ContainsFold(name, "Wiring_") || ContainsFold(name, "Core_");
				rec.pipe = tags.emitBehind || tags.hasLeak || ContainsFold(name, "pipe") ||
				           ContainsFold(name, "vent") || ContainsFold(name, "hose") ||
				           ContainsFold(name, "fuel") || ContainsFold(name, "coolant");
				const auto behave = BehaviorFor(rec.material);
				rec.hp = tags.hasHp ? tags.hp : (rec.hasMat ? behave.hp : g_defaultHP);
				rec.impulse = tags.impulse > 0.0f ? tags.impulse : behave.impulse;
				if (tags.hasBreak) {
					rec.mode = tags.breakMode;
				} else {
					rec.mode = behave.mode;
				}
				a_out.push_back(std::move(rec));
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					Walk(child.get(), a_out, a_depth + 1, a_visited);
				}
			}
		}

		[[nodiscard]] RE::NiAVObject* Root3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}
	}

	Behavior BehaviorFor(std::uint32_t a_material) noexcept
	{
		const auto& d = Catalog::Get(a_material);
		Behavior b;
		b.hp = d.hp;
		b.impulse = d.impulse;
		b.debris = d.debris;
		b.mode = d.hide ? BreakMode::Hide : BreakMode::Detach;
		b.sparks = d.sparks;
		b.shatter = d.shatter;
		b.emitLiquid = d.emitLiquid;
		return b;
	}

	std::vector<Record> ScopedParts(RE::TESObjectREFR* owner, RE::NiAVObject* root, std::string_view jsonText)
	{
		std::vector<Record> records;
		auto doc = nlohmann::json::parse(jsonText, nullptr, false);
		if (doc.is_object()) ApplyJsonRoot(owner, root, records, doc);
		return records;
	}

	void Init(float a_defaultHP, bool a_discoverOnLoad, bool a_discoverActors)
	{
		g_defaultHP = std::max(1.0f, a_defaultHP);
		g_discoverOnLoad = a_discoverOnLoad;
		g_discoverActors = a_discoverActors;
	}

	void Forget(std::uint32_t a_formID)
	{
		const std::scoped_lock lock{ g_mutex };
		g_objects.erase(a_formID);
		g_scanned.erase(a_formID);
	}

	void ForgetAll(std::uint32_t a_formID)
	{
		const std::scoped_lock lock{ g_mutex };
		g_objects.erase(a_formID);
		g_scanned.erase(a_formID);
		g_overlays.erase(a_formID);
	}

	void Clear()
	{
		const std::scoped_lock lock{ g_mutex };
		g_objects.clear();
		g_scanned.clear();
		g_overlays.clear();
	}

	std::int32_t Discover(RE::TESObjectREFR* a_ref, bool a_force)
	{
		if (!a_ref) {
			return 0;
		}
		const auto living = a_ref->As<RE::Actor>() != nullptr;
		const auto id = a_ref->GetFormID();
		if (living && !a_force && !g_discoverActors) {
			const std::scoped_lock lock{ g_mutex };
			g_scanned.insert(id);
			return 0;
		}
		bool firstScan = false;
		{
			const std::scoped_lock lock{ g_mutex };
			if (!a_force && g_scanned.contains(id)) {
				auto it = g_objects.find(id);
				return it == g_objects.end() ? 0 : static_cast<std::int32_t>(it->second.size());
			}
			firstScan = !g_scanned.contains(id);
		}

		auto* root = Root3D(a_ref);
		if (!root) {
			return 0;
		}
		std::vector<Record> found;
		{
			std::size_t visited = 0;
			if (auto* node = root->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					Walk(child.get(), found, 1, visited);
				}
			} else if (IsSegmentNode(root)) {
				std::size_t visitedRoot = 0;
				Walk(root, found, 0, visitedRoot);
			}
			ApplySidecar(a_ref, root, found);
			ApplyMemoryOverlay(a_ref, root, found);
			if (living) {
				for (auto& rec : found) {
					// A conjuration seal is a breakable visual, never actor tissue.
					if (rec.group=="fluxseal") {
						rec.role=Role::Break;
						rec.mode=BreakMode::Hide;
						continue;
					}
					if (!rec.hasMat && rec.material == 0) {
						rec.material = static_cast<std::uint32_t>(Emit::Material::Flesh);
						rec.hasMat = true;
					}
					if (rec.role == Role::Tile) {
						rec.role = Role::Limb;
					}
					if (rec.role != Role::Detach) {
						rec.mode = BreakMode::Hide;
					}
				}
			}
		}

		if (firstScan) {
			for (const auto& rec : found) {
				if (!rec.startHidden) {
					continue;
				}
				if (auto* n = Resolve(root, rec)) {
					n->flags |= 1ull;
				}
			}
		}

		const auto n = static_cast<std::int32_t>(found.size());
		{
			const std::scoped_lock lock{ g_mutex };
			g_scanned.insert(id);
			if (found.empty()) {
				g_objects.erase(id);
			} else {
				g_objects[id] = std::move(found);
			}
		}
		if (n > 0) {
			const auto logN = g_logged.fetch_add(1, std::memory_order_relaxed);
			if (logN < 8) {
				REX::INFO(
					"[Seg] form {:08X} registered {} segment(s){}.",
					id,
					n,
					living ? " (actor limbs, bones stay)" : "");
			}
		}
		return n;
	}

	bool Has(std::uint32_t a_formID) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		auto it = g_objects.find(a_formID);
		return it != g_objects.end() && !it->second.empty();
	}

	std::vector<std::uint32_t> KnownIDs()
	{
		const std::scoped_lock lock{ g_mutex };
		std::vector<std::uint32_t> out;
		out.reserve(g_objects.size());
		for (const auto& [id, recs] : g_objects) {
			if (!recs.empty()) {
				out.push_back(id);
			}
		}
		return out;
	}

	std::vector<Record> Records(std::uint32_t a_formID)
	{
		const std::scoped_lock lock{ g_mutex };
		auto it = g_objects.find(a_formID);
		if (it == g_objects.end()) {
			return {};
		}
		return it->second;
	}

	bool Find(std::uint32_t a_formID, std::string_view a_key, Record& a_out)
	{
		const std::scoped_lock lock{ g_mutex };
		auto it = g_objects.find(a_formID);
		if (it == g_objects.end()) {
			return false;
		}
		const auto want = LowerCopy(a_key);
		for (const auto& rec : it->second) {
			if (rec.key == want || LowerCopy(rec.nodeName) == want) {
				a_out = rec;
				return true;
			}
		}
		return false;
	}

	RE::NiAVObject* Resolve(RE::NiAVObject* a_root, const Record& a_rec)
	{
		if (!a_root) {
			return nullptr;
		}
		if (!a_rec.nodeName.empty()) {
			const RE::BSFixedString exact{ a_rec.nodeName.c_str() };
			if (auto* hit = a_root->GetObjectByName(exact)) {
				return hit;
			}
		}
		return nullptr;
	}

	bool DiscoverOnLoad() noexcept
	{
		return g_discoverOnLoad;
	}

	std::int32_t ApplyOverlay(RE::TESObjectREFR* a_ref, std::string_view a_json)
	{
		if (!a_ref) {
			return 0;
		}
		json doc;
		try {
			doc = nlohmann::json::parse(a_json.begin(), a_json.end());
		} catch (...) {
			REX::WARN("[Seg] ApplyOverlay parse failed for form {:08X}", a_ref->GetFormID());
			return -1;
		}
		if (!doc.is_object()) {
			return -1;
		}
		{
			const std::scoped_lock lock{ g_mutex };
			g_overlays[a_ref->GetFormID()] = std::move(doc);
		}
		return Discover(a_ref, true);
	}

	std::int32_t ClearOverlay(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return 0;
		}
		{
			const std::scoped_lock lock{ g_mutex };
			g_overlays.erase(a_ref->GetFormID());
		}
		return Discover(a_ref, true);
	}
}
