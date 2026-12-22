# Use the shared CommonLibSF configuration and SFSE staging rules.
$ErrorActionPreference = 'Stop'
$buildHost = Join-Path $PSScriptRoot '..\..\SFCoreFixes'
if (!(Test-Path -LiteralPath "$buildHost\xmake.lua")) {
    throw 'Expected the SFCoreFixes checkout beside ArcaneConduit.'
}
$xmake = (Get-Command xmake.exe -ErrorAction SilentlyContinue).Source
if (!$xmake) { $xmake = 'D:\tools\xmake\xmake\xmake.exe' }
if (!(Test-Path -LiteralPath $xmake)) { throw 'Install Xmake or add xmake.exe to PATH.' }
Push-Location -LiteralPath $buildHost
try {
    & $xmake build MadScience
    if ($LASTEXITCODE -ne 0) { throw "MadScience build failed ($LASTEXITCODE)" }
    $moduleDir = Join-Path $PSScriptRoot '..\..\Build\Data\SFSE\Plugins\MadScience'
    New-Item -ItemType Directory -Path $moduleDir -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LivingModules.json') -Destination $moduleDir -Force
} finally {
    Pop-Location
}
