# Nov 28: after reel-encode-2479e9cf.ps1, re-encode its FAIL takes at crf 2 (then crf 0 if still under 0.995), PNGs kept.
$B = 'D:\dev\ss-fix\Artifacts\bench'; $Out = "$B\encode-2479e9cf"
function Note([string]$t) { Add-Content "$Out\status.txt" ("{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $t) }
while (-not (Select-String -Path "$Out\status.txt" -Pattern 'ENCODE DONE' -Quiet)) { Start-Sleep 30 }
try {
	$fails = @(Import-Csv "$Out\encode.csv" | Where-Object { $_.state -eq 'FAIL' } | ForEach-Object take | Select-Object -Unique)
	foreach ($t in $fails) {
		$dir = @("D:\dev\reel\saturday-Windows-2479e9cf\$t", "D:\dev\reel\saturday-Windows-2479e9cf-lofix\$t") | Where-Object { Test-Path "$_\rec" } | Select-Object -First 1
		foreach ($c in 2, 0) {
			if (Test-Path "$Out\STOP") { throw 'STOP file' }
			$r = & "$B\reel-encode.ps1" -Take $dir -KeepPngs -Crf $c -Log "$Out\encode-retry.csv"; Note "retry crf $c $t : $r"
			if ($r -match ',PASS-KEPT,') { break }
		}
	}
} catch { Note "RETRY STOPPED: $_" } finally { Note 'RETRY DONE' }
