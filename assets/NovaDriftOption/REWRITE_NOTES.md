# Rework notes

1. Soft-load when `bEnabled=1` — do not re-import biometal hulls from this pack.
   MadScience `ShipWeaponPowers` `[NovaDriftOption]` is the live flag.
2. Optional BA2: `ArcaneConduitLivingWeapons - Main/Textures.ba2`.
3. Rename Data texture folder off `NovaDrift` for release branding if desired.
4. Ships stay in the main biometal / Transcendence import — do not merge ship
   GLBs back into this option. `bRegisterShips` is forced off.
