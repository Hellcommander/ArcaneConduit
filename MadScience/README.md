# MadScience native runtime

ArcaneConduit owns the gameplay code compiled into MadScience.dll. Edit MadScience.ini and plugins/ArcaneConduit configuration and templates here too.

| Location | Purpose |
| --- | --- |
| src/main.cpp | SFSE entry point |
| src | Dynamic forms, actor values, sidecars, assembly and Magitech |
| plugins/ArcaneConduit/src | Spell Grid, component editor backend, casting and weapon crafting |
| plugins | Combat shields, dual wielding and the other gameplay modules |
| test and plugins/*/tests | Offline regression tests |
| xmake.lua | MadScience target included by the SFCoreFixes build host |

Keep ArcaneConduit, SFCoreFixes and SFMAG as sibling checkouts in the Starfield folder. SFCoreFixes supplies engine fixes, shared utilities, CommonLibSF, zlib, other module INIs and data. SFMAG supplies the JSON headers.

Run `./MadScience/build.ps1` in PowerShell from ArcaneConduit. The equivalent command from SFCoreFixes is `xmake build MadScience`. The build writes `Build/Data/SFSE/Plugins/MadScience.dll` under the game folder. Installation is a separate step through `tools/install_build.py` in the game folder.

Keep changes to both repositories together. The old source paths in SFCoreFixes have been retired. Restoring duplicate copies into its engine source glob will cause duplicate definitions.

## Offline tests

From a Visual Studio x64 developer shell in ArcaneConduit, run
`python MadScience/test/run_native.py`. It builds into a temporary directory and
checks the installed spell pack. Pass `--db PATH` to test a staged SpellDB directory.

## License and credits

The project source is licensed under [GPL-3.0-or-later](LICENSE) WITH the
[Modding Exception and GPL-3.0 Linking Exception (with Corresponding Source)](EXCEPTIONS),
using the same exception terms as [CommonLibSF](https://github.com/libxse/commonlibsf).
For these exceptions, the Modded Code is Starfield and its variants, and the
Modding Libraries include SFSE.

See [credits](CREDITS.md) for attributions. When distributing MadScience.dll,
provide the Corresponding Source, including the matching SFCoreFixes and
ArcaneConduit revisions.

Private keys used to pack or unpack the mods' sound archives are excluded
from the source release.
