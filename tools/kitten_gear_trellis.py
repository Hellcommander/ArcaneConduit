"""Robo-kitten dock gear: SD 3.5 concepts -> TRELLIS meshes, local models only (shared GPU lease).

Replaces the bevelled-box placeholders that _robo_kitten_gear.py drew for RKG_00..97 with real meshes.
Each FAMILY is one concept and one TRELLIS mesh; the Blender gear script fits that mesh to every part
listed for it (see tools/blender/_robo_kitten_gear.py and _robo_kitten_gear_trellis.py).

Design rules (user, 2026-12-12):
- Nothing may sit under or in front of the claws or under the paw pads: the kitten grips and hits with them.
  Paw gear is a cuff on the lower leg (pastern) above the toes; claw upgrades ride on top of the claw
  and share its tip.
- Pieces look purpose-built for a small mechanical cat (white ceramic plates, graphite, coral trim,
  teal lights), not boxes bolted on.

    python kitten_gear_trellis.py concepts [--seeds 2] [--only collar,talon]
    python kitten_gear_trellis.py meshes [--only ...] [--resolution 1024]   # uses PICKS (family -> seed)

Writes ArcaneConduit/art/kitten_gear_concepts/<family>_s<seed>.png, prompts.json and
<family>.glb (TRELLIS output of the picked concept).
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
OUT = ROOT / "ArcaneConduit" / "art" / "kitten_gear_concepts"

# Batch 1 (seeds 7101-7102) used STYLE1; naming the cat made SD draw the cat, so batch 2 leaves it out.
STYLE1 = ("sci-fi hard surface game asset for a small robot cat companion, white ceramic armor plates, "
          "dark graphite metal, coral orange trim, small teal status lights, smooth sculpted bevelled forms, "
          "single isolated object, centered, whole object in frame, plain white background, soft even studio "
          "lighting, product render")
STYLE = ("sci-fi hard surface game asset, white ceramic armor plates, "
         "dark graphite metal, coral orange trim, small teal status lights, smooth sculpted bevelled forms, "
         "single isolated object, centered, whole object in frame, plain white background, soft even studio "
         "lighting, product render")
NEGATIVE = ("cat, kitten, animal, fur, paws, person, hand, face, text, watermark, logo, signature, frame, "
            "multiple objects, cropped, cut off, blurry, low detail, cartoon, drawing, sketch, shadow on floor, "
            "background scenery, ears, cat ears, helmet, head, character, robot, mascot")

# family: (prompt subject, parts it serves, placement kind)
# kinds: ring (wraps a limb/neck/tail around its bone), shell (conforms over a body region),
#        mount (rigid device at a point), talon (one per claw, shares the claw tip), tip (tail tip sleeve)
FAMILY = {
    "talon":        ("one single curved hook-shaped claw blade lying on a table, a crescent shaped steel talon "
                     "tapering to a sharp point with a hollow socket at its wide end, serrated inner edge, a thin "
                     "glowing teal line along its outer curve, side view, only one blade", (0, 1, 2, 18, 19, 20, 35, 36, 37, 38, 39, 40, 48, 49), "talon"),
    "knuckle":      ("a small articulated knuckle armor plate for a robot cat toe, curved segmented ceramic and "
                     "graphite plate, low profile, three-quarter view", (41, 42, 43, 44, 45, 46, 47, 50, 90, 91, 92, 93), "knuckle"),
    "paw_bracer":   ("an empty standalone armored bracelet cuff lying on a table, a short wide hollow ring band "
                     "of overlapping curved white ceramic plates with coral orange trim and one small teal light, "
                     "nothing inside the ring, three-quarter view from above", (9, 86, 97), "ring"),
    "paw_servo":    ("a compact servo actuator ankle cuff for a robot cat leg, ring shaped with a hollow center, "
                     "two small hydraulic pistons and coil springs on the sides, graphite and chrome, "
                     "three-quarter view", (10, 21, 22, 23, 51, 52, 96), "ring"),
    "paw_soft":     ("a soft padded fabric ankle band for a small pet, ring shaped with a hollow center, quilted "
                     "navy blue fabric with coral orange piping and a small metal tag, three-quarter view",
                     (11, 72), "ring"),
    "collar":       ("a segmented sci-fi pet collar, closed ring of curved white ceramic plates on a graphite "
                     "band, coral orange front clasp with a small teal light, three-quarter view",
                     (3,), "ring"),
    "dress_collar": ("an empty standalone pet collar lying on a table, a closed ring strap of navy blue leather "
                     "with gold studs and a small round brass name tag hanging at the front, nothing inside the "
                     "ring, three-quarter view from above", (70,), "ring"),
    "scarf":        ("an empty knitted scarf loop lying on a table, a short closed cowl ring of chunky coral "
                     "orange and cream striped knit with a knot and two short tails, nothing inside, "
                     "three-quarter view from above", (71,), "ring"),
    "barding":      ("a curved armored back shell for a small four-legged robot, saddle-shaped draped barding of "
                     "overlapping white ceramic plates with coral orange edge trim, concave underside, "
                     "three-quarter view from above", (6, 7, 8, 15, 16, 17, 64, 65, 66, 67, 68, 75, 76, 77, 78, 79,
                                                       80, 81), "shell"),
    "jacket":       ("an empty small padded vest on its own lying flat, quilted navy blue fabric with coral orange "
                     "piping, three-quarter view from above", (69,), "shell"),
    "belly":        ("a curved segmented belly armor plate for a small robot quadruped, long gently curved "
                     "graphite plates with white ceramic edges, underside armor, three-quarter view", (85, 83),
                     "shell"),
    "backpack":     ("a compact empty sci-fi backpack module on its own, rounded white ceramic shell with two small "
                     "side pouches, graphite straps and coral orange latches, three-quarter view",
                     (12, 74), "mount"),
    "panniers":     ("a pair of small empty cargo saddlebags joined by a curved bridge strap, on their own, rounded "
                     "white ceramic boxes with graphite lids and coral orange clips, three-quarter view",
                     (13,), "mount"),
    "utility_pod":  ("a small rounded utility gadget pod on its own, smooth white ceramic capsule with a graphite lens "
                     "ring, side vents and a small teal light, three-quarter view",
                     (4, 5, 14, 27, 28, 29, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 88, 89), "mount"),
    "shoulder_pod": ("a tiny shoulder mounted sci-fi turret pod on a curved base plate, rounded white ceramic "
                     "housing with a short graphite barrel and teal sensor, three-quarter view", (94, 95), "mount"),
    "visor":        ("a curved wraparound sensor visor goggles band on its own, translucent teal lens in a thin white "
                     "ceramic frame, no helmet, front three-quarter view", (82, 24, 25, 26), "mount"),
    "ear_guard":    ("one single pointed triangular armor cap on its own, hollow cone shaped shell of white ceramic "
                     "plates with coral orange trim and a small antenna, three-quarter view", (73, 84), "shell"),
    "tail_blade":   ("a sci-fi tail tip blade attachment, short cylindrical socket sleeve ending in a curved "
                     "double edged dagger blade, graphite and polished steel with coral orange trim, side view",
                     (30,), "tip"),
    "tail_laser":   ("a short cylindrical laser emitter barrel on its own, cooling fins and a teal crystal lens at the "
                     "front end, white ceramic and graphite, side view", (31,), "tip"),
    "tail_flamer":  ("a short cylindrical flamethrower nozzle on its own, a fuel ring around the body and one flared "
                     "blackened nozzle at the front end, graphite with coral orange heat bands, side view", (32,), "tip"),
    "tail_siphon":  ("a short cylindrical energy siphon probe on its own, glowing teal coils around the body ending in "
                     "one thin needle tip, white ceramic and graphite, side view", (33,), "tip"),
    "tail_cuff":    ("a segmented armored ring cuff for a robot tail, short hollow cylinder of interlocking white "
                     "ceramic bands with coral orange trim, three-quarter view", (34, 63), "ring"),
}
# Wearable rings and sleeves: SD likes to draw the limb inside them, and TRELLIS would mesh it.
_NO_LIMB = (", leg, foot, shoe, boot, ankle, wrist, arm, neck, head, toy, figure, mannequin, stand, pedestal, "
            "base, display stand, multiple blades")
EXTRA_NEGATIVE = {f: _NO_LIMB for f, (_, _, kind) in FAMILY.items() if kind in ("ring", "tip", "talon")}
# Retired slots keep their RKG number (the dock, RoboKitten.cpp and Appearance.ini count 98 shapes) but get no art.
# 87 Rider saddle: dropped (user, 2026-12-12: "you can't mount a tiny kitten").
RETIRED = (87,)
# Picked concept seed per family (reviewed on a contact sheet). Missing -> first seed.
PICKS: dict[str, int] = {"collar": 7101, "paw_servo": 7101, "paw_soft": 7102, "knuckle": 7101,
                         "barding": 7101, "belly": 7101, "shoulder_pod": 7102, "tail_blade": 7102,
                         "tail_cuff": 7102, "paw_bracer": 7201, "talon": 7202,
                         "backpack": 7201, "dress_collar": 7201, "ear_guard": 7201, "jacket": 7201,
                         "panniers": 7202, "scarf": 7202, "tail_laser": 7202, "utility_pod": 7202,
                         "visor": 7201, "tail_flamer": 7302, "tail_siphon": 7302}
FIRST_SEED = 7101


def concept(family: str) -> str:
    return f"{FAMILY[family][0]}, {STYLE}"


def check() -> None:
    served = [i for _, parts, _ in FAMILY.values() for i in parts] + list(RETIRED)
    assert sorted(served) == list(range(98)), sorted(set(range(98)) - set(served))
    assert len(served) == len(set(served)), "part served twice"


def concepts(only: list[str], seeds: int, first: int = FIRST_SEED) -> None:
    sys.path[:0] = [str(ROOT), str(ROOT / "SFMAG" / "tools")]
    import aamt_bridge
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "prompts.json").write_text(json.dumps(
        {"style": STYLE, "negative": NEGATIVE, "families": {f: concept(f) for f in FAMILY}}, indent=2), encoding="utf-8")
    started = aamt_bridge.ensure("image")
    if not started.get("ok"):
        raise SystemExit(f"SD server not available: {started}")
    try:
        for fam in only:
            for seed in range(first, first + seeds):
                out = OUT / f"{fam}_s{seed}.png"
                if out.is_file():
                    continue
                negative = NEGATIVE + EXTRA_NEGATIVE.get(fam, "")
                aamt_bridge.make_image(concept(fam), out, negative_prompt=negative, width=1024, height=1024,
                                       steps=32, guidance_scale=6.5, seed=seed)
                out.with_suffix(".json").write_text(json.dumps(
                    {"prompt": concept(fam), "negative": negative, "seed": seed, "steps": 32, "guidance": 6.5,
                     "model": "SD 3.5 (local, toolkit sd35_server)"}, indent=1), encoding="utf-8")
                print(f"wrote {out.name}", flush=True)
    finally:
        aamt_bridge.stop_image()


def meshes(only: list[str], resolution: int) -> None:
    sys.path[:0] = [str(ROOT), str(ROOT / "SFMAG" / "tools")]
    import os
    import aamt_bridge
    os.environ["AAMT_TRELLIS_KEEP_SERVER"] = "1"   # one TRELLIS load for the whole run; stopped below
    # make_mesh stops the SD server before it queues for the card; queue first, so that never cuts off
    # another agent's SD request in flight.
    aamt_bridge._ensure_path()
    from gpu_hub import hold_gpu_job
    hold_gpu_job("kitten_gear_trellis.py: TRELLIS gear meshes")
    try:
        _meshes(aamt_bridge, only, resolution)
    finally:
        aamt_bridge.stop_mesh()


def _meshes(aamt_bridge, only: list[str], resolution: int) -> None:
    for fam in only:
        seed = PICKS.get(fam, FIRST_SEED)
        src = OUT / f"{fam}_s{seed}.png"
        out = OUT / f"{fam}.glb"
        if out.is_file() or not src.is_file():
            print(f"skip {fam}: {'done' if out.is_file() else 'no concept ' + src.name}", flush=True)
            continue
        aamt_bridge.make_mesh(src, out, resolution=resolution, seed=seed, texture_size=1024)
        print(f"wrote {out.name}", flush=True)


def main() -> int:
    check()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=("concepts", "meshes", "check"))
    ap.add_argument("--only", default=",".join(FAMILY))
    ap.add_argument("--seeds", type=int, default=2)
    ap.add_argument("--first-seed", type=int, default=FIRST_SEED)
    ap.add_argument("--resolution", type=int, default=1024)
    args = ap.parse_args()
    only = [f for f in args.only.split(",") if f]
    assert set(only) <= set(FAMILY), set(only) - set(FAMILY)
    if args.command == "concepts":
        concepts(only, args.seeds, args.first_seed)
    elif args.command == "meshes":
        meshes(only, args.resolution)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
