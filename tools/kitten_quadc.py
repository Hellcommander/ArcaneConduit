"""Adapt the Robo-Kitten's finished clips to the QuadrupedC land graph (2026-12-07).

The kitten runs QuadrupedC's behaviour graph (see robokitten_assets.py). This module turns the kitten export's
clips into the file set that graph and our patched copy of it (kitten_graph.py) ask for:

* every QuadrupedC clip name the kitten has a motion for, one-to-one for attacks (CLIPS);
* stance variants derived from the finished clips (no Blender): ``Sneak_*`` (crouched stalk), ``Swim_*``
  (paddling), ``Climb_*`` (up a wall) and ``Leap_*`` (a hop), played through the tag prefixes the patched graph adds
  (VARIANTS);
* the creature furniture folders (sleep, ambush, graze) for the Furniture subgraph (FURNITURE);
* an .afx for each file built from QuadrupedC's own .afx (tag, prefix, flags, events, foley, variables), with
  every frame rescaled to the kitten clip's length. The export's .afx came from the SwimmerA bank and named
  the wrong tags once copied ("Motion Driven" attacks with no hit payload, an additive walk start).

    build(anim_dir, rig) -> report dict
"""
from __future__ import annotations

import importlib
import os
import re
import struct
import sys
import types
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

QC = "meshes/actors/quadrupedc/animations/"

# QuadrupedC clip -> kitten source clip (a file of the kitten export). Attacks are one-to-one with the kitten's own
# motions; the race's attack list (build_robokitten_plugin.py ATTACKS) names exactly these.
CLIPS = {
    "idle": "idle", "relaxed_idle": "relaxed_idle", "ready_idle": "idle", "ready_idle_taunt01": "diversion",
    "relaxed_idle_flavor01": "relaxed_idle_flavor01", "relaxed_idle_flavor02": "relaxed_idle_flavor02",
    "relaxed_idle_flavor03": "relaxed_idle_flavor03", "relaxed_idle_flavor04": "relaxed_idle_flavor01",
    "graze_idle": "relaxed_idle_flavor03", "graze_start": "relaxed_idle_flavor03", "graze_stop": "relaxed_idle_flavor03",
    "hide_idle": "furniture/ambush/idle", "hide_start": "furniture/ambush/enterfromstand",
    "hide_stop": "furniture/ambush/exittostand",
    "tunnelstart": "furniture/ambush/enterfromstand", "tunnelstop": "furniture/ambush/exittostand",
    "walkforward": "walkforward", "walkbackward": "walkbackward", "jogforward": "runforward", "runforward": "runforward",
    "sprint": "runforward", "relaxed_walkforwardstart": "relaxed_walkforwardstart",
    "relaxed_walkforward_start": "walkforward_start", "ready_runforward_start": "runstart",
    "relaxed_walkforward_stop_leftfoot": "walkforward_stop", "relaxed_walkforward_stop_rightfoot": "walkforward_stop",
    "ready_walkforward_stop_leftfoot": "walkforward_stop", "ready_walkforward_stop_rightfoot": "walkforward_stop",
    **{f"{m}_turninplace_{d}{a}": f"turninplace_{d}{a}" for m in ("relaxed", "ready")
       for d in ("left", "right") for a in ("30", "90", "180")},
    **{f"relaxed_walkdeparture_{d}{a}": f"walkdeparture_{d}{a}" for d in ("left", "right") for a in ("90", "180")},
    "rundeparture_left180": "walkdeparture_left180", "rundeparture_right180": "walkdeparture_right180",
    # Attacks, one per kitten motion: claw (attack_b), swipe (attack_a), tail stab, bite, pounce.
    "meleeattack_claw01": "meleeattack_claw01",
    "meleeattack_claw02": "meleeattack01",
    "meleeattack_tail01": "meleeattack_bite01",
    "meleeattack_bite01": "firesingle_mouth1",
    "meleeattackpower01": "meleeattackpower01",
    "death_backward01": "death_backward01", "death_backward02": "death_backward01", "death_backward03": "death_backward01",
    "death_forward01": "death_forward01", "death_left01": "death_left01", "death_right01": "death_right01",
    "death_moving_forward01": "death_moving_forward01",
    # Bleedout = the powered-down kitten: low crouch, not a looping fall.
    "bleedout_start": "furniture/ambush/enterfromstand", "bleedout_idle": "furniture/ambush/idle",
    "bleedout_stop": "furniture/ambush/exittostand", "bleedout_walkforward": "walkforward",
    **{f"bleedout_turninplace_{d}{a}": f"turninplace_{d}{a}" for d in ("left", "right") for a in ("90", "180")},
    "knockdown_backward": "death_backward01", "knockdown_forward": "death_forward01",
    "getup_left": "getup_left", "getup_right": "getup_right",
    "staggerforward": "staggerforward", "staggerleft": "staggerleft", "staggerright": "staggerright",
    "staggerbackwardsmall": "staggerbackwardmedium", "staggerbackwardmedium": "staggerbackwardmedium",
    "staggerbackwardlarge": "staggerbackwardmedium",
    "criticalhit_head": "staggerbackwardmedium", "criticalhit_legs": "staggerbackwardmedium",
    "criticalhit_torso": "staggerbackwardmedium",
    # flinch_* and lookdirections are ADDITIVE layers in QuadrupedC: a full-pose kitten clip there would double the
    # pose, so they are left out (no flinch layer; the hit reaction is the stagger).
    "dodgeback": "staggerbackwardmedium", "dodgeleft": "staggerleft", "dodgeright": "staggerright",
    "evadeleft": "staggerleft", "evaderight": "staggerright",
    "jumprunforward": "meleeattackpower01", "jumptraversal": "meleeattackpower01",
    "jumprunforwardfall": "idle", "jumprunforwardfallloop": "idle", "jumprunland": "runstop",
}

# Event timing of the kitten's attack motions as a fraction of the clip (from _robo_kitten_anim.ATTACK_EVENTS),
# keyed by the kitten source clip. Replaces QuadrupedC's frames for these events.
ATTACK_TIMING = {
    "meleeattack01": {"WeaponSwing": 0.30, "PreHitFrame": 0.45, "HitFrame": 0.55},
    "meleeattack_claw01": {"WeaponSwing": 0.30, "PreHitFrame": 0.45, "HitFrame": 0.55},
    "meleeattack_bite01": {"WeaponSwing": 0.28, "PreHitFrame": 0.38, "HitFrame": 0.48},
    "firesingle_mouth1": {"WeaponSwing": 0.35, "PreHitFrame": 0.42, "HitFrame": 0.48},
    "meleeattackpower01": {"WeaponSwing": 0.30, "PreHitFrame": 0.55, "HitFrame": 0.68},
}

# Stance variants: prefix -> {QuadrupedC base tag file: (kitten source clip, derivation)}. The base tag's own
# QuadrupedC .afx is the template; the prefix goes into <prefix> and the file name.
_TURNS = {f"turninplace_{d}{a}": f"turninplace_{d}{a}" for d in ("left", "right") for a in ("30", "90", "180")}
VARIANTS = {
    "Sneak": {
        "idle": ("furniture/ambush/idle", None),            # the stalk crouch, already authored low
        "walkforward": ("walkforward", "sneak"), "jogforward": ("walkforward", "sneak"),
        "runforward": ("runforward", "sneak"), "walkbackward": ("walkbackward", "sneak"),
        "walkforward_start": ("walkforward_start", "sneak"), "runforward_start": ("runstart", "sneak"),
        "walkforward_stop_leftfoot": ("walkforward_stop", "sneak"),
        "walkforward_stop_rightfoot": ("walkforward_stop", "sneak"),
        **{k: (v, "sneak") for k, v in _TURNS.items()},
    },
    # The brain floats the kitten and moves it itself in water, so the graph sits in Idle: Swim_Idle paddles.
    "Swim": {
        "idle": ("walkforward", "swim"), "walkforward": ("walkforward", "swim"), "jogforward": ("runforward", "swim"),
        "runforward": ("runforward", "swim"), "walkforward_start": ("walkforward", "swim"),
        "runforward_start": ("walkforward", "swim"),
        "walkforward_stop_leftfoot": ("walkforward", "swim"), "walkforward_stop_rightfoot": ("walkforward", "swim"),
        **{k: ("walkforward", "swim") for k in _TURNS},
    },
    # Straight up a wall face (the brain's climb links): the stride turned nose-up.
    "Climb": {
        "idle": ("walkforward", "climb"), "walkforward": ("walkforward", "climb"), "jogforward": ("runforward", "climb"),
        "runforward": ("runforward", "climb"), "walkforward_start": ("walkforward", "climb"),
        "runforward_start": ("walkforward", "climb"),
        "walkforward_stop_leftfoot": ("walkforward", "climb"), "walkforward_stop_rightfoot": ("walkforward", "climb"),
        **{k: ("walkforward", "climb") for k in _TURNS},
    },
    # A hop between perches / over a gap (the brain's jump and drop links): crouch, spring, tuck, land.
    "Leap": {
        "idle": ("meleeattackpower01", "leap"), "walkforward": ("meleeattackpower01", "leap"),
        "jogforward": ("meleeattackpower01", "leap"), "runforward": ("meleeattackpower01", "leap"),
        "walkforward_start": ("meleeattackpower01", "leap"), "runforward_start": ("meleeattackpower01", "leap"),
        "walkforward_stop_leftfoot": ("meleeattackpower01", "leap"),
        "walkforward_stop_rightfoot": ("meleeattackpower01", "leap"),
        **{k: ("meleeattackpower01", "leap") for k in _TURNS},
    },
}
# Which QuadrupedC .afx is the template for a variant tag (the plain tag where QuadrupedC has no plain file).
VARIANT_TEMPLATE = {"walkforward_start": "relaxed_walkforward_start", "runforward_start": "ready_runforward_start",
                    "walkforward_stop_leftfoot": "relaxed_walkforward_stop_leftfoot",
                    "walkforward_stop_rightfoot": "relaxed_walkforward_stop_rightfoot",
                    **{k: f"relaxed_{k}" for k in _TURNS}}

# Creature furniture (Furniture.agx subgraph): folder/clip -> kitten source clip.
_AMB = {"enterfromstand": "furniture/ambush/enterfromstand", "exittostand": "furniture/ambush/exittostand",
        "idle": "furniture/ambush/idle"}
FURNITURE = {
    "ambush": {**_AMB, "frontenterfromstand": _AMB["enterfromstand"], "frontexittostand": _AMB["exittostand"],
               "frontexittorun": _AMB["exittostand"]},
    "ambushjumpdown": {"enterfromstand": _AMB["enterfromstand"], "frontexittostand": _AMB["exittostand"],
                       "idle": _AMB["idle"]},
    "graze": {"enterfromstand": _AMB["enterfromstand"], "exittostand": _AMB["exittostand"],
              "idle": "relaxed_idle_flavor03"},
    # Curl-up nap (relaxed_idle_flavor02 = flavor_b) on sleep markers: the dock can become one.
    "sleep": {"enterfromstand": _AMB["enterfromstand"], "exittostand": _AMB["exittostand"],
              "quickexittostand": _AMB["exittostand"], "idle": "relaxed_idle_flavor02"},
}


def af_frames(blob: bytes) -> int:
    """Frame count from an .af header (the u16 run `5, bones, frames, 2|8`, 0x24 in ours, 0x28 in vanilla)."""
    for i in range(0x18, 0x40, 2):
        a, bones, frames, d = struct.unpack_from("<4H", blob, i)
        if a == 5 and d in (2, 8, 0x1C) and 0 < bones < 512 and 0 < frames < 10000:   # 0x1C: additive clips
            return frames
    raise ValueError(f"no frame count in .af header: {blob[:0x48].hex(' ')}")


class _Vanilla:
    def __init__(self) -> None:
        sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
        import ba2
        self.ba2 = ba2
        self.arc = sfpaths.DATA / "Starfield - Animations.ba2"
        self.names = {n[1]: n for n in ba2.iter_names(self.arc, (QC,))}

    def read(self, rel: str) -> bytes | None:
        n = self.names.get(QC + rel.lower())
        return self.ba2.extract_one(self.arc, n[2], n[3], n[4]) if n else None


def _retime(afx: str, qc_len: int, own_len: int, timing: dict | None, *, swim: bool) -> str:
    scale = (own_len - 1) / max(qc_len - 1, 1)

    def frame(f: int) -> int:
        return max(0, min(own_len - 1, round(f * scale)))

    def ev(m: re.Match) -> str:
        f, name = int(m.group(1)), m.group(2)
        if timing and name in timing:
            f2 = round(timing[name] * (own_len - 1))
        else:
            f2 = frame(f)
        return f"<frame>{f2}</frame><name>{name}</name>"

    out = re.sub(r"<frame>(\d+)</frame><name>([^<]+)</name>", ev, afx)
    out = re.sub(r"<audio><frame>(\d+)</frame>", lambda m: f"<audio><frame>{frame(int(m.group(1)))}</frame>", out)
    out = re.sub(r"<start>(\d+)</start><end>(\d+)</end>",
                 lambda m: f"<start>{frame(int(m.group(1)))}</start><end>{frame(int(m.group(2)))}</end>", out)
    if swim:   # no footsteps or foot foley in water
        out = re.sub(r"\s*<event><frame>\d+</frame><name>Foot(Left|Right)</name><payload>[^<]*</payload></event>", "", out)
        out = re.sub(r"\s*<audios>.*?</audios>", "", out, flags=re.S)
    return out


def _with_prefix(afx: str, prefix: str) -> str:
    tag = re.search(r"<tag>([^<]+)</tag>", afx).group(1).strip()
    filename = f"{prefix}_{tag}.af"
    afx = re.sub(r"\s*<prefix>[^<]*</prefix>", "", afx)
    afx = re.sub(r"<filename>[^<]*</filename>", f"<filename>{filename}</filename>\n\t<prefix>{prefix}</prefix>", afx, count=1)
    return afx


def _derive(api, rig: Path, rig_data, src: Path, dst: Path, profile: str) -> None:
    from _robo_kitten_motion_finish import finish_clip
    finish_clip(api, rig, src, dst, profile, rig_data, {})


def _api():
    addon = Path(os.environ["APPDATA"]) / "Blender Foundation" / "Blender" / "5.0" / "scripts" / "addons" / "sf_animation_io"
    sys.path.insert(0, str(addon))
    sys.modules.setdefault("imp", types.ModuleType("imp"))
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS / "blender"))
    return importlib.import_module("API.AnimConverterFunc")


def _title(stem: str) -> str:
    """QuadrupedC-style file name for a lower-case stem (the .afx <filename>)."""
    return "_".join(p[:1].upper() + p[1:] for p in stem.split("_")) + ".af"


def build_curved_walks(anim_dir, rig, api, rig_data):
    template = (anim_dir / "walkforward.afx").read_bytes()
    for side in ("Left", "Right"):
        for tight in ("", "Tight"):
            tag = "WalkForward_Turn" + side + tight
            profile = "veer_" + side.lower() + ("_tight" if tight else "")
            dest = anim_dir / (tag.lower() + ".af")
            _derive(api, rig, rig_data, anim_dir / "walkforward.af", dest, profile)
            dest.with_suffix(".afx").write_bytes(template.replace(b"WalkForward", tag.encode("ascii")))


def ground_clip(stem):
    base = re.sub(r"^(?:sneak_|relaxed_|ready_|bleedout_)", "", stem.lower())
    return base.startswith(("walkforward", "walkbackward", "runforward", "jogforward",
                            "walkdeparture_", "rundeparture_")) or base == "sprint"


def add_ground_travel(anim_dir, rig, api, rig_data):
    from _robo_kitten_motion_finish import finish_clip
    for clip in sorted(anim_dir.glob("*.af")):
        if ground_clip(clip.stem):
            finish_clip(api, rig, clip, clip, "ground_travel", rig_data, {})


def build_motion_bank(anim_dir: Path, rig: Path, api=None, rig_data=None) -> None:
    """Author the graph's scripted motions on the staged kitten skeleton."""
    api = api or _api()
    from _robo_kitten_walk import rig_frames
    rig_data = rig_data or rig_frames(api, rig)
    from _robo_kitten_motion_finish import finish_clip
    # Solve these cycles on the final equipment rig. Imported leg keys can
    # otherwise lift a front paw above COM during the run.
    for stem, profile in (("walkforward", "walk"), ("runforward", "run")):
        clip = anim_dir / (stem + ".af")
        finish_clip(api, rig, clip, clip, profile, rig_data, {})
    build_curved_walks(anim_dir, rig, api, rig_data)
    # Hold/stroke clips start with the kitten's standing pose. The gait, spring,
    # stalk and sleeping clips already have their own foot contacts or curl.
    poses = {"Paddle": "idle", "WallClimb": "idle", "KittenLeap": "leap_idle",
             "Stalk": "sneak_walkforward", "ShoulderRide": "idle", "CreatureGrip": "idle",
             "RobotDive": "idle", "ShoulderMount": "leap_idle", "ShoulderDismount": "leap_idle",
             "LedgeMantle": "idle", "KittenDrop": "leap_idle", "KittenNap": "relaxed_idle_flavor02"}
    for tag, source in poses.items():
        dest = anim_dir / (tag.lower() + ".af")
        finish_clip(api, rig, anim_dir / (source + ".af"), dest, tag, rig_data, {})
        dest.with_suffix(".afx").write_text(
            f"<root>\\n  <is_state>1</is_state>\\n  <tag>{tag}</tag>\\n  <filename>{dest.name}</filename>\\n</root>\\n",
            encoding="utf-8")


    add_ground_travel(anim_dir, rig, api, rig_data)


def stage_motions(stage: Path) -> None:
    """Update an already expanded kitten bank, preserving its equipment rig and skins."""
    actor = stage / "Meshes" / "Actors" / "RoboKitten"
    folder = actor / "Animations"
    rig = actor / "CharacterAssets" / "skeleton.rig"
    van = _Vanilla()
    for name, existing in (("sprint", "runforward"), ("relaxed_walkforwardstart", "relaxed_walkforward_start")):
        af = (folder / (existing + ".af")).read_bytes()
        (folder / (name + ".af")).write_bytes(af)
        template = van.read(name + ".afx").decode()
        (folder / (name + ".afx")).write_text(
            _retime(template, af_frames(van.read(name + ".af")), af_frames(af), None, swim=False),
            encoding="utf-8")
    build_motion_bank(folder, rig)
    import kitten_graph
    graphs = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs"
    for name, graph in kitten_graph.build().items():
        (graphs / name).write_bytes(graph)


def build(anim_dir: Path, rig: Path) -> dict:
    van = _Vanilla()
    src = {f.relative_to(anim_dir).with_suffix("").as_posix().lower(): f.read_bytes() for f in anim_dir.rglob("*.af")}
    wanted = set(CLIPS.values()) | {v for d in VARIANTS.values() for v, _p in d.values()} \
        | {v for d in FURNITURE.values() for v in d.values()}
    missing = sorted(w for w in wanted if w not in src)
    if missing:
        return {"ok": False, "missing": missing}
    for f in list(anim_dir.rglob("*.af")) + list(anim_dir.rglob("*.afx")):
        f.unlink()
    report = {"ok": True, "clips": 0, "afx_from_quadc": 0, "afx_fallback": [], "variants": 0, "furniture": 0}

    def write(rel: str, blob: bytes, afx_template: str | None, src_stem: str, *, prefix: str | None = None,
              swim: bool = False) -> None:
        dest = anim_dir / f"{rel}.af"
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(blob)
        tpl = van.read(f"{afx_template}.afx") if afx_template else None
        qc_af = van.read(f"{afx_template}.af") if afx_template else None
        if tpl is None or qc_af is None:
            report["afx_fallback"].append(rel)
            name = Path(rel).name
            tag = _title(name)[:-3]
            text = (f"<root>\n\t<is_state>0</is_state>\n\t<tag>{tag}</tag>\n\t<filename>{_title(name)}</filename>\n"
                    f"\t<rampout>6</rampout>\n</root>\n")
        else:
            text = _retime(tpl.decode("utf-8", "replace"), af_frames(qc_af), af_frames(blob),
                           ATTACK_TIMING.get(src_stem), swim=swim)
            report["afx_from_quadc"] += 1
        if prefix:
            text = _with_prefix(text, prefix)
        dest.with_suffix(".afx").write_text(text, encoding="utf-8")

    for dst, s in CLIPS.items():
        write(dst, src[s], dst, s)
        report["clips"] += 1

    api = _api()
    from _robo_kitten_walk import rig_frames
    rig_data = rig_frames(api, rig)
    tmp = anim_dir / "_variant_src"
    tmp.mkdir(exist_ok=True)
    for prefix, table in VARIANTS.items():
        for base, (s, profile) in table.items():
            rel = f"{prefix.lower()}_{base}"
            if profile:
                s_path = tmp / f"{s.replace('/', '_')}.af"
                s_path.write_bytes(src[s])
                out = tmp / f"{rel}.af"
                _derive(api, rig, rig_data, s_path, out, profile)
                blob = out.read_bytes()
            else:
                blob = src[s]
            tpl = base if van.read(f"{base}.afx") is not None else VARIANT_TEMPLATE.get(base, base)
            write(rel, blob, tpl, s, prefix=prefix, swim=prefix in ("Swim", "Climb", "Leap"))
            report["variants"] += 1
    build_motion_bank(anim_dir, rig, api, rig_data)
    for f in tmp.iterdir():
        f.unlink()
    tmp.rmdir()

    for folder, table in FURNITURE.items():
        for clip, s in table.items():
            rel = f"furniture/{folder}/{clip}"
            tpl = rel if van.read(f"{rel}.afx") is not None else f"furniture/{folder}/front{clip}"
            write(rel, src[s], tpl, s)
            report["furniture"] += 1
    return report



if __name__ == "__main__":
    stage_motions(sfpaths.STAGE)
