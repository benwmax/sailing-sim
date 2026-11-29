# Moth slice 9, game import (docs/moth-13). Windows twin of scripts/make-moth.sh: builds the hydrofoil moth
# (Tools/shipkit/moth/build_moth.py), her far-off copies (light_moth.py), cuts both into the game's parts
# (export_game_moth.py -> Artifacts\models\SM_Moth_*.fbx, SM_Moth_*_Light.fbx and Moth_sockets.json) and imports them to
# /Game/Boats/Moth (scripts/import_boats.py moth). Build the editor and run make_materials.py first (the boat library).
# Usage: scripts\windows\make-moth.ps1 [-Rebuild] [-NoImport] [-DryExport]
#   -Rebuild: build the .blend and its light copy again even when they exist (about 8 min together).
#   -DryExport: check the parts, twins and sockets without writing FBX files (then stops).
#   Python: $env:BPY, a python with the bpy module, numpy and scipy (the frigate's D:\dev\frigate\venv has them), else
#   that venv.
param(
	[switch]$Rebuild,
	[switch]$NoImport,
	[switch]$DryExport
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Models = Join-Path $Artifacts 'models'
$Build = Join-Path $Artifacts 'moth-build'
New-Item -ItemType Directory -Force -Path $Models, $Build | Out-Null
$Src = Join-Path $RepoRoot 'Tools\shipkit\moth'
$Bpy = if ($env:BPY) { $env:BPY } else { 'D:\dev\frigate\venv\Scripts\python.exe' }
if (-not (Test-Path $Bpy)) { throw "No python with bpy at $Bpy; set `$env:BPY" }
function Run-Bpy([string]$Script, [string]$ScriptArgs, [string]$Log) {
	$C = Invoke-Tool $Bpy "-I `"$Src\$Script`" -- $ScriptArgs" (Join-Path $Artifacts $Log) | Select-Object -Last 1
	if ($C -ne 0) { throw "$Script failed; see Artifacts\$Log" }
	Select-String -Path (Join-Path $Artifacts $Log) -Pattern '^(Moth|MothGame|Light)' | ForEach-Object { $_.Line }
}
if ($Rebuild -or -not (Test-Path (Join-Path $Build 'light.json'))) {
	Run-Bpy 'build_moth.py' "`"$Build`"" 'moth-build.log'
	Run-Bpy 'light_moth.py' "`"$Build`"" 'moth-light.log'
}
if ($DryExport) { Run-Bpy 'export_game_moth.py' "`"$Build`" `"$Models`" --dry" 'moth-export.log'; exit 0 }
Run-Bpy 'export_game_moth.py' "`"$Build`" `"$Models`"" 'moth-export.log'
if ($NoImport) { exit 0 }
& (Join-Path $PSScriptRoot 'run-python.ps1') -Script import_boats.py -ScriptArgs 'moth'
exit $LASTEXITCODE
