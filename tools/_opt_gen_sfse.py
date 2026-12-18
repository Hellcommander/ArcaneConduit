"""Generate Opt SFSE modules + Targeting/Spells/Plugin/Config/INI/build patches.

  python ArcaneConduit/tools/_opt_gen_sfse.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

from pathlib import Path

ROOT = sfpaths.GAME_ROOT
SRC = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src"
INI = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini"
BUILD = ROOT / "ArcaneConduit" / "tools" / "build.py"

# (CppNamespace, keyword_suffix, catalog_key, audio_prefix, kind)
# kind: flying | zone | aura | payload | dash | tether
MODULES = [
    ("Horology", "Horology", "horology", "horology", "zone"),
    ("SteamCone", "SteamCone", "steam_cone", "furnacebreath", "cone"),
    ("Ratchet", "Ratchet", "ratchet", "ratchet", "aura"),
    ("Cograil", "Cograil", "cograil", "cograil", "flying"),
    ("Glyph", "Glyph", "glyph", "glyph", "zone"),
    ("WatchRune", "WatchRune", "watch_rune", "watchrune", "zone"),
    ("Lane", "Lane", "lane", "lane", "zone"),
    ("StarSpike", "StarSpike", "star_spike", "starspike", "flying"),
    ("Umbra", "Umbra", "umbra", "umbra", "zone"),
    ("Stake", "Stake", "stake", "stake", "zone"),
    ("Prism", "Prism", "prism", "prism", "aura"),
    ("CryoCrust", "CryoCrust", "cryo_crust", "cryocrust", "payload"),
    ("TacticsDash", "TacticsDash", "tactics_dash", "tacticsdash", "dash"),
    ("BreachMark", "BreachMark", "breach_mark", "breachmark", "payload"),
    ("TracerNet", "TracerNet", "tracer_net", "tracernet", "payload"),
    ("PilotSeal", "PilotSeal", "pilot_seal", "pilotseal", "aura"),
    ("GravTether", "GravTether", "grav_tether", "gravtether", "tether"),
    ("Lattice", "Lattice", "lattice", "lattice", "aura"),
]

HEADER = """#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}}

namespace ARC::{ns}
{{
	// Opt Conduit module. Keyword Arc_Behavior_{kw}.
	// Unique HAZD via [Spells] hazard column + PlaceHazard / PlaceTrackedHazard.

	void BindMesh(RE::TESObjectREFR* a_ref);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads);

	void TryProc(const RE::NiPoint3& a_pos);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}}
"""

# Shared CPP body parameterized
CPP_TEMPLATE = r'''#include "{ns}.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Havok.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::{ns}
{{
	namespace
	{{
		constexpr float kUnitsPerMeter = 70.0f;

		struct Unit
		{{
			RE::TESFormID              caster{{ 0 }};
			RE::TESFormID              spell{{ 0 }};
			RE::TESFormID              meshRef{{ 0 }};
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir{{ 0.0f, 1.0f, 0.0f }};
			float                      speed{{ 0.0f }};
			float                      radius{{ 120.0f }};
			float                      damage{{ 18.0f }};
			float                      remaining{{ 6.0f }};
			float                      tickAcc{{ 0.0f }};
			float                      armLeft{{ 0.0f }};
			std::uint32_t              loopSound{{ 0 }};
			std::uint32_t              material{{ 0 }};
			bool                       flying{{ false }};
			bool                       payload{{ false }};
		}};

		std::vector<Unit> g_live;
		std::vector<RE::TESFormID> g_pendingMesh;

		[[nodiscard]] bool Enabled()
		{{
			return Config::Get().{ns}Enabled();
		}}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {{
				return 0;
			}}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {{
				return it->second;
			}}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {{
				if (form.hazardEditorID.empty()) {{
					continue;
				}}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {{
					continue;
				}}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {{
					resolved = hazard->GetFormID();
				}} else {{
					REX::WARN("[{ns}] hazard '{{}}' missing for '{{}}'.",
						form.hazardEditorID, form.displayName);
				}}
				break;
			}}
			cache.emplace(key, resolved);
			return resolved;
		}}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{{
			if (auto* target = Targeting::CombatTarget(a_caster)) {{
				auto aim = target->GetPosition();
				aim.z += 80.0f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {{
					return dir;
				}}
			}}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return RE::NiPoint3{{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) }};
		}}

		void StopLoop(Unit& a_u)
		{{
			if (a_u.loopSound) {{
				Audio::Stop(a_u.loopSound);
				a_u.loopSound = 0;
			}}
		}}

		void DiscardMesh(Unit& a_u)
		{{
			if (a_u.meshRef) {{
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef)) {{
					(void)VmBridge::DeleteConstruct(ref);
				}}
				a_u.meshRef = 0;
			}}
		}}

		void MoveMesh(Unit& a_u)
		{{
			if (!a_u.meshRef) {{
				return;
			}}
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef);
			if (!ref) {{
				a_u.meshRef = 0;
				return;
			}}
			ref->data.location = a_u.pos;
			const auto lock = ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->data3D) {{
				return;
			}}
			auto* root = data->data3D.get();
			if (auto* parent = root->parent) {{
				RE::NiTransform world = root->world;
				world.translate = a_u.pos;
				root->local = parent->world.Inverse() * world;
			}} else {{
				root->local.translate = a_u.pos;
			}}
			root->world.translate = a_u.pos;
			ref->Set3DUpdateFlag(1u);
		}}

		void Dump(Unit& a_u, RE::Actor* a_caster)
		{{
			StopLoop(a_u);
			DiscardMesh(a_u);
			Audio::Play("{audio}_break", a_u.pos, false);
			VisualFx::OverlayBurst(a_u.pos, a_u.material, 0.55f);
			if (a_caster) {{
				for (auto id : a_u.payloads) {{
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {{
						(void)VmBridge::CastSpell(a_caster, payload, a_caster);
					}}
				}}
			}}
			Triggers::ReportImpact();
		}}

		void TickHostiles(Unit& a_u, RE::Actor* a_caster, float a_damage)
		{{
			if (!a_caster || a_damage <= 0.0f) {{
				return;
			}}
			const auto victims = Targeting::ActorsNearPoint(
				a_caster, a_u.pos, a_u.radius, a_caster);
			for (auto* victim : victims) {{
				if (!victim || !victim->IsHostileToActor(a_caster)) {{
					continue;
				}}
				Kinetics::ApplyDamage(victim, a_damage);
				Kinetics::Track(victim, a_caster);
				(void)Havok::Impulse(victim, a_u.dir * (a_damage * 0.35f));
				VisualFx::OverlayBurst(victim->GetPosition(), a_u.material, 0.18f);
			}}
		}}
	}}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{{
		if (!a_ref || g_live.empty()) {{
			return;
		}}
		auto& unit = g_live.back();
		if (unit.meshRef) {{
			return;
		}}
		unit.meshRef = a_ref->GetFormID();
		unit.pos = a_ref->data.location;
	}}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{{
		if (!a_caster || !a_spell || !Enabled()) {{
			return false;
		}}
		const auto& cfg = Config::Get();
		const std::uint32_t emitters = std::max(1u, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters));

		while (g_live.size() + 1 > cfg.{ns}MaxLive() && !g_live.empty()) {{
			auto* oldest = g_live.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_live.front().caster) : nullptr;
			Dump(g_live.front(), oldest);
			g_live.erase(g_live.begin());
		}}

		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.spell = a_spell->GetFormID();
		unit.material = Construct::LastMaterial();
		unit.damage = cfg.{ns}Damage() * fatten;
		unit.radius = cfg.{ns}Radius() * kUnitsPerMeter * fatten;
		unit.remaining = cfg.FormLifeSeconds(a_spell) >= 0.25f ?
			cfg.FormLifeSeconds(a_spell) : cfg.{ns}Duration();
		unit.armLeft = cfg.{ns}ArmTime();
		unit.flying = cfg.{ns}Flying();
		unit.payload = cfg.{ns}PayloadOnly();
		unit.pos = a_caster->GetPosition();
		unit.pos.z += cfg.{ns}LaunchHeight() * kUnitsPerMeter;
		unit.dir = AimFrom(a_caster, unit.pos);
		unit.speed = cfg.{ns}Speed() * kUnitsPerMeter;

		if (a_payloads) {{
			for (auto* payload : *a_payloads) {{
				if (payload && payload != a_spell) {{
					unit.payloads.push_back(payload->GetFormID());
				}}
			}}
		}}

		if (unit.payload) {{
			// Payload-only: hang effect on caster briefly / mark for TryProc.
			unit.flying = false;
			unit.remaining = std::max(unit.remaining, 4.0f);
			Audio::Play("{audio}_spawn", unit.pos, false);
			VisualFx::OverlayBurst(unit.pos, unit.material, 0.35f);
			g_live.push_back(std::move(unit));
			return true;
		}}

		if (!unit.flying) {{
			if (auto* target = Targeting::CombatTarget(a_caster)) {{
				unit.pos = target->GetPosition();
			}} else {{
				unit.pos = unit.pos + (unit.dir * (cfg.{ns}PlaceRange() * kUnitsPerMeter));
			}}
			unit.speed = 0.0f;
		}}

		if (const auto hazard = HazardFor(a_spell)) {{
			if (unit.flying) {{
				(void)VmBridge::PlaceTrackedHazard(hazard, a_caster);
			}} else {{
				(void)VmBridge::PlaceHazard(hazard, a_caster);
			}}
		}}

		Audio::Play("{audio}_spawn", unit.pos, false);
		VisualFx::OverlayBurst(unit.pos, unit.material, 0.55f);
		unit.loopSound = Audio::Play("{audio}_loop", unit.pos, true);
		Construct::Spawn(a_caster, unit.remaining);
		g_live.push_back(std::move(unit));
		return true;
	}}

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{{
		if (!a_caster || !Enabled()) {{
			return;
		}}
		// Payload hang: brief caster aura until TryProc / timeout.
		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.pos = a_caster->GetPosition();
		unit.material = Construct::LastMaterial();
		unit.remaining = 8.0f;
		unit.payload = true;
		unit.radius = Config::Get().{ns}Radius() * kUnitsPerMeter;
		unit.damage = Config::Get().{ns}Damage() *
			std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
		if (a_payloads) {{
			for (auto* payload : *a_payloads) {{
				if (payload) {{
					unit.payloads.push_back(payload->GetFormID());
				}}
			}}
		}}
		Audio::Play("{audio}_spawn", unit.pos, false);
		g_live.push_back(std::move(unit));
	}}

	void TryProc(const RE::NiPoint3& a_pos)
	{{
		if (g_live.empty()) {{
			return;
		}}
		for (auto& unit : g_live) {{
			if (!unit.payload) {{
				continue;
			}}
			unit.pos = a_pos;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Audio::Play("{audio}_hit", a_pos, false);
			VisualFx::OverlayBurst(a_pos, unit.material, 0.45f);
			TickHostiles(unit, caster, unit.damage);
			unit.remaining = 0.0f;
		}}
	}}

	void Update(float a_seconds)
	{{
		if (g_live.empty() || a_seconds <= 0.0f) {{
			return;
		}}
		const auto& cfg = Config::Get();
		for (auto it = g_live.begin(); it != g_live.end();) {{
			auto& unit = *it;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			unit.remaining -= a_seconds;
			if (unit.armLeft > 0.0f) {{
				unit.armLeft = std::max(0.0f, unit.armLeft - a_seconds);
			}}

			if (unit.flying && unit.speed > 0.0f) {{
				unit.pos = unit.pos + (unit.dir * (unit.speed * a_seconds));
				MoveMesh(unit);
				if (caster) {{
					TickHostiles(unit, caster, unit.damage * a_seconds * 2.0f);
				}}
			}} else if (!unit.payload && unit.armLeft <= 0.0f) {{
				unit.tickAcc += a_seconds;
				if (unit.tickAcc >= cfg.{ns}TickInterval()) {{
					unit.tickAcc = 0.0f;
					Audio::Play("{audio}_hit", unit.pos, false);
					TickHostiles(unit, caster, unit.damage);
				}}
			}}

			if (unit.payload && caster) {{
				unit.pos = caster->GetPosition();
			}}

			if (!caster || unit.remaining <= 0.0f) {{
				Dump(unit, caster);
				it = g_live.erase(it);
				continue;
			}}
			++it;
		}}
	}}

	std::size_t Count()
	{{
		return g_live.size();
	}}

	void Collapse()
	{{
		for (auto& unit : g_live) {{
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Dump(unit, caster);
		}}
		g_live.clear();
	}}

	void Clear()
	{{
		for (auto& unit : g_live) {{
			StopLoop(unit);
			DiscardMesh(unit);
		}}
		g_live.clear();
	}}
}}
'''


def write_modules() -> None:
    for ns, kw, _ck, audio, kind in MODULES:
        (SRC / f"{ns}.h").write_text(
            HEADER.format(ns=ns, kw=kw), encoding="utf-8"
        )
        flying = "true" if kind == "flying" else "false"
        payload = "true" if kind == "payload" else "false"
        # Specialize a few flags via Config defaults later; template uses getters.
        cpp = CPP_TEMPLATE.format(ns=ns, audio=audio)
        # Patch flying/payload defaults into Fire via Config getters already.
        (SRC / f"{ns}.cpp").write_text(cpp, encoding="utf-8")
        print(f"wrote {ns}.h/.cpp flying={flying} payload={payload}")


def patch_targeting_h() -> None:
    path = SRC / "Targeting.h"
    text = path.read_text(encoding="utf-8")
    marker = '\tinline constexpr const char* kShrinkwarpKeyword = "Arc_Behavior_Shrinkwarp";'
    block_lines = [
        "",
        "\t// --- Opt theme modules (Clockwork / Runics / Tactics / Illumination / …) ---",
    ]
    for ns, kw, _ck, _a, _k in MODULES:
        block_lines.append(
            f'\tinline constexpr const char* k{kw}Keyword = "Arc_Behavior_{kw}";'
        )
    block = "\n".join(block_lines) + "\n"
    if "kHorologyKeyword" not in text:
        text = text.replace(marker, marker + block)

    decls = "\n".join(
        f"\t[[nodiscard]] bool Is{kw}Spell(RE::SpellItem* a_spell);"
        for _ns, kw, _ck, _a, _k in MODULES
    )
    if "IsHorologySpell" not in text:
        text = text.replace(
            "\t[[nodiscard]] bool IsShrinkwarpSpell(RE::SpellItem* a_spell);",
            "\t[[nodiscard]] bool IsShrinkwarpSpell(RE::SpellItem* a_spell);\n\n"
            + decls,
        )
    path.write_text(text, encoding="utf-8")
    print("Targeting.h patched")


def patch_targeting_cpp() -> None:
    path = SRC / "Targeting.cpp"
    text = path.read_text(encoding="utf-8")
    impls = []
    for _ns, kw, _ck, _a, _k in MODULES:
        impls.append(
            f"bool Is{kw}Spell(RE::SpellItem* a_spell)\n"
            f"{{\n"
            f"\treturn a_spell && a_spell->HasKeywordString(k{kw}Keyword);\n"
            f"}}\n"
        )
    block = "\n" + "\n".join(impls)
    if "IsHorologySpell" not in text:
        # Insert before ShipCastOf
        text = text.replace(
            "ShipCastPolicy ShipCastOf(RE::SpellItem* a_spell)",
            block + "\nShipCastPolicy ShipCastOf(RE::SpellItem* a_spell)",
        )

    # ShipCast forbid for modules that need it
    forbid_check = (
        "\t    IsHorologySpell(a_spell) ||\n"
        "\t    IsRatchetSpell(a_spell) ||\n"
        "\t    IsGlyphSpell(a_spell) ||\n"
        "\t    IsWatchRuneSpell(a_spell) ||\n"
        "\t    IsUmbraSpell(a_spell) ||\n"
        "\t    IsStakeSpell(a_spell) ||\n"
        "\t    IsPrismSpell(a_spell) ||\n"
        "\t    IsTacticsDashSpell(a_spell) ||\n"
        "\t    IsPilotSealSpell(a_spell) ||\n"
        "\t    IsLatticeSpell(a_spell) ||\n"
    )
    if "IsHorologySpell(a_spell)" not in text.split("ShipCastOf")[1][:2000]:
        text = text.replace(
            "\t    IsShrinkwarpSpell(a_spell) ||\n",
            "\t    IsShrinkwarpSpell(a_spell) ||\n" + forbid_check,
        )

    # Payload tags
    payload_add = (
        "\t       a_spell->HasKeywordString(kHorologyKeyword) ||\n"
        "\t       a_spell->HasKeywordString(kBreachMarkKeyword) ||\n"
        "\t       a_spell->HasKeywordString(kTracerNetKeyword) ||\n"
        "\t       a_spell->HasKeywordString(kCryoCrustKeyword) ||\n"
        "\t       a_spell->HasKeywordString(kPilotSealKeyword) ||\n"
    )
    if "kBreachMarkKeyword" not in text:
        text = text.replace(
            "\treturn a_spell->HasKeywordString(kStunKeyword) ||\n",
            "\treturn a_spell->HasKeywordString(kStunKeyword) ||\n" + payload_add,
        )

    path.write_text(text, encoding="utf-8")
    print("Targeting.cpp patched")


def patch_spells_cpp() -> None:
    path = SRC / "Spells.cpp"
    text = path.read_text(encoding="utf-8")
    includes = "\n".join(f'#include "{ns}.h"' for ns, *_ in MODULES)
    if '#include "Horology.h"' not in text:
        text = text.replace('#include "Saw.h"', '#include "Saw.h"\n' + includes)

    # Dispatch block before Field
    lines = []
    for ns, kw, _ck, _a, kind in MODULES:
        if kind == "payload":
            # Payload modules still Fire when primary; Hang is separate.
            pass
        lines.append(
            f"\t\t\t\t}} else if (Targeting::Is{kw}Spell(primary)) {{\n"
            f"\t\t\t\t\tprimaryOK = {ns}::Fire(player, primary, branch.projectiles, &payloads);\n"
        )
    block = "\n".join(lines)
    needle = "\t\t\t\t}} else if (Targeting::IsFieldSpell(primary)) {{"
    # Fix - use actual braces
    needle = "\t\t\t\t} else if (Targeting::IsFieldSpell(primary)) {"
    insert = block.replace("}}", "}").replace("{{", "{")
    # Rebuild cleanly
    parts = []
    for ns, kw, _ck, _a, _kind in MODULES:
        parts.append(
            f"\t\t\t\t}} else if (Targeting::Is{kw}Spell(primary)) {{\n"
            f"\t\t\t\t\tprimaryOK = {ns}::Fire(player, primary, branch.projectiles, &payloads);"
        )
    insert = "\n".join(parts).replace("}}", "}").replace("{{", "{")
    # The f-string already has correct braces if we write carefully
    insert_lines = []
    for ns, kw, *_rest in MODULES:
        insert_lines.append(
            f"\t\t\t\t}} else if (Targeting::Is{kw}Spell(primary)) {{"
        )
        insert_lines.append(
            f"\t\t\t\t\tprimaryOK = {ns}::Fire(player, primary, branch.projectiles, &payloads);"
        )
    # Use real braces
    insert_lines = []
    for ns, kw, *_rest in MODULES:
        insert_lines.append(
            "\t\t\t\t} else if (Targeting::Is%sSpell(primary)) {" % kw
        )
        insert_lines.append(
            "\t\t\t\t\tprimaryOK = %s::Fire(player, primary, branch.projectiles, &payloads);" % ns
        )
    insert = "\n".join(insert_lines) + "\n"
    if "IsHorologySpell(primary)" not in text:
        text = text.replace(needle, insert + needle)

    # Dual-cast Hang for payload modules — search for Hang patterns
    # Add Update consume if needed later

    path.write_text(text, encoding="utf-8")
    print("Spells.cpp patched")


def patch_plugin() -> None:
    path = SRC / "Plugin.cpp"
    text = path.read_text(encoding="utf-8")
    includes = "\n".join(f'#include "{ns}.h"' for ns, *_ in MODULES)
    if '#include "Horology.h"' not in text:
        text = text.replace('#include "Saw.h"', '#include "Saw.h"\n' + includes)

    updates = "\n".join(f"\t\t\t\t{ns}::Update(seconds);" for ns, *_ in MODULES)
    if "Horology::Update" not in text:
        text = text.replace(
            "\t\t\t\tSaw::Update(seconds);",
            "\t\t\t\tSaw::Update(seconds);\n" + updates,
        )

    clears = "\n".join(f"\t\t{ns}::Clear();" for ns, *_ in MODULES)
    if "Horology::Clear" not in text:
        text = text.replace(
            "\t\tSaw::Clear();",
            "\t\tSaw::Clear();\n" + clears,
        )

    # BindMesh fan-out
    binds = "\n".join(f"\t\t\t{ns}::BindMesh(a_ref);" for ns, *_ in MODULES)
    # VmBridge has NativeBindElectricOrbMesh - patch there instead
    path.write_text(text, encoding="utf-8")
    print("Plugin.cpp patched")

    vm = SRC / "VmBridge.cpp"
    vt = vm.read_text(encoding="utf-8")
    if "Horology::BindMesh" not in vt:
        vt = vt.replace(
            "ElectricOrb::BindMesh(a_ref);",
            "ElectricOrb::BindMesh(a_ref);\n"
            + "\n".join(f"\t\t\t{ns}::BindMesh(a_ref);" for ns, *_ in MODULES),
        )
        # includes
        inc = "\n".join(f'#include "{ns}.h"' for ns, *_ in MODULES)
        if '#include "Horology.h"' not in vt:
            vt = vt.replace('#include "ElectricOrb.h"', '#include "ElectricOrb.h"\n' + inc)
        vm.write_text(vt, encoding="utf-8")
        print("VmBridge.cpp BindMesh patched")


def patch_config() -> None:
    h = SRC / "Config.h"
    c = SRC / "Config.cpp"
    ht = h.read_text(encoding="utf-8")
    ct = c.read_text(encoding="utf-8")

    getters = []
    members = []
    loads = []
    for ns, kw, _ck, _a, kind in MODULES:
        flying = "true" if kind == "flying" else "false"
        payload = "true" if kind == "payload" else "false"
        getters.append(
            f"\t\t[[nodiscard]] bool          {ns}Enabled() const noexcept {{ return _{ns[0].lower() + ns[1:]}Enabled; }}\n"
            f"\t\t[[nodiscard]] std::size_t   {ns}MaxLive() const noexcept {{ return _{ns[0].lower() + ns[1:]}MaxLive; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Duration() const noexcept {{ return _{ns[0].lower() + ns[1:]}Duration; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Radius() const noexcept {{ return _{ns[0].lower() + ns[1:]}Radius; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Damage() const noexcept {{ return _{ns[0].lower() + ns[1:]}Damage; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Speed() const noexcept {{ return _{ns[0].lower() + ns[1:]}Speed; }}\n"
            f"\t\t[[nodiscard]] float         {ns}LaunchHeight() const noexcept {{ return _{ns[0].lower() + ns[1:]}LaunchHeight; }}\n"
            f"\t\t[[nodiscard]] float         {ns}PlaceRange() const noexcept {{ return _{ns[0].lower() + ns[1:]}PlaceRange; }}\n"
            f"\t\t[[nodiscard]] float         {ns}ArmTime() const noexcept {{ return _{ns[0].lower() + ns[1:]}ArmTime; }}\n"
            f"\t\t[[nodiscard]] float         {ns}TickInterval() const noexcept {{ return _{ns[0].lower() + ns[1:]}TickInterval; }}\n"
            f"\t\t[[nodiscard]] bool          {ns}Flying() const noexcept {{ return _{ns[0].lower() + ns[1:]}Flying; }}\n"
            f"\t\t[[nodiscard]] bool          {ns}PayloadOnly() const noexcept {{ return _{ns[0].lower() + ns[1:]}PayloadOnly; }}\n"
        )
        # Use consistent private name: _horologyEnabled from Horology -> lower first only is wrong for SteamCone
        # Better: lowercase all: horology from Horology
        key = ns[0].lower() + ns[1:]  # SteamCone -> steamCone — ugly
        # Use full lower of ns for member: horology, steamcone
        key = ns.lower()
        getters = []  # rebuild with key
        break

    getters = []
    members = []
    loads = []
    for ns, kw, _ck, _a, kind in MODULES:
        key = ns.lower()
        flying = "true" if kind == "flying" else "false"
        payload = "true" if kind == "payload" else "false"
        speed = "28.0f" if kind == "flying" else "0.0f"
        getters.append(
            f"\t\t[[nodiscard]] bool          {ns}Enabled() const noexcept {{ return _{key}Enabled; }}\n"
            f"\t\t[[nodiscard]] std::size_t   {ns}MaxLive() const noexcept {{ return _{key}MaxLive; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Duration() const noexcept {{ return _{key}Duration; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Radius() const noexcept {{ return _{key}Radius; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Damage() const noexcept {{ return _{key}Damage; }}\n"
            f"\t\t[[nodiscard]] float         {ns}Speed() const noexcept {{ return _{key}Speed; }}\n"
            f"\t\t[[nodiscard]] float         {ns}LaunchHeight() const noexcept {{ return _{key}LaunchHeight; }}\n"
            f"\t\t[[nodiscard]] float         {ns}PlaceRange() const noexcept {{ return _{key}PlaceRange; }}\n"
            f"\t\t[[nodiscard]] float         {ns}ArmTime() const noexcept {{ return _{key}ArmTime; }}\n"
            f"\t\t[[nodiscard]] float         {ns}TickInterval() const noexcept {{ return _{key}TickInterval; }}\n"
            f"\t\t[[nodiscard]] bool          {ns}Flying() const noexcept {{ return _{key}Flying; }}\n"
            f"\t\t[[nodiscard]] bool          {ns}PayloadOnly() const noexcept {{ return _{key}PayloadOnly; }}\n"
        )
        members.append(
            f"\t\tbool          _{key}Enabled{{ true }};\n"
            f"\t\tstd::size_t   _{key}MaxLive{{ 6 }};\n"
            f"\t\tfloat         _{key}Duration{{ 6.0f }};\n"
            f"\t\tfloat         _{key}Radius{{ 2.4f }};\n"
            f"\t\tfloat         _{key}Damage{{ 18.0f }};\n"
            f"\t\tfloat         _{key}Speed{{ {speed} }};\n"
            f"\t\tfloat         _{key}LaunchHeight{{ 1.0f }};\n"
            f"\t\tfloat         _{key}PlaceRange{{ 8.0f }};\n"
            f"\t\tfloat         _{key}ArmTime{{ 0.35f }};\n"
            f"\t\tfloat         _{key}TickInterval{{ 0.45f }};\n"
            f"\t\tbool          _{key}Flying{{ {flying} }};\n"
            f"\t\tbool          _{key}PayloadOnly{{ {payload} }};\n"
        )
        loads.append(
            f'\t\t_{key}Enabled = ini.GetBool("{ns}", "bEnabled", _{key}Enabled);\n'
            f'\t\t_{key}MaxLive = static_cast<std::size_t>(ini.GetUInt("{ns}", "uMaxLive", static_cast<std::uint64_t>(_{key}MaxLive)));\n'
            f'\t\t_{key}Duration = ini.GetFloat("{ns}", "fDuration", _{key}Duration);\n'
            f'\t\t_{key}Radius = ini.GetFloat("{ns}", "fRadius", _{key}Radius);\n'
            f'\t\t_{key}Damage = ini.GetFloat("{ns}", "fDamage", _{key}Damage);\n'
            f'\t\t_{key}Speed = ini.GetFloat("{ns}", "fSpeed", _{key}Speed);\n'
            f'\t\t_{key}LaunchHeight = ini.GetFloat("{ns}", "fLaunchHeight", _{key}LaunchHeight);\n'
            f'\t\t_{key}PlaceRange = ini.GetFloat("{ns}", "fPlaceRange", _{key}PlaceRange);\n'
            f'\t\t_{key}ArmTime = ini.GetFloat("{ns}", "fArmTime", _{key}ArmTime);\n'
            f'\t\t_{key}TickInterval = ini.GetFloat("{ns}", "fTickInterval", _{key}TickInterval);\n'
            f'\t\t_{key}Flying = ini.GetBool("{ns}", "bFlying", _{key}Flying);\n'
            f'\t\t_{key}PayloadOnly = ini.GetBool("{ns}", "bPayloadOnly", _{key}PayloadOnly);\n'
        )

    gblock = "\n".join(getters)
    mblock = "\n".join(members)
    lblock = "\n".join(loads)

    if "HorologyEnabled" not in ht:
        ht = ht.replace(
            "\t\t[[nodiscard]] bool          NeedleShowerEnabled() const noexcept { return _needleShowerEnabled; }",
            gblock
            + "\n\t\t[[nodiscard]] bool          NeedleShowerEnabled() const noexcept { return _needleShowerEnabled; }",
        )
        # members near _needleShowerEnabled
        ht = ht.replace(
            "\t\tbool          _needleShowerEnabled{ true };",
            mblock + "\n\t\tbool          _needleShowerEnabled{ true };",
        )
        h.write_text(ht, encoding="utf-8")
        print("Config.h patched")

    if 'GetBool("Horology"' not in ct and "Horology" not in ct[ct.find("_needleShowerEnabled") : ct.find("_needleShowerEnabled") + 500]:
        # Insert loads before NeedleShower block
        ct = ct.replace(
            '\t\t_needleShowerEnabled = ini.GetBool("NeedleShower", "bEnabled", _needleShowerEnabled);',
            lblock
            + '\n\t\t_needleShowerEnabled = ini.GetBool("NeedleShower", "bEnabled", _needleShowerEnabled);',
        )
        c.write_text(ct, encoding="utf-8")
        print("Config.cpp patched")


def patch_ini() -> None:
    text = INI.read_text(encoding="utf-8")
    if "[Horology]" in text:
        print("INI already has Horology")
        return
    blocks = ["\n; --- Opt theme modules ---\n"]
    for ns, kw, _ck, _a, kind in MODULES:
        flying = 1 if kind == "flying" else 0
        payload = 1 if kind == "payload" else 0
        speed = 28.0 if kind == "flying" else 0.0
        blocks.append(
            f"; Arc_Behavior_{kw}\n"
            f"[{ns}]\n"
            f"bEnabled=1\n"
            f"uMaxLive=6\n"
            f"fDuration=6.0\n"
            f"fRadius=2.4\n"
            f"fDamage=18.0\n"
            f"fSpeed={speed}\n"
            f"fLaunchHeight=1.0\n"
            f"fPlaceRange=8.0\n"
            f"fArmTime=0.35\n"
            f"fTickInterval=0.45\n"
            f"bFlying={flying}\n"
            f"bPayloadOnly={payload}\n\n"
        )
    text = text.rstrip() + "\n" + "".join(blocks)
    INI.write_text(text, encoding="utf-8")
    # deploy copy
    deploy = ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "ArcaneConduit.ini"
    if deploy.parent.is_dir():
        deploy.write_text(text, encoding="utf-8")
    print("INI patched")


def patch_build() -> None:
    text = BUILD.read_text(encoding="utf-8")
    hazds = [
        ("Arc_Hazd_OptFurnaceBreath", "fx_furnacebreath.nif", "Furnace Breath"),
        ("Arc_Hazd_OptRatchet", "fx_ratchet.nif", "Ratchet Bind"),
        ("Arc_Hazd_OptGlyphLatch", "fx_glyphlatch.nif", "Glyph Latch"),
        ("Arc_Hazd_OptWatchbeam", "fx_watchbeam.nif", "Watchbeam"),
        ("Arc_Hazd_OptBreachMark", "fx_breachmark.nif", "Breach Mark"),
        ("Arc_Hazd_OptCoverFan", "fx_coverfan.nif", "Cover Fan"),
        ("Arc_Hazd_OptSuppressLane", "fx_suppresslane.nif", "Suppress Lane"),
        ("Arc_Hazd_OptUmbraPool", "fx_umbrapool.nif", "Umbra Pool"),
        ("Arc_Hazd_OptStarNail", "proj_starnail.nif", "Star Nail"),
        ("Arc_Hazd_OptEclipseShutter", "fx_eclipseshutter.nif", "Eclipse Shutter"),
        ("Arc_Hazd_OptHardlightFence", "fx_hardlightfence.nif", "Hardlight Fence"),
        ("Arc_Hazd_OptMirrorShard", "proj_mirrorshard.nif", "Mirror Shard"),
        ("Arc_Hazd_OptIonShear", "fx_ionshear.nif", "Ion Shear"),
        ("Arc_Hazd_OptCograil", "proj_cograil.nif", "Cograil"),
        ("Arc_Hazd_OptMainspring", "fx_mainspring.nif", "Mainspring Trap"),
        ("Arc_Hazd_OptPilotSeal", "fx_pilotseal.nif", "Pilot Seal"),
        ("Arc_Hazd_OptSigilNest", "fx_sigilnest.nif", "Sigil Nest"),
        ("Arc_Hazd_OptOathwire", "fx_oathwire.nif", "Oathwire"),
        ("Arc_Hazd_OptKillbox", "fx_killbox.nif", "Killbox"),
        ("Arc_Hazd_OptLumenSpike", "proj_lumenspike.nif", "Lumen Spike"),
        ("Arc_Hazd_OptShadowHinge", "fx_shadowhinge.nif", "Shadow Hinge"),
        ("Arc_Hazd_OptPrismWard", "fx_prismward.nif", "Prism Ward"),
        ("Arc_Hazd_OptBeaconStake", "fx_beaconstake.nif", "Beacon Stake"),
        ("Arc_Hazd_OptPressureLid", "fx_pressurelid.nif", "Pressure Lid"),
        ("Arc_Hazd_OptCryoTooth", "proj_cryotooth.nif", "Cryo Tooth"),
        ("Arc_Hazd_OptGravTether", "fx_gravtether.nif", "Grav Tether"),
        ("Arc_Hazd_OptStaticLattice", "fx_staticlattice.nif", "Static Lattice"),
    ]
    if "Arc_Hazd_OptCograil" in text:
        print("build.py already has Opt HAZDs")
        return
    mesh_lines = []
    factory_lines = []
    for edid, nif, name in hazds:
        mesh_lines.append(f'    "{edid}": "{nif}",')
        tpl = "T_HAZD_FLAME" if nif.startswith("proj_") else "T_HAZD_WARP"
        if "Umbra" in edid or "Void" in edid:
            tpl = "T_HAZD_WELL" if "T_HAZD_WELL" in text else "T_HAZD_WARP"
        factory_lines.append(f'        ("{edid}", {tpl}, "{name}"),')
    # Insert mesh map before ElectricOrb line
    mesh_block = "\n".join(mesh_lines) + "\n"
    text = text.replace(
        '    "Arc_Hazd_ElectricOrb": "proj_electricorb.nif",',
        mesh_block + '    "Arc_Hazd_ElectricOrb": "proj_electricorb.nif",',
    )
    text = text.replace(
        '        ("Arc_Hazd_ElectricOrb", T_HAZD_MOTES, "Electric Orb"),',
        "\n".join(factory_lines)
        + '\n        ("Arc_Hazd_ElectricOrb", T_HAZD_MOTES, "Electric Orb"),',
    )
    BUILD.write_text(text, encoding="utf-8")
    print("build.py HAZD patched")


def main() -> int:
    write_modules()
    patch_targeting_h()
    patch_targeting_cpp()
    patch_spells_cpp()
    patch_plugin()
    patch_config()
    patch_ini()
    patch_build()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
