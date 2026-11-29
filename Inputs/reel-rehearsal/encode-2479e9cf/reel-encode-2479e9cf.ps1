# Nov 28: encode every take of the Saturday capture (and its lighting-only reshoot) with reel-encode.ps1, PNGs KEPT
# (-KeepPngs) until Bean OKs removing them in their own words; then -DeleteIfVerified removes only PASS takes outside P1-*.
$B = 'D:\dev\ss-fix\Artifacts\bench'; $Out = "$B\encode-2479e9cf"; New-Item -ItemType Directory -Force $Out | Out-Null
function Note([string]$t) { Add-Content "$Out\status.txt" ("{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $t) }
try {
	Note "ENCODE START; D: $([math]::Round((Get-PSDrive D).Free/1GB,1)) GB free"
	$takes = @(Get-ChildItem 'D:\dev\reel\saturday-Windows-2479e9cf' -Directory) + @(Get-ChildItem 'D:\dev\reel\saturday-Windows-2479e9cf-lofix' -Directory)
	foreach ($t in $takes | Sort-Object { @(Get-ChildItem -LiteralPath (Join-Path $_.FullName 'rec') -Filter *.png -ErrorAction SilentlyContinue).Count }) {
		if (Test-Path "$Out\STOP") { throw 'STOP file' }
		$r = & "$B\reel-encode.ps1" -Take $t.FullName -KeepPngs -Log "$Out\encode.csv"
		Note "$($t.Parent.Name)\$($t.Name): $r"
	}
} catch { Note "STOPPED: $_" } finally { Note "ENCODE DONE; D: $([math]::Round((Get-PSDrive D).Free/1GB,1)) GB free" }
