"""Regenerate weave Mk1–5 (clean + corrupted) and lattice_mk3–5 spines."""
from __future__ import annotations

import json
from pathlib import Path

PARTS = Path(__file__).resolve().parent / "conduit_parts.json"

# Shallower bays a Mk-N plate rejects (must seat on lattice_mkN or deeper / twin etc.).
SHALLOW = {
	1: [],
	2: ["weave_bay"],
	3: ["weave_bay", "lattice_mk2"],
	4: ["weave_bay", "lattice_mk2", "lattice_mk3"],
	5: ["weave_bay", "lattice_mk2", "lattice_mk3", "lattice_mk4"],
}

CORRUPTION_BASE = {
	"fractured": {
		"title": "Fractured",
		"mutates": "+magnitude; micro-split bolts; liquids fragment; brittle summons",
		"cost": "Instability on split; glass-cannon summons",
		"instability": 0.35,
		"heat": 0.5,
		"extra_forbids": [],
	},
	"parasitic": {
		"title": "Parasitic",
		"mutates": "Steals magnitude from neighbors; leech bolts; siphon summons",
		"cost": "Neighbors weaken; essence trickle while seated",
		"instability": 0.15,
		"heat": 0.25,
		"extra_forbids": [],
	},
	"chaotic": {
		"title": "Chaotic",
		"mutates": "School flicker; size/speed variance; morphing summons",
		"cost": "Hard to tune; Silence rods fight the flicker",
		"instability": 0.3,
		"heat": 0.5,
		"extra_forbids": ["rigid_keel"],
	},
	"inverted": {
		"title": "Inverted",
		"mutates": "Polarity flip: growth↔shrink, seek↔repel, fork↔merge, phase-in↔out",
		"cost": "Expected combos invert; Filter cannot clean a reversed feed",
		"instability": 0.2,
		"heat": 0.25,
		"extra_forbids": [],
	},
	"overclocked": {
		"title": "Overclocked",
		"mutates": "Faster cadence; +magnitude; overcharge bolts; fast-decay summons",
		"cost": "Steep instability; bolts cook early",
		"instability": 0.5,
		"heat": 1.0,
		"extra_forbids": [],
	},
	"void_touched": {
		"title": "Void-Touched",
		"mutates": "Void tint; space warp; blink summons; instability→void pulses",
		"cost": "Phase stutter; liquid teleport scatter",
		"instability": 0.35,
		"heat": 0.5,
		"extra_forbids": [],
	},
	"rift_scarred": {
		"title": "Rift-Scarred",
		"mutates": "Rift trails; rift shards; storm micro-tears; rift-bleed summons",
		"cost": "Random teleport risk on bolt or caster",
		"instability": 0.4,
		"heat": 0.75,
		"extra_forbids": [],
	},
	"metallic": {
		"title": "Metallic",
		"mutates": "Magnetic affinity; chain-link; armored summons; metal pull",
		"cost": "Heavier spin-up; non-metal MaterialIDs sluggish",
		"instability": 0.15,
		"heat": 0.5,
		"extra_forbids": [],
	},
	"frostbite": {
		"title": "Frostbite",
		"mutates": "Frost tint; freeze-shatter; crystallize liquids; freeze-aura summons",
		"cost": "Frost-burst wrap risk; slower RPM",
		"instability": 0.25,
		"heat": 0.25,
		"extra_forbids": [],
	},
	"plasma_warped": {
		"title": "Plasma-Warped",
		"mutates": "Plasma tint; threads; ionize liquids; arc-burst instability",
		"cost": "Bright muzzle tell; sear while hot",
		"instability": 0.3,
		"heat": 1.0,
		"extra_forbids": [],
	},
}

CLEAN = {
	1: (
		"Mk I Weave Plate",
		"Seats the compile layout (few occupied nodes)",
		"Mk I bay only — denser plates need deeper lattice",
	),
	2: (
		"Mk II Weave Plate",
		"Denser compile layout — more occupied nodes",
		"Needs Mk II Lattice Bay or deeper",
	),
	3: (
		"Mk III Weave Plate",
		"Dense compile — many occupied nodes, tighter cross-talk",
		"Needs Mk III Lattice Bay or deeper",
	),
	4: (
		"Mk IV Weave Plate",
		"Very dense compile — near-full grid occupancy",
		"Needs Mk IV Lattice Bay or deeper; heavy spin-up",
	),
	5: (
		"Mk V Weave Plate",
		"Maximum density compile — full lattice saturation",
		"Needs Mk V Lattice Bay; heaviest spin-up / heat if dumping",
	),
}


def tier_scale(mk: int) -> float:
	return 1.0 + 0.2 * (mk - 1)


def forbids_for(mk: int, extra: list[str]) -> list[str]:
	out = list(SHALLOW[mk])
	for e in extra:
		if e not in out:
			out.append(e)
	return out


def build_weave() -> list[dict]:
	weave: list[dict] = []
	for mk, (name, mutates, cost) in CLEAN.items():
		entry = {
			"id": f"mk{mk}_plate",
			"name": name,
			"tier": f"mk{mk}",
			"mutates": mutates,
			"cost": cost,
			"forbids": list(SHALLOW[mk]),
		}
		if mk == 1:
			entry["default_obts"] = True
		weave.append(entry)

	# Utility plates stay Mk I density (not corruption-tiered).
	weave.extend(
		[
			{
				"id": "filter_plate",
				"name": "Filter Plate",
				"tier": "mk1",
				"mutates": "Strips school-mismatch heat from the mag path before it hits the rods",
				"cost": "Magnitude tax on every shot (cleaner heat, weaker weave)",
				"forbids": [],
			},
			{
				"id": "echo_plate",
				"name": "Echo Plate",
				"tier": "mk1",
				"mutates": "Caches the last compile for a fast re-fire of the same layout",
				"cost": "+heat per mag shot; Instability rods corrupt the cache",
				"forbids": ["instability"],
			},
			{
				"id": "lattice_shunt",
				"name": "Lattice Shunt Plate",
				"tier": "mk1",
				"mutates": "Routes spare grid nodes into the Open Socket mutation collar",
				"cost": "Useless without Open Socket; with it, heat multiplier still applies",
				"forbids": [],
			},
		]
	)

	for cid, base in CORRUPTION_BASE.items():
		for mk in range(1, 6):
			s = tier_scale(mk)
			dense = "Whole-spell" if mk == 1 else f"Mk {['I','II','III','IV','V'][mk-1]} denser warp"
			weave.append(
				{
					"id": f"{cid}_mk{mk}",
					"name": f"{base['title']} Plate (Mk {['I','II','III','IV','V'][mk-1]})",
					"tier": f"mk{mk}",
					"corruption": cid,
					"mutates": f"{dense}: {base['mutates']}",
					"cost": (
						base["cost"]
						if mk == 1
						else f"Needs Mk {['I','II','III','IV','V'][mk-1]} Lattice Bay or deeper; "
						f"{base['cost']} (scaled)"
					),
					"forbids": forbids_for(mk, base["extra_forbids"]),
					"instability_add": round(base["instability"] * s, 3),
					"heat_add": round(base["heat"] * s, 3),
				}
			)
	return weave


def patch_spines(spines: list[dict]) -> list[dict]:
	# Keep existing non-lattice spines; replace/extend lattice_mk2+ ladder.
	keep = [s for s in spines if not str(s.get("id", "")).startswith("lattice_mk")]
	lattice = [
		{
			"id": "lattice_mk2",
			"name": "Mk II Lattice Bay",
			"visual": "Deeper hex bay, denser rail",
			"mutates": "Accepts Mk II weave plates / denser occupied nodes",
			"cost": "Heavier spin-up; +heat per mag shot",
			"forbids": [],
			"bay_tier": 2,
		},
		{
			"id": "lattice_mk3",
			"name": "Mk III Lattice Bay",
			"visual": "Deep hex bay, triple rail",
			"mutates": "Accepts Mk III weave plates",
			"cost": "Heavier spin-up; +heat; rejects shallow Mk I/II-only chassis tricks",
			"forbids": [],
			"bay_tier": 3,
		},
		{
			"id": "lattice_mk4",
			"name": "Mk IV Lattice Bay",
			"visual": "Very deep hex bay, quad rail",
			"mutates": "Accepts Mk IV weave plates",
			"cost": "Long spin-up; +heat; dense corruptions cook hard",
			"forbids": [],
			"bay_tier": 4,
		},
		{
			"id": "lattice_mk5",
			"name": "Mk V Lattice Bay",
			"visual": "Maximum-depth hex bay, saturated rail",
			"mutates": "Accepts Mk V weave plates — full lattice saturation",
			"cost": "Longest spin-up; highest bay heat tax",
			"forbids": [],
			"bay_tier": 5,
		},
	]
	# Insert lattices after weave_bay if present.
	out: list[dict] = []
	inserted = False
	for s in keep:
		out.append(s)
		if s.get("id") == "weave_bay":
			s.setdefault("bay_tier", 1)
			out.extend(lattice)
			inserted = True
	if not inserted:
		out = keep + lattice
	return out


def main() -> None:
	data = json.loads(PARTS.read_text(encoding="utf-8"))
	data["meta"]["corruption"] = (
		"Corrupted weave plates seat a CorruptionID into the compile. "
		"Every corruption has Mk I–V plates. Mk N needs Lattice Mk N bay or deeper "
		"(Weave Bay = Mk I). Tempting upside, always paired with instability / heat. "
		"Optional chaos — never mandatory. Mutates MaterialID response and spell-mod "
		"behavior; does not replace the grid's spell identity."
	)
	data["weave"] = build_weave()
	data["spine"] = patch_spines(list(data.get("spine") or []))
	PARTS.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
	corr = [w for w in data["weave"] if w.get("corruption")]
	print(f"weave={len(data['weave'])} corrupted={len(corr)} spines={len(data['spine'])}")
	print("spine ids:", [s["id"] for s in data["spine"]])


if __name__ == "__main__":
	main()
