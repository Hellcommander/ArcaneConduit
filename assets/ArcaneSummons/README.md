# Flux summons

Source geometry is authored in sculpt.py from the Flux turret and stone golem references listed in references.json. Each stone, track segment and lens section belongs to one rigid joint. Meshes face Blender -Y. Preview placement is applied after individual GLB export. To preview an action in ArcaneSummons.blend, solo its NLA track. The clips are new 3D interpretations and use a 30 fps timeline.

Clay follows the stone sheet's proportions with original kiln ceramics and a spiral seal. Iron uses the steel sprite sheet's helmet, shoulder plates and narrow waist. Variants.blend contains both editable skins. Their matching skeletons share the stone rig in game. Summon Clay Golem uses 88 percent scale and 390 base health. Forge Iron Sentinel and Iron Thrall use the same full scale iron skin with 590 base health. The two variants use NPC skin overrides on the common race and keep the existing fallback when their records are unavailable.

Summon Treant and Awaken Tree use Arc_NPC_FluxTreant at normal scale with 450 base health. The bark, leaves, branching crown and roots use the shared construct skeleton. Treant Form remains a separate field effect. Without the optional Treant record, both summons still use the Mycohydra Strider. Test both spells together and confirm that each actor retires independently. Check the native log for the spell ID followed by Arc_NPC_FluxTreant and a distinct ticket.

## Additional summon actors

The package step combines the base records with Animated Construct, Death Knight, Skeleton Warrior, Crystal Skeleton, Ghoul, Lesser Demon, Bone Golem and Bone Specter Golem. See ../ArcaneConstructs/README.md for the asset rebuild, spell scales and test scenarios. The final archives are in Build/FluxConstruct/Combined/Data. Build/FluxSummons/Data remains the five-model baseline. Use the final FluxSummons-MO2.zip for the integrated test. This contains the full MadScience build from the shared workspace, which can include unrelated development changes.

## Rebuild

Run in the Starfield root. Set $blender to Blender 5.2 with Void SFG Bridge. The bridge requires writable addon metadata. The first build used BLENDER_USER_SCRIPTS pointing to Build/FluxBases/scripts.

```powershell
$d='ArcaneConduit/assets/ArcaneSummons'
python "$d/variants.py" # imports sculpt.py to rebuild the original pair too
& $blender -b --factory-startup --python-exit-code 1 -P "$d/rig.py"
python "$d/parts.py"
python Tools/unity2sf/unity2sf.py convert Build/FluxSummons/input/FluxTurret.glb --mod FluxSummons --out Build/FluxSummons/Data --no-collision
python Tools/unity2sf/unity2sf.py convert "$d/ArcaneStoneGolem.glb" --mod FluxGolemBake --out Build/FluxSummons/Bake --no-collision
& $blender -b --factory-startup --disable-autoexec --python-exit-code 1 -P "$d/actor.py"
& $blender -b --factory-startup --python-exit-code 1 -P "$d/rig.py" -- --variants
foreach ($m in 'FluxClayGolem','FluxIronGolem') {
    & $blender -b --factory-startup --disable-autoexec --python-exit-code 1 -P "$d/actor.py" -- --variant $m
    python Tools/unity2sf/unity2sf.py convert "$d/$($m.Replace('Flux','Arcane')).glb" --mod FluxGolemBake --out Build/FluxSummons/Bake --no-collision
}
python "$d/treant.py"
& $blender -b --factory-startup --python-exit-code 1 -P "$d/rig.py" -- --tree
& $blender -b --factory-startup --disable-autoexec --python-exit-code 1 -P "$d/actor.py" -- --variant FluxTreant
python Tools/unity2sf/unity2sf.py convert "$d/ArcaneTreant.glb" --mod FluxGolemBake --out Build/FluxSummons/Bake --no-collision
python "$d/stage.py"
```

Build MadScience with xmake from SFCoreFixes. Keep both XSE install path variables unset. The plugin uses Arc_Hazd_FluxSentryBody only for Arc_Spell_FluxDeployTurret. The three BSGeometry nodes must retain their identity transforms and numbered order. The native runtime animates the upper two nodes. The static NIF exporter does not include the GLB actions. Without the companion ESM the generic device model is used. No edits to the live game are made by these steps.

The golem requires sf_animation_io and Void SFG Bridge. Use the installed ArcaneConduit.esm and Burrowback animation metadata as build inputs. The rig has 20 bones with 15 weighted joints. Its 15 motion files supply 102 graph slots using the QuadrupedC land graph. Additive-only tracks are excluded. Hit, dodge and stagger share a reaction. Power attacks use the casting pose. The event frames are retimed before rebuilding the animation offsets. Stone Golem uses full scale. Summon Stone Warrior uses 92 percent scale. Both retain the mech fallback if the optional NPC record is absent.

After compiling MadScience and staging Build/Data/Scripts/arc_summonactor.pex from ArcaneConduit/Papyrus/Source/arc_summonactor.psc, run python "$d/package.py" to check the records, archives and animation data and produce both ZIPs. FluxSummons-MO2.zip contains the complete staged MadScience.dll and must win the file conflict with the existing DLL for this test. Use the existing Arcane Conduit and SFSE setup. Enable FluxSummons.esm in the test profile and check each summon, pathing, attack timing, retirement, concurrent deployments and the turret. These are offline builds until playtested.

## Optional motion previews

The package build needs no animation renders. Run preview.py with --tree for a single sample. The optional full sequence uses two CPU render threads, no persistent render cache and a separate low_load output folder. Only run gif.py after all 60 frames have completed.

```powershell
& $blender -b --factory-startup --python-exit-code 1 -P "$d/preview.py" -- --full-preview --tree
python "$d/gif.py" --tree
& $blender -b --factory-startup --python-exit-code 1 -P "$d/preview.py" -- --full-preview --variants
python "$d/gif.py" --variants
& $blender -b --factory-startup --python-exit-code 1 -P "$d/preview.py" -- --full-preview
python "$d/gif.py"
```
