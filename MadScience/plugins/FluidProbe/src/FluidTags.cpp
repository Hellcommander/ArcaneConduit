#include "FluidTags.h"

#include "EmitQueue.h"

#include "MaterialCatalog.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <system_error>

namespace FLP
{
	namespace
	{
		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::uint32_t LookupMaterial(std::string_view a_name)
		{
			if (const auto id = Catalog::Lookup(a_name)) {
				return *id;
			}
			return 0;
		}

		void ParseAbsorb(Tags& a_tags, std::string_view a_value)
		{
			std::size_t start = 0;
			while (start <= a_value.size()) {
				const auto comma = a_value.find(',', start);
				const auto piece = a_value.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
				// Unknown names are skipped: LookupMaterial's 0 is water, so a
				// typo would quietly absorb water instead.
				if (!piece.empty()) {
					if (const auto id = Catalog::Lookup(piece)) {
						a_tags.absorb.push_back(*id);
					}
				}
				if (comma == std::string_view::npos) {
					break;
				}
				start = comma + 1;
			}
		}
	}

	bool NameLooksTagged(std::string_view a_name)
	{
		if (a_name.size() >= 4 && (a_name.starts_with("FLP:") || a_name.starts_with("FLP_") || a_name.starts_with("flp:") || a_name.starts_with("flp_"))) {
			return true;
		}
		return a_name.find("FLP_Swell") != std::string_view::npos ||
		       a_name.find("flp_swell") != std::string_view::npos ||
		       a_name.find("FLP_Expand") != std::string_view::npos ||
		       a_name.find("flp_expand") != std::string_view::npos ||
		       a_name.find("FLP_Compress") != std::string_view::npos ||
		       a_name.find("flp_compress") != std::string_view::npos ||
		       a_name.find("FLP_Deform") != std::string_view::npos ||
		       a_name.find("flp_deform") != std::string_view::npos ||
		       a_name.find("FLP_Detach") != std::string_view::npos ||
		       a_name.find("flp_detach") != std::string_view::npos ||
		       a_name.find("FLP_Tile") != std::string_view::npos ||
		       a_name.find("flp_tile") != std::string_view::npos ||
		       a_name.find("FLP_Seg") != std::string_view::npos ||
		       a_name.find("flp_seg") != std::string_view::npos ||
		       a_name.find("FLP_Break") != std::string_view::npos ||
		       a_name.find("flp_break") != std::string_view::npos;
	}

	namespace
	{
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

		[[nodiscard]] std::size_t FindFold(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return std::string_view::npos;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<char>(std::tolower(static_cast<unsigned char>(a_hay[i + j])));
					const auto b = static_cast<char>(std::tolower(static_cast<unsigned char>(a_needle[j])));
					if (a != b) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return i;
				}
			}
			return std::string_view::npos;
		}

		[[nodiscard]] bool ContainsFold(std::string_view a_hay, std::string_view a_needle)
		{
			return FindFold(a_hay, a_needle) != std::string_view::npos;
		}

		[[nodiscard]] bool ParseAxis(std::string_view a_value, DeformAxis& a_out)
		{
			const auto v = Lower(a_value);
			if (v == "x" || v == "u") {
				a_out = DeformAxis::X;
				return true;
			}
			if (v == "y" || v == "v") {
				a_out = DeformAxis::Y;
				return true;
			}
			if (v == "z" || v == "w" || v == "up") {
				a_out = DeformAxis::Z;
				return true;
			}
			if (v == "all" || v == "xyz" || v == "uniform") {
				a_out = DeformAxis::All;
				return true;
			}
			return false;
		}
	}

	bool LooksLikeMorph(std::string_view a_name)
	{
		if (a_name.empty()) {
			return false;
		}
		if (ContainsFold(a_name, "FLP_Swell") || ContainsFold(a_name, "FLP_Expand") ||
		    ContainsFold(a_name, "FLP_Compress") || ContainsFold(a_name, "FLP_Deform") ||
		    ContainsFold(a_name, "flp_swell") || ContainsFold(a_name, "flp_expand") ||
		    ContainsFold(a_name, "flp_compress") || ContainsFold(a_name, "flp_deform")) {
			return true;
		}
		if (StartsFold(a_name, "Compress_") || StartsFold(a_name, "Deform_") ||
		    StartsFold(a_name, "Swell_") || StartsFold(a_name, "Expand_")) {
			return true;
		}
		const auto tags = ParseTags(a_name);
		return tags.hasSwell || tags.hasShrink || tags.hasCompress || tags.hasExpand;
	}

	bool LooksLikeMount(std::string_view a_name)
	{
		if (a_name.empty()) {
			return false;
		}
		if (ContainsFold(a_name, "FLP_Mount") || ContainsFold(a_name, "flp_mount") ||
		    ContainsFold(a_name, "Mount_Seat") || ContainsFold(a_name, "Seat_Rider") ||
		    ContainsFold(a_name, "Rider_Seat")) {
			return true;
		}
		if (StartsFold(a_name, "Mount_") || StartsFold(a_name, "Saddle") ||
		    StartsFold(a_name, "Saddle_") || StartsFold(a_name, "Rider_")) {
			return true;
		}
		if (FindFold(a_name, "mount=") != std::string_view::npos) {
			return true;
		}
		const auto tags = ParseTags(a_name);
		return tags.hasMount;
	}

	bool LooksLikeSegment(std::string_view a_name)
	{
		if (a_name.empty()) {
			return false;
		}
		if (NameLooksTagged(a_name) || a_name.find("FLP:") != std::string_view::npos ||
		    a_name.find("flp:") != std::string_view::npos) {
			return true;
		}
		if (a_name.find("mat=") != std::string_view::npos ||
		    a_name.find("MaterialID=") != std::string_view::npos ||
		    a_name.find("materialid=") != std::string_view::npos) {
			return true;
		}
		return StartsFold(a_name, "Segment_") || StartsFold(a_name, "Seg_") ||
		       StartsFold(a_name, "Detach_") || StartsFold(a_name, "DamageGroup_") ||
		       StartsFold(a_name, "Tile_") || StartsFold(a_name, "Limb_") ||
		       StartsFold(a_name, "Plate_") || StartsFold(a_name, "Hull_") ||
		       StartsFold(a_name, "Armor_") || StartsFold(a_name, "Panel_") ||
		       StartsFold(a_name, "Wing_") || StartsFold(a_name, "Tail_") ||
		       StartsFold(a_name, "Mandible_") || StartsFold(a_name, "Mech_") ||
		       StartsFold(a_name, "Thruster_") || StartsFold(a_name, "Gear_") ||
		       StartsFold(a_name, "Membrane_") || StartsFold(a_name, "Tendril_") ||
		       StartsFold(a_name, "Pod_") || StartsFold(a_name, "Internal_") ||
		       StartsFold(a_name, "Core_") || StartsFold(a_name, "Barrel_") ||
		       StartsFold(a_name, "Scope_") || StartsFold(a_name, "Stock_") ||
		       StartsFold(a_name, "Wheel_") || StartsFold(a_name, "Window_") ||
		       StartsFold(a_name, "Console_") || StartsFold(a_name, "Crate_") ||
		       StartsFold(a_name, "Bridge_") || StartsFold(a_name, "Railing_") ||
		       StartsFold(a_name, "Floor_") || StartsFold(a_name, "Sensor_") ||
		       StartsFold(a_name, "Pipe_") || StartsFold(a_name, "Joint_") ||
		       StartsFold(a_name, "Hatch_") || StartsFold(a_name, "Door_") ||
		       StartsFold(a_name, "Turret_") || StartsFold(a_name, "Engine_") ||
		       StartsFold(a_name, "Cockpit_") || StartsFold(a_name, "Shield_") ||
		       StartsFold(a_name, "Crystal_") || StartsFold(a_name, "Graft_") ||
		       StartsFold(a_name, "Tumor_") || StartsFold(a_name, "Claw_") ||
		       StartsFold(a_name, "Horn_") || StartsFold(a_name, "Spike_");
	}

	std::uint32_t MaterialFromName(std::string_view a_name)
	{
		return LookupMaterial(a_name);
	}

	Tags ParseTags(std::string_view a_text)
	{
		Tags tags;
		std::string_view body = a_text;
		if (const auto flp = FindFold(body, "FLP:"); flp != std::string_view::npos) {
			body.remove_prefix(flp + 4);
		}
		if (body.empty()) {
			return tags;
		}

		bool any = false;
		auto parseMat = [&](std::string_view a_value, std::uint32_t& a_out, bool& a_has) {
			const auto v = Lower(a_value);
			std::uint32_t id = 0;
			const auto* first = a_value.data();
			const auto [ptr, ec] = std::from_chars(first, first + a_value.size(), id);
			if (ec == std::errc{} && ptr == first + a_value.size()) {
				a_out = id;
				a_has = true;
			} else {
				a_out = MaterialFromName(v);
				a_has = a_out != 0 || v == "water" || v == "coolant";
			}
		};
		std::size_t start = 0;
		while (start <= body.size()) {
			const auto semi = body.find(';', start);
			const auto pair = body.substr(start, semi == std::string_view::npos ? std::string_view::npos : semi - start);
			const auto eq = pair.find('=');
			if (eq != std::string_view::npos) {
				const auto key = Lower(pair.substr(0, eq));
				const auto value = pair.substr(eq + 1);
				if (key == "absorb") {
					ParseAbsorb(tags, value);
					any = true;
				} else if (key == "swell") {
					float swell = tags.swell;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), swell);
					tags.swell = std::clamp(swell, 0.0f, 4.0f);
					tags.hasSwell = true;
					any = true;
				} else if (key == "expand" || key == "grow" || key == "inflate") {
					float expand = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), expand);
					tags.expand = std::clamp(expand, 0.0f, 4.0f);
					tags.hasExpand = true;
					if (!tags.hasSwell) {
						tags.swell = tags.expand;
					}
					any = true;
				} else if (key == "shrink") {
					float shrink = tags.shrink;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), shrink);
					tags.shrink = std::clamp(shrink, 0.0f, 0.95f);
					tags.hasShrink = true;
					any = true;
				} else if (key == "compress" || key == "squash") {
					float compress = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), compress);
					tags.compress = std::clamp(compress, 0.0f, 0.95f);
					tags.hasCompress = true;
					any = true;
				} else if (key == "axis") {
					if (ParseAxis(value, tags.axis)) {
						any = true;
					}
				} else if (key == "deform") {
					if (ParseAxis(value, tags.axis)) {
						tags.hasCompress = true;
						any = true;
					} else {
						float compress = 0.0f;
						const auto* first = value.data();
						std::from_chars(first, first + value.size(), compress);
						tags.compress = std::clamp(compress, 0.0f, 0.95f);
						tags.hasCompress = true;
						any = true;
					}
				} else if (key == "emit") {
					const auto v = Lower(value);
					tags.emitBehind = v == "behind" || v == "rear" || v == "back";
					any = true;
				} else if (key == "phase") {
					const auto v = Lower(value);
					tags.solid = v == "solid" || v == "waste";
					tags.granular = v == "sand" || v == "granular" || v == "dust" ||
					                v == "glass" || v == "ice" || v == "metal" ||
					                v == "shard" || v == "fragment" ||
					                v == "wood" || v == "splinter" ||
					                v == "plastic" || v == "polymer" ||
					                v == "ceramic" || v == "porcelain" ||
					                v == "slush" || v == "magmaglass" || v == "slag" ||
					                v == "salt" || v == "nacl" || v == "halite" ||
					                v == "magnetite" || v == "lodestone" || v == "magnet" ||
					                v == "flesh" || v == "bone" || v == "chitin" || v == "carapace" ||
					                v == "paper" || v == "parchment" || v == "scroll" ||
					                v == "silver" || v == "copper" || v == "brass" || v == "gold";
					if (!tags.granular && !tags.solid) {
						if (const auto id = Catalog::Lookup(v)) {
							const auto& d = Catalog::Get(*id);
							tags.granular = d.granular;
							tags.solid = d.solid;
						}
					}
					any = true;
				} else if (key == "detach") {
					float detach = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), detach);
					tags.detach = std::clamp(detach, 0.0f, 1.0f);
					tags.hasDetach = true;
					any = true;
				} else if (key == "lifetime") {
					float life = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), life);
					tags.lifetime = std::max(0.0f, life);
					any = true;
				} else if (key == "hp" || key == "health") {
					float hp = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), hp);
					tags.hp = std::max(0.0f, hp);
					tags.hasHp = true;
					any = true;
				} else if (key == "impulse" || key == "kick") {
					float impulse = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), impulse);
					tags.impulse = std::max(0.0f, impulse);
					any = true;
				} else if (key == "break") {
					const auto v = Lower(value);
					if (v == "hide" || v == "cull") {
						tags.breakMode = BreakMode::Hide;
					} else if (v == "swap" || v == "replace") {
						tags.breakMode = BreakMode::Swap;
					} else if (v == "disable" || v == "ref") {
						tags.breakMode = BreakMode::Disable;
					} else {
						tags.breakMode = BreakMode::Detach;
					}
					tags.hasBreak = true;
					any = true;
				} else if (key == "swap") {
					tags.swap = std::string{ value };
					any = true;
				} else if (key == "reveal" || key == "under" || key == "expose") {
					tags.reveal = std::string{ value };
					any = true;
				} else if (key == "group" || key == "layer") {
					tags.group = Lower(value);
					any = true;
				} else if (key == "crack" || key == "stage") {
					float crack = 0.5f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), crack);
					tags.crack = std::clamp(crack, 0.0f, 1.0f);
					any = true;
				} else if (key == "collide" || key == "havok" || key == "collision") {
					const auto v = Lower(value);
					tags.hasCollide = true;
					tags.collide = (v == "0" || v == "off" || v == "no" || v == "false" ||
					                v == "visual") ?
						static_cast<std::int8_t>(0) :
						static_cast<std::int8_t>(1);
					any = true;
				} else if (key == "hidden" || key == "hide") {
					const auto v = Lower(value);
					tags.startHidden = v != "0" && v != "false" && v != "no" && v != "off";
					any = true;
				} else if (key == "id") {
					tags.id = Lower(value);
					any = true;
				} else if (key == "mat" || key == "debris" || key == "material") {
					parseMat(value, tags.material, tags.hasMat);
					any = true;
				} else if (key == "leak" || key == "splash") {
					parseMat(value, tags.leak, tags.hasLeak);
					any = true;
				} else if (key == "weak" || key == "vuln") {
					parseMat(value, tags.weak, tags.hasWeak);
					any = true;
				} else if (key == "resist" || key == "tank") {
					parseMat(value, tags.resist, tags.hasResist);
					any = true;
				} else if (key == "chain" || key == "onbreak" || key == "then") {
					tags.chain = Lower(value);
					any = true;
				} else if (key == "chaindmg" || key == "chainhp") {
					float dmg = -1.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), dmg);
					tags.chainDmg = dmg;
					any = true;
				} else if (key == "hazard" || key == "hz") {
					tags.hazard = Lower(value);
					any = true;
				} else if (key == "anim" || key == "graph" || key == "pose") {
					tags.anim = Lower(value);
					any = true;
				} else if (key == "radius" || key == "range") {
					float radius = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), radius);
					tags.radius = std::max(0.0f, radius);
					any = true;
				} else if (key == "drip") {
					float drip = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), drip);
					tags.drip = std::max(0.0f, drip);
					any = true;
				} else if (key == "mount" || key == "saddle" || key == "seat" || key == "rider") {
					const auto v = Lower(value);
					tags.hasMount = v != "0" && v != "false" && v != "no" && v != "off";
					if (tags.hasMount) {
						tags.mount = (v == "1" || v == "true" || v == "yes" || v == "on") ? "saddle" : v;
					}
					any = true;
				} else if (key == "offset" || key == "seatoffset") {
					float offset = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), offset);
					tags.mountOffset = offset;
					any = true;
				} else if (key == "speed" || key == "mountspeed") {
					float speed = 0.0f;
					const auto* first = value.data();
					std::from_chars(first, first + value.size(), speed);
					tags.mountSpeed = std::max(0.0f, speed);
					any = true;
				}
			}
			if (semi == std::string_view::npos) {
				break;
			}
			start = semi + 1;
		}
		tags.valid = any;
		return tags;
	}
}
