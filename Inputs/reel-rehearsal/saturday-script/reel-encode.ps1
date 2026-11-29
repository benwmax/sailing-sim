# Nov 28 (Bean: "auto encode reels"): encode one reel take's PNG frames to a 10-bit 4:4:4 HEVC master beside its folder,
# check it, and only then (unless -KeepPngs, or the take matches -Protect) delete that take's PNGs.
#   reel-encode.ps1 -Take D:\dev\reel\<set>\<take> [-KeepPngs] [-Protect 'P1-*'] [-Log <csv>] [-DeleteIfVerified]
# Encode: ffmpeg libx265 -pix_fmt yuv444p10le -crf 6 -preset medium -tag:v hvc1 (crf 12 slow missed SSIM 0.995 on R13 and ran
# 0.39 fps; crf 6 medium: SSIM 0.9958+ at 1 fps, 17x smaller than the PNGs), to <set>\<take>.mp4, at the take's own
# rate (1 / -SailingRecordInterval from its args.txt; time-lapse takes, interval 0.05 s or more, play at 30 fps).
# Checks: the video's decoded frame count equals the PNG count, and SSIM >= 0.995 on 10 evenly spaced frames against their
# PNGs (both as yuv444p10le). On a pass the take keeps frames-manifest.txt (every frame name, sha256 of the first and
# last, the SSIMs, sizes) and its rec\ folder is removed with -LiteralPath; on a fail the PNGs stay and it says FAIL.
# -DeleteIfVerified: no encode; delete only when the .mp4 is there and frames-manifest.txt says PASS (a later OK).
# Single-frame takes (stills) are left as they are. Uses only the ffmpeg/ffprobe already on the PC.
param([Parameter(Mandatory)][string]$Take, [switch]$KeepPngs, [string[]]$Protect = @('P1-*'), [string]$Log = '', [switch]$DeleteIfVerified, [double]$MinSsim = 0.995, [int]$Crf = 6, [string]$Preset = 'medium')
$ErrorActionPreference = 'Stop'
$Take = (Resolve-Path -LiteralPath $Take).Path.TrimEnd('\')
if (-not $Take.StartsWith('D:\dev\reel\')) { throw "not a reel take: $Take" }
$name = Split-Path $Take -Leaf; $rec = Join-Path $Take 'rec'; $mp4 = "$Take.mp4"; $man = Join-Path $Take 'frames-manifest.txt'
function Row([string]$state, [int]$n, [double]$fps, [double]$gbBefore, [double]$gbAfter, [double]$ssimMin, [string]$note) {
	$line = '{0},{1},{2},{3},{4:F2},{5:F3},{6:F4},{7},{8}' -f (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'), $name, $state, $n, $fps, $gbBefore, $ssimMin, $gbAfter, $note
	if ($Log) { if (-not (Test-Path $Log)) { Set-Content $Log 'time,take,state,frames,fps,png_gb,ssim_min,gb_after,note' }; Add-Content $Log $line }
	$line
}
$protected = @($Protect | Where-Object { $name -like $_ }).Count -gt 0
if (-not (Test-Path -LiteralPath $rec)) { return (Row 'NO-REC' 0 0 0 0 0 'no rec folder (already removed?)') }
$pngs = @(Get-ChildItem -LiteralPath $rec -Filter 'frame_*.png' -File | Sort-Object Name)
$n = $pngs.Count; $gb = ($pngs | Measure-Object Length -Sum).Sum / 1GB
if ($n -lt 2) { return (Row 'STILL' $n 0 $gb $gb 0 'single frame: left as is') }
if ($DeleteIfVerified) {
	if ($protected) { return (Row 'KEPT' $n 0 $gb $gb 0 'protected: PNGs kept') }
	if (-not (Test-Path -LiteralPath $mp4) -or -not (Select-String -LiteralPath $man -Pattern '^result: PASS' -Quiet -ErrorAction SilentlyContinue)) { return (Row 'NOT-VERIFIED' $n 0 $gb $gb 0 'no PASS manifest: PNGs kept') }
	Remove-Item -LiteralPath $rec -Recurse -Force
	return (Row 'DELETED' $n 0 $gb ((Get-Item -LiteralPath $mp4).Length / 1GB) 0 "rec removed: $(-not (Test-Path -LiteralPath $rec))")
}
# Rate from the take's own args.
$iv = 0.0166667; $a = Join-Path $Take 'args.txt'
if (Test-Path -LiteralPath $a) { $m = [regex]::Match((Get-Content -LiteralPath $a -Raw), 'SailingRecordInterval=([0-9.]+)'); if ($m.Success) { $iv = [double]$m.Groups[1].Value } }
$fps = if ($iv -ge 0.05) { 30 } else { [math]::Round(1 / $iv) }
$first = $pngs[0].Name; $pat = Join-Path $rec ($first -replace '\d+\.png$', ('%0' + ($first -replace '^frame_(\d+)\.png$', '$1').Length + 'd.png'))
$start = [int]($first -replace '^frame_(\d+)\.png$', '$1')
$t0 = Get-Date
& ffmpeg -hide_banner -loglevel error -y -framerate $fps -start_number $start -i $pat -c:v libx265 -pix_fmt yuv444p10le -crf $Crf -preset $Preset -tag:v hvc1 -x265-params log-level=error $mp4
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $mp4)) { return (Row 'FAIL' $n $fps $gb $gb 0 "ffmpeg exit ${LASTEXITCODE}: PNGs kept") }
$secs = [int]((Get-Date) - $t0).TotalSeconds
$cnt = [int]((& ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames -of csv=p=0 $mp4) -join '').Trim()
$ss = @()
foreach ($k in 0..9) {
	$i = [int][math]::Round($k * ($n - 1) / 9)
	$o = & ffmpeg -hide_banner -nostats -i $mp4 -i $pngs[$i].FullName -lavfi "[0:v]select='eq(n\,$i)',setpts=N/TB,format=yuv444p10le[a];[1:v]format=yuv444p10le[b];[a][b]ssim" -f null - 2>&1
	$mm = [regex]::Match(($o -join "`n"), 'All:([0-9.]+)')
	$ss += [pscustomobject]@{ Frame = $pngs[$i].Name; Ssim = $(if ($mm.Success) { [double]$mm.Groups[1].Value } else { -1 }) }
}
$ssMin = ($ss | Measure-Object Ssim -Minimum).Minimum
$pass = ($cnt -eq $n) -and ($ssMin -ge $MinSsim)
$mgb = (Get-Item -LiteralPath $mp4).Length / 1GB
$h1 = (Get-FileHash -LiteralPath $pngs[0].FullName -Algorithm SHA256).Hash; $h2 = (Get-FileHash -LiteralPath $pngs[-1].FullName -Algorithm SHA256).Hash
$lines = @("take: $name", "result: $(if ($pass) { 'PASS' } else { 'FAIL' })", "video: $(Split-Path $mp4 -Leaf) ($('{0:F3}' -f $mgb) GB), libx265 yuv444p10le crf $Crf preset $Preset hvc1, $fps fps, encoded in $secs s",
	"frames: $n PNG ($('{0:F3}' -f $gb) GB), $cnt decoded from the video", "sha256 first $first $h1", "sha256 last $($pngs[-1].Name) $h2",
	"ssim (video frame vs its PNG, yuv444p10le): " + (($ss | ForEach-Object { "$($_.Frame) $($_.Ssim)" }) -join '; '), 'frame names:') + @($pngs | ForEach-Object Name)
Set-Content -LiteralPath $man $lines
if (-not $pass) { return (Row 'FAIL' $n $fps $gb $gb $ssMin "count $cnt/$n, ssim min ${ssMin}: PNGs kept") }
if ($KeepPngs -or $protected) { return (Row 'PASS-KEPT' $n $fps $gb ($gb + $mgb) $ssMin "$(if ($protected) { 'protected' } else { '-KeepPngs' }): PNGs kept; mp4 $('{0:F3}' -f $mgb) GB") }
Remove-Item -LiteralPath $rec -Recurse -Force
Row 'PASS-DELETED' $n $fps $gb $mgb $ssMin "rec removed: $(-not (Test-Path -LiteralPath $rec))"
