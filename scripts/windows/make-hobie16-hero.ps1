# Hobie 16 rebuild, game wiring (docs/hobie16-11). Windows twin of scripts/make-hobie16-hero.sh: builds the rebuild's model
# (Tools/shipkit/hobie16/build_hobie16.py), cuts it into the game's parts (export_game_hobie16.py ->
# Artifacts\models\SM_Hobie16Hero_*.fbx and Hobie16Hero_sockets.json) and imports them to /Game/Boats/Hobie16Hero
# (scripts/import_boats.py hobie16hero). Build the editor and run make_materials.py first (the boat library).
# Usage: scripts\windows\make-hobie16-hero.ps1 [-Rebuild] [-NoImport]
#   -Rebuild: build the .blend again even when it exists (it takes about 1 min). Blender: $env:BLENDER, else the newest
#   under C:\Program Files\Blender Foundation.
param(
	[switch]$Rebuild,
	[switch]$NoImport
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Models = Join-Path $Artifacts 'models'
$Build = Join-Path $Artifacts 'hobie16-build'
New-Item -ItemType Directory -Force -Path $Models, $Build | Out-Null
$Src = Join-Path $RepoRoot 'Tools\shipkit\hobie16'
$Blender = if ($env:BLENDER) { $env:BLENDER } else { (Get-ChildItem 'C:\Program Files\Blender Foundation\*\blender.exe' | Sort-Object FullName | Select-Object -Last 1).FullName }
function Run-Blender([string]$Script, [string]$ScriptArgs, [string]$Log, [string]$Prefix) {
	$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$Src\$Script`" -- $ScriptArgs" (Join-Path $Artifacts $Log) | Select-Object -Last 1
	if ($C -ne 0) { throw "Blender $Script failed; see Artifacts\$Log" }
	Select-String -Path (Join-Path $Artifacts $Log) -Pattern "^$Prefix" | ForEach-Object { $_.Line }
}
if ($Rebuild -or -not (Test-Path (Join-Path $Build 'hobie16.blend'))) { Run-Blender 'build_hobie16.py' "`"$Build`"" 'blender-hobie16.log' 'H16:' }
Run-Blender 'export_game_hobie16.py' "`"$Build`" `"$Models`"" 'blender-hobie16hero.log' 'Hobie16Hero:'
if ($NoImport) { exit 0 }
& (Join-Path $PSScriptRoot 'run-python.ps1') -Script import_boats.py -ScriptArgs 'hobie16hero'
exit $LASTEXITCODE
