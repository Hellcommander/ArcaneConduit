$ErrorActionPreference='Stop'
$w='Build/ElinConstruct'
$out=(New-Item -ItemType Directory -Force "$w/MagicScripts").FullName;$game=(Resolve-Path 'Data/Scripts/Source').Path;$inputDir=(New-Item -ItemType Directory -Force "$w/MagicSource").FullName;Copy-Item 'ArcaneConduit/Papyrus/Source/arc_summonactor.psc' $inputDir;& './Tools/Papyrus Compiler/PapyrusCompiler.exe' "$inputDir" -all "-import=$inputDir;$game\User;$game\Base;$game" "-output=$out" "-flags=$game\Base\Starfield_Papyrus_Flags.flg" -release -final -optimize
if($LASTEXITCODE){throw 'Magic script compilation failed'}
