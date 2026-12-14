param(
    [string]$Blender='D:/tools/Blender Foundation/Blender 5.0/blender.exe',
    [string]$Texconv='D:/decompilers/DirectXTex/texconv.exe',
    [string]$Scripts='Build/ElinBases/scripts'
)
$ErrorActionPreference='Stop'
function Invoke-SpellBuildStep {
    $parameters=$args[1..($args.Length-1)]
    & $args[0] @parameters
    if ($LASTEXITCODE -ne 0) { throw "Spell build failed in $($args[0])" }
}
Push-Location "$PSScriptRoot/../../.."
$previousScripts=$env:BLENDER_USER_SCRIPTS
$previousThreads=$env:OPENBLAS_NUM_THREADS
try {
    $env:BLENDER_USER_SCRIPTS=(Resolve-Path $Scripts).Path
    $env:OPENBLAS_NUM_THREADS='1'
    $stage='Build/SpellVisuals'
    Invoke-SpellBuildStep python -B "$PSScriptRoot/plan.py"
    Invoke-SpellBuildStep $Blender -b -t 6 --factory-startup --disable-autoexec --python-exit-code 1 -P "$PSScriptRoot/export.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/textures.py" $Texconv
    Invoke-SpellBuildStep python -B ArcaneConduit/tools/bolt_looks.py --visuals "$stage/jobs.json" --output "$stage/Data/SFSE/Plugins/ArcaneConduit_BoltLooks.ini"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/particles.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/casting.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/hazards.py"
    Invoke-SpellBuildStep $Blender -b -t 6 --factory-startup --disable-autoexec --python-exit-code 1 -P "$PSScriptRoot/preview.py"
    Invoke-SpellBuildStep $Blender -b -t 6 --factory-startup --disable-autoexec --python-exit-code 1 -P "$PSScriptRoot/preview.py" -- --world
    Invoke-SpellBuildStep python -B "$PSScriptRoot/verify.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/packed.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/preview_particles.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/reference.py"
    Invoke-SpellBuildStep python -B "$PSScriptRoot/package.py"
} finally {
    $env:BLENDER_USER_SCRIPTS=$previousScripts
    $env:OPENBLAS_NUM_THREADS=$previousThreads
    Pop-Location
}
