# Lagoon 42 rebuild, game wiring (docs/lagoon42-14). Windows twin of scripts/make-lagoon42-hero.sh: builds the rebuild's model
# (Tools/shipkit/lagoon42/build_lagoon42.py), cuts it into the game's parts (export_game_lagoon42.py ->
# Artifacts\models\SM_Lagoon42Hero_*.fbx and Lagoon42Hero_sockets.json) and imports them to /Game/Boats/Lagoon42Hero
# (scripts/import_boats.py lagoon42hero). Build the editor and run make_materials.py first (the boat library).
# Usage: scripts\windows\make-lagoon42-hero.ps1 [-Rebuild] [-NoImport]
#   -Rebuild: build the .blend again even when it exists (several minutes). Blender: $env:BLENDER, else the newest
#   under C:\Program Files\Blender Foundation.
param(
	[switch]$Rebuild,
	[switch]$NoImport
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Models = Join-Path $Artifacts 'models'
$Build = Join-Path $Artifacts 'lagoon42-build'
New-Item -ItemType Directory -Force -Path $Models, $Build | Out-Null
$Src = Join-Path $RepoRoot 'Tools\shipkit\lagoon42'
$Blender = if ($env:BLENDER) { $env:BLENDER } else { (Get-ChildItem 'C:\Program Files\Blender Foundation\*\blender.exe' | Sort-Object FullName | Select-Object -Last 1).FullName }
function Run-Blender([string]$Script, [string]$ScriptArgs, [string]$Log, [string]$Prefix) {
	$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$Src\$Script`" -- $ScriptArgs" (Join-Path $Artifacts $Log) | Select-Object -Last 1
	if ($C -ne 0) { throw "Blender $Script failed; see Artifacts\$Log" }
	Select-String -Path (Join-Path $Artifacts $Log) -Pattern "^$Prefix" | ForEach-Object { $_.Line }
}
if ($Rebuild -or -not (Test-Path (Join-Path $Build 'lagoon42.blend'))) { Run-Blender 'build_lagoon42.py' "`"$Build`"" 'blender-lagoon42.log' 'Lagoon 42:' }
Run-Blender 'export_game_lagoon42.py' "`"$Build`" `"$Models`"" 'blender-lagoon42hero.log' 'Lagoon42Hero:'
if ($NoImport) { exit 0 }
& (Join-Path $PSScriptRoot 'run-python.ps1') -Script import_boats.py -ScriptArgs 'lagoon42hero'
exit $LASTEXITCODE
