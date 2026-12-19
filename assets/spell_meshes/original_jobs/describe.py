from pathlib import Path
import json
g=Path(r'D:\games\Steam\steamapps\common\Starfield')
a=g/'ArcaneConduit'
d=g/'SFCoreFixes/plugins/ArcaneConduit/src'
cat={s['id']:s for s in json.loads((a/'spells/catalog.json').read_text(encoding='utf8'))['spells']}
items=[]
def subject(stem,header,ident,text,axis,mode='fx'):
 file=d/(header+'.h')
 desc=cat[ident]['desc'] if ident else ' '.join(s.strip()[2:].strip() for s in file.read_text(encoding='utf8').splitlines() if s.strip().startswith('// '))[:450]
 items.append(dict(stem=stem,catalog_id=ident,header=file.name,source=desc,axis=axis,mode=mode,seed=78000+len(items),reference=text))
subject('fx_anchor_swing','AnchorSwing',None,'A single spectral anchor hanging vertically, seen almost straight on. Open round suspension eye above a long central shank and a short crossbar, two broad curved upward flukes below. Solid pale sea-glass with a fine luminous-looking seam carved into its edges. The chain attaches separately.','eye up','solid')
subject('fx_flail_core','Flail','Ballandchain','A single massive spherical graviton core, the dense weight at the end of a quantum tether. Nearly round dark heavy mass, recessed curved compression bands converging at one small tether socket at the top. Smooth strained surface as if bent inward by its own gravity. Isolate the ball without the tether.','socket up','solid')
subject('proj_spectral_needle','NeedleShower','NeedleShower','One thin spectral ice needle in its solid phase. A single elongated sharply tapered hexagonal ice splinter pointing up, extremely narrow point, faint pale blue internal frost striations running lengthwise, slightly wider fractured ice base. No shaft fittings.','tip up','solid')
subject('fx_chain_link','ChainTether','Anchorchain','One separate closed elongated oval iron link from an arcane gravitic tether. Large completely open center, consistent solid forged cross section with one narrow inlaid seam. Broad face toward camera. Only one link.','long axis up','solid')
subject('fx_electric_charge','ElectricCharge','ElectricCharge','A single tightly compressed seed of stored lightning, a compact packet of thick braided blue-white electric filaments twisted together and terminating at one discharge point. Solid sculpture of the concentrated capacitor seed phase.','discharge up','solid')
subject('fx_groundburst','Groundburst','Groundburst','A very low circular terrain impact splash of gel, one continuous thin expanding shock front wrapped around a sunken impact center. Sparse outward radial creases, ground contact flat underneath, seen obliquely from above.','ground Z')
subject('proj_arcing_bolt','ArcingBolt',None,'One narrow forward electric filament with short branching forks that open toward the forward tip in a cone. A single continuous jagged line of solidified electricity.','forward tip up')
subject('fx_magnetic_twister','MagneticTwister','MagneticTwister','A compact dust devil of iron filings. Two connected helical ridges of compressed iron fragments spiral around a tight dark core inside a wider circulating envelope.','column up')
subject('fx_mini_twister','MiniTwister','MiniTwister','A short cylindrical wind column, two delicate pale ridges curving upward and curling away at the top, minimal connecting ribs and open air between.','column up')
subject('fx_reflect_energy','ReflectEnergy','ReflectEnergy','A single thin reaction membrane with a shallow inward dimple at the center and a concentric wave returning outward. Tilted to show its wafer-thin edge.','front normal')
subject('fx_shadow_vortex','ShadowVortex','ShadowVortex','A dark rotating singularity, wide flat curling ribbons of near-black mist sinking into one deep circular central well. View from slightly above.','opening up')
subject('fx_shrinkwarp','Shrinkwarp','Shrinkwarp','A short hollow directional warp tunnel whose continuous rippled walls squeeze down toward one narrow exit. Both ends open. Oblique view through the passage.','travel axis')
subject('fx_storm','Storm','Storm','A small localized thunderhead, one compact suspended bank of dense billowing cloud, a flattened dark underside with a swollen anvil crown.','cloud up')
subject('fx_catch_projectile','CatchProjectile','CatchProjectile','A single smooth hollow spherical stasis bubble wrapped around a small slit-like micro-rift, a recessed circular mouth where an incoming round is held. Thin mist shell with radial taut folds.','mouth toward viewer')
subject('fx_surface_ride','SurfaceRide',None,'An extremely thin contact ripple hugging a flat surface, swept back into a low directional wake with a raised leading edge. A neutral layer beneath the moving spell.','normal up')
Path('references.json').write_text(json.dumps(items,indent=2,ensure_ascii=False),encoding='utf8')
