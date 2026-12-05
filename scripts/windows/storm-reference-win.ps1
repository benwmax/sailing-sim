# docs/storm-reference/: the storm reference set on the PC (twin of scripts/storm-reference.sh). The eight views in
# scripts\storm-reference-views.txt on each tier of the packaged Windows game: per view and tier a measured run (every
# frame's time, GPU slices, a still), a 10 s clip, and the night view's held strike still.
# Usage: scripts\windows\storm-reference-win.ps1 [-Label main-8eddba2] [-Tiers Medium,High,Ultra] [-ResX 1920 -ResY 1080]
#   -Seconds 12 measured; -Only a,b just those views; -NoClips stills and frame times only; -ClipSeconds 10 -ClipFps 30;
#   -Extra "..." more game arguments for every run (a switch to compare, e.g. -Extra '-SailingNoChurn': quoted, or PowerShell reads it as a parameter name); -Package as bench-win.ps1.
# Writes Artifacts\storm-reference\<Label>\ (stills, clips as .mp4 when ffmpeg is on the PATH, else the frames folder
# zipped, frames, summary.csv/.md, sheet.jpg) for the inputs branch: Inputs/bench/storm-reference-<label>/pc/.
param(
	[string]$Label = '',
	[string[]]$Tiers = @('Medium', 'High', 'Ultra'),
	[int]$Seconds = 12,
	[int]$ResX = 1920,
	[int]$ResY = 1080,
	[string]$Only = '',
	[switch]$NoClips,
	[int]$ClipSeconds = 10,
	[int]$ClipFps = 30,
	[string]$Extra = '',
	[string]$Package = ''
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Tiers = @($Tiers | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $Label) { $Label = (git -C $RepoRoot rev-parse --short HEAD).Trim() }
$Out = Join-Path $Artifacts "storm-reference\$Label"
foreach ($D in 'stills', 'clips', 'frames') { New-Item -ItemType Directory -Force -Path (Join-Path $Out $D) | Out-Null }
$Picked = @($Only -split ',' | Where-Object { $_ })

$Views = [ordered]@{}
foreach ($Line in Get-Content (Join-Path $RepoRoot 'scripts\storm-reference-views.txt')) {
	if (-not $Line.Trim() -or $Line.StartsWith('#')) { continue }
	$Name, $ViewArgs = $Line -split '\|', 2
	if ($Picked -and $Picked -notcontains $Name) { continue }
	$Views[$Name] = $ViewArgs
}
Write-Host "Storm reference set '$Label': $($Views.Count) views x $($Tiers -join ', ')"
$Game = Resolve-PackagedGame $Package
$BenchDirs = Get-SavedDirs (Split-Path $Game) | ForEach-Object { Join-Path $_ 'Bench' }
$Ffmpeg = Get-Command ffmpeg -ErrorAction SilentlyContinue

function Find-Bench([string]$File) {
	foreach ($B in $BenchDirs) { $P = Join-Path $B $File; if (Test-Path $P) { return $P } }
	return $null
}

foreach ($Q in $Tiers) {
	foreach ($Name in $Views.Keys) {
		$VArgs = $Views[$Name]
		$Shot = "$Name-$($Q.ToLower())"
		# High at full resolution, as the Mac's gate pins it (docs/bench-fullres/), so the two compare.
		$Pin = if ($Q -eq 'High') { ' -SailingScreenPct=100' } else { '' }
		# Measured: every frame's time from the start (-SailingBenchTrace) and the bench's still.
		$BenchJson = Join-Path $Artifacts 'bench.json'
		Remove-Item -Force -ErrorAction SilentlyContinue $BenchJson
		& (Join-Path $PSScriptRoot 'bench-win.ps1') -Seconds $Seconds -ResX $ResX -ResY $ResY -Quality $Q -Shot $Shot `
			-GameArgs "$VArgs -SailingBenchTrace$Pin $Extra" -Demo -Package $Package | Out-Null
		if (Test-Path $BenchJson) {
			Copy-Item -Force $BenchJson (Join-Path $Out "frames\$Shot.bench.json")
			$Trace = Find-Bench "$Shot.frames.csv"
			if ($Trace) { Copy-Item -Force $Trace (Join-Path $Out "frames\$Shot.frames.csv") }
			$B = Get-Content -Raw $BenchJson | ConvertFrom-Json
			Write-Host ("{0,-22} {1,-6} {2,6} fps  p99 {3} ms" -f $Name, $Q, $B.avg_fps, $B.p99_ms)
		} else {
			Write-Host ("{0,-22} {1,-6} no result (see Artifacts\bench.log)" -f $Name, $Q) -ForegroundColor Red
		}
		$Png = Join-Path $Artifacts "$Shot.png"
		if (Test-Path $Png) { Copy-Item -Force $Png (Join-Path $Out "stills\$Shot.png") }
		if ($Name -eq 'night-strike') {
			# The strike held at half a flash for the still (-SailingFlashHold, docs/lightning-comfort/).
			$FShot = "night-strike-flash-$($Q.ToLower())"
			& (Join-Path $PSScriptRoot 'bench-win.ps1') -Seconds 4 -ResX $ResX -ResY $ResY -Quality $Q -Shot $FShot `
				-GameArgs "$VArgs -SailingFlashHold=0.5 $Extra" -Demo -Package $Package | Out-Null
			$FPng = Join-Path $Artifacts "$FShot.png"
			if (Test-Path $FPng) { Copy-Item -Force $FPng (Join-Path $Out "stills\$FShot.png") }
		}
		if ($NoClips) { continue }
		# The clip: the film mode's fixed step (-benchmark -fps), a frame every 1/ClipFps s of game time, at 1280x720.
		$Interval = [string](1.0 / $ClipFps)
		& (Join-Path $PSScriptRoot 'bench-win.ps1') -Seconds $ClipSeconds -ResX 1280 -ResY 720 -Quality $Q -Shot "$Shot-clip" -Record $ClipSeconds `
			-GameArgs "$VArgs -benchmark -fps=$ClipFps -SailingRecordInterval=$Interval -SailingBenchWarmup=3 $Extra" -Demo -Package $Package | Out-Null
		$Rec = $BenchDirs | ForEach-Object { Join-Path $_ 'rec' } | Where-Object { Test-Path $_ } | Select-Object -First 1
		if ($Rec) {
			$N = @(Get-ChildItem (Join-Path $Rec 'frame_*.png')).Count
			if ($Ffmpeg) {
				& $Ffmpeg.Source -loglevel error -y -framerate $ClipFps -i (Join-Path $Rec 'frame_%04d.png') -c:v libx264 -pix_fmt yuv420p -crf 18 (Join-Path $Out "clips\$Shot.mp4")
				Write-Host "$Name $Q`: clip of $N frames"
			} else {
				Compress-Archive -Force -Path (Join-Path $Rec 'frame_*.png') -DestinationPath (Join-Path $Out "clips\$Shot-frames.zip")
				Write-Host "$Name $Q`: $N frames zipped (no ffmpeg on the PATH)" -ForegroundColor Yellow
			}
			Remove-Item -Recurse -Force $Rec
		} else {
			Write-Host "$Name $Q`: no clip frames" -ForegroundColor Red
		}
	}
}

$Py = Get-Command python -ErrorAction SilentlyContinue
if (-not $Py) { $Py = Get-Command py -ErrorAction SilentlyContinue }
if ($Py) {
	& $Py.Source -I (Join-Path $RepoRoot 'scripts\storm_reference.py') summary $Out --machine pc
	& $Py.Source -I (Join-Path $RepoRoot 'scripts\storm_reference.py') sheet $Out
} else {
	Write-Host 'No python on the PATH: run scripts\storm_reference.py summary and sheet on the folder elsewhere' -ForegroundColor Yellow
}
Write-Host "Storm reference set: $Out"
