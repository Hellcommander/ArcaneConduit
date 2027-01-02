"""ArcaneConduit_LivingShips.esm: living ship creature bodies (small master). Test 1: the Space Shark.

Same method as build_robokitten_plugin.py: the record factories write less than a working creature needs, so the
race, skin ARMA and NPC are grafted onto the Hydromeycel records of the installed ArcaneConduit.esm (a legless
swimmer on the SwimmerA graph, like the shark) and only our own values are kept. Starfield.esm is the only
master; the builder fails if a grafted subrecord still points at an ArcaneConduit.esm record.

    python build_livingships_plugin.py --plan
    python build_livingships_plugin.py --stage        # Build/Data/ArcaneConduit_LivingShips.esm
Export the Venom spitter with export_venom_spitter.py before staging the ESM.
Then (game closed): install the loose actor files, then
    python ../anim_textdata.py --stage --source <staged esm> --archive "ArcaneConduit_LivingShips - Main.ba2" --no-models
    python -B pack_actor_skins.py
Run pack_actor_skins.py after fitting growth and mouth anchors and after any animation archive rebuild.
Regenerate the designer skin with motion_skin.py once the matching loose models and geometry are installed.
For the fresh-cell living_hull_skeleton_check run, validate the returned actor data with
    node ../../MadScience/test/LivingSkeleton.cjs <run-directory>/result.json
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOLS = HERE.parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
sys.path.insert(0, str(TOOLS))
import sfpaths  # noqa: E402
from inject_thornquill_rat import graft  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import ARMA_IS_SKIN, KYWD_NONE, arma, armo, creature, kywd, race, stat  # noqa: E402
from sfplugin import Sub, build_tes4, iter_records, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit_LivingShips.esm"
# Stable order shared with arc_shipgrowth.SignatureIndex, 813-81B and 81C-824.
SIGNATURES = (
	("Dragon", "Scale Foundry", "BiometalDragon_heart_core", "Grow polymer every 24 hours"),
	("Whale", "Chorus Chamber", "SpaceWhale_songsac_cluster", "Heal yourself and followers aboard by 20% every 6 hours"),
	("Leviathan", "Purification Basin", "Leviathan_purification_basin", "Filter antimicrobial every 12 hours"),
	("Ceratotitan", "Resin Cradle", "Ceratotitan_drone_cradle", "Collect adhesive every 18 hours"),
	("Horn", "Hive Forge", "Horn_hive_forge", "Collect two sealant every 12 hours"),
	("Manta", "Tidal Resonator", "SpaceManta_song_sac", "Restore oxygen to yourself and followers aboard every 30 minutes"),
	("FaunaScout", "Veil Gland", "SpaceManta_aether_heart", "Secrete biosuppressant every 24 hours"),
	("FaunaGuard", "Carapace Kiln", "Ceratotitan_mandible_brace", "Harvest two membranes every 24 hours"),
	("FaunaCare", "Culture Spire", "Horn_nexus_spire", "Grow three nutrient every 12 hours"),
)
DONOR_PLUGIN = "ArcaneConduit.esm"
MASTERS = ["Starfield.esm"]
FIRST_OBJECT_ID = 0x800
ACTOR = "LivingShark"
SKELETON = rf"Actors\{ACTOR}\CharacterAssets\skeleton.nif"
RIG = rf"Actors\{ACTOR}\CharacterAssets\skeleton.rig"
SKIN_NIF = rf"Actors\{ACTOR}\Mesh\{ACTOR}_Body\{ACTOR}_Body.nif"
ANIMS = rf"Actors\{ACTOR}\Animations"
GRAPH = rf"AnimTextData\Tables\Graphs\{ACTOR}_Root.agx"

KW_EDID = "KW_LivingShipSpecies"
ARMA_EDID = "Arc_ARMA_LivingSharkBody"
SKIN_EDID = "Arc_ARMO_Skin_LivingShark"
RACE_EDID = "Arc_Race_LivingShark"
NPC_EDID = "Arc_NPC_LivingShark"
# Walkable shell: invisible static with the shark's hollow skin collision (shark_body_collision.py), placed on the
# shark's pose. Creature collision cannot block characters; a separate ref does, as on landed ships.
SHELL_EDID = "Arc_Stat_LivingSharkShell"
SHELL_NIF = r"ArcaneConduit\LivingShips\LivingShark_Shell.nif"
SHELL_SCRIPT = "arc_livingshell"     # on the NPC: places / keeps / removes the shell (Papyrus/Source)
NEW_EDIDS = (KW_EDID, ARMA_EDID, SKIN_EDID, RACE_EDID, NPC_EDID, SHELL_EDID)
DONORS = {RACE_EDID: "Arc_Race_Hydromeycel", ARMA_EDID: "Arc_ARMA_HydromeycelBody", NPC_EDID: "Arc_NPC_HydromeycelMistCrawler"}


def factory_records(actor=ACTOR, title="Space Shark") -> list:
	def path(value):
		return value.replace(ACTOR, actor)
	n = [0x01000800]

	def next_id() -> int:
		n[0] += 1
		return n[0]

	recs = []
	kw = kywd(KW_EDID, next_id(), type=KYWD_NONE, full="Living Ship",
	          notes="Biometal ship creature body (living ships). Own LivingShark skeleton / root graph.",
	          color=(40, 200, 210, 0))
	recs.append(kw)
	race_id = next_id()
	a = arma(path(ARMA_EDID), next_id(), race=race_id, model=path(SKIN_NIF), flags=ARMA_IS_SKIN)
	recs.append(a)
	skin = armo(path(SKIN_EDID), next_id(), race=race_id, full=title+" Hide", addons=[(0, a.form_id)])
	recs.append(skin)
	recs.append(race(path(RACE_EDID), race_id, full=title, desc="Living Biometal ship: " + title,
	                 skeleton=path(SKELETON), rig=path(RIG), animations=path(ANIMS), anim_graph=path(GRAPH), skin=skin.form_id,
	                 keywords=[kw.form_id], male_height=1.0, female_height=1.0))
	recs.append(creature(path(NPC_EDID), next_id(), race=race_id, full=title, level=30, calc_min=10,
	                     calc_max=80, xp_offset=0, health=2000, action_points=100, height=1.0, aggression=0,
	                     confidence=4, energy=50, keywords=[kw.form_id], respawn=False))
	recs.append(stat(path(SHELL_EDID), next_id(), model=path(SHELL_NIF)))
	return recs


def donor_self_refs(recs, donor_ids: set[int]) -> list[str]:
	"""Kept 4-byte values that name an ArcaneConduit.esm record (0x01xxxxxx in a Starfield.esm-only plugin)."""
	out = []
	for r in recs:
		own = {x.form_id & 0xFFFFFF for x in recs}
		for s in r.subs:
			if s.tag in (b"EDID", b"FULL", b"DESC", b"ANAM", b"NAM5", b"NAM6", b"DNAM", b"MOD2", b"MODL",
			             b"ACBS", b"AIDT", b"DAT2", b"DATA", b"NAM4"):
				continue
			d = bytes(s.data)
			for i in range(0, len(d) - 3, 4):
				v = struct.unpack_from("<I", d, i)[0]
				if v >> 24 == 0x01 and (v & 0xFFFFFF) in donor_ids and (v & 0xFFFFFF) not in own:
					out.append(f"{r.editor_id}.{s.tag.decode()}@{i}: {v:08X}")
	return out


def graft_body(recs, donor):
	graft(recs[RACE_EDID], donor[DONORS[RACE_EDID]],
	      keep=(b"EDID", b"FULL", b"DESC", b"WNAM", b"KSIZ", b"KWDA", b"ANAM", b"NAM5", b"NAM6", b"DNAM"),
	      drop=(b"SGNM", b"SAPT", b"SRAF"))
	graft(recs[ARMA_EDID], donor[DONORS[ARMA_EDID]], keep=(b"EDID", b"RNAM", b"MOD2"))
	graft(recs[NPC_EDID], donor[DONORS[NPC_EDID]],
	      keep=(b"EDID", b"ACBS", b"RNAM", b"AIDT", b"KSIZ", b"KWDA", b"FULL", b"DNAM", b"NAM6", b"NAM4"),
	      drop=(b"ECOR", b"DPLT", b"ZNAM", b"INAM", b"SPLO"))


def unity_eggs(doc):
	"""Keep companion bodies separate from usable hulls and their shell scripts."""
	from copy import deepcopy
	from build import build_vmad
	from sfform import Form, misc
	def prompt(local, edid, text, labels):
		f = Form("MESG", 0x01000000 + local, edid=edid)
		f.string("DESC", text)
		f.string("FULL", "Living Ship | Unity Egg")
		f.u32("INAM", 0)
		f.u32("DNAM", 1)
		f.u32("BNAM", 0xFFFFFFFF)
		for label in labels:
			f.string("ITXT", label)
		return f.build()
	items = [
		misc("Arc_UnityShipEgg", 0x0100087C, full="Living Ship Egg",
		     model=r"ArcaneConduit\Interiors\int_scBiometalDragon_egg_cluster.nif"),
		prompt(0x87D, "Arc_EggSeal", "Store the home ship's memories for the next universe? The egg automatically remembers new growth, mutations and living designs. Its current body stays here.",
		       ("Cancel", "Seal a Unity egg")),
		prompt(0x87E, "Arc_EggChoose", "Choose a travelling form or hatch it as your home ship. Hatching requires open terrain with 100 metres clear ahead.",
		       ("Cancel", "Next living ship", "Follow or rest", "Hatch as home ship", "Seal current ship")),
		kywd("Arc_EggEscortLink", 0x0100087F, type=KYWD_NONE)]
	originals = {r.form_id & 0xfff:r for r in doc.by_edid().values()}
	for index, source in enumerate((0x804,0x828,0x830,0x838,0x840,0x848,0x850,0x855,0x85B,0x860,0x868)):
		npc = deepcopy(originals[source])
		assert npc.signature == b"NPC_"
		npc.form_id = 0x01000880 + index
		npc.set_sub(b"EDID", f"Arc_EggEscort_{index}\0".encode())
		npc.set_sub(b"VMAD", build_vmad("arc_eggescort", []))
		items.append(npc)
	inject_factory_records(doc,items)
	for local,item in enumerate(items,0x87C):
		record = doc.by_edid()[item.editor_id]
		assert record.form_id & 0xfff == local
		if local == 0x87D:
			record.set_sub(b"DESC", item.sub(b"DESC"))
		if local >= 0x880:
			# A companion must never be found by the usable living hull keyword.
			record.set_sub(b"KWDA", struct.pack("<I", doc.by_edid()["Arc_EggEscortLink"].form_id))
			record.set_sub(b"KSIZ", struct.pack("<I", 1))


def main(argv: list[str] | None = None) -> int:
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument("--plan", action="store_true")
	ap.add_argument("--stage", action="store_true")
	ap.add_argument("--donor", type=Path, default=sfpaths.DATA / DONOR_PLUGIN)
	ap.add_argument("--out", type=Path, default=sfpaths.STAGE / PLUGIN)
	args = ap.parse_args(argv)
	if not (args.plan or args.stage):
		ap.error("pick --plan or --stage")
	donor = PluginDocument.load(args.donor).by_edid()
	absent = [d for d in DONORS.values() if d not in donor]
	if absent:
		print(f"{args.donor}: needs {absent} as templates", file=sys.stderr)
		return 1
	have = PluginDocument.load(args.out).by_edid() if args.out.is_file() else {}
	linked = (("Dragon", "Biometal Dragon", 0x825), ("Whale", "Space Whale", 0x82D),
	          ("Leviathan", "Leviathan", 0x835), ("Ceratotitan", "Ceratotitan", 0x83D),
	          ("HornRam", "Horn Ram", 0x845), ("HornScythe", "Horn Scythe", 0x84D),
	          ("Manta", "Space Manta", 0x852),
	          ("MantaScout", "Manta Scout", 0x858), ("MantaGuardian", "Manta Guardian", 0x85D),
	          ("MantaRift", "Manta Rift", 0x865))
	linked_ids = [e.replace(ACTOR, "Living"+family) for family, _, _ in linked for e in NEW_EDIDS[1:]]
	missing = [e for e in (*NEW_EDIDS, *linked_ids, "Arc_STAT_LeviathanCollider") if e not in have]
	print(f"{args.out}: " + (f"{len(have)} EditorIDs" if have else "not staged yet"))
	print("to add: " + (", ".join(missing) or "nothing (already present)"))
	if not args.stage:
		return 0
	if not args.out.is_file():
		args.out.parent.mkdir(parents=True, exist_ok=True)
		args.out.write_bytes(build_tes4(masters=MASTERS, record_count=0, next_object_id=FIRST_OBJECT_ID,
		                                description="Living ship creature bodies (small master)", is_esm=True, small=True))
	doc = PluginDocument.load(args.out)
	recs = {r.editor_id: r for r in factory_records()}
	graft_body(recs, donor)
	donor_ids = {r.form_id & 0xFFFFFF for r in iter_records(args.donor)}
	bad = donor_self_refs(list(recs.values()), donor_ids)
	if bad:
		print("grafted subrecords still point at ArcaneConduit.esm:\n  " + "\n  ".join(bad[:30]), file=sys.stderr)
		return 1
	added, _refs = inject_factory_records(doc, [r for e, r in recs.items() if e in missing])
	# The shark NPC carries the shell script (VMAD right after EDID). Added to an already staged NPC as well.
	npc = doc.by_edid()[NPC_EDID]
	if npc.sub(b"VMAD") is None:
		from build import build_vmad
		subs = npc.subs
		at = next(i for i, x in enumerate(subs) if x.tag == b"EDID") + 1
		subs.insert(at, Sub(b"VMAD", build_vmad(SHELL_SCRIPT, [])))
		npc.sync()
		print(f"{NPC_EDID}: script {SHELL_SCRIPT} attached")
	from crew_deck import records
	for station in records():
		current = doc.by_edid()
		if station.editor_id not in current:
			assert all((v.form_id & 0xfff) != (station.form_id & 0xfff) for v in current.values())
			inject_factory_records(doc, [station])
		else:
			existing = current[station.editor_id]
			target = station.sub(b"SNAM")
			for sub in existing.subs:
				if sub.tag == b"SNAM" and sub.data != target:
					sub.data = target
					existing.sync()
		assert doc.by_edid()[station.editor_id].form_id & 0xfff == station.form_id & 0xfff
	# Visual-only grafts. The original interior props carry solid physics.
	for local, stem in enumerate(("ceiling_vein", "wall_rib", "gill_pad"), 0x809):
		edid = "Arc_Growth_" + stem
		current = doc.by_edid()
		if edid not in current:
			assert all((v.form_id & 0xfff) != local for v in current.values())
			model = rf"ArcaneConduit\LivingShips\Growth_{stem}.nif"
			inject_factory_records(doc, [stat(edid, 0x01000000 + local, model=model)])
		assert doc.by_edid()[edid].form_id & 0xfff == local
	from build import build_vmad
	from sfform import acti
	link = kywd("Arc_GrowthOwner", 0x0100080C, type=KYWD_NONE)
	manager = acti("Arc_GrowthController", 0x0100080D)
	manager.subs.insert(1, Sub(b"VMAD", build_vmad("arc_shipgrowth", [])))
	manager.sync()
	organs = [
		acti("Arc_Growth_RegenHeart", 0x0100080E, full="Regenerative Heart",
		     model=r"ArcaneConduit\Interiors\int_scSpaceShark_heart_organ.nif"),
		acti("Arc_Growth_FluxLung", 0x0100080F, full="Flux Lung",
		     model=r"ArcaneConduit\Interiors\int_scSpaceManta_flux_lung.nif"),
		acti("Arc_Growth_BroodNest", 0x01000810, full="Membrane Nest",
		     model=r"ArcaneConduit\Interiors\int_scBiometalDragon_egg_cluster.nif"),
	]
	for index, (family, title, stem, _) in enumerate(SIGNATURES):
		organs.append(acti("Arc_Growth_" + family, 0x01000813 + index, full=title,
		                   model=rf"ArcaneConduit\Interiors\int_sc{stem}.nif"))
	from ship_usables import mesh_bounds
	for organ in organs:
		model_path = sfpaths.STAGE / "Meshes" / organ.sub(b"MODL").rstrip(b"\0").decode()
		organ.set_sub(b"OBND", struct.pack("<6f", *mesh_bounds(model_path)))
	from sfform import Form
	def menu(local, edid, title, prompt, buttons):
		f = Form("MESG", 0x01000000 + local, edid=edid)
		f.string("DESC", prompt)
		f.string("FULL", title)
		f.u32("INAM", 0)
		f.u32("DNAM", 1)
		f.u32("BNAM", 0xFFFFFFFF)
		for button in ("Cancel", *buttons):
			f.string("ITXT", button)
		return f.build()
	styles = ("Original fittings", "Living veins", "Veins and ribs")
	menus = [
		menu(0x811, "Arc_Growth_RoomMenu", "Living ship | Room",
		     "Choose fittings or an organ for this room. Each organ type shares a recovery time across the ship.",
		     (*styles, "Heart - heal 25% every 6 hours", "Lung - recover 50% oxygen every 15 min",
		      "Nest - harvest membrane daily", "Use ship default")),
		menu(0x812, "Arc_Growth_ShipMenu", "Living ship | Ship default",
		     "Choose a default for unassigned rooms. Reset all also removes every room override and organ.",
		     (*styles, "Reset all to original fittings", "Reset all to veins", "Reset all to veins and ribs")),
	]
	for index, (family, title, _, effect) in enumerate(SIGNATURES):
		menus.append(menu(0x81C + index, "Arc_Growth_RoomMenu_" + family, "Living ship | " + title,
		                  title + " - " + effect + ". Shared across this vessel.",
		                  (*styles, "Regenerative Heart", "Flux Lung", "Membrane Nest", "Use ship default", title)))
	for record in sorted((link, manager, *organs, *menus), key=lambda r: r.form_id):
		current = doc.by_edid()
		if record.editor_id not in current:
			assert all((v.form_id & 0xfff) != (record.form_id & 0xfff) for v in current.values())
			inject_factory_records(doc, [record])
		elif record in menus:
			existing = current[record.editor_id]
			existing.subs[:] = record.subs
			existing.sync()
		elif record in organs:
			existing = current[record.editor_id]
			assert existing.sub(b"MODL") == record.sub(b"MODL")
			existing.set_sub(b"OBND", record.sub(b"OBND"))
		assert doc.by_edid()[record.editor_id].form_id & 0xfff == record.form_id & 0xfff
	# Include the existing keyword so the injector remaps both KWDA arrays.
	for family, title, first in linked:
		# Preserve the published 0x857 collider between the original Manta and Scout.
		if first == 0x858:
			edid = "Arc_STAT_LeviathanCollider"
			if edid not in doc.by_edid():
				inject_factory_records(doc, [stat(edid, 0x01000857, model=r"ArcaneConduit\LivingShips\LeviathanCollider.nif")])
			assert doc.by_edid()[edid].form_id & 0xfff == 0x857
		body = factory_records("Living"+family, title)
		ids = [r.editor_id for r in body[1:]]
		graft_body(dict(zip(NEW_EDIDS, body)), donor)
		assert not donor_self_refs(body, donor_ids)
		inject_factory_records(doc, body)
		for local, edid in enumerate(ids, first):
			assert doc.by_edid()[edid].form_id & 0xfff == local
		npc = doc.by_edid()[ids[3]]
		if npc.sub(b"VMAD") is None:
			npc.subs.insert(1, Sub(b"VMAD", build_vmad(SHELL_SCRIPT, [])))
			npc.sync()
		if family in ("HornScythe", "Manta", "MantaScout"):
			continue
		for station in records(family):
			if station.editor_id not in doc.by_edid():
				inject_factory_records(doc, [station])
			assert doc.by_edid()[station.editor_id].form_id & 0xfff == station.form_id & 0xfff
	# StarPower_Self and Artifact_Power with a self-delivered script effect.
	# Keep the vanilla power animation keyword but no Sense Star Stuff effects.
	from sfform import mgef, spel
	effect = mgef("Arc_MGEF_LivingBond", 0x0100086D, full="Living Ship Bond",
	              desc="Reach your living ship.", archetype=1, casting_type=1,
	              delivery_type=0, dual_casting_scale=1., flags=0x1000)
	effect.subs.insert(1, Sub(b"VMAD", build_vmad("arc_bondpower", [])))
	effect.sync()
	power = spel("Arc_Power_LivingBond", 0x0100086E, full="Living Ship Bond",
	             desc="Communicate with your bonded home ship and direct its movements.",
	             effect=effect.form_id, duration=1, keywords=[0x2C5A61,0x1EC4E4,0x1FD3D3],
	             equip_type=0x13F43, delivery=0, spit_flags=0x80001)
	bond = [effect, power,
	        menu(0x86F, "Arc_Bond_Field", "Living Ship Bond", "Choose a surface order.",
	             ("Come", "Follow", "Stay", "Defend", "Hunt", "Scout", "Return", "Possess", "Care")),
	        menu(0x870, "Arc_Bond_Cabin", "Living Ship Bond", "Choose a command.",
	             ("Gravity", "Explore", "Hover", "Land", "Camera", "Feed", "Living ship designer", "Abilities", "Listen")),
	        menu(0x871, "Arc_Bond_Care", "Living Ship Bond", "Care and abilities.",
	             ("Listen", "Feed one nutrient", "Cabin growth", "Gravity drive", "Scout", "Equip bond", "Release control", "Living ship designer"))]
	designer = menu(0x872, "Arc_Bond_Designer", "Living ship designer",
	                "Choose a replacement graft layout. The full spatial editor requires OSF UI. Cabin furnishings are preserved.",
	                ("Explorer - two fins and boost vein", "Guardian - relay, lens and heart", "Restore automatic growth"))
	bond.append(designer)
	current = doc.by_edid()
	# The small master stores FE-prefixed IDs. Preserve already remapped
	# effect links and refresh only the menu text on incremental builds.
	inject_factory_records(doc, bond)
	for local, r in enumerate(bond, 0x86D):
		assert doc.by_edid()[r.editor_id].form_id & 0xfff == local
		if local >= 0x86F and r.editor_id in current:
			old = current[r.editor_id]
			old.subs[:] = r.subs
			old.sync()
	# Reuse installed Conduit materials. Keep the render-only geometry and
	# replace both the shader path and its corresponding MaterialID.
	from material_links import material_id
	from growth import nc, SKINS
	# Keep the original graft STAT IDs. The dedicated mesh has one contiguous
	# FormID per palette, in the same order as the designer's art lookup.
	venom = "venom_spitter"
	venom_model = rf"ArcaneConduit\LivingShips\Growth_{venom}.nif"
	if not sfpaths.resolve_data("Meshes/" + venom_model).is_file():
		raise FileNotFoundError("Stage Growth_venom_spitter.nif with export_venom_spitter.py")
	venom_art = [(0x890, "Arc_Growth_" + venom, venom_model)]
	for palette, shade in enumerate(("cryonics", "pyrolysis", "vitalics")):
		mat = rf"Materials\ArcaneConduit\weap_conduit_tint_{shade}.mat"
		assert (sfpaths.STAGE / mat).exists() or (sfpaths.DATA / mat).exists()
		for index, stem in enumerate((*SKINS, venom)):
			local = 0x891 + palette if stem == venom else 0x873 + palette * 3 + index
			name = f"Design_{shade}_{stem}"
			model = rf"ArcaneConduit\LivingShips\{name}.nif"
			mesh = sfpaths.STAGE / "Meshes" / model
			n = nc.NifFile((mesh.parent / f"Growth_{stem}.nif").read_bytes())
			for tag, block in n.blocks:
				if tag == "BSLightingShaderProperty":
					struct.pack_into("<I",block,0,n.string(mat))
				elif tag == "NiIntegerExtraData" and n.strings[struct.unpack_from("<I",block)[0]]=="MaterialID":
					struct.pack_into("<I",block,4,material_id(mat))
			payload = n.encode()
			if not mesh.exists() or mesh.read_bytes()!=payload:
				mesh.write_bytes(payload)
			edid = "Arc_Growth_" + name
			if stem == venom:
				venom_art.append((local, edid, model))
				continue
			if edid not in doc.by_edid():
				inject_factory_records(doc,[stat(edid,0x01000000+local,model=model)])
			assert doc.by_edid()[edid].form_id & 0xfff == local
	unity_eggs(doc)
	for local, edid, model in venom_art:
		form = (doc.local_prefix() << 24) | local
		existing = doc.by_edid().get(edid)
		if existing is None:
			assert all(r.form_id != form for r in doc.iter_records()), hex(form)
			doc.inject_records([stat(edid, form, model=model)])
		else:
			assert existing.form_id == form and existing.sub(b"MODL").rstrip(b"\0").decode() == model
	dest = doc.save(args.out)
	errs = validate_plugin(dest)
	print(f"staged {dest} ({dest.stat().st_size} bytes), added {added}; validate: {errs or 'ok'}")
	return 1 if any(not err.startswith("[walked ") for err in errs) else 0


if __name__ == "__main__":
	raise SystemExit(main())
