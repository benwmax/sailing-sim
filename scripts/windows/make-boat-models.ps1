# Regenerates the boat models on Windows. Windows twin of scripts/make-boat-models.sh: exports the physics geometry
# (Tools/BoatExport, standalone C++, built with MSVC), builds the models in Blender headless (Tools/blender/build_*.py ->
# Artifacts\models\*.fbx), then imports them with scripts/import_boats.py. Build the editor first.
# Usage: scripts\windows\make-boat-models.ps1 [-Parts fleet,j22,gear,berthed,maxi,bluebonnet] [-Fleet Sunfish,Catalina30] [-NoImport]
#   -Parts: what to rebuild (default: all). -Fleet narrows the fleet to some classes. maxi: the prologue's hero maxi
#   (Tools/boats/maxi/build_maxi.py; no physics export, her hull is the sections).
#   bluebonnet: our 1937 J-Class (J-Class 14): her shipkit build (Tools/shipkit/jclass/build_jclass.py, made again only when
#   a source there is newer than Artifacts\jclass-build\jclass.blend; -RebuildJClass forces it) and its game parts
#   (export_game.py).
#   Blender: $env:BLENDER, else the newest under C:\Program Files\Blender Foundation.
#   HR69: as make-boat-models.sh --hr69, Blender writes fixed fallbacks for her dense parts (Tools/blender/hr69_fallback_lods.py,
#   <name>_LOD0.fbx; $env:HR69_LOD0_ONLY="SM_a SM_b" limits them), the import takes them as LOD0 and an editor run
#   (scripts/import_hr69_hires.py) adds the full meshes as the Nanite hi-res source: docs/hr69/README.md.
param(
	[string[]]$Parts = @('fleet', 'j22', 'gear', 'berthed', 'maxi', 'bluebonnet'),
	[string[]]$Fleet = @('Sunfish', 'ILCA7', 'Catalina22', 'Catalina30', 'Hobie16', 'Corsair880', 'Lagoon42', 'HR69'),
	[switch]$NoImport,
	[switch]$RebuildJClass
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Parts = @($Parts | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Fleet = @($Fleet | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
$Models = Join-Path $Artifacts 'models'
New-Item -ItemType Directory -Force -Path $Models | Out-Null

# The exporter: SailingPhysics + Tools/BoatExport/main.cpp, with MSVC from the newest Visual Studio.
$VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$Vs = & $VsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$VcVars = Join-Path $Vs 'VC\Auxiliary\Build\vcvars64.bat'
$Src = Join-Path $RepoRoot 'Source\SailingPhysics'
$Cpp = (Get-ChildItem (Join-Path $Src 'Private\*.cpp') | Where-Object { $_.Name -ne 'SailingPhysicsModule.cpp' } | ForEach-Object { "`"$($_.FullName)`"" }) -join ' '
$Exe = Join-Path $Artifacts 'boat-export.exe'
$Obj = Join-Path $Artifacts 'boat-export-obj'
New-Item -ItemType Directory -Force -Path $Obj | Out-Null
$Cl = "cl /nologo /std:c++17 /O2 /EHsc /W3 /I`"$Src\Public`" $Cpp `"$RepoRoot\Tools\BoatExport\main.cpp`" /Fo`"$Obj/`" /Fe`"$Exe`""
$Code = Invoke-Tool $env:ComSpec "/d /s /c `"`"$VcVars`" >nul && $Cl`"" (Join-Path $Artifacts 'boat-export-build.log') | Select-Object -Last 1
if (-not (Test-Path $Exe)) { throw "boat-export did not build; see Artifacts\boat-export-build.log" }

$Blender = if ($env:BLENDER) { $env:BLENDER } else { (Get-ChildItem 'C:\Program Files\Blender Foundation\*\blender.exe' | Sort-Object FullName | Select-Object -Last 1).FullName }
function Run-Blender([string]$Script, [string]$ScriptArgs, [string]$Log) {
	$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$RepoRoot\Tools\blender\$Script`" -- $ScriptArgs" (Join-Path $Artifacts $Log) | Select-Object -Last 1
	if ($C -ne 0) { throw "Blender $Script failed; see Artifacts\$Log" }
}
function Export-Boat([string]$Key) {
	& $Exe $Key (Join-Path $Models "$Key.json")
	if ($LASTEXITCODE -ne 0) { throw "boat-export $Key failed" }
}

if ($Parts -contains 'j22' -or $Parts -contains 'berthed') { Export-Boat 'j22' }
if ($Parts -contains 'j22') {
	Run-Blender 'build_j22.py' "`"$Models\j22.json`" `"$Models`"" 'blender-j22.log'
	Run-Blender 'build_crew.py' "`"$Models`"" 'blender-crew.log'
}
if ($Parts -contains 'gear') { Run-Blender 'build_crew_gear.py' "`"$Models`"" 'blender-gear.log' }
$Keys = @{ Sunfish = 'sunfish'; ILCA7 = 'ilca7'; Catalina22 = 'catalina22'; Catalina30 = 'catalina30'; Hobie16 = 'hobie16'; Corsair880 = 'corsair880'; Lagoon42 = 'lagoon42'; HR69 = 'hr69' }
if ($Parts -contains 'fleet') {
	foreach ($Tag in $Fleet) {
		Export-Boat $Keys[$Tag]
		if ($Tag -eq 'Lagoon42') {
			$Layout = Join-Path $RepoRoot 'Tools\shipkit\lagoon42'
			$Stage = Join-Path $Artifacts 'lagoon42-build'
			New-Item -ItemType Directory -Force -Path $Stage | Out-Null
			$Code = Invoke-Tool $Blender "-b --factory-startup --python-exit-code 1 -P `"$Layout\build_lagoon42.py`" -- `"$Stage`"" (Join-Path $Artifacts 'blender-Lagoon42.log') | Select-Object -Last 1
			if ($Code -ne 0) { throw "Lagoon 42 build failed" }
			$Code = Invoke-Tool $Blender "-b --factory-startup `"$Stage\lagoon42.blend`" --python-exit-code 1 -P `"$RepoRoot\Tools\shipkit\leopard45\build_leopard45.py`" -- `"$Models`" `"$RepoRoot\Content\TerrainData\Ships\Leopard45.walk`"" (Join-Path $Artifacts 'blender-Lagoon42-export.log') | Select-Object -Last 1
			if ($Code -ne 0) { throw "Lagoon 42 export failed" }
			continue
		}
		Run-Blender 'build_fleet.py' "`"$Models\$($Keys[$Tag]).json`" $Tag `"$Models`"" "blender-$Tag.log"
		Select-String -Path (Join-Path $Artifacts "blender-$Tag.log") -Pattern "^$($Tag): LOA" | ForEach-Object { $_.Line }
		if ($Tag -eq 'HR69') {
			# The dense parts' fixed fallbacks (a seedless collapse, the same every build). --python-exit-code: a failed
			# script must fail the build here, or the importer would fall back to Nanite's own simplifier.
			$C = Invoke-Tool $Blender "-b --factory-startup -noaudio --python-exit-code 1 -P `"$RepoRoot\Tools\blender\hr69_fallback_lods.py`" -- `"$Models`" $env:HR69_LOD0_ONLY" (Join-Path $Artifacts 'blender-hr69-lod0.log') | Select-Object -Last 1
			if ($C -ne 0) { throw "Blender hr69_fallback_lods.py failed; see Artifacts\blender-hr69-lod0.log" }
			Select-String -Path (Join-Path $Artifacts 'blender-hr69-lod0.log') -Pattern '^HR69 LOD0' | ForEach-Object { $_.Line }
		}
	}
}
if ($Parts -contains 'berthed') {
	foreach ($K in 'catalina22', 'catalina30') { if (-not (Test-Path (Join-Path $Models "$K.json"))) { Export-Boat $K } }
	foreach ($V in 0..5) {
		foreach ($Pair in @(@('J22', 'j22'), @('Catalina22', 'catalina22'), @('Catalina30', 'catalina30'))) {
			Run-Blender 'build_berthed.py' "$($Pair[0]) `"$Models\$($Pair[1]).json`" `"$Models`" $V" "blender-berthed-$($Pair[0])-$V.log"
		}
	}
}
if ($Parts -contains 'maxi') {
	$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$RepoRoot\Tools\boats\maxi\build_maxi.py`" -- `"$Models`"" (Join-Path $Artifacts 'blender-maxi.log') | Select-Object -Last 1
	if ($C -ne 0) { throw "Blender build_maxi.py failed; see Artifacts\blender-maxi.log" }
	Select-String -Path (Join-Path $Artifacts 'blender-maxi.log') -Pattern '^Maxi:' | ForEach-Object { $_.Line }
}
if ($Parts -contains 'bluebonnet') {
	$JBuild = Join-Path $Artifacts 'jclass-build'
	$JSrc = Join-Path $RepoRoot 'Tools\shipkit\jclass'
	$Blend = Join-Path $JBuild 'jclass.blend'
	$Stale = -not (Test-Path $Blend)
	if (-not $Stale) {
		$Built = (Get-Item $Blend).LastWriteTime
		$Stale = [bool](Get-ChildItem $JSrc -File | Where-Object { ($_.Extension -in '.py', '.json') -and ($_.Name -notin 'export_game.py', 'game_bluebonnet.json') -and $_.LastWriteTime -gt $Built })
	}
	if ($RebuildJClass -or $Stale) {
		$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$JSrc\build_jclass.py`" -- `"$JBuild`"" (Join-Path $Artifacts 'blender-jclass.log') | Select-Object -Last 1
		if ($C -ne 0) { throw "Blender build_jclass.py failed; see Artifacts\blender-jclass.log" }
	}
	$C = Invoke-Tool $Blender "-b --factory-startup -noaudio -P `"$JSrc\export_game.py`" -- `"$JBuild`" `"$Models`"" (Join-Path $Artifacts 'blender-bluebonnet.log') | Select-Object -Last 1
	if ($C -ne 0) { throw "Blender export_game.py failed; see Artifacts\blender-bluebonnet.log" }
	Select-String -Path (Join-Path $Artifacts 'blender-bluebonnet.log') -Pattern '^Bluebonnet:' | ForEach-Object { $_.Line }
}
if ($NoImport) { exit 0 }
# import_boats.py, one run per part asked for: `fleet` (generated fleet models), `j22only`, `gearonly`, `dress` (the
# keelboats' berthed dresses). The old single run passed `dress` whenever berthed was asked for, and that branch
# imports only what its flags name, so `-Parts j22,berthed` (and the default, every part) never re-imported the J/22.
$Runs = @()
if ($Parts -contains 'fleet') {
    # (-Fleet HR69 alone: the Veyrholm 69's own import, her cabin and glazing with her)
    if ($PSBoundParameters.ContainsKey('Fleet') -and $Fleet.Count -eq 1 -and $Fleet[0] -eq 'HR69') { $Runs += 'hr69' }
    else { $Runs += $(if ($PSBoundParameters.ContainsKey('Fleet')) { "fleet only=$($Fleet -join ',')" } else { 'fleet' }) }   # (-Fleet: import just those classes)
}
if ($Parts -contains 'j22') { $Runs += 'j22only' }
if ($Parts -contains 'gear') { $Runs += 'gearonly' }
if ($Parts -contains 'berthed') { $Runs += 'dress' }
if ($Parts -contains 'maxi') { $Runs += 'maxi' }
if ($Parts -contains 'bluebonnet') { $Runs += 'bluebonnet' }
foreach ($R in $Runs) { & (Join-Path $PSScriptRoot 'run-python.ps1') -Script import_boats.py -ScriptArgs $R }
$ImportCode = $LASTEXITCODE
# The 69's full meshes as Nanite's hi-res source, once her parts are imported: an editor with its subsystems (the
# commandlet has no static mesh editor subsystem), -nullrhi, quitting itself when done.
$HR69Imported = ($Parts -contains 'fleet') -and ($Fleet -contains 'HR69')
if ($ImportCode -eq 0 -and $HR69Imported) {
	$Line = Join-Path $RepoRoot 'scripts\import_hr69_hires.py'
	$Log = Join-Path $Artifacts 'import-hr69-hires.log'
	$null = Invoke-Tool $EditorCmd "`"$Project`" -ExecutePythonScript=`"$Line`" -ini:Engine:[ConsoleVariables]:HomeScreen.EnableHomeScreen=0 -nullrhi -unattended -NoCrashReporter -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput" $Log
	Select-String -Path $Log -Pattern 'LogPython: (Error: )?HiRes' | ForEach-Object { $_.Line -replace '^.*LogPython: ', '' }
	if (-not (Select-String -Path $Log -Pattern 'LogPython: HiRes done' -Quiet)) { throw "HR69 hi-res import failed; see Artifacts\import-hr69-hires.log" }
}
exit $ImportCode
