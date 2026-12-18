#include "MaterialCatalog.h"

#include "EmitQueue.h"
#include "Util/Ini.h"

#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#undef ERROR

#include <algorithm>
#include <array>
#include <iterator>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace FLP::Catalog
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		struct PendingBecomeWith
		{
			std::uint32_t self{ 0 };
			std::string   catalyst;
			std::string   products;
		};

		struct State
		{
			std::array<Def, kMaxSlots>                        defs{};
			std::array<bool, kMaxSlots>                       sectionApplied{};
			std::unordered_map<std::string, std::uint32_t>    names;
			std::unordered_map<std::uint64_t, float>          reactions;
			std::unordered_map<std::uint32_t, std::uint32_t>  particleReact;
			std::unordered_map<std::uint64_t, std::uint32_t>  mixes;
			std::vector<PendingBecomeWith>                    pendingBecomeWith;
			std::uint32_t                                     extra{ 0 };
			bool                                              loaded{ false };
		};

		State      g_state;
		std::mutex g_mutex;

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::string Trim(std::string_view a_text)
		{
			std::size_t a = 0;
			std::size_t b = a_text.size();
			while (a < b && std::isspace(static_cast<unsigned char>(a_text[a]))) {
				++a;
			}
			while (b > a && std::isspace(static_cast<unsigned char>(a_text[b - 1]))) {
				--b;
			}
			return std::string{ a_text.substr(a, b - a) };
		}

		[[nodiscard]] std::uint64_t PackPair(std::uint32_t a_a, std::uint32_t a_b) noexcept
		{
			const auto lo = (std::min)(a_a, a_b);
			const auto hi = (std::max)(a_a, a_b);
			return (static_cast<std::uint64_t>(lo) << 32) | hi;
		}

		[[nodiscard]] std::optional<std::uint32_t> ResolveToken(std::string_view a_tok);
		[[nodiscard]] std::uint32_t ResolveProduct(std::string_view a_tok, bool& a_ok);

		[[nodiscard]] float ParseLevel(std::string_view a_text, float a_fallback)
		{
			const auto v = Lower(Trim(a_text));
			if (v.empty()) {
				return a_fallback;
			}
			if (v == "none" || v == "off" || v == "0") {
				return 0.0f;
			}
			if (v == "low") {
				return 0.25f;
			}
			if (v == "medium" || v == "med") {
				return 0.50f;
			}
			if (v == "high") {
				return 0.75f;
			}
			if (v == "veryhigh" || v == "very_high" || v == "vh") {
				return 0.90f;
			}
			if (v == "extreme") {
				return 1.0f;
			}
			float out = a_fallback;
			std::from_chars(v.data(), v.data() + v.size(), out);
			return std::clamp(out, 0.0f, 1.0f);
		}

		[[nodiscard]] std::uint32_t ParseDamage(std::string_view a_text, std::uint32_t a_fallback)
		{
			const auto v = Lower(Trim(a_text));
			if (v.empty() || v == "none") {
				return a_fallback;
			}
			std::uint32_t mask = 0;
			std::size_t start = 0;
			while (start <= v.size()) {
				auto comma = v.find_first_of(",+|/", start);
				const auto piece = Trim(v.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
				if (piece == "arcane") {
					mask |= Dmg::Arcane;
				} else if (piece == "impact") {
					mask |= Dmg::Impact;
				} else if (piece == "frost" || piece == "ice" || piece == "cryo") {
					mask |= Dmg::Frost;
				} else if (piece == "shock" || piece == "lightning" || piece == "electric") {
					mask |= Dmg::Shock;
				} else if (piece == "fire" || piece == "burn" || piece == "heat") {
					mask |= Dmg::Fire;
				} else if (piece == "void" || piece == "null") {
					mask |= Dmg::Void;
				} else if (piece == "plasma") {
					mask |= Dmg::Plasma;
				} else if (piece == "metal") {
					mask |= Dmg::Metal;
				} else if (piece == "blunt") {
					mask |= Dmg::Blunt;
				} else if (piece == "chill") {
					mask |= Dmg::Chill;
				} else if (piece == "corruption" || piece == "corrupt") {
					mask |= Dmg::Corruption;
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}
			return mask ? mask : a_fallback;
		}

		[[nodiscard]] DeathKind ParseDeath(std::string_view a_text, DeathKind a_fallback)
		{
			const auto v = Lower(Trim(a_text));
			if (v == "motes" || v == "dissipate" || v == "light") {
				return DeathKind::Motes;
			}
			if (v == "residue" || v == "leave") {
				return DeathKind::Residue;
			}
			if (v == "flash" || v == "evaporate") {
				return DeathKind::Flash;
			}
			if (v == "implode" || v == "silent") {
				return DeathKind::Implode;
			}
			if (v == "sparks" || v == "arcs") {
				return DeathKind::Sparks;
			}
			if (v == "solidify" || v == "harden" || v == "scrap") {
				return DeathKind::Solidify;
			}
			if (v == "crystal" || v == "freeze") {
				return DeathKind::Crystal;
			}
			if (v == "collapse" || v == "arccollapse") {
				return DeathKind::Collapse;
			}
			if (v == "char") {
				return DeathKind::Char;
			}
			if (v == "web" || v == "webbing") {
				return DeathKind::Web;
			}
			return a_fallback;
		}

		[[nodiscard]] PhaseAction ParsePhaseAction(std::string_view a_text, PhaseAction a_fallback)
		{
			const auto v = Lower(Trim(a_text));
			if (v == "phasefluid" || v == "phase") {
				return PhaseAction::PhaseFluid;
			}
			if (v == "solidify" || v == "solid") {
				return PhaseAction::Solidify;
			}
			if (v == "ignite" || v == "burn") {
				return PhaseAction::Ignite;
			}
			if (v == "crystallize" || v == "crystal") {
				return PhaseAction::Crystallize;
			}
			if (v == "chainlink" || v == "chain") {
				return PhaseAction::ChainLink;
			}
			if (v == "arcburst" || v == "arc") {
				return PhaseAction::ArcBurst;
			}
			if (v == "flamejet" || v == "jet") {
				return PhaseAction::FlameJet;
			}
			if (v == "lavaburst" || v == "lava") {
				return PhaseAction::LavaBurst;
			}
			if (v == "phaseout" || v == "out") {
				return PhaseAction::PhaseOut;
			}
			if (v == "teleport" || v == "rift") {
				return PhaseAction::Teleport;
			}
			if (v == "harden") {
				return PhaseAction::Harden;
			}
			if (v == "condense") {
				return PhaseAction::Condense;
			}
			if (v == "none" || v.empty()) {
				return PhaseAction::None;
			}
			return a_fallback;
		}

		void DeriveGpu(Def& a_d)
		{
			a_d.gravMul = std::clamp(a_d.density, 0.05f, 2.80f);
			a_d.bounceMul = std::clamp(1.0f - (a_d.surfaceTension * 1.6f), 0.05f, 0.95f);
			a_d.slide = std::clamp(1.0f - (a_d.viscosity * 0.90f), 0.12f, 1.0f);
			a_d.air = std::clamp(0.920f + (std::clamp(a_d.density, 0.0f, 2.5f) / 2.5f) * 0.075f, 0.920f, 0.995f);
		}

		void ApplyPhys(
			std::uint32_t a_id,
			float         a_density,
			float         a_visc,
			float         a_tension,
			float         a_cond,
			float         a_mag,
			float         a_freeze,
			float         a_melt,
			float         a_vap,
			float         a_ignite,
			std::uint32_t a_damage,
			std::uint8_t  a_splitMin,
			std::uint8_t  a_splitMax,
			float         a_vel,
			float         a_mergeDmg,
			float         a_mergeInst,
			float         a_residue,
			DeathKind     a_death,
			PhaseAction   a_phase,
			float         a_phaseInst,
			float         a_phaseAeth,
			float         a_phaseMag)
		{
			if (a_id >= kMaxSlots) {
				return;
			}
			auto& d = g_state.defs[a_id];
			d.density = a_density;
			d.viscosity = a_visc;
			d.surfaceTension = a_tension;
			d.conductivity = a_cond;
			d.magneticAffinity = a_mag;
			d.freezeC = a_freeze;
			d.meltC = a_melt;
			d.vaporizeC = a_vap;
			d.igniteC = a_ignite;
			d.damageMask = a_damage;
			d.splitMin = a_splitMin;
			d.splitMax = a_splitMax;
			d.splitVelInherit = a_vel;
			d.mergeDamage = a_mergeDmg;
			d.mergeInstability = a_mergeInst;
			d.residueSeconds = a_residue;
			d.death = a_death;
			d.phaseAction = a_phase;
			d.phaseInstability = a_phaseInst;
			d.phaseAether = a_phaseAeth;
			d.phaseMagnetic = a_phaseMag;
		}

		void AddName(std::uint32_t a_id, std::string_view a_name, bool a_alias)
		{
			auto bind = [&](const std::string& key) {
				if (key.empty() || a_id >= kMaxSlots) {
					return;
				}
				auto it = g_state.names.find(key);
				if (it != g_state.names.end() && it->second != a_id) {
					REX::WARN(
						"[Materials] name '{}' already used by id {} — not binding to {}.",
						key,
						it->second,
						a_id);
					return;
				}
				g_state.names[key] = a_id;
			};
			auto key = Lower(Trim(a_name));
			if (key.empty() || a_id >= kMaxSlots) {
				return;
			}
			bind(key);
			if (!a_alias && g_state.defs[a_id].name.empty()) {
				g_state.defs[a_id].name = key;
			}
			if (key.find('_') != std::string::npos) {
				std::string spaced = key;
				for (auto& c : spaced) {
					if (c == '_') {
						c = ' ';
					}
				}
				bind(spaced);
			}
		}

		void RegisterMix(std::uint32_t a_a, std::uint32_t a_b, std::uint32_t a_result)
		{
			if (a_a == a_b || a_a >= kMaxSlots || a_b >= kMaxSlots || a_result >= kMaxSlots) {
				return;
			}
			const auto key = PackPair(a_a, a_b);
			auto it = g_state.mixes.find(key);
			if (it != g_state.mixes.end() && it->second != a_result) {
				REX::WARN(
					"[Materials] mix {}+{} already → {} — not rebinding to {}.",
					a_a,
					a_b,
					it->second,
					a_result);
				return;
			}
			g_state.mixes[key] = a_result;
			auto putGpu = [&](std::uint32_t self, std::uint32_t other) {
				const auto idx = self * kMaxSlots + other;
				auto git = g_state.particleReact.find(idx);
				if (git != g_state.particleReact.end() && git->second != a_result) {
					REX::WARN(
						"[Materials] ParticleReact {}+{} already → {} — mix {} skipped.",
						self,
						other,
						git->second,
						a_result);
					return;
				}
				g_state.particleReact[idx] = a_result;
			};
			putGpu(a_a, a_b);
			putGpu(a_b, a_a);
		}

		// Directed ParticleReact cell. Skip when occupied by a different product.
		void RegisterParticleReactCell(std::uint32_t a_self, std::uint32_t a_other, std::uint32_t a_prod)
		{
			if (a_self >= kMaxSlots || a_other >= kMaxSlots || a_prod == kReactNone) {
				return;
			}
			const auto idx = a_self * kMaxSlots + a_other;
			auto it = g_state.particleReact.find(idx);
			if (it != g_state.particleReact.end() && it->second != a_prod) {
				REX::WARN(
					"[Materials] BecomeWith/ParticleReact {}+{} already → {} — {} skipped.",
					a_self,
					a_other,
					it->second,
					a_prod);
				return;
			}
			g_state.particleReact[idx] = a_prod;
		}

		void SetBecomeSibling(std::uint32_t a_id, std::string_view a_key, std::string_view a_tok)
		{
			if (a_id >= kMaxSlots) {
				return;
			}
			const auto raw = Trim(a_tok);
			if (raw.empty()) {
				return;
			}
			const auto sib = ResolveToken(raw);
			if (!sib || *sib == 0) {
				REX::WARN("[Materials] id {} {}='{}' unknown — ignored.", a_id, a_key, raw);
				return;
			}
			if (*sib == a_id) {
				REX::WARN("[Materials] id {} {}= self — ignored.", a_id, a_key);
				return;
			}
			auto& d = g_state.defs[a_id];
			const auto k = Lower(a_key);
			if (k == "becomesolid") {
				d.becomeSolid = *sib;
			} else if (k == "becomeliquid") {
				d.becomeLiquid = *sib;
			} else if (k == "becomegas") {
				d.becomeGas = *sib;
			}
		}

		void QueueBecomeWith(std::uint32_t a_self, std::string_view a_spec)
		{
			auto raw = Trim(a_spec);
			if (raw.empty() || a_self >= kMaxSlots) {
				return;
			}
			// catalyst:aTo,bTo  (also catalyst=aTo,bTo)
			std::size_t mid = raw.find(':');
			if (mid == std::string::npos) {
				mid = raw.find('=');
			}
			if (mid == std::string::npos) {
				REX::WARN(
					"[Materials] id {} BecomeWith='{}' needs catalyst:aTo,bTo.",
					a_self,
					raw);
				return;
			}
			g_state.pendingBecomeWith.push_back(PendingBecomeWith{
				a_self,
				Trim(raw.substr(0, mid)),
				Trim(raw.substr(mid + 1)),
			});
		}

		void ApplyBecomeKeys(const SFCF::Ini& a_ini, std::uint32_t a_id, std::string_view a_section)
		{
			const auto solid = a_ini.GetString(a_section, "BecomeSolid", "");
			if (!solid.empty()) {
				SetBecomeSibling(a_id, "BecomeSolid", solid);
			}
			const auto liquid = a_ini.GetString(a_section, "BecomeLiquid", "");
			if (!liquid.empty()) {
				SetBecomeSibling(a_id, "BecomeLiquid", liquid);
			}
			const auto gas = a_ini.GetString(a_section, "BecomeGas", "");
			if (!gas.empty()) {
				SetBecomeSibling(a_id, "BecomeGas", gas);
			}
			// One BecomeWith= key, plus BecomeWith.N / BecomeWithN extras from pairs.
			const auto one = a_ini.GetString(a_section, "BecomeWith", "");
			if (!one.empty()) {
				QueueBecomeWith(a_id, one);
			}
			for (const auto& [key, val] : a_ini.GetSectionPairs(a_section)) {
				const auto k = Lower(Trim(key));
				if (k == "becomewith") {
					continue; // already via GetString
				}
				if (k.starts_with("becomewith.") ||
				    (k.starts_with("becomewith") && k.size() > 10 &&
				     std::isdigit(static_cast<unsigned char>(k[10])))) {
					QueueBecomeWith(a_id, val);
				}
			}
		}

		void RegisterBecomeReactions()
		{
			for (const auto& row : g_state.pendingBecomeWith) {
				const auto cat = ResolveToken(row.catalyst);
				if (!cat) {
					REX::WARN(
						"[Materials] BecomeWith id {} catalyst '{}' unknown — skipped.",
						row.self,
						row.catalyst);
					continue;
				}
				auto raw = Trim(row.products);
				std::size_t mid = raw.find(',');
				if (mid == std::string::npos) {
					mid = raw.find('+');
				}
				bool okA = false;
				bool okB = false;
				const auto aTo = ResolveProduct(
					mid == std::string::npos ? raw : raw.substr(0, mid),
					okA);
				const auto bTo = ResolveProduct(
					mid == std::string::npos ? "keep"sv : raw.substr(mid + 1),
					okB);
				if (!okA || !okB) {
					REX::WARN(
						"[Materials] BecomeWith id {}+{} products '{}' unknown — skipped.",
						row.self,
						*cat,
						row.products);
					continue;
				}
				RegisterParticleReactCell(row.self, *cat, aTo);
				RegisterParticleReactCell(*cat, row.self, bTo);
			}
			g_state.pendingBecomeWith.clear();
		}

		bool BlendFromParents(
			std::uint32_t        a_dst,
			const std::uint32_t* a_ids,
			const float*         a_w,
			std::uint32_t        a_n,
			bool                 a_mix)
		{
			if (a_n < 2 || a_n > kMaxParents || a_dst >= kMaxSlots || !a_ids || !a_w) {
				return false;
			}
			float w[kMaxParents]{};
			float sum = 0.0f;
			for (std::uint32_t i = 0; i < a_n; ++i) {
				if (a_ids[i] >= kMaxSlots || a_ids[i] == a_dst || !g_state.defs[a_ids[i]].defined) {
					REX::WARN("[Materials] id {} composite parent {} missing.", a_dst, a_ids[i]);
					return false;
				}
				w[i] = a_w[i] > 0.0f ? a_w[i] : 1.0f;
				sum += w[i];
			}
			if (sum <= 0.0f) {
				return false;
			}
			for (std::uint32_t i = 0; i < a_n; ++i) {
				w[i] /= sum;
			}

			auto& d = g_state.defs[a_dst];
			const auto keepName = d.name;
			const bool keepBuiltin = d.builtin;
			d = Def{};
			d.name = keepName;
			d.builtin = keepBuiltin;
			d.defined = true;
			d.parentCount = static_cast<std::uint8_t>(a_n);
			d.speed = 0.0f;
			d.spread = 0.0f;
			d.hp = 0.0f;
			d.impulse = 0.0f;
			d.debris = 0;
			d.gravMul = 0.0f;
			d.bounceMul = 0.0f;
			d.slide = 0.0f;
			d.air = 0.0f;
			d.density = 0.0f;
			d.viscosity = 0.0f;
			d.surfaceTension = 0.0f;
			d.conductivity = 0.0f;
			d.magneticAffinity = 0.0f;
			d.splitVelInherit = 0.0f;
			d.mergeDamage = 0.0f;
			d.mergeInstability = 0.0f;
			d.residueSeconds = 0.0f;
			d.albedoR = 0.0f;
			d.albedoG = 0.0f;
			d.albedoB = 0.0f;
			d.splitMin = 0;
			d.splitMax = 0;
			d.damageMask = 0;
			d.hide = false;
			d.sparks = false;
			d.shatter = false;
			d.tissue = false;
			d.phaseFluid = false;
			d.emitLiquid = false;
			for (std::uint32_t i = 0; i < a_n; ++i) {
				d.parents[i] = a_ids[i];
				d.parentW[i] = w[i];
			}

			float deathW[16]{};
			float phaseW[16]{};
			float kindW[4]{};
			auto accTemp = [](float& out, float& wt, float v) {
				if (v < kNoTemp * 0.5f) {
					out += v;
					wt += 1.0f;
				}
			};
			auto accThresh = [](float& out, float& wt, float v) {
				if (v > kNoThreshold + 0.0001f) {
					out += v;
					wt += 1.0f;
				}
			};

			float freeze = 0, freezeW = 0, melt = 0, meltW = 0, vap = 0, vapW = 0;
			float ignite = 0, igniteW = 0, condense = 0, condenseW = 0;
			float pInst = 0, pInstW = 0, pAeth = 0, pAethW = 0, pMag = 0, pMagW = 0;

			for (std::uint32_t i = 0; i < a_n; ++i) {
				const auto& s = g_state.defs[a_ids[i]];
				const float wi = w[i];
				d.speed += s.speed * wi;
				d.spread += s.spread * wi;
				d.hp += s.hp * wi;
				d.impulse += s.impulse * wi;
				d.debris += static_cast<std::uint32_t>(s.debris * wi + 0.5f);
				d.gravMul += s.gravMul * wi;
				d.bounceMul += s.bounceMul * wi;
				d.slide += s.slide * wi;
				d.air += s.air * wi;
				d.density += s.density * wi;
				d.viscosity += s.viscosity * wi;
				d.surfaceTension += s.surfaceTension * wi;
				d.conductivity += s.conductivity * wi;
				d.magneticAffinity += s.magneticAffinity * wi;
				d.splitVelInherit += s.splitVelInherit * wi;
				d.mergeDamage += s.mergeDamage * wi;
				d.mergeInstability += s.mergeInstability * wi;
				d.residueSeconds += s.residueSeconds * wi;
				d.contact.healthPerSecond += s.contact.healthPerSecond * wi;
				d.contact.linger += s.contact.linger * wi;
				d.contact.reactObjects |= s.contact.reactObjects && wi > 0.0f;
				// Arbitrary spells are not blendable. Give a composite its own spell.
				d.albedoR += s.albedoR * wi;
				d.albedoG += s.albedoG * wi;
				d.albedoB += s.albedoB * wi;
				d.splitMin = static_cast<std::uint8_t>(
					d.splitMin + static_cast<std::uint8_t>(s.splitMin * wi + 0.5f));
				d.splitMax = static_cast<std::uint8_t>(
					d.splitMax + static_cast<std::uint8_t>(s.splitMax * wi + 0.5f));
				d.damageMask |= s.damageMask;
				d.hide = d.hide || s.hide;
				d.sparks = d.sparks || s.sparks;
				d.shatter = d.shatter || s.shatter;
				d.tissue = d.tissue || s.tissue;
				d.phaseFluid = d.phaseFluid || s.phaseFluid;
				accTemp(freeze, freezeW, s.freezeC);
				accTemp(melt, meltW, s.meltC);
				accTemp(vap, vapW, s.vaporizeC);
				accTemp(ignite, igniteW, s.igniteC);
				accTemp(condense, condenseW, s.condenseC);
				accThresh(pInst, pInstW, s.phaseInstability);
				accThresh(pAeth, pAethW, s.phaseAether);
				accThresh(pMag, pMagW, s.phaseMagnetic);
				const auto di = static_cast<unsigned>(s.death);
				if (di < 16) {
					deathW[di] += wi;
				}
				const auto pi = static_cast<unsigned>(s.phaseAction);
				if (pi < 16) {
					phaseW[pi] += wi;
				}
				if (s.gas) {
					kindW[2] += wi;
				} else if (s.solid) {
					kindW[1] += wi;
				} else if (s.granular) {
					kindW[3] += wi;
				} else {
					kindW[0] += wi;
				}
			}

			d.mergeInstability += 0.03f * static_cast<float>(a_n - 1);
			if (d.splitMin < 1) {
				d.splitMin = 1;
			}
			if (d.splitMax < d.splitMin) {
				d.splitMax = d.splitMin;
			}
			d.freezeC = freezeW > 0.0f ? freeze / freezeW : kNoTemp;
			d.meltC = meltW > 0.0f ? melt / meltW : kNoTemp;
			d.vaporizeC = vapW > 0.0f ? vap / vapW : kNoTemp;
			d.igniteC = igniteW > 0.0f ? ignite / igniteW : kNoTemp;
			d.condenseC = condenseW > 0.0f ? condense / condenseW : kNoTemp;
			d.phaseInstability = pInstW > 0.0f ? pInst / pInstW : kNoThreshold;
			d.phaseAether = pAethW > 0.0f ? pAeth / pAethW : kNoThreshold;
			d.phaseMagnetic = pMagW > 0.0f ? pMag / pMagW : kNoThreshold;

			unsigned deathBest = 0;
			unsigned phaseBest = 0;
			for (unsigned i = 1; i < 16; ++i) {
				if (deathW[i] > deathW[deathBest]) {
					deathBest = i;
				}
				if (phaseW[i] > phaseW[phaseBest]) {
					phaseBest = i;
				}
			}
			d.death = static_cast<DeathKind>(deathBest);
			d.phaseAction = static_cast<PhaseAction>(phaseBest);

			unsigned kindBest = 0;
			for (unsigned i = 1; i < 4; ++i) {
				if (kindW[i] > kindW[kindBest]) {
					kindBest = i;
				}
			}
			d.gas = kindBest == 2;
			d.solid = kindBest == 1;
			d.granular = kindBest == 3;
			d.emitLiquid = kindBest == 0 || kindBest == 2;

			g_state.sectionApplied[a_dst] = true;
			if (a_mix && a_n == 2) {
				RegisterMix(a_ids[0], a_ids[1], a_dst);
			} else if (a_mix && a_n != 2) {
				REX::WARN("[Materials] id {} Mix= needs exactly 2 parents.", a_dst);
			}
			return true;
		}

		[[nodiscard]] bool ParseCompositeList(
			std::string_view a_raw,
			std::uint32_t*   a_ids,
			float*           a_w,
			std::uint32_t&   a_n)
		{
			a_n = 0;
			std::size_t start = 0;
			const auto text = Trim(a_raw);
			while (start <= text.size() && a_n < kMaxParents) {
				const auto comma = text.find(',', start);
				const auto piece = Trim(
					text.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
				if (!piece.empty()) {
					// An owning string: Trim() returns a temporary, and a view of it
					// dangled (2026-12-15: parents printed as blanks and composites
					// 52 / 53 were rejected as "needs 2-4 known parents").
					std::string name = piece;
					float weight = 1.0f;
					auto sep = piece.find(':');
					if (sep == std::string_view::npos) {
						sep = piece.find('*');
					}
					if (sep != std::string_view::npos) {
						name = Trim(piece.substr(0, sep));
						const auto wtok = Trim(piece.substr(sep + 1));
						std::from_chars(wtok.data(), wtok.data() + wtok.size(), weight);
					}
					const auto id = ResolveToken(name);
					if (!id) {
						REX::WARN("[Materials] composite parent '{}' unknown.", name);
						return false;
					}
					a_ids[a_n] = *id;
					a_w[a_n] = weight;
					++a_n;
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}
			return a_n >= 2;
		}

		void SeedGpu(Def& a_d, std::uint32_t a_id)
		{
			// Matches the former integrate-shader if-chain.
			struct Row
			{
				float g, b, s, a;
			};
			constexpr Row k[] = {
				{ 1.00f, 1.00f, 1.00f, 1.000f }, { 1.00f, 1.00f, 1.00f, 1.000f },
				{ 1.00f, 1.00f, 1.00f, 1.000f }, { 1.00f, 1.00f, 1.00f, 1.000f },
				{ 1.05f, 0.35f, 0.52f, 0.988f }, { 1.00f, 0.25f, 1.00f, 1.000f },
				{ 1.20f, 0.12f, 0.35f, 0.970f }, { 1.05f, 0.58f, 0.72f, 0.995f },
				{ 0.92f, 0.38f, 0.88f, 0.990f }, { 1.50f, 0.08f, 0.22f, 0.960f },
				{ 1.12f, 0.22f, 0.48f, 0.982f }, { 0.78f, 0.45f, 0.55f, 0.988f },
				{ 0.72f, 0.62f, 0.68f, 0.992f }, { 1.18f, 0.28f, 0.38f, 0.985f },
				{ 1.15f, 0.20f, 0.55f, 0.980f }, { 1.40f, 0.12f, 0.32f, 0.965f },
				{ 0.90f, 0.75f, 0.88f, 0.988f }, { 1.05f, 0.25f, 0.60f, 0.978f },
				{ 0.15f, 0.90f, 0.95f, 0.940f }, { 1.85f, 0.42f, 0.65f, 0.990f },
				{ 0.08f, 0.95f, 1.00f, 0.920f }, { 0.85f, 0.40f, 0.55f, 0.970f },
				{ 1.35f, 0.22f, 0.40f, 0.972f }, { 0.70f, 0.15f, 0.45f, 0.975f },
				{ 1.55f, 0.08f, 0.18f, 0.955f }, { 1.90f, 0.15f, 0.30f, 0.968f },
				{ 1.55f, 0.18f, 0.42f, 0.974f }, { 1.35f, 0.18f, 0.42f, 0.975f },
				{ 1.70f, 0.10f, 0.16f, 0.962f }, { 1.10f, 0.18f, 0.42f, 0.978f },
				{ 1.15f, 0.32f, 0.40f, 0.984f }, { 1.22f, 0.24f, 0.36f, 0.980f },
				{ 0.42f, 0.28f, 0.72f, 0.988f }, { 1.68f, 0.14f, 0.22f, 0.966f },
				{ 1.55f, 0.12f, 0.22f, 0.966f }, { 1.50f, 0.10f, 0.18f, 0.963f },
				{ 1.95f, 0.06f, 0.12f, 0.955f }, { 1.02f, 0.80f, 0.88f, 0.990f },
			};
			static_assert(std::size(k) == static_cast<unsigned>(Emit::Material::Count));
			if (a_id < std::size(k)) {
				a_d.gravMul = k[a_id].g;
				a_d.bounceMul = k[a_id].b;
				a_d.slide = k[a_id].s;
				a_d.air = k[a_id].a;
			}
		}

		void SeedWorldScience()
		{
			using M = Emit::Material;
			constexpr auto kNo = kNoTemp;
			constexpr auto kOff = kNoThreshold;
			constexpr auto steel = WorldId::Steel;
			constexpr auto stainless = WorldId::Stainless;
			constexpr auto aluminum = WorldId::Aluminum;
			constexpr auto titanium = WorldId::Titanium;
			constexpr auto tungsten = WorldId::Tungsten;
			constexpr auto lead = WorldId::Lead;
			constexpr auto tin = WorldId::Tin;
			constexpr auto nickel = WorldId::Nickel;
			constexpr auto zinc = WorldId::Zinc;
			constexpr auto bronze = WorldId::Bronze;
			constexpr auto granite = WorldId::Granite;
			constexpr auto marble = WorldId::Marble;
			constexpr auto concrete = WorldId::Concrete;
			constexpr auto limestone = WorldId::Limestone;
			constexpr auto dirt = WorldId::Dirt;
			constexpr auto rubber = WorldId::Rubber;
			constexpr auto leather = WorldId::Leather;
			constexpr auto cloth = WorldId::Cloth;
			constexpr auto carbon = WorldId::CarbonFiber;
			constexpr auto seawater = WorldId::Seawater;
			constexpr auto ethanol = WorldId::Ethanol;
			constexpr auto honey = WorldId::Honey;
			constexpr auto glycerol = WorldId::Glycerol;
			constexpr auto snow = WorldId::Snow;
			static_assert(WorldId::Last - WorldId::First + 1 == 24);
			const auto water = static_cast<std::uint32_t>(M::Water);
			const auto lava = static_cast<std::uint32_t>(M::Lava);
			const auto acid = static_cast<std::uint32_t>(M::Acid);
			const auto ice = static_cast<std::uint32_t>(M::Ice);
			const auto sand = static_cast<std::uint32_t>(M::Sand);
			const auto ember = static_cast<std::uint32_t>(M::Ember);
			const auto mist = static_cast<std::uint32_t>(M::Mist);
			const auto slag = static_cast<std::uint32_t>(M::MagmaGlass);

			auto stamp = [&](
							 std::uint32_t id,
							 std::uint32_t like,
							 const char*   name,
							 float         albedoR,
							 float         albedoG,
							 float         albedoB) -> Def& {
				auto& d = g_state.defs[id];
				d = g_state.defs[like];
				d.name = name;
				d.builtin = true;
				d.defined = true;
				d.albedoR = albedoR;
				d.albedoG = albedoG;
				d.albedoB = albedoB;
				g_state.sectionApplied[id] = true;
				AddName(id, name, false);
				return d;
			};

			auto morph = [&](std::uint32_t a, std::uint32_t b, float delta) {
				g_state.reactions[PackPair(a, b)] = delta;
			};
			auto gpuSelf = [&](std::uint32_t self, std::uint32_t other, std::uint32_t becomes) {
				if (becomes != kReactNone) {
					g_state.particleReact[self * kMaxSlots + other] = becomes;
				}
			};

			// Solids: solver density is iron-normalized (catalog iron 2.50 ≈ 7.87 g/cm³)
			// clamp 0.45–2.75. Liquids use specific gravity. MeltC is °C.

			{
				auto& d = stamp(steel, static_cast<std::uint32_t>(M::Metal), "steel", 0.62f, 0.64f, 0.66f);
				ApplyPhys(steel, 2.49f, 0.00f, 0.00f, 0.32f, 0.82f, kNo, 1510.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 4, 9, 0.32f, 0.16f, 0.03f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.42f);
				d.hp = 110.0f;
				d.impulse = 2.4f;
				d.debris = 88;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(steel, "mildsteel", true);
				AddName(steel, "carbonsteel", true);
			}
			{
				auto& d = stamp(stainless, steel, "stainless", 0.74f, 0.76f, 0.78f);
				ApplyPhys(stainless, 2.52f, 0.00f, 0.00f, 0.22f, 0.12f, kNo, 1450.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 3, 8, 0.30f, 0.14f, 0.03f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.18f);
				d.hp = 118.0f;
				d.sparks = true;
				DeriveGpu(d);
				AddName(stainless, "stainlesssteel", true);
				AddName(stainless, "inox", true);
			}
			{
				auto& d = stamp(aluminum, static_cast<std::uint32_t>(M::Metal), "aluminum", 0.80f, 0.82f, 0.84f);
				ApplyPhys(aluminum, 0.86f, 0.00f, 0.00f, 0.61f, 0.00f, kNo, 660.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 6, 14, 0.45f, 0.10f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 48.0f;
				d.impulse = 3.5f;
				d.debris = 140;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(aluminum, "aluminium", true);
				AddName(aluminum, "al", true);
			}
			{
				auto& d = stamp(titanium, static_cast<std::uint32_t>(M::Metal), "titanium", 0.55f, 0.54f, 0.52f);
				ApplyPhys(titanium, 1.43f, 0.00f, 0.00f, 0.18f, 0.00f, kNo, 1668.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 3, 7, 0.28f, 0.14f, 0.03f, 0.0f, DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 100.0f;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(titanium, "ti", true);
			}
			{
				auto& d = stamp(tungsten, static_cast<std::uint32_t>(M::Metal), "tungsten", 0.38f, 0.38f, 0.40f);
				ApplyPhys(tungsten, 2.75f, 0.00f, 0.00f, 0.31f, 0.00f, kNo, 3422.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 2, 6, 0.22f, 0.20f, 0.02f, 0.0f, DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 140.0f;
				d.impulse = 2.0f;
				d.debris = 64;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(tungsten, "w", true);
				AddName(tungsten, "wolfram", true);
			}
			{
				auto& d = stamp(lead, static_cast<std::uint32_t>(M::Metal), "lead", 0.34f, 0.35f, 0.38f);
				ApplyPhys(lead, 2.75f, 0.00f, 0.00f, 0.18f, 0.00f, kNo, 327.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 8, 16, 0.50f, 0.08f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 16.0f;
				d.impulse = 4.5f;
				d.debris = 180;
				d.sparks = false;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(lead, "pb", true);
			}
			{
				auto& d = stamp(tin, static_cast<std::uint32_t>(M::Metal), "tin", 0.72f, 0.72f, 0.70f);
				ApplyPhys(tin, 2.32f, 0.00f, 0.00f, 0.15f, 0.00f, kNo, 232.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 6, 12, 0.48f, 0.08f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 22.0f;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(tin, "sn", true);
			}
			{
				auto& d = stamp(nickel, static_cast<std::uint32_t>(M::Metal), "nickel", 0.58f, 0.56f, 0.52f);
				ApplyPhys(nickel, 2.65f, 0.00f, 0.00f, 0.22f, 0.70f, kNo, 1455.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 4, 8, 0.32f, 0.14f, 0.03f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.35f);
				d.hp = 90.0f;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(nickel, "ni", true);
			}
			{
				auto& d = stamp(zinc, static_cast<std::uint32_t>(M::Metal), "zinc", 0.70f, 0.72f, 0.68f);
				ApplyPhys(zinc, 2.27f, 0.00f, 0.00f, 0.27f, 0.00f, kNo, 420.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 5, 11, 0.42f, 0.10f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 35.0f;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(zinc, "zn", true);
			}
			{
				auto& d = stamp(bronze, static_cast<std::uint32_t>(M::Copper), "bronze", 0.72f, 0.48f, 0.22f);
				ApplyPhys(bronze, 2.48f, 0.00f, 0.00f, 0.28f, 0.08f, kNo, 950.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 4, 9, 0.34f, 0.14f, 0.03f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.20f);
				d.hp = 72.0f;
				d.sparks = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
			}
			{
				auto& d = stamp(granite, static_cast<std::uint32_t>(M::Ceramic), "granite", 0.45f, 0.42f, 0.38f);
				ApplyPhys(granite, 2.35f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, 1215.0f, kNo, kNo, Dmg::Impact, 6, 14, 0.55f, 0.04f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 70.0f;
				d.shatter = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(granite, "stone", true);
				AddName(granite, "rock", true);
			}
			{
				auto& d = stamp(marble, granite, "marble", 0.88f, 0.86f, 0.82f);
				ApplyPhys(marble, 2.28f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, 825.0f, kNo, kNo, Dmg::Impact, 7, 16, 0.58f, 0.04f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 40.0f;
				d.shatter = true;
				DeriveGpu(d);
				AddName(marble, "calcite", true);
			}
			{
				auto& d = stamp(concrete, granite, "concrete", 0.55f, 0.54f, 0.52f);
				ApplyPhys(concrete, 2.15f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, 1200.0f, kNo, kNo, Dmg::Impact, 8, 16, 0.52f, 0.05f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 55.0f;
				d.shatter = true;
				DeriveGpu(d);
				AddName(concrete, "cement", true);
			}
			{
				auto& d = stamp(limestone, marble, "limestone", 0.82f, 0.78f, 0.70f);
				ApplyPhys(limestone, 2.10f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, 825.0f, kNo, kNo, Dmg::Impact, 8, 18, 0.60f, 0.04f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 32.0f;
				d.shatter = true;
				DeriveGpu(d);
			}
			{
				auto& d = stamp(dirt, sand, "dirt", 0.42f, 0.32f, 0.18f);
				ApplyPhys(dirt, 1.35f, 0.08f, 0.04f, 0.02f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 10, 20, 0.62f, 0.03f, 0.02f, 0.8f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 12.0f;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(dirt, "soil", true);
				AddName(dirt, "earth", true);
				AddName(dirt, "loam", true);
			}
			{
				auto& d = stamp(rubber, static_cast<std::uint32_t>(M::Plastic), "rubber", 0.16f, 0.14f, 0.12f);
				ApplyPhys(rubber, 0.92f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, kNo, kNo, 260.0f, Dmg::Impact, 4, 8, 0.35f, 0.06f, 0.05f, 0.0f, DeathKind::Char, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 28.0f;
				d.bounceMul = 0.85f;
				d.granular = true;
				d.emitLiquid = false;
				d.gravMul = 0.92f;
				d.slide = 0.55f;
				AddName(rubber, "elastomer", true);
			}
			{
				auto& d = stamp(leather, static_cast<std::uint32_t>(M::Flesh), "leather", 0.45f, 0.28f, 0.16f);
				ApplyPhys(leather, 0.86f, 0.20f, 0.08f, 0.05f, 0.00f, kNo, kNo, kNo, 220.0f, Dmg::Impact, 5, 10, 0.45f, 0.06f, 0.04f, 0.6f, DeathKind::Char, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 20.0f;
				d.hide = true;
				d.tissue = true;
				d.granular = false;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(leather, "hide", true);
			}
			{
				auto& d = stamp(cloth, static_cast<std::uint32_t>(M::Paper), "cloth", 0.70f, 0.68f, 0.62f);
				ApplyPhys(cloth, 0.40f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, kNo, kNo, 250.0f, Dmg::Fire | Dmg::Impact, 12, 24, 0.75f, 0.02f, 0.05f, 0.0f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.55f, kOff);
				d.hp = 8.0f;
				d.hide = true;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(cloth, "fabric", true);
				AddName(cloth, "textile", true);
			}
			{
				auto& d = stamp(carbon, static_cast<std::uint32_t>(M::Plastic), "carbon_fiber", 0.12f, 0.12f, 0.14f);
				ApplyPhys(carbon, 1.55f, 0.00f, 0.00f, 0.55f, 0.00f, kNo, kNo, kNo, 600.0f, Dmg::Impact, 3, 7, 0.28f, 0.08f, 0.03f, 0.0f, DeathKind::Char, PhaseAction::None, kOff, kOff, kOff);
				d.hp = 95.0f;
				d.granular = true;
				d.emitLiquid = false;
				DeriveGpu(d);
				AddName(carbon, "carbonfibre", true);
				AddName(carbon, "cfrp", true);
			}
			{
				auto& d = stamp(seawater, water, "seawater", 0.12f, 0.38f, 0.46f);
				ApplyPhys(seawater, 1.025f, 0.42f, 0.26f, 0.70f, 0.00f, -2.0f, -2.0f, 100.4f, kNo, Dmg::Impact, 6, 12, 0.50f, 0.05f, 0.02f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
				d.gas = false;
				d.granular = false;
				d.solid = false;
				d.emitLiquid = true;
				DeriveGpu(d);
				AddName(seawater, "brinewater", true);
				AddName(seawater, "ocean", true);
			}
			{
				auto& d = stamp(ethanol, static_cast<std::uint32_t>(M::Volatile), "ethanol", 0.88f, 0.90f, 0.94f);
				ApplyPhys(ethanol, 0.789f, 0.22f, 0.18f, 0.02f, 0.00f, -114.0f, -114.0f, 78.0f, 13.0f, Dmg::Fire, 8, 16, 0.60f, 0.08f, 0.06f, 0.0f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.75f, kOff);
				d.gas = false;
				d.granular = false;
				d.emitLiquid = true;
				DeriveGpu(d);
				AddName(ethanol, "alcohol", true);
				AddName(ethanol, "etoh", true);
			}
			{
				auto& d = stamp(honey, static_cast<std::uint32_t>(M::Sludge), "honey", 0.82f, 0.55f, 0.12f);
				ApplyPhys(honey, 1.42f, 0.92f, 0.48f, 0.02f, 0.00f, kNo, kNo, kNo, 180.0f, Dmg::Impact, 3, 6, 0.25f, 0.12f, 0.06f, 2.0f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
				d.emitLiquid = true;
				d.granular = false;
				DeriveGpu(d);
			}
			{
				auto& d = stamp(glycerol, honey, "glycerol", 0.78f, 0.84f, 0.80f);
				ApplyPhys(glycerol, 1.26f, 0.88f, 0.42f, 0.05f, 0.00f, 18.0f, 18.0f, 290.0f, 160.0f, Dmg::Impact, 3, 6, 0.28f, 0.10f, 0.05f, 1.2f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
				d.emitLiquid = true;
				DeriveGpu(d);
				AddName(glycerol, "glycerin", true);
			}
			{
				auto& d = stamp(snow, ice, "snow", 0.92f, 0.94f, 0.96f);
				ApplyPhys(snow, 0.40f, 0.00f, 0.02f, 0.08f, 0.00f, 0.0f, 0.0f, kNo, kNo, Dmg::Frost, 10, 20, 0.70f, 0.04f, 0.04f, 0.0f, DeathKind::Crystal, PhaseAction::Crystallize, 0.40f, kOff, kOff);
				d.granular = true;
				d.emitLiquid = false;
				d.shatter = false;
				DeriveGpu(d);
			}

			morph(steel, acid, 0.14f);
			morph(stainless, acid, 0.06f);
			morph(aluminum, acid, 0.22f);
			morph(titanium, acid, 0.05f);
			morph(lead, acid, 0.10f);
			morph(tin, acid, 0.12f);
			morph(zinc, acid, 0.18f);
			morph(bronze, acid, 0.12f);
			morph(nickel, acid, 0.10f);
			morph(seawater, steel, 0.12f);
			morph(seawater, aluminum, 0.08f);
			morph(seawater, lava, 0.20f);
			morph(ethanol, lava, 0.32f);
			morph(ethanol, ember, 0.28f);
			morph(cloth, lava, 0.32f);
			morph(cloth, ember, 0.30f);
			morph(cloth, water, 0.16f);
			morph(rubber, lava, 0.18f);
			morph(leather, lava, 0.22f);
			morph(leather, ember, 0.18f);
			morph(marble, acid, 0.22f);
			morph(limestone, acid, 0.24f);
			morph(concrete, acid, 0.16f);
			morph(granite, acid, 0.06f);
			morph(granite, lava, 0.18f);
			morph(dirt, water, 0.14f);
			morph(dirt, lava, 0.16f);
			morph(snow, lava, 0.24f);
			morph(snow, water, 0.10f);
			morph(honey, water, 0.10f);
			morph(carbon, lava, 0.12f);
			morph(bronze, lava, 0.14f);

			const std::uint32_t acidDie[]{ steel, aluminum, lead, tin, zinc, bronze, nickel };
			for (const auto m : acidDie) {
				gpuSelf(m, acid, kReactDie);
			}
			gpuSelf(ethanol, ember, ember);
			gpuSelf(ethanol, lava, ember);
			gpuSelf(cloth, ember, ember);
			gpuSelf(cloth, lava, ember);
			gpuSelf(rubber, lava, ember);
			gpuSelf(leather, lava, ember);
			gpuSelf(leather, ember, ember);
			gpuSelf(seawater, lava, mist);
			gpuSelf(lava, seawater, slag);
			gpuSelf(snow, lava, water);
			gpuSelf(lava, snow, slag);
			gpuSelf(snow, ember, water);
			gpuSelf(dirt, lava, slag);
			gpuSelf(concrete, lava, slag);
			gpuSelf(granite, lava, slag);
			gpuSelf(honey, water, water);
		}

#include "ElementSeed.inc"
#include "VortexSeed.inc"
#include "ResourceSeed.inc"

		// Flame colour by chemistry. A flame's colour is its temperature (hot
		// soot glows like a black body: deep red, orange, yellow, white) plus
		// the emission lines of whatever is burning: the flame test colours.
		// Clean-burning fuels (alcohol, hydrogen, sulfur) show their own blue.
		void SeedFlames()
		{
			struct Row { const char* name; float c; float r, g, b, tint; };
			static constexpr Row kRows[] = {
				// soot flames: colour is temperature only
				{ "wood", 1100.f, 1, 1, 1, 0.f },   { "paper", 1000.f, 1, 1, 1, 0.f },
				{ "cloth", 1000.f, 1, 1, 1, 0.f },  { "oil", 1200.f, 1, 1, 1, 0.f },
				{ "tar", 1100.f, 1, 1, 1, 0.f },    { "carbon", 1200.f, 1, 1, 1, 0.f },
				{ "ember", 1050.f, 1, 1, 1, 0.f },  { "iron", 1500.f, 1, 1, 1, 0.f },
				// white-hot metal fires
				{ "magnesium", 3100.f, 1, 1, 1, 0.f }, { "aluminum", 3000.f, 1, 1, 1, 0.f },
				{ "aluminium", 3000.f, 1, 1, 1, 0.f }, { "titanium", 2800.f, 1, 1, 1, 0.f },
				// clean flames: pale blue
				{ "alcohol", 1900.f, 0.25f, 0.45f, 1.0f, 0.6f }, { "ethanol", 1900.f, 0.25f, 0.45f, 1.0f, 0.6f },
				{ "fuel", 1950.f, 0.30f, 0.50f, 1.0f, 0.35f },   { "hydrogen", 2100.f, 0.50f, 0.60f, 1.0f, 0.8f },
				{ "sulfur", 1200.f, 0.25f, 0.35f, 1.0f, 0.85f },
				// flame-test colours
				{ "sodium", 1600.f, 1.0f, 0.75f, 0.15f, 0.9f },    { "copper", 1300.f, 0.15f, 1.0f, 0.45f, 0.85f },
				{ "potassium", 1400.f, 0.75f, 0.45f, 1.0f, 0.8f }, { "lithium", 1400.f, 1.0f, 0.08f, 0.18f, 0.85f },
				{ "strontium", 1400.f, 1.0f, 0.10f, 0.05f, 0.85f },{ "barium", 1400.f, 0.55f, 1.0f, 0.25f, 0.8f },
				{ "boron", 1500.f, 0.30f, 1.0f, 0.30f, 0.8f },     { "calcium", 1400.f, 1.0f, 0.40f, 0.10f, 0.75f },
				{ "caesium", 1400.f, 0.55f, 0.50f, 1.0f, 0.7f },   { "cesium", 1400.f, 0.55f, 0.50f, 1.0f, 0.7f },
				{ "rubidium", 1400.f, 0.90f, 0.30f, 0.60f, 0.7f }, { "zinc", 1400.f, 0.55f, 0.90f, 0.70f, 0.6f },
				{ "phosphorus", 1300.f, 0.90f, 0.95f, 0.70f, 0.4f },
			};
			for (const auto& row : kRows) {
				const auto it = g_state.names.find(row.name);
				if (it == g_state.names.end() || it->second >= g_state.defs.size()) {
					continue;
				}
				auto& d = g_state.defs[it->second];
				d.flameC = row.c;
				d.flameR = row.r;
				d.flameG = row.g;
				d.flameB = row.b;
				d.flameTint = row.tint;
			}
		}

		void SeedBuiltins()
		{
			static constexpr const char* kNames[] = {
				"water",      "oil",      "lava",     "acid",       "urine",
				"waste",      "sand",     "glass",    "ice",        "metal",
				"blood",      "wood",     "plastic",  "ceramic",    "gel",
				"sludge",     "volatile", "slush",    "mist",       "mercury",
				"plasma",     "ember",    "magmaglass","slime",     "tar",
				"iron",       "alloy",    "salt",     "magnetite",  "flesh",
				"bone",       "chitin",   "paper",    "silver",     "copper",
				"brass",      "gold",     "bleach"
			};
			static_assert(std::size(kNames) == static_cast<unsigned>(Emit::Material::Count));

			g_state.names.clear();
			g_state.reactions.clear();
			g_state.particleReact.clear();
			g_state.mixes.clear();
			g_state.pendingBecomeWith.clear();
			g_state.extra = 0;
			for (std::uint32_t i = 0; i < kMaxSlots; ++i) {
				auto& d = g_state.defs[i];
				d = Def{};
				g_state.sectionApplied[i] = false;
				if (i < static_cast<std::uint32_t>(Emit::Material::Count)) {
					d.name = kNames[i];
					d.speed = Emit::DefaultSpeed(i);
					d.spread = Emit::SpreadMul(i);
					d.hp = Emit::DefaultBreakHP(i);
					d.impulse = Emit::DefaultBreakImpulse(i);
					d.debris = Emit::DefaultBreakDebris(i);
					d.hide = Emit::PreferHideOnBreak(i);
					d.solid = Emit::IsSolid(i);
					d.gas = Emit::IsGas(i);
					d.granular = Emit::IsGranular(i);
					d.tissue = Emit::IsTissue(i);
					d.emitLiquid = Emit::IsLiquid(i);
					d.builtin = true;
					d.defined = true;
					g_state.sectionApplied[i] = true;
					SeedGpu(d, i);
					AddName(i, d.name, false);
				}
			}

			constexpr float kAlbedo[][3] = {
				{ 0.22f, 0.48f, 0.82f }, { 0.22f, 0.16f, 0.06f }, { 0.95f, 0.32f, 0.06f },
				{ 0.40f, 0.82f, 0.22f }, { 0.72f, 0.70f, 0.28f }, { 0.35f, 0.28f, 0.18f },
				{ 0.72f, 0.62f, 0.38f }, { 0.70f, 0.82f, 0.88f }, { 0.78f, 0.90f, 0.98f },
				{ 0.55f, 0.55f, 0.58f }, { 0.55f, 0.08f, 0.08f }, { 0.45f, 0.32f, 0.16f },
				{ 0.55f, 0.58f, 0.62f }, { 0.85f, 0.78f, 0.68f }, { 0.45f, 0.35f, 0.72f },
				{ 0.28f, 0.32f, 0.22f }, { 0.85f, 0.55f, 0.12f }, { 0.70f, 0.85f, 0.95f },
				{ 0.75f, 0.82f, 0.88f }, { 0.62f, 0.62f, 0.68f }, { 0.45f, 0.85f, 1.00f },
				{ 0.95f, 0.40f, 0.08f }, { 0.55f, 0.22f, 0.12f }, { 0.28f, 0.55f, 0.28f },
				{ 0.12f, 0.10f, 0.10f }, { 0.45f, 0.42f, 0.48f }, { 0.50f, 0.52f, 0.58f },
				{ 0.90f, 0.90f, 0.88f }, { 0.22f, 0.18f, 0.20f }, { 0.55f, 0.18f, 0.18f },
				{ 0.88f, 0.85f, 0.78f }, { 0.42f, 0.32f, 0.22f }, { 0.82f, 0.78f, 0.68f },
				{ 0.72f, 0.74f, 0.78f }, { 0.72f, 0.42f, 0.22f }, { 0.78f, 0.62f, 0.28f },
				{ 0.90f, 0.75f, 0.22f }, { 0.85f, 0.90f, 0.95f },
			};
			static_assert(std::size(kAlbedo) == static_cast<unsigned>(Emit::Material::Count));
			for (std::uint32_t i = 0; i < std::size(kAlbedo); ++i) {
				g_state.defs[i].albedoR = kAlbedo[i][0];
				g_state.defs[i].albedoG = kAlbedo[i][1];
				g_state.defs[i].albedoB = kAlbedo[i][2];
			}

			auto alias = [](std::uint32_t id, std::string_view n) { AddName(id, n, true); };
			alias(0, "coolant");
			alias(0, "h2o");
			alias(0, "liquid_water");
			alias(1, "fuel");
			alias(5, "solid");
			alias(6, "dust");
			alias(7, "shard");
			alias(7, "shards");
			alias(8, "frost");
			alias(8, "frozen_water");
			alias(8, "solid_h2o");
			alias(9, "scrap");
			alias(9, "shrapnel");
			alias(10, "gore");
			alias(10, "bleed");
			alias(11, "timber");
			alias(11, "splinter");
			alias(11, "splinters");
			alias(11, "plank");
			alias(12, "polymer");
			alias(12, "plexi");
			alias(13, "porcelain");
			alias(13, "pottery");
			alias(13, "china");
			alias(13, "composite");
			alias(14, "arcane");
			alias(16, "naphtha");
			alias(17, "cryo");
			alias(18, "vapor");
			alias(18, "fog");
			alias(18, "steam");
			alias(18, "gas_h2o");
			alias(19, "quicksilver");
			alias(21, "resin");
			alias(22, "obsidian");
			alias(22, "slag");
			alias(23, "void");
			alias(23, "null");
			alias(24, "rift");
			alias(25, "liquidiron");
			alias(27, "nacl");
			alias(27, "sodiumchloride");
			alias(27, "brine");
			alias(27, "halite");
			alias(28, "lodestone");
			alias(28, "fe3o4");
			alias(28, "magnet");
			alias(29, "meat");
			alias(29, "skin");
			alias(29, "goreflesh");
			alias(30, "bones");
			alias(31, "carapace");
			alias(31, "keratin");
			alias(31, "shell");
			alias(32, "parchment");
			alias(32, "page");
			alias(32, "scroll");
			alias(32, "cardboard");
			alias(33, "ag");
			alias(33, "sterling");
			alias(34, "cu");
			alias(36, "au");
			alias(36, "aurum");
			alias(37, "hypochlorite");
			alias(37, "naocl");
			alias(37, "javelle");

			// H2O family: liquid water, solid ice, gas mist (steam stand-in).
			// Contact heat (lava/ember) drives swaps via BecomeWith → ParticleReact.
			{
				using M = Emit::Material;
				const auto water = static_cast<std::uint32_t>(M::Water);
				const auto ice = static_cast<std::uint32_t>(M::Ice);
				const auto mist = static_cast<std::uint32_t>(M::Mist);
				g_state.defs[water].becomeSolid = ice;
				g_state.defs[water].becomeGas = mist;
				g_state.defs[ice].becomeLiquid = water;
				g_state.defs[ice].becomeGas = mist;
				g_state.defs[mist].becomeLiquid = water;
				g_state.defs[mist].becomeSolid = ice;
				// Match FillGpuReactions builtins (Register skips conflicts).
				QueueBecomeWith(water, "lava:mist,slag");
				QueueBecomeWith(water, "ember:mist,mist");
				QueueBecomeWith(ice, "lava:water,slag");
				QueueBecomeWith(ice, "ember:water,keep");
			}

			using M = Emit::Material;
			auto spark = [](M m) {
				g_state.defs[static_cast<std::uint32_t>(m)].sparks = true;
			};
			spark(M::Metal);
			spark(M::Iron);
			spark(M::Alloy);
			spark(M::Magnetite);
			spark(M::Silver);
			spark(M::Copper);
			spark(M::Brass);
			spark(M::Gold);
			g_state.defs[static_cast<std::uint32_t>(M::Glass)].shatter = true;
			g_state.defs[static_cast<std::uint32_t>(M::Ceramic)].shatter = true;
			g_state.defs[static_cast<std::uint32_t>(M::Ice)].shatter = true;
			g_state.defs[static_cast<std::uint32_t>(M::Salt)].shatter = true;

			g_state.defs[static_cast<std::uint32_t>(M::Plasma)].phaseFluid = true;

			// World reagents. GPU profiles stay on SeedGpu; these are CPU
			// split / merge / thermal / damage rules.
			constexpr auto kNo = kNoTemp;
			constexpr auto kOff = kNoThreshold;
			ApplyPhys(0, 1.00f, 0.40f, 0.25f, 0.58f, 0.00f, 0.0f, 0.0f, 100.0f, kNo, Dmg::Impact, 6, 12, 0.50f, 0.05f, 0.02f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(1, 0.85f, 0.55f, 0.16f, 0.05f, 0.00f, -40.0f, kNo, 250.0f, 80.0f, Dmg::Fire, 8, 16, 0.55f, 0.08f, 0.06f, 1.5f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.70f, kOff);
			ApplyPhys(2, 2.70f, 0.88f, 0.38f, 0.20f, 0.20f, kNo, 700.0f, 1200.0f, 50.0f, Dmg::Fire | Dmg::Impact, 3, 7, 0.30f, 0.20f, 0.08f, 14.0f, DeathKind::Char, PhaseAction::FlameJet, 0.55f, kOff, kOff);
			ApplyPhys(3, 1.12f, 0.32f, 0.16f, 0.72f, 0.00f, -10.0f, kNo, 110.0f, kNo, Dmg::Arcane | Dmg::Corruption, 8, 14, 0.55f, 0.12f, 0.04f, 1.2f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(4, 1.02f, 0.38f, 0.20f, 0.48f, 0.00f, -2.0f, kNo, 100.0f, kNo, Dmg::Impact, 5, 10, 0.45f, 0.04f, 0.02f, 0.8f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(5, 1.20f, 0.90f, 0.40f, 0.00f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Blunt, 2, 5, 0.25f, 0.15f, 0.03f, 2.5f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(6, 1.60f, 0.05f, 0.02f, 0.00f, 0.05f, kNo, kNo, kNo, kNo, Dmg::Impact, 10, 20, 0.60f, 0.02f, 0.01f, 1.0f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(7, 2.40f, 0.00f, 0.00f, 0.05f, 0.00f, kNo, 1400.0f, kNo, kNo, Dmg::Impact, 8, 18, 0.70f, 0.05f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(8, 0.92f, 0.00f, 0.05f, 0.10f, 0.00f, 0.0f, 0.0f, kNo, kNo, Dmg::Frost, 6, 14, 0.55f, 0.08f, 0.05f, 0.0f, DeathKind::Crystal, PhaseAction::Crystallize, 0.50f, kOff, kOff);
			ApplyPhys(9, 1.90f, 0.00f, 0.00f, 0.70f, 0.55f, kNo, 1400.0f, kNo, kNo, Dmg::Impact | Dmg::Metal, 4, 10, 0.35f, 0.18f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.40f);
			ApplyPhys(10, 1.06f, 0.55f, 0.22f, 0.62f, 0.00f, -2.0f, kNo, 100.0f, kNo, Dmg::Impact, 6, 12, 0.45f, 0.08f, 0.03f, 1.4f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(11, 0.70f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, kNo, kNo, 250.0f, Dmg::Impact, 6, 14, 0.50f, 0.04f, 0.03f, 0.0f, DeathKind::Char, PhaseAction::Ignite, kOff, 0.75f, kOff);
			ApplyPhys(12, 1.05f, 0.00f, 0.00f, 0.05f, 0.00f, kNo, 160.0f, kNo, 90.0f, Dmg::Impact, 6, 12, 0.50f, 0.04f, 0.03f, 0.0f, DeathKind::Char, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(13, 2.20f, 0.00f, 0.00f, 0.05f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 8, 16, 0.65f, 0.04f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);

			// Family 1–6 spell fluids (builtins 14–26). Names ARCANE_FLUID_01 …
			ApplyPhys(14, 1.10f, 0.55f, 0.22f, 0.50f, 0.10f, 5.0f, kNo, 140.0f, kNo, Dmg::Arcane | Dmg::Impact, 4, 8, 0.40f, 0.10f, 0.05f, 0.0f, DeathKind::Motes, PhaseAction::PhaseFluid, 0.45f, kOff, kOff);
			ApplyPhys(15, 1.45f, 0.82f, 0.35f, 0.25f, 0.05f, kNo, 60.0f, kNo, kNo, Dmg::Blunt | Dmg::Arcane, 3, 6, 0.28f, 0.18f, 0.06f, 2.2f, DeathKind::Residue, PhaseAction::Solidify, 0.60f, kOff, kOff);
			ApplyPhys(16, 0.88f, 0.28f, 0.12f, 0.75f, 0.05f, kNo, kNo, 80.0f, 40.0f, Dmg::Fire | Dmg::Arcane, 8, 16, 0.60f, 0.12f, 0.08f, 0.0f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.70f, kOff);
			ApplyPhys(17, 1.30f, 0.70f, 0.30f, 0.25f, 0.00f, 0.0f, 10.0f, kNo, kNo, Dmg::Frost, 5, 10, 0.40f, 0.14f, 0.06f, 0.0f, DeathKind::Crystal, PhaseAction::Crystallize, 0.50f, kOff, kOff);
			ApplyPhys(18, 0.12f, 0.00f, 0.00f, 0.50f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Chill | Dmg::Arcane, 10, 20, 0.70f, 0.08f, 0.04f, 0.0f, DeathKind::Motes, PhaseAction::Solidify, kOff, 0.60f, kOff);
			g_state.defs[18].condenseC = -5.0f;
			ApplyPhys(19, 2.10f, 0.40f, 0.25f, 0.90f, 0.75f, kNo, kNo, 200.0f, kNo, Dmg::Shock | Dmg::Impact, 4, 8, 0.40f, 0.12f, 0.05f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.35f);
			ApplyPhys(20, 0.05f, 0.00f, 0.00f, 1.00f, 0.40f, kNo, kNo, kNo, kNo, Dmg::Plasma, 8, 16, 0.65f, 0.16f, 0.08f, 0.0f, DeathKind::Collapse, PhaseAction::ArcBurst, 0.40f, kOff, kOff);
			g_state.defs[20].meltC = 100.0f;
			ApplyPhys(21, 0.95f, 0.45f, 0.18f, 0.25f, 0.00f, kNo, kNo, kNo, 50.0f, Dmg::Fire, 5, 10, 0.50f, 0.12f, 0.07f, 1.0f, DeathKind::Char, PhaseAction::FlameJet, 0.50f, kOff, kOff);
			ApplyPhys(22, 1.80f, 0.90f, 0.40f, 0.50f, 0.10f, kNo, 120.0f, kNo, kNo, Dmg::Fire | Dmg::Impact, 3, 7, 0.30f, 0.20f, 0.08f, 0.0f, DeathKind::Solidify, PhaseAction::LavaBurst, kOff, 0.80f, kOff);
			ApplyPhys(23, 0.60f, 0.75f, 0.10f, 0.00f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Void, 4, 8, 0.35f, 0.16f, 0.06f, 0.0f, DeathKind::Implode, PhaseAction::PhaseOut, 0.30f, kOff, kOff);
			ApplyPhys(24, 1.50f, 0.95f, 0.50f, 0.25f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Void | Dmg::Corruption, 2, 5, 0.22f, 0.22f, 0.10f, 1.8f, DeathKind::Residue, PhaseAction::Teleport, kOff, kOff, kOff);
			ApplyPhys(25, 2.50f, 0.55f, 0.35f, 0.75f, 0.85f, 20.0f, kNo, kNo, kNo, Dmg::Impact | Dmg::Metal, 3, 6, 0.30f, 0.24f, 0.06f, 0.0f, DeathKind::Solidify, PhaseAction::ChainLink, kOff, kOff, 0.30f);
			ApplyPhys(26, 1.70f, 0.65f, 0.28f, 0.50f, 0.45f, kNo, 80.0f, kNo, kNo, Dmg::Arcane | Dmg::Metal, 4, 8, 0.35f, 0.18f, 0.07f, 0.0f, DeathKind::Solidify, PhaseAction::Harden, 0.60f, kOff, kOff);

			ApplyPhys(27, 2.10f, 0.00f, 0.00f, 0.40f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 8, 16, 0.55f, 0.04f, 0.03f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(28, 2.40f, 0.00f, 0.00f, 0.55f, 0.95f, kNo, kNo, kNo, kNo, Dmg::Impact | Dmg::Metal, 4, 8, 0.30f, 0.16f, 0.05f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.25f);
			ApplyPhys(29, 1.05f, 0.60f, 0.18f, 0.15f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 4, 8, 0.40f, 0.10f, 0.04f, 1.0f, DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(30, 1.40f, 0.00f, 0.00f, 0.05f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 5, 12, 0.50f, 0.06f, 0.03f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(31, 1.25f, 0.00f, 0.00f, 0.10f, 0.00f, kNo, kNo, kNo, kNo, Dmg::Impact, 3, 8, 0.40f, 0.08f, 0.03f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(32, 0.55f, 0.00f, 0.00f, 0.00f, 0.00f, kNo, kNo, kNo, 40.0f, Dmg::Fire | Dmg::Impact, 10, 22, 0.70f, 0.02f, 0.05f, 0.0f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.50f, kOff);
			ApplyPhys(33, 1.85f, 0.00f, 0.00f, 0.95f, 0.30f, kNo, kNo, kNo, kNo, Dmg::Shock | Dmg::Metal, 5, 10, 0.40f, 0.10f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.45f);
			ApplyPhys(34, 1.75f, 0.00f, 0.00f, 0.85f, 0.40f, kNo, kNo, kNo, kNo, Dmg::Shock | Dmg::Metal, 4, 8, 0.35f, 0.12f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.40f);
			ApplyPhys(35, 1.72f, 0.00f, 0.00f, 0.70f, 0.35f, kNo, kNo, kNo, kNo, Dmg::Impact | Dmg::Metal, 3, 7, 0.32f, 0.14f, 0.04f, 0.0f, DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.38f);
			ApplyPhys(36, 2.20f, 0.00f, 0.00f, 0.80f, 0.20f, kNo, kNo, kNo, kNo, Dmg::Impact | Dmg::Metal, 6, 14, 0.45f, 0.08f, 0.03f, 0.0f, DeathKind::Motes, PhaseAction::None, kOff, kOff, kOff);
			ApplyPhys(37, 1.08f, 0.30f, 0.14f, 0.45f, 0.00f, -5.0f, kNo, 95.0f, kNo, Dmg::Fire | Dmg::Corruption, 8, 14, 0.55f, 0.10f, 0.08f, 0.6f, DeathKind::Flash, PhaseAction::Ignite, kOff, 0.65f, kOff);
			{
				// Lava is molten rock carrying a lot of iron (basaltic): heavier
				// than plain rock melt, slightly magnetic, and it lives long
				// enough (ResidueSeconds 14) to creep, pool and cool to a crust.
				// The parents are metadata for Compose / magnet pulls; the tuned
				// values above are kept (a composite blend would reset them).
				auto& lava = g_state.defs[2];
				lava.parentCount = 2;
				lava.parents[0] = WorldId::Granite;
				lava.parentW[0] = 0.80f;
				lava.parents[1] = static_cast<std::uint32_t>(M::Iron);
				lava.parentW[1] = 0.20f;
				// Heavy and viscous: it had water's neutral row (full bounce,
				// frictionless slide), so it splashed and slid like water.
				lava.gravMul = 1.35f;
				lava.bounceMul = 0.02f;
				lava.slide = 0.25f;
				lava.air = 0.97f;
				// Cooled lava hardens: when a lava particle's life runs out on the
				// GPU it becomes obsidian (magmaglass 22, also what water quenches
				// lava into), stops, and stays as glassy black rock.
				lava.becomeSolid = static_cast<std::uint32_t>(M::MagmaGlass);
				auto& obsidian = g_state.defs[static_cast<std::uint32_t>(M::MagmaGlass)];
				obsidian.albedoR = 0.025f;
				obsidian.albedoG = 0.024f;
				obsidian.albedoB = 0.030f;
				obsidian.grainShape = 5.0f;  // drawn as a continuous sheet, not grains
				obsidian.gravMul = 1.2f;
				obsidian.bounceMul = 0.0f;
				obsidian.slide = 0.0f;
				obsidian.air = 0.90f;
				// Magic stone: fades after ResidueSeconds ([Materials] section
				// of magmaglass/obsidian in FluidProbe.ini).
				obsidian.residueSeconds = 120.0f;
				AddName(static_cast<std::uint32_t>(M::MagmaGlass), "obsidian", true);
				// Pumice: lava that froths as it cools in open air. Light, porous,
				// light grey; fades like the other magic stone.
				{
					constexpr std::uint32_t kPumice = 2000;
					auto& pumice = g_state.defs[kPumice];
					pumice = obsidian;
					pumice.name = "pumice";
					pumice.albedoR = 0.62f;
					pumice.albedoG = 0.60f;
					pumice.albedoB = 0.55f;
					pumice.density = 0.60f;
					pumice.grainShape = 7.0f;
					pumice.residueSeconds = 120.0f;
					pumice.defined = true;
					pumice.builtin = true;
					AddName(kPumice, "pumice", false);
					// Scoria: what iron-rich (basaltic) lava actually froths into.
					// Pumice is pale because it comes from silica-rich lava; iron-
					// rich lava cools to dark, rust-brown, bubbly cinder instead.
					// White pumice on this lava read as "salt crystals".
					constexpr std::uint32_t kScoria = 2005;
					auto& scoria = g_state.defs[kScoria];
					scoria = pumice;
					scoria.name = "scoria";
					scoria.albedoR = 0.16f;
					scoria.albedoG = 0.085f;
					scoria.albedoB = 0.06f;
					scoria.density = 1.1f;
					scoria.defined = true;
					scoria.builtin = true;
					AddName(kScoria, "scoria", false);
					lava.becomeAirSolid = kScoria;
				}
				// Decay products: things turn into something when their time is
				// up instead of vanishing.
				{
					constexpr std::uint32_t kAcidFumes = 2001;
					constexpr std::uint32_t kDriedBlood = 2002;
					constexpr std::uint32_t kAsh = 2003;
					const auto acidId = static_cast<std::uint32_t>(M::Acid);
					const auto bloodId = static_cast<std::uint32_t>(M::Blood);
					const auto emberId = static_cast<std::uint32_t>(M::Ember);
					const auto oilId = static_cast<std::uint32_t>(M::Oil);
					const auto mistId = static_cast<std::uint32_t>(M::Mist);

					auto& fumes = g_state.defs[kAcidFumes];
					fumes = g_state.defs[mistId];
					fumes.name = "acid_fumes";
					fumes.albedoR = 0.62f; fumes.albedoG = 0.80f; fumes.albedoB = 0.48f;
					fumes.damageMask = g_state.defs[acidId].damageMask;
					fumes.residueSeconds = 8.0f;
					fumes.becomeLiquid = 0; fumes.becomeSolid = 0; fumes.becomeGas = 0;
					fumes.defined = fumes.builtin = true;
					AddName(kAcidFumes, "acid_fumes", false);
					AddName(kAcidFumes, "acid fumes", true);

					auto& dried = g_state.defs[kDriedBlood];
					dried = g_state.defs[bloodId];
					dried.name = "dried_blood";
					dried.solid = true; dried.gas = dried.granular = dried.tissue = dried.emitLiquid = false;
					dried.albedoR = 0.22f; dried.albedoG = 0.05f; dried.albedoB = 0.04f;
					dried.grainShape = 8.0f;  // flat stain
					dried.gravMul = 1.0f; dried.bounceMul = 0.0f; dried.slide = 0.0f; dried.air = 0.9f;
					dried.residueSeconds = -1.0f;  // stays until cleaned up
					dried.becomeLiquid = dried.becomeSolid = dried.becomeGas = 0;
					dried.defined = dried.builtin = true;
					AddName(kDriedBlood, "dried_blood", false);
					AddName(kDriedBlood, "dried blood", true);

					auto& ash = g_state.defs[kAsh];
					ash = g_state.defs[static_cast<std::uint32_t>(M::Sand)];
					ash.name = "ash";
					ash.albedoR = 0.34f; ash.albedoG = 0.33f; ash.albedoB = 0.32f;
					ash.density = 0.35f;
					ash.grainSize = 0.008f; ash.grainShape = 3.0f;  // fine flakes
					ash.residueSeconds = -1.0f;
					ash.becomeLiquid = ash.becomeSolid = ash.becomeGas = 0;
					ash.defined = ash.builtin = true;
					AddName(kAsh, "ash", false);

					g_state.defs[acidId].residueSeconds = 25.0f;
					g_state.defs[acidId].decayTo = kAcidFumes;
					g_state.defs[bloodId].residueSeconds = 30.0f;
					g_state.defs[bloodId].decayTo = kDriedBlood;
					g_state.defs[emberId].decayTo = kAsh;
					g_state.defs[oilId].residueSeconds = 60.0f;
					g_state.defs[oilId].decayTo = static_cast<std::uint32_t>(M::Tar);
					// Arcane motes: what magic-born liquid breaks into when its time
					// is up (faint violet glowing specks that drift up and wink out).
					{
						constexpr std::uint32_t kMotes = 2004;
						auto& motes = g_state.defs[kMotes];
						motes = g_state.defs[mistId];
						motes.name = "arcane_motes";
						motes.albedoR = 0.62f; motes.albedoG = 0.42f; motes.albedoB = 1.0f;
						motes.glow = 2.5f;
						motes.gravMul = -0.05f;  // drifts up
						motes.grainSize = 0.012f; motes.grainShape = 0.0f;
						motes.residueSeconds = 3.0f;
						motes.magicBorn = true;
						motes.becomeLiquid = motes.becomeSolid = motes.becomeGas = 0;
						motes.defined = motes.builtin = true;
						AddName(kMotes, "arcane_motes", false);
						AddName(kMotes, "arcane motes", true);
					}
					// Conjured materials: the arcane spell fluids and plasma.
					for (const auto id : { 14u, 15u, 16u, 20u }) {
						g_state.defs[id].magicBorn = true;
					}
				}
				// Waste (SFMAG) clumps and is viscous: it had a frictionless,
				// bouncy row and slid around like loose pieces.
				{
					auto& waste = g_state.defs[static_cast<std::uint32_t>(M::Waste)];
					waste.bounceMul = 0.05f;
					waste.slide = 0.15f;
					waste.air = 0.97f;
					// Permanent until cleaned up (flp_fluid.CleanUp / ClearAll).
					waste.residueSeconds = -1.0f;
				}
				// Sand piles up and stays (like ash and waste). Its split-table
				// residue of 1.0 s was read by the particle sim as its whole
				// life, so every pour vanished a second after landing.
				g_state.defs[static_cast<std::uint32_t>(M::Sand)].residueSeconds = -1.0f;
				// Urine evaporates: a puddle lasts as long as water does
				// ([Particles] EvaporateSeconds), then goes off as a faint,
				// mostly invisible vapour that drifts up and thins out. Its
				// split-table residue (0.8 s) was read as the puddle's whole life.
				{
					constexpr std::uint32_t kUrineVapor = 2006;
					const auto urineId = static_cast<std::uint32_t>(M::Urine);
					auto& vapor = g_state.defs[kUrineVapor];
					vapor = g_state.defs[static_cast<std::uint32_t>(M::Mist)];
					vapor.name = "urine_vapor";
					vapor.albedoR = 0.80f; vapor.albedoG = 0.78f; vapor.albedoB = 0.55f;
					vapor.grainSize = 0.004f;  // below a pixel past arm's length
					vapor.gravMul = -0.03f;    // drifts up
					vapor.residueSeconds = 5.0f;
					vapor.becomeLiquid = vapor.becomeSolid = vapor.becomeGas = 0;
					vapor.decayTo = 0;
					vapor.defined = vapor.builtin = true;
					AddName(kUrineVapor, "urine_vapor", false);
					AddName(kUrineVapor, "urine vapor", true);
					auto& urine = g_state.defs[urineId];
					urine.residueSeconds = 0.0f;  // life comes from EvaporateSeconds
					urine.becomeGas = kUrineVapor;
				}
				// Absorbent gel: the swollen hydrogel that spills out of a MAG
				// core breaking apart near its limit. Soft translucent crumbs
				// that pile like wet grit and stay until cleaned up.
				{
					constexpr std::uint32_t kAbsorbentGel = 2007;
					auto& gel = g_state.defs[kAbsorbentGel];
					gel = g_state.defs[static_cast<std::uint32_t>(M::Sand)];
					gel.name = "absorbent_gel";
					gel.albedoR = 0.86f; gel.albedoG = 0.90f; gel.albedoB = 0.92f;
					gel.density = 1.02f;
					gel.viscosity = 0.85f;  // squishy: clumps rather than rolls
					gel.grainSize = 0.006f; gel.grainShape = 0.0f;  // round crumbs
					gel.gravMul = 1.0f; gel.bounceMul = 0.05f; gel.slide = 0.25f; gel.air = 0.97f;
					gel.residueSeconds = -1.0f;
					gel.becomeLiquid = gel.becomeSolid = gel.becomeGas = 0;
					gel.decayTo = 0;
					gel.defined = gel.builtin = true;
					AddName(kAbsorbentGel, "absorbent_gel", false);
					AddName(kAbsorbentGel, "absorbent gel", true);
					AddName(kAbsorbentGel, "mag_gel", true);
				}
				// Embers are burning droplets: they glow but have no melt point.
				g_state.defs[static_cast<std::uint32_t>(M::Ember)].glow = 2.0f;
			}

			alias(14, "arcane_fluid_01");
			alias(14, "base_arcane_gel");
			alias(15, "arcane_fluid_02");
			alias(15, "arcane_sludge");
			alias(16, "arcane_fluid_03");
			alias(16, "arcane_oil");
			alias(17, "frost_fluid_01");
			alias(17, "cryo_slush");
			alias(18, "frost_fluid_02");
			alias(18, "spectral_ice_mist");
			alias(19, "electro_fluid_01");
			alias(19, "arcane_mercury");
			alias(20, "electro_fluid_02");
			alias(20, "plasma_thread");
			alias(21, "fire_fluid_01");
			alias(21, "ember_resin");
			alias(22, "fire_fluid_02");
			alias(22, "volcanic_arcane_glass");
			alias(23, "void_fluid_01");
			alias(23, "null_slime");
			alias(24, "void_fluid_02");
			alias(24, "rift_tar");
			alias(25, "metal_fluid_01");
			alias(26, "metal_fluid_02");
			alias(26, "arcane_alloy_gel");
			SeedWorldScience();
			SeedWorldElements();
			SeedVortexAnomalies();
			SeedGameResources();
			// Apply after seeding unrelated copies, before weighted mixes.
			auto& acidContact = g_state.defs[static_cast<std::uint32_t>(Emit::Material::Acid)].contact;
			acidContact.healthPerSecond = -3.0f;
			acidContact.linger = 1.0f;
			acidContact.reactObjects = true;
			auto& lavaContact = g_state.defs[static_cast<std::uint32_t>(Emit::Material::Lava)].contact;
			lavaContact.healthPerSecond = -8.0f;
			lavaContact.reactObjects = true;
			SeedCompiledMixes();
			SeedFlames();
		}

		[[nodiscard]] std::optional<std::uint32_t> ParseId(std::string_view a_text)
		{
			const auto t = Trim(a_text);
			if (t.empty()) {
				return std::nullopt;
			}
			std::uint32_t id = 0;
			const auto res = std::from_chars(t.data(), t.data() + t.size(), id);
			if (res.ec != std::errc{} || res.ptr != t.data() + t.size()) {
				return std::nullopt;
			}
			return id;
		}

		[[nodiscard]] std::optional<std::uint32_t> ResolveToken(std::string_view a_tok)
		{
			if (const auto id = ParseId(a_tok)) {
				if (*id < kMaxSlots) {
					return id;
				}
				return std::nullopt;
			}
			auto it = g_state.names.find(Lower(Trim(a_tok)));
			if (it == g_state.names.end()) {
				return std::nullopt;
			}
			return it->second;
		}

		void ApplyPhase(Def& a_d, std::string_view a_phase)
		{
			const auto p = Lower(Trim(a_phase));
			a_d.solid = p == "solid" || p == "waste";
			a_d.gas = p == "gas" || p == "mist" || p == "vapor" || p == "plasma" || p == "phasefluid" || p == "phase";
			a_d.tissue = p == "tissue" || p == "flesh" || p == "bone" || p == "chitin";
			a_d.granular = p == "granular" || p == "sand" || p == "dust" || p == "glass" ||
			               p == "ice" || p == "metal" || p == "shard" || p == "fragment" ||
			               p == "wood" || p == "paper" || p == "salt" || p == "ore";
			a_d.phaseFluid = p == "phasefluid" || p == "phase" || p == "plasma";
			if (p == "liquid") {
				a_d.solid = a_d.gas = a_d.granular = a_d.tissue = a_d.phaseFluid = false;
			}
			a_d.emitLiquid = !a_d.solid && !a_d.gas && !a_d.granular && !a_d.tissue;
		}

		// Copy template Def into a_id when Base=/Template= is set, then the
		// section’s keys adjust values on that copy. Missing or not-yet-applied
		// bases fall through to blank-then-fill (caller’s keys).
		void TryInheritBase(const SFCF::Ini& a_ini, std::uint32_t a_id, std::string_view a_section)
		{
			auto& d = g_state.defs[a_id];
			auto baseTok = a_ini.GetString(a_section, "Base", "");
			if (baseTok.empty()) {
				baseTok = a_ini.GetString(a_section, "Template", "");
			}
			if (baseTok.empty()) {
				return;
			}
			if (d.builtin) {
				REX::WARN("[Materials] id {} is builtin — Base=/Template= ignored.", a_id);
				return;
			}
			const auto baseId = ResolveToken(baseTok);
			if (!baseId) {
				REX::WARN(
					"[Materials] id {} Base='{}' unknown — applying keys on blank Def.",
					a_id,
					Trim(baseTok));
				return;
			}
			if (*baseId == a_id) {
				REX::WARN("[Materials] id {} Base= self — ignored.", a_id);
				return;
			}
			if (!g_state.sectionApplied[*baseId] || !g_state.defs[*baseId].defined) {
				REX::WARN(
					"[Materials] id {} Base='{}' not ready (missing/cycle) — blank then fill.",
					a_id,
					Trim(baseTok));
				return;
			}
			const auto keepName = d.name;
			const bool wasDefined = d.defined;
			d = g_state.defs[*baseId];
			d.builtin = false;
			d.defined = wasDefined;
			if (!keepName.empty()) {
				d.name = keepName;
			}
		}

		[[nodiscard]] bool TryInheritComposite(const SFCF::Ini& a_ini, std::uint32_t a_id, std::string_view a_section)
		{
			auto tok = a_ini.GetString(a_section, "Composite", "");
			if (tok.empty()) {
				tok = a_ini.GetString(a_section, "Parents", "");
			}
			if (tok.empty()) {
				return false;
			}
			auto& d = g_state.defs[a_id];
			if (d.builtin) {
				REX::WARN("[Materials] id {} is builtin — Composite= ignored.", a_id);
				return true;
			}
			const auto baseTok = a_ini.GetString(a_section, "Base", "");
			const auto tmplTok = a_ini.GetString(a_section, "Template", "");
			if (!baseTok.empty() || !tmplTok.empty()) {
				REX::WARN("[Materials] id {} Composite= ignores Base=/Template=.", a_id);
			}
			std::uint32_t ids[kMaxParents]{};
			float         w[kMaxParents]{};
			std::uint32_t n = 0;
			if (!ParseCompositeList(tok, ids, w, n)) {
				REX::WARN("[Materials] id {} Composite='{}' needs 2–4 known parents.", a_id, Trim(tok));
				return true;
			}
			const bool mix = a_ini.GetBool(a_section, "Mix", n == 2);
			BlendFromParents(a_id, ids, w, n, mix);
			return true;
		}

		void ReadContact(const SFCF::Ini& ini, std::string_view section, ContactEffect& effect)
		{
			const auto bounded = [&](const char* key, float previous, float lo, float hi) {
				const float value = ini.GetFloat(section, key, previous);
				return std::isfinite(value) ? std::clamp(value, lo, hi) : previous;
			};
			effect.healthPerSecond = bounded("ContactHealthPerSecond", effect.healthPerSecond, -1000.0f, 1000.0f);
			effect.linger = bounded("ContactLinger", effect.linger, 0.0f, 60.0f);
			effect.interval = bounded("ContactSpellInterval", effect.interval, 0.5f, 60.0f);
			effect.reactObjects = ini.GetBool(section, "ContactReactObjects", effect.reactObjects);
			effect.spell = Trim(ini.GetString(section, "ContactSpell", effect.spell));
			if (Lower(effect.spell) == "none") { effect.spell.clear(); }
		}

		void ApplySection(const SFCF::Ini& a_ini, std::uint32_t a_id, std::string_view a_section)
		{
			if (a_id >= kMaxSlots) {
				REX::WARN("[Materials] id {} out of range (max {}).", a_id, kMaxSlots - 1);
				return;
			}
			auto& d = g_state.defs[a_id];
			if (d.builtin) {
				// Keep compiled physics, allow contact and phase annotations.
				ReadContact(a_ini, a_section, d.contact);
				const auto aliases = a_ini.GetString(a_section, "Aliases", "");
				std::size_t start = 0;
				while (start <= aliases.size()) {
					const auto comma = aliases.find(',', start);
					const auto piece =
						aliases.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
					if (!piece.empty()) {
						AddName(a_id, piece, true);
					}
					if (comma == std::string::npos) {
						break;
					}
					start = comma + 1;
				}
				ApplyBecomeKeys(a_ini, a_id, a_section);
				return;
			}
			// Materials list may have marked defined already; sectionApplied
			// is what prevents double-counting extras across inherits.
			const bool firstExtra = !d.builtin && !g_state.sectionApplied[a_id] && !d.defined;

			if (!TryInheritComposite(a_ini, a_id, a_section)) {
				TryInheritBase(a_ini, a_id, a_section);
			}

			ReadContact(a_ini, a_section, d.contact);
			const auto name = a_ini.GetString(a_section, "Name", d.name);
			if (!name.empty()) {
				if (d.builtin && Lower(name) != d.name) {
					REX::WARN("[Materials] id {} is builtin — Name= ignored (keep {}).", a_id, d.name);
				} else {
					AddName(a_id, name, false);
					d.name = Lower(Trim(name));
				}
			}

			const auto aliases = a_ini.GetString(a_section, "Aliases", "");
			std::size_t start = 0;
			while (start <= aliases.size()) {
				const auto comma = aliases.find(',', start);
				const auto piece = aliases.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
				if (!piece.empty()) {
					AddName(a_id, piece, true);
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}

			d.speed = a_ini.GetFloat(a_section, "Speed", d.speed);
			d.spread = a_ini.GetFloat(a_section, "Spread", d.spread);
			d.hp = a_ini.GetFloat(a_section, "HP", d.hp);
			d.impulse = a_ini.GetFloat(a_section, "Impulse", d.impulse);
			d.debris = static_cast<std::uint32_t>(a_ini.GetUInt(a_section, "Debris", d.debris));
			d.gravMul = a_ini.GetFloat(a_section, "GravMul", d.gravMul);
			d.bounceMul = a_ini.GetFloat(a_section, "BounceMul", d.bounceMul);
			d.slide = a_ini.GetFloat(a_section, "Slide", d.slide);
			d.air = a_ini.GetFloat(a_section, "Air", d.air);
			d.hide = a_ini.GetBool(a_section, "Hide", d.hide);
			d.albedoR = a_ini.GetFloat(a_section, "AlbedoR", d.albedoR);
			d.albedoG = a_ini.GetFloat(a_section, "AlbedoG", d.albedoG);
			d.albedoB = a_ini.GetFloat(a_section, "AlbedoB", d.albedoB);
			d.sparks = a_ini.GetBool(a_section, "Sparks", d.sparks);
			d.shatter = a_ini.GetBool(a_section, "Shatter", d.shatter);
			const auto phase = a_ini.GetString(a_section, "Phase", "");
			if (!phase.empty()) {
				ApplyPhase(d, phase);
			}
			if (a_ini.GetString(a_section, "EmitLiquid", "").size() > 0) {
				d.emitLiquid = a_ini.GetBool(a_section, "EmitLiquid", d.emitLiquid);
			}

			const bool hadGrav = !a_ini.GetString(a_section, "GravMul", "").empty();
			const auto densityRaw = a_ini.GetString(a_section, "Density", "");
			if (!densityRaw.empty()) {
				d.density = a_ini.GetFloat(a_section, "Density", d.density);
			}
			d.viscosity = a_ini.GetFloat(a_section, "Viscosity", d.viscosity);
			d.surfaceTension = a_ini.GetFloat(a_section, "SurfaceTension", d.surfaceTension);
			const auto condRaw = a_ini.GetString(a_section, "Conductivity", "");
			if (condRaw.empty()) {
				const auto alt = a_ini.GetString(a_section, "ArcaneConductivity", "");
				if (!alt.empty()) {
					d.conductivity = ParseLevel(alt, d.conductivity);
				}
			} else {
				d.conductivity = ParseLevel(condRaw, d.conductivity);
			}
			const auto magRaw = a_ini.GetString(a_section, "MagneticAffinity", "");
			if (!magRaw.empty()) {
				d.magneticAffinity = ParseLevel(magRaw, d.magneticAffinity);
			}
			d.freezeC = a_ini.GetFloat(a_section, "FreezeC", d.freezeC);
			d.meltC = a_ini.GetFloat(a_section, "MeltC", d.meltC);
			d.vaporizeC = a_ini.GetFloat(a_section, "VaporizeC", d.vaporizeC);
			d.igniteC = a_ini.GetFloat(a_section, "IgniteC", d.igniteC);
			d.condenseC = a_ini.GetFloat(a_section, "CondenseC", d.condenseC);
			d.phaseInstability = a_ini.GetFloat(a_section, "PhaseInstability", d.phaseInstability);
			d.phaseAether = a_ini.GetFloat(a_section, "PhaseAether", d.phaseAether);
			d.phaseMagnetic = a_ini.GetFloat(a_section, "PhaseMagnetic", d.phaseMagnetic);
			const auto dmgRaw = a_ini.GetString(a_section, "DamageType", "");
			if (!dmgRaw.empty()) {
				d.damageMask = ParseDamage(dmgRaw, d.damageMask);
			}
			d.splitMin = static_cast<std::uint8_t>(std::clamp(a_ini.GetUInt(a_section, "SplitMin", d.splitMin), 1ull, 32ull));
			d.splitMax = static_cast<std::uint8_t>(std::clamp(a_ini.GetUInt(a_section, "SplitMax", d.splitMax), 1ull, 48ull));
			if (d.splitMax < d.splitMin) {
				d.splitMax = d.splitMin;
			}
			d.splitVelInherit = a_ini.GetFloat(a_section, "SplitVel", d.splitVelInherit);
			d.mergeDamage = a_ini.GetFloat(a_section, "MergeDamage", d.mergeDamage);
			d.mergeInstability = a_ini.GetFloat(a_section, "MergeInstability", d.mergeInstability);
			d.residueSeconds = a_ini.GetFloat(a_section, "ResidueSeconds", d.residueSeconds);
			d.glow = a_ini.GetFloat(a_section, "Glow", d.glow);
			d.magicBorn = a_ini.GetBool(a_section, "MagicBorn", d.magicBorn);
			d.flameC = a_ini.GetFloat(a_section, "FlameC", d.flameC);
			d.flameTint = a_ini.GetFloat(a_section, "FlameTint", d.flameTint);
			{
				const auto fc = a_ini.GetString(a_section, "FlameColor", "");
				float r = 0, g = 0, b = 0;
				if (!fc.empty() && std::sscanf(std::string(fc).c_str(), "%f , %f , %f", &r, &g, &b) == 3) {
					d.flameR = r;
					d.flameG = g;
					d.flameB = b;
				}
			}
			{
				const auto decay = a_ini.GetString(a_section, "DecayTo", "");
				if (!decay.empty()) {
					// Already under the catalog lock here: read the name map directly.
					if (const auto id = ParseId(decay)) {
						d.decayTo = *id;
					} else if (auto it = g_state.names.find(Lower(Trim(decay))); it != g_state.names.end()) {
						d.decayTo = it->second;
					}
				}
			}
			d.grainSize = a_ini.GetFloat(a_section, "GrainSize", d.grainSize);
			{
				auto shape = a_ini.GetString(a_section, "GrainShape", "");
				for (auto& ch : shape) {
					ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
				}
				if (shape == "round") d.grainShape = 0.0f;
				else if (shape == "cube") d.grainShape = 1.0f;
				else if (shape == "shard") d.grainShape = 2.0f;
				else if (shape == "flake") d.grainShape = 3.0f;
				else if (shape == "grain") d.grainShape = 4.0f;
				else if (!shape.empty() && shape[0] >= '0' && shape[0] <= '4') d.grainShape = static_cast<float>(shape[0] - '0');
			}
			const auto deathRaw = a_ini.GetString(a_section, "OnDeath", "");
			if (!deathRaw.empty()) {
				d.death = ParseDeath(deathRaw, d.death);
			}
			const auto phaseActRaw = a_ini.GetString(a_section, "PhaseAction", "");
			if (!phaseActRaw.empty()) {
				d.phaseAction = ParsePhaseAction(phaseActRaw, d.phaseAction);
			}
			if (!hadGrav && !densityRaw.empty()) {
				DeriveGpu(d);
			}

			ApplyBecomeKeys(a_ini, a_id, a_section);

			d.defined = true;
			g_state.sectionApplied[a_id] = true;
			if (firstExtra) {
				++g_state.extra;
			}
		}

		[[nodiscard]] bool BaseReadyFor(std::uint32_t a_id, std::string_view a_section, const SFCF::Ini& a_ini)
		{
			auto compTok = a_ini.GetString(a_section, "Composite", "");
			if (compTok.empty()) {
				compTok = a_ini.GetString(a_section, "Parents", "");
			}
			if (!compTok.empty()) {
				std::uint32_t ids[kMaxParents]{};
				float         w[kMaxParents]{};
				std::uint32_t n = 0;
				if (!ParseCompositeList(compTok, ids, w, n)) {
					return true;
				}
				for (std::uint32_t i = 0; i < n; ++i) {
					if (ids[i] == a_id || !g_state.sectionApplied[ids[i]]) {
						return false;
					}
				}
				return true;
			}
			auto baseTok = a_ini.GetString(a_section, "Base", "");
			if (baseTok.empty()) {
				baseTok = a_ini.GetString(a_section, "Template", "");
			}
			if (baseTok.empty()) {
				return true;
			}
			const auto baseId = ResolveToken(baseTok);
			if (!baseId || *baseId == a_id) {
				return true; // ApplySection will warn and blank-fill
			}
			return g_state.sectionApplied[*baseId];
		}

		void LoadReactions(const SFCF::Ini& a_ini)
		{
			for (const auto& [key, val] : a_ini.GetSectionPairs("Reactions")) {
				auto k = Trim(key);
				std::size_t split = k.find(',');
				if (split == std::string::npos) {
					split = k.find('+');
				}
				if (split == std::string::npos) {
					REX::WARN("[Materials] reaction '{}' needs a,b or a+b.", k);
					continue;
				}
				const auto aTok = k.substr(0, split);
				const auto bTok = k.substr(split + 1);
				const auto a = ResolveToken(aTok);
				const auto b = ResolveToken(bTok);
				if (!a || !b) {
					REX::WARN("[Materials] reaction '{}' — unknown material.", k);
					continue;
				}
				float delta = 0.05f;
				const auto raw = Trim(val);
				std::from_chars(raw.data(), raw.data() + raw.size(), delta);
				g_state.reactions[PackPair(*a, *b)] = delta;
			}
		}

		[[nodiscard]] std::uint32_t ResolveProduct(std::string_view a_tok, bool& a_ok)
		{
			a_ok = true;
			const auto t = Lower(Trim(a_tok));
			if (t.empty() || t == "keep" || t == "-") {
				return kReactNone;
			}
			if (t == "die" || t == "kill") {
				return kReactDie;
			}
			const auto id = ResolveToken(t);
			if (!id) {
				a_ok = false;
				return kReactNone;
			}
			return *id;
		}

		void LoadParticleReact(const SFCF::Ini& a_ini)
		{
			for (const auto& [key, val] : a_ini.GetSectionPairs("ParticleReact")) {
				auto k = Trim(key);
				std::size_t split = k.find(',');
				if (split == std::string::npos) {
					split = k.find('+');
				}
				if (split == std::string::npos) {
					REX::WARN("[Materials] ParticleReact '{}' needs a,b.", k);
					continue;
				}
				const auto a = ResolveToken(k.substr(0, split));
				const auto b = ResolveToken(k.substr(split + 1));
				if (!a || !b) {
					REX::WARN("[Materials] ParticleReact '{}' — unknown material.", k);
					continue;
				}
				auto raw = Trim(val);
				std::size_t mid = raw.find(',');
				if (mid == std::string::npos) {
					mid = raw.find('+');
				}
				bool okA = false;
				bool okB = false;
				const auto aTo = ResolveProduct(mid == std::string::npos ? raw : raw.substr(0, mid), okA);
				const auto bTo = ResolveProduct(mid == std::string::npos ? "keep"sv : raw.substr(mid + 1), okB);
				if (!okA || !okB) {
					REX::WARN("[Materials] ParticleReact '{}' — unknown product.", k);
					continue;
				}
				if (aTo != kReactNone) {
					g_state.particleReact[*a * kMaxSlots + *b] = aTo;
				}
				if (bTo != kReactNone) {
					g_state.particleReact[*b * kMaxSlots + *a] = bTo;
				}
			}
		}

		void LoadIni(const SFCF::Ini& a_ini)
		{
			if (!a_ini.Exists()) {
				return;
			}
			for (const auto& [key, val] : a_ini.GetSectionPairs("Materials")) {
				if (const auto id = ParseId(key)) {
					if (*id >= kMaxSlots) {
						continue;
					}
					if (g_state.defs[*id].builtin) {
						REX::WARN("[Materials] id {} is builtin — list entry ignored.", *id);
						continue;
					}
					const bool first = !g_state.defs[*id].defined;
					AddName(*id, val, false);
					g_state.defs[*id].defined = true;
					if (g_state.defs[*id].name.empty()) {
						g_state.defs[*id].name = Lower(Trim(val));
					}
					if (first) {
						++g_state.extra;
					}
				}
			}

			struct Pending
			{
				std::uint32_t id;
				std::string   section;
			};
			std::vector<Pending> pending;
			for (const auto& section : a_ini.GetSectionNames()) {
				const auto lower = Lower(section);
				constexpr auto prefix = "material."sv;
				if (!lower.starts_with(prefix)) {
					continue;
				}
				const auto id = ParseId(lower.substr(prefix.size()));
				if (!id) {
					continue;
				}
				pending.push_back(Pending{ *id, section });
			}

			// Two-pass: apply sections whose Base=/Template= is already ready
			// (builtins or earlier extras). Break cycles by forcing the rest.
			std::vector<bool> done(pending.size(), false);
			std::size_t remaining = pending.size();
			while (remaining > 0) {
				std::size_t progressed = 0;
				for (std::size_t i = 0; i < pending.size(); ++i) {
					if (done[i]) {
						continue;
					}
					if (!BaseReadyFor(pending[i].id, pending[i].section, a_ini)) {
						continue;
					}
					ApplySection(a_ini, pending[i].id, pending[i].section);
					done[i] = true;
					++progressed;
					--remaining;
				}
				if (progressed == 0) {
					for (std::size_t i = 0; i < pending.size(); ++i) {
						if (done[i]) {
							continue;
						}
						REX::WARN(
							"[Materials] id {} Base=/Composite= cycle or unresolved — forcing section apply.",
							pending[i].id);
						ApplySection(a_ini, pending[i].id, pending[i].section);
						done[i] = true;
						--remaining;
					}
					break;
				}
			}
			LoadReactions(a_ini);
			LoadParticleReact(a_ini);
		}

		[[nodiscard]] std::filesystem::path PluginDir()
		{
			const auto ini = SFCF::Ini::FromPluginModule(kIniName);
			return std::filesystem::path(ini.Path()).parent_path();
		}

		// Builtin GPU ParticleReact cells (oil+ember, water+lava, acid+metal, …).
		// INI / BecomeWith occupy first; this fills empty cells only.
		template <typename F>
		void EachBuiltinDirected(F&& put)
		{
			using M = Emit::Material;
			auto id = [](M m) { return static_cast<std::uint32_t>(m); };
			const auto water = id(M::Water);
			const auto oil = id(M::Oil);
			const auto lava = id(M::Lava);
			const auto acid = id(M::Acid);
			const auto ice = id(M::Ice);
			const auto metal = id(M::Metal);
			const auto blood = id(M::Blood);
			const auto wood = id(M::Wood);
			const auto plastic = id(M::Plastic);
			const auto glass = id(M::Glass);
			const auto sand = id(M::Sand);
			const auto volatileOil = id(M::Volatile);
			const auto slush = id(M::Slush);
			const auto mist = id(M::Mist);
			const auto mercury = id(M::Mercury);
			const auto plasma = id(M::Plasma);
			const auto ember = id(M::Ember);
			const auto slag = id(M::MagmaGlass);
			const auto tar = id(M::Tar);
			const auto iron = id(M::Iron);
			const auto alloy = id(M::Alloy);
			const auto salt = id(M::Salt);
			const auto magnetite = id(M::Magnetite);
			const auto flesh = id(M::Flesh);
			const auto paper = id(M::Paper);
			const auto silver = id(M::Silver);
			const auto copper = id(M::Copper);
			const auto brass = id(M::Brass);
			const auto gold = id(M::Gold);
			const auto bleach = id(M::Bleach);
			const auto urine = id(M::Urine);

			put(water, lava, mist, slag);
			put(water, ember, mist, mist);
			put(water, plasma, mist, plasma);
			put(oil, lava, ember, kReactNone);
			put(oil, ember, ember, ember);
			put(oil, plasma, ember, kReactNone);
			put(volatileOil, lava, ember, kReactNone);
			put(volatileOil, ember, ember, ember);
			put(tar, lava, ember, kReactNone);
			put(tar, ember, ember, ember);
			put(wood, lava, ember, kReactNone);
			put(wood, ember, ember, ember);
			put(paper, lava, ember, kReactNone);
			put(paper, ember, ember, ember);
			put(paper, plasma, ember, kReactNone);
			put(plastic, lava, ember, kReactNone);
			put(plastic, ember, ember, kReactNone);
			put(ice, lava, water, slag);
			put(ice, ember, water, kReactNone);
			put(ice, water, slush, kReactNone);
			put(blood, lava, ember, kReactNone);
			put(blood, water, water, kReactNone);
			put(blood, acid, kReactDie, kReactNone);
			put(sand, lava, slag, kReactNone);
			put(glass, lava, slag, kReactNone);
			put(salt, water, kReactDie, kReactNone);
			put(salt, ice, slush, slush);
			put(mercury, silver, alloy, alloy);
			put(bleach, acid, mist, mist);
			put(bleach, urine, mist, mist);
			put(flesh, lava, ember, kReactNone);
			put(flesh, acid, kReactDie, kReactNone);
			put(flesh, ember, ember, kReactNone);

			const std::uint32_t metals[]{ metal, iron, alloy, magnetite, silver, copper, brass, gold };
			for (const auto m : metals) {
				put(acid, m, kReactNone, kReactDie);
			}
		}

		void LoadAll()
		{
			if (g_state.loaded) {
				return;
			}
			SeedBuiltins();
			LoadIni(SFCF::Ini::FromPluginModule(kIniName));
			std::error_code ec;
			const auto dir = PluginDir() / "MadScience" / "Materials";
			if (std::filesystem::exists(dir, ec)) {
				std::vector<std::filesystem::path> files;
				for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
					if (!entry.is_regular_file(ec)) {
						continue;
					}
					auto name = entry.path().filename().string();
					auto lower = Lower(name);
					if (!lower.ends_with(".ini") || lower.starts_with("example")) {
						continue;
					}
					files.push_back(entry.path());
				}
				std::sort(files.begin(), files.end());
				for (const auto& path : files) {
					LoadIni(SFCF::Ini{ path.string() });
					REX::INFO("[Materials] loaded {}", path.filename().string());
				}
			}
			RegisterBecomeReactions();
			EachBuiltinDirected([](std::uint32_t a, std::uint32_t b, std::uint32_t aTo, std::uint32_t bTo) {
				if (aTo != kReactNone) {
					RegisterParticleReactCell(a, b, aTo);
				}
				if (bTo != kReactNone) {
					RegisterParticleReactCell(b, a, bTo);
				}
			});
			g_state.loaded = true;
			std::uint32_t builtins = 0;
			for (const auto& d : g_state.defs) {
				if (d.builtin) {
					++builtins;
				}
			}
			REX::INFO(
				"[Materials] {} builtin + {} extra (slots 0–{}). Drop-ins: {}",
				builtins,
				g_state.extra,
				kMaxSlots - 1,
				dir.string());
		}

		void ApplyOverlayFields(Def& a_dst, const Overlay& a_o) noexcept
		{
			if (a_o.hasSpeed) {
				a_dst.speed = a_o.speed;
			}
			if (a_o.hasSpread) {
				a_dst.spread = a_o.spread;
			}
			if (a_o.hasHp) {
				a_dst.hp = a_o.hp;
			}
			if (a_o.hasImpulse) {
				a_dst.impulse = a_o.impulse;
			}
			if (a_o.hasDebris) {
				a_dst.debris = a_o.debris;
			}
			if (a_o.hasGravMul) {
				a_dst.gravMul = a_o.gravMul;
			}
			if (a_o.hasBounceMul) {
				a_dst.bounceMul = a_o.bounceMul;
			}
			if (a_o.hasSlide) {
				a_dst.slide = a_o.slide;
			}
			if (a_o.hasAir) {
				a_dst.air = a_o.air;
			}
			if (a_o.hasHide) {
				a_dst.hide = a_o.hide;
			}
			if (a_o.hasDensity) {
				a_dst.density = a_o.density;
			}
			if (a_o.hasViscosity) {
				a_dst.viscosity = a_o.viscosity;
			}
			if (a_o.hasSurfaceTension) {
				a_dst.surfaceTension = a_o.surfaceTension;
			}
			if (a_o.hasConductivity) {
				a_dst.conductivity = a_o.conductivity;
			}
			if (a_o.hasMagneticAffinity) {
				a_dst.magneticAffinity = a_o.magneticAffinity;
			}
			if (a_o.hasDamageMask) {
				a_dst.damageMask = a_o.damageMask;
			}
			if (a_o.hasSplitMin) {
				a_dst.splitMin = a_o.splitMin;
			}
			if (a_o.hasSplitMax) {
				a_dst.splitMax = a_o.splitMax;
			}
			if (a_dst.splitMax < a_dst.splitMin) {
				a_dst.splitMax = a_dst.splitMin;
			}
			if (a_o.hasSplitVel) {
				a_dst.splitVelInherit = a_o.splitVelInherit;
			}
			if (a_o.hasMergeDamage) {
				a_dst.mergeDamage = a_o.mergeDamage;
			}
			if (a_o.hasMergeInstability) {
				a_dst.mergeInstability = a_o.mergeInstability;
			}
			if (a_o.hasResidueSeconds) {
				a_dst.residueSeconds = a_o.residueSeconds;
			}
			if (a_o.hasDeath) {
				a_dst.death = a_o.death;
			}
			if (a_o.hasPhaseAction) {
				a_dst.phaseAction = a_o.phaseAction;
			}
			if (a_o.hasPhase && !a_o.phase.empty()) {
				ApplyPhase(a_dst, a_o.phase);
			}
		}

		void Ensure()
		{
			if (!g_state.loaded) {
				LoadAll();
			}
		}
	}

	void Load()
	{
		const std::scoped_lock lock{ g_mutex };
		LoadAll();
	}

	const Def& Get(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0];
	}

	Def Resolve(std::uint32_t a_id)
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0];
	}

	void ApplyOverlay(Def& a_dst, const Overlay& a_overlay) noexcept
	{
		ApplyOverlayFields(a_dst, a_overlay);
	}

	std::optional<std::uint32_t> Lookup(std::string_view a_name)
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		if (const auto id = ParseId(a_name)) {
			if (*id < kMaxSlots && g_state.defs[*id].defined) {
				return id;
			}
			if (*id < kMaxSlots) {
				return id;
			}
			return std::nullopt;
		}
		auto it = g_state.names.find(Lower(Trim(a_name)));
		if (it == g_state.names.end()) {
			return std::nullopt;
		}
		return it->second;
	}

	std::uint32_t Clamp(std::uint32_t a_id) noexcept
	{
		return a_id < kMaxSlots ? a_id : 0;
	}

	std::uint32_t ExtraCount() noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.extra;
	}

	std::optional<float> TryReaction(std::uint32_t a_a, std::uint32_t a_b) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		auto it = g_state.reactions.find(PackPair(a_a, a_b));
		if (it == g_state.reactions.end()) {
			return std::nullopt;
		}
		return it->second;
	}

	std::optional<std::uint32_t> MixOf(std::uint32_t a_a, std::uint32_t a_b) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		auto it = g_state.mixes.find(PackPair(a_a, a_b));
		if (it == g_state.mixes.end()) {
			return std::nullopt;
		}
		return it->second;
	}

	std::optional<std::uint32_t> ProductOf(std::uint32_t a_self, std::uint32_t a_other) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		if (a_self >= kMaxSlots || a_other >= kMaxSlots) {
			return std::nullopt;
		}
		const auto idx = a_self * kMaxSlots + a_other;
		if (const auto it = g_state.particleReact.find(idx); it != g_state.particleReact.end()) {
			if (it->second == kReactNone) {
				return std::nullopt;
			}
			return it->second;
		}
		auto mix = g_state.mixes.find(PackPair(a_self, a_other));
		if (mix == g_state.mixes.end()) {
			return std::nullopt;
		}
		return mix->second;
	}

	std::uint8_t ParentCount(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return a_id < kMaxSlots ? g_state.defs[a_id].parentCount : 0;
	}

	std::uint32_t ParentAt(std::uint32_t a_id, std::uint32_t a_index) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		if (a_id >= kMaxSlots) {
			return 0;
		}
		const auto& d = g_state.defs[a_id];
		if (a_index >= d.parentCount) {
			return 0;
		}
		return d.parents[a_index];
	}

	float ParentWeight(std::uint32_t a_id, std::uint32_t a_index) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		if (a_id >= kMaxSlots) {
			return 0.0f;
		}
		const auto& d = g_state.defs[a_id];
		if (a_index >= d.parentCount) {
			return 0.0f;
		}
		return d.parentW[a_index];
	}

	float Speed(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].speed;
	}

	float Spread(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].spread;
	}

	float BreakHP(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].hp;
	}

	float BreakImpulse(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].impulse;
	}

	std::uint32_t BreakDebris(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].debris;
	}

	bool PreferHide(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].hide;
	}

	bool IsSolid(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].solid;
	}

	bool IsGas(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].gas;
	}

	bool IsGranular(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].granular;
	}

	bool IsTissue(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].tissue;
	}

	bool IsLiquid(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		const auto& d = g_state.defs[a_id < kMaxSlots ? a_id : 0];
		return d.emitLiquid || (!d.solid && !d.gas && !d.granular && !d.tissue);
	}

	bool IsPhaseFluid(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].phaseFluid;
	}

	float Density(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].density;
	}

	float Viscosity(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].viscosity;
	}

	float SurfaceTension(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].surfaceTension;
	}

	float Conductivity(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].conductivity;
	}

	float MagneticAffinity(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].magneticAffinity;
	}

	std::uint32_t DamageMask(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].damageMask;
	}

	std::uint8_t SplitMin(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].splitMin;
	}

	std::uint8_t SplitMax(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].splitMax;
	}

	float SplitVelInherit(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].splitVelInherit;
	}

	float MergeDamage(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].mergeDamage;
	}

	float MergeInstability(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].mergeInstability;
	}

	float ResidueSeconds(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].residueSeconds;
	}

	DeathKind DeathOf(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].death;
	}

	PhaseAction PhaseOf(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].phaseAction;
	}

	std::uint32_t BecomeSolid(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].becomeSolid;
	}

	std::uint32_t BecomeLiquid(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].becomeLiquid;
	}

	std::uint32_t BecomeGas(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return g_state.defs[a_id < kMaxSlots ? a_id : 0].becomeGas;
	}

	std::uint32_t PhaseSibling(std::uint32_t a_id, std::string_view a_phase) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		const auto& d = g_state.defs[a_id < kMaxSlots ? a_id : 0];
		std::string s{ a_phase };
		for (auto& c : s) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		std::size_t a = 0;
		std::size_t b = s.size();
		while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) {
			++a;
		}
		while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) {
			--b;
		}
		const auto p = std::string_view{ s }.substr(a, b - a);
		if (p == "solid" || p == "ice" || p == "freeze") {
			return d.becomeSolid;
		}
		if (p == "liquid" || p == "melt" || p == "condense") {
			return d.becomeLiquid;
		}
		if (p == "gas" || p == "vapor" || p == "mist" || p == "steam" || p == "boil") {
			return d.becomeGas;
		}
		return 0;
	}

	std::string_view PhaseName(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		const auto& d = g_state.defs[a_id < kMaxSlots ? a_id : 0];
		if (d.phaseFluid) {
			return "phasefluid";
		}
		if (d.gas) {
			return "gas";
		}
		if (d.solid) {
			return "solid";
		}
		if (d.granular) {
			return "granular";
		}
		if (d.tissue) {
			return "tissue";
		}
		return "liquid";
	}

	std::string DamageName(std::uint32_t a_id)
	{
		const auto mask = DamageMask(a_id);
		std::string out;
		auto add = [&](std::uint32_t bit, std::string_view name) {
			if (mask & bit) {
				if (!out.empty()) {
					out += ',';
				}
				out += name;
			}
		};
		add(Dmg::Arcane, "arcane");
		add(Dmg::Impact, "impact");
		add(Dmg::Frost, "frost");
		add(Dmg::Shock, "shock");
		add(Dmg::Fire, "fire");
		add(Dmg::Void, "void");
		add(Dmg::Plasma, "plasma");
		add(Dmg::Metal, "metal");
		add(Dmg::Blunt, "blunt");
		add(Dmg::Chill, "chill");
		add(Dmg::Corruption, "corruption");
		return out;
	}

	namespace
	{
		struct Successor
		{
			float x;  // material it becomes when its life runs out (0 = none)
			float y;  // seconds the successor lives
		};

		// Nothing just disappears: a melt hardens (lava -> obsidian), a liquid
		// with a gas form evaporates (water -> mist), a solid with a melt form
		// melts (ice -> water). Materials without a successor either persist
		// (see ParticleSim ExpandBurst) or are magic/gas and fade.
		Successor SuccessorOf(std::uint32_t a_id, const Def& a_d, float a_kind) noexcept
		{
			(void)a_id;
			auto lifeOf = [](std::uint32_t a_to, float a_fallback) {
				if (a_to < kMaxSlots && g_state.defs[a_to].residueSeconds > 0.0f) {
					return g_state.defs[a_to].residueSeconds;
				}
				if (a_to < kMaxSlots && g_state.defs[a_to].residueSeconds < 0.0f) {
					return 1.0e7f;  // permanent until cleaned up
				}
				return a_fallback;
			};
			if (a_d.decayTo && a_d.decayTo < kMaxSlots && a_d.decayTo != a_id) {
				return { static_cast<float>(a_d.decayTo), lifeOf(a_d.decayTo, 18.0f) };
			}
			const bool glows = a_d.glow > 0.0f || (!a_d.solid && !a_d.gas && a_d.meltC >= 500.0f && a_d.meltC < kNoTemp);
			if (glows && a_d.becomeSolid) {
				// Two outcomes packed in one float (exact up to 2^24): low 12 bits
				// = resting body (obsidian), high = cooled in air (pumice).
				const std::uint32_t air = a_d.becomeAirSolid < 4096 ? a_d.becomeAirSolid : 0u;
				return { static_cast<float>(a_d.becomeSolid + air * 4096u), lifeOf(a_d.becomeSolid, 120.0f) };
			}
			if (a_kind == 0.0f && a_d.becomeGas && a_d.becomeGas != a_id) {
				return { static_cast<float>(a_d.becomeGas), 6.0f };
			}
			if ((a_kind == 1.0f || a_kind == 3.0f) && a_d.becomeLiquid && a_d.becomeLiquid != a_id) {
				return { static_cast<float>(a_d.becomeLiquid), lifeOf(a_d.becomeLiquid, 18.0f) };
			}
			return { 0.0f, 0.0f };
		}
	}

	bool MagicBorn(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		return a_id < kMaxSlots && g_state.defs[a_id].magicBorn;
	}

	bool PersistsByDefault(std::uint32_t a_id) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		if (a_id >= kMaxSlots) {
			return false;
		}
		const auto& d = g_state.defs[a_id];
		// Magic (conjured arcane fluids, plasma) and gases fade.
		if (a_id == 14 || a_id == 15 || a_id == 16 || a_id == 20 || d.gas || d.phaseFluid) {
			return false;
		}
		// Anything with a natural successor turns into it instead.
		if (d.decayTo || d.glow > 0.0f || d.becomeGas || d.becomeLiquid || (d.meltC >= 500.0f && d.meltC < kNoTemp && !d.solid)) {
			return false;
		}
		return true;  // debris, waste, oil, acid, blood...: stays until cleaned up
	}

	void FillGpuProfiles(GpuProfile* a_out, std::uint32_t a_count) noexcept
	{
		if (!a_out || a_count == 0) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		const auto n = (std::min)(a_count, kMaxSlots);
		for (std::uint32_t i = 0; i < n; ++i) {
			const auto& d = g_state.defs[i];
			float kind = 0.0f;
			if (d.solid) {
				kind = 1.0f;
			} else if (d.gas || d.phaseFluid) {
				kind = 2.0f;
			} else if (d.granular) {
				kind = 3.0f;
			}
			// The 4th colour slot was a constant 0.45 alpha. Above 1 it now means
			// "glows": the splat draws it as HDR light that cools over its life
			// (molten rock and metal, embers). glow < 0 = automatic.
			float glow = d.glow;
			if (glow < 0.0f) {
				glow = (!d.solid && !d.gas && d.meltC >= 500.0f && d.meltC < kNoTemp) ? 3.0f : 0.0f;
			}
			float grain = d.grainSize;
			float shape = d.grainShape;
			if (grain < 0.0f || shape < 0.0f) {
				// Defaults: per built-in material first, then by kind.
				float g = 0.02f;
				float sh = 0.0f;
				switch (i) {
				case 6: g = 0.010f; sh = 4.0f; break;                  // sand
				case 7: case 12: case 22: g = 0.030f; sh = 2.0f; break; // glass, plastic, slag
				case 8: g = 0.030f; sh = 2.0f; break;                   // ice
				case 9: g = 0.025f; sh = 4.0f; break;                   // metal fragments
				case 11: g = 0.040f; sh = 3.0f; break;                  // wood splinters
				case 13: case 30: g = 0.025f; sh = 2.0f; break;         // ceramic, bone
				case 27: g = 0.008f; sh = 1.0f; break;                  // salt cubes
				case 28: g = 0.012f; sh = 4.0f; break;                  // magnetite
				case 31: g = 0.030f; sh = 3.0f; break;                  // chitin
				case 32: g = 0.050f; sh = 3.0f; break;                  // paper
				case 33: case 34: case 35: case 36: g = 0.020f; sh = 3.0f; break; // leaf metals
				case 270: g = 0.012f; sh = 4.0f; break;                 // dirt
				case 279: g = 0.015f; sh = 0.0f; break;                 // snow
				case 5: g = 0.03f; sh = 6.0f; break;                    // waste (SFMAG): cohesive clumps, drawn as lumps
				case 21: g = 0.035f; sh = 0.0f; break;                  // ember / flame tongues (glowing puffs)
				default:
					if (kind == 3.0f) { g = 0.012f; sh = 4.0f; }
					else if (kind == 1.0f) { g = 0.025f; sh = 2.0f; }
					else if (kind == 2.0f) { g = 0.050f; sh = 0.0f; }
					break;
				}
				if (grain < 0.0f) grain = g;
				if (shape < 0.0f) shape = sh;
			}
			a_out[i] = GpuProfile{
				d.gravMul, d.bounceMul, d.slide, d.air,
				d.density, d.viscosity, d.surfaceTension, kind,
				d.albedoR, d.albedoG, d.albedoB, glow > 0.0f ? 1.0f + glow : 0.45f,
				grain, shape,
				// Glowing melts harden into their BecomeSolid sibling when their
				// life runs out (lava -> obsidian), which then lasts 600 s.
				SuccessorOf(i, d, kind).x,
				SuccessorOf(i, d, kind).y,
				// Flame: tint x strength, temperature (automatic 1100 C for
				// anything with an ignition point).
				d.flameR * std::clamp(d.flameTint, 0.0f, 1.0f),
				d.flameG * std::clamp(d.flameTint, 0.0f, 1.0f),
				d.flameB * std::clamp(d.flameTint, 0.0f, 1.0f),
				d.flameC >= 0.0f ? d.flameC : (d.igniteC < kNoTemp ? 1100.0f : 0.0f)
			};
		}
		for (std::uint32_t i = n; i < a_count; ++i) {
			a_out[i] = GpuProfile{ 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.40f, 0.20f, 0.0f, 0.40f, 0.55f, 0.50f, 0.45f, 0.02f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		}
	}

	void FillGpuReactions(std::uint32_t* a_out, std::uint32_t a_count) noexcept
	{
		if (!a_out || a_count == 0) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		Ensure();
		const auto n = (std::min)(a_count, kReactCells);
		std::memset(a_out, 0xFF, sizeof(std::uint32_t) * n);

		auto put = [a_out, n](std::uint32_t a, std::uint32_t b, std::uint32_t aTo, std::uint32_t bTo) {
			if (aTo != kReactNone) {
				const auto i = a * kMaxSlots + b;
				if (i < n) {
					a_out[i] = aTo;
				}
			}
			if (bTo != kReactNone) {
				const auto i = b * kMaxSlots + a;
				if (i < n) {
					a_out[i] = bTo;
				}
			}
		};
		EachBuiltinDirected(put);

		for (const auto& [idx, prod] : g_state.particleReact) {
			if (idx < n) {
				a_out[idx] = prod;
			}
		}
	}
}
