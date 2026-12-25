# The Friday tester build (slice issue #406): one command from main to a zip for Bean and the testers.
# Usage: scripts\windows\friday.ps1 [-Commit <sha or ref>] [-NoCheckout] [-BenchSeconds 30] [-Since <sha>]
#   Checks out origin/main (fetched) or -Commit, detached; -NoCheckout builds whatever is checked out (a dry run of a
#   branch). Refuses a tree with tracked changes, and stops when the running script differs from the commit's own.
#   Then: build.ps1, a full-cook Shipping package into Packaged\Shipping-<commit> (never over one that exists), with the
#   version line on the title screen (Content\BuildStamp\version.txt, removed afterwards); the smoke checks by launch args
#   and UI script only (no synthetic input): the game reaches Title > Gallery and renders its thumbnails, and two Ultra
#   Lake benches (the second reported: the first after a cook runs slow); the zip Packaged\ReadyAbout-<commit>-Win64.zip
#   (Windows' own tar.exe: zip64, the .ucas is over 2 GB) with TESTER-GUIDE.md in it; Packaged\Shipping-<commit>\BUILD.md
#   (commit, date, fps, the checks, the crash logs' place, what merged since the last Friday build: the newest other
#   BUILD.md under this checkout's Packaged and the main checkout's, so a worktree build sees the PC's earlier builds;
#   -Since <sha> names the last shared build instead).
#   Crash reports: a Sentry DSN from Artifacts\sentry\dsn.txt (or $env:SENTRY_DSN) is appended to
#   Config\Windows\WindowsEngine.ini for the cook and the file restored afterwards (the values quoted; the build stops
#   unless the staged Dsn line reads back as a quoted https:// URL); the Shipping symbols go up with
#   sentry-cli when it and Artifacts\sentry\auth.token and project.txt are there (skipped otherwise). All git-ignored.
#   The slice build (#399): [SailingSim.Slice] bSliceBuild=True goes into the same ini for the cook, so the testers' menus
#   show only the vertical slice (USailingSettings::SliceOnly); -FullGame leaves it out. The Gallery smoke runs with
#   -SailingSlice=0 (its menus hide the Gallery).
#   Result line in Artifacts\friday-<commit>.txt. Bean does the gamepad and settings checks by hand.
param(
	[string]$Commit = '',
	[switch]$NoCheckout,
	[switch]$FullGame,
	[int]$BenchSeconds = 30,
	[string]$Since = ''
)
. (Join-Path $PSScriptRoot 'env.ps1')
$Start = Get-Date
Push-Location $RepoRoot
try {
	function Step([string]$Text) { Write-Host ("[{0:HH:mm:ss}] {1}" -f (Get-Date), $Text) -ForegroundColor Cyan }
	function Upload-Symbols([string]$Dir, [string]$SentryDir) {
		# winget installs it as `sentry` (Sentry.sentry-cli), npm as `sentry-cli`.
		$Cli = Get-Command sentry-cli, sentry -ErrorAction SilentlyContinue | Select-Object -First 1
		$TokenFile = Join-Path $SentryDir 'auth.token'
		$ProjectFile = Join-Path $SentryDir 'project.txt'
		if (-not $Cli) { return 'Symbols: skipped (sentry-cli is not installed)' }
		if (-not (Test-Path $TokenFile)) { return 'Symbols: skipped (no Artifacts\sentry\auth.token)' }
		if (-not (Test-Path $ProjectFile)) { return 'Symbols: skipped (no Artifacts\sentry\project.txt, "<org>/<project>")' }
		$OrgProject = (Get-Content -Raw $ProjectFile).Trim().Split('/')
		if ($OrgProject.Count -ne 2) { return 'Symbols: skipped (Artifacts\sentry\project.txt should read <org>/<project>)' }
		Step 'Uploading debug symbols to Sentry'
		# The token goes by environment, not on the command line.
		$env:SENTRY_AUTH_TOKEN = (Get-Content -Raw $TokenFile).Trim()
		try {
			& $Cli.Source debug-files upload --org $OrgProject[0] --project $OrgProject[1] --include-sources $Dir
			if ($LASTEXITCODE -ne 0) { return "Symbols: upload FAILED (sentry-cli exit $LASTEXITCODE); the build is fine" }
			return 'Symbols: uploaded to Sentry'
		} catch {
			return "Symbols: upload FAILED ($($_.Exception.Message)); the build is fine"
		} finally {
			Remove-Item Env:\SENTRY_AUTH_TOKEN -ErrorAction SilentlyContinue
		}
	}

	# 1. The commit.
	if (git status --porcelain --untracked-files=no) { throw 'Tracked changes in the tree: commit or set them aside first' }
	if (-not $NoCheckout) {
		$Ref = if ($Commit) { $Commit } else { 'origin/main' }
		Step "Checking out $Ref"
		git fetch -q origin main
		if ($LASTEXITCODE -ne 0) { throw 'git fetch failed' }
		git checkout -q --detach $Ref
		if ($LASTEXITCODE -ne 0) { throw "git checkout $Ref failed" }
	}
	$Sha = (git rev-parse --short=8 HEAD).Trim()
	$Subject = (git log -1 --format=%s HEAD).Trim()
	# PowerShell read this script before the checkout: an older friday.ps1 would build the new commit the old way (it
	# once made a full-game zip under the old name). Stop unless the running script is the commit's own.
	$Mine = (Get-Content -Raw $PSCommandPath) -replace "`r`n", "`n"
	$Theirs = (git show "HEAD:scripts/windows/friday.ps1" | Out-String) -replace "`r`n", "`n"
	if ($Mine.TrimEnd() -ne $Theirs.TrimEnd()) {
		throw "This friday.ps1 is not $Sha's own (it was read before the checkout). The tree is at $Sha now: run scripts\windows\friday.ps1 -NoCheckout"
	}
	$Into = "Shipping-$Sha"
	$Folder = Join-Path $Packaged $Into
	$Zip = Join-Path $Packaged "ReadyAbout-$Sha-Win64.zip"
	if (Test-Path $Folder) { throw "$Folder exists: this commit already has a Friday build" }
	if (Test-Path $Zip) { throw "$Zip exists" }
	Step "Friday build of $Sha ($Subject)"

	# 2. Build and package, the version line staged with it.
	Step 'Building the editor target'
	& (Join-Path $PSScriptRoot 'build.ps1')
	if ($LASTEXITCODE -ne 0) { throw 'build.ps1 failed' }
	$StampDir = Join-Path $RepoRoot 'Content\BuildStamp'
	New-Item -ItemType Directory -Force $StampDir | Out-Null
	$Date = Get-Date -Format 'MMM d yyyy'
	# ASCII only: the game reads it without a byte order mark.
	[System.IO.File]::WriteAllText((Join-Path $StampDir 'version.txt'), "$Sha, $Date", [System.Text.Encoding]::ASCII)
	# Crash reports: the Sentry DSN lives on this PC only (Artifacts\sentry\dsn.txt, git-ignored, or $env:SENTRY_DSN; the
	# file wins) and goes into the package through Config\Windows\WindowsEngine.ini, appended for the cook and put back
	# byte for byte afterwards. OverrideReleaseName makes the plugin use our Release: every report path (SDK crashes and the
	# HTTP feedback) reads GetEffectiveRelease, which without it ignores Release= and names the project's own version.
	$SentryDir = Join-Path $Artifacts 'sentry'
	$DsnFile = Join-Path $SentryDir 'dsn.txt'
	$Dsn = if (Test-Path $DsnFile) { (Get-Content -Raw $DsnFile).Trim() } elseif ($env:SENTRY_DSN) { $env:SENTRY_DSN.Trim() } else { '' }
	$EngineIni = Join-Path $RepoRoot 'Config\Windows\WindowsEngine.ini'
	$EngineIniBytes = if (Test-Path $EngineIni) { [System.IO.File]::ReadAllBytes($EngineIni) } else { $null }
	try {
		if ($Dsn) {
			Step 'Crash reports: Sentry DSN staged for the cook'
			# The string values go in quotes: unquoted, the DSN was read as just "https:", so every zip before
			# pc/feedback-dsn carried an invalid DSN (the SDK rejected it and nothing could be sent). The release
			# and environment are quoted too, so an '@' or a later change can't cut them the same way.
			$Section = "`r`n[/Script/Sentry.SentrySettings]`r`nDsn=`"$Dsn`"`r`nOverrideReleaseName=True`r`nRelease=`"sailing-sim@$Sha`"`r`nEnvironment=`"tester`"`r`n"
			[System.IO.File]::AppendAllText($EngineIni, $Section, [System.Text.Encoding]::ASCII)
			# Guard: read the staged line back and stop the build unless the DSN is quoted and is an https:// URL (only
			# yes/no is printed, never the key). A self-hosted http:// DSN is rejected on purpose: ours is https.
			$Staged = @(Get-Content $EngineIni | Where-Object { $_ -match '^\s*Dsn\s*=' } | Select-Object -Last 1)
			$Quoted = $Staged.Count -eq 1 -and $Staged[0] -match '^\s*Dsn\s*="https://[^"\s]+"\s*$'
			Write-Host "  Sentry DSN staged, quoted: $(if ($Quoted) { 'yes' } else { 'no' })"
			if (-not $Quoted) { throw 'The staged Sentry DSN is not a quoted https:// URL: the game would not read it' }
		} else {
			Write-Host '  No Sentry DSN (Artifacts\sentry\dsn.txt or SENTRY_DSN): the build carries no crash-report key'
		}
		if (-not $FullGame) {
			Step 'Slice build: the menus show the vertical slice only (-FullGame for everything)'
			[System.IO.File]::AppendAllText($EngineIni, "`r`n[SailingSim.Slice]`r`nbSliceBuild=True`r`n", [System.Text.Encoding]::ASCII)
		}
		Step "Packaging Shipping into Packaged\$Into (full cook)"
		& (Join-Path $PSScriptRoot 'package-win.ps1') -Config Shipping -Full -Into $Into
		if ($LASTEXITCODE -ne 0) { throw 'package-win.ps1 failed' }
	} finally {
		Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $StampDir
		if ($null -ne $EngineIniBytes) { [System.IO.File]::WriteAllBytes($EngineIni, $EngineIniBytes) }
		elseif (Test-Path $EngineIni) { Remove-Item -Force $EngineIni }
	}
	$Exe = Join-Path $Folder 'Windows\SailingSim.exe'
	if (-not (Test-Path $Exe)) { throw "No $Exe after packaging" }

	# Debug symbols to Sentry, so crash reports have function names. Optional: skipped without sentry-cli, the token
	# (Artifacts\sentry\auth.token) or the org/project (Artifacts\sentry\project.txt); a failed upload doesn't fail the build.
	$Symbols = Upload-Symbols $Folder $SentryDir
	Write-Host "  $Symbols"

	# 3. Smoke checks: launch args and the UI script only.
	$Saved = Join-Path $env:LOCALAPPDATA 'SailingSim\Saved'
	# The PC's own save (Bean's career and settings) is held aside while the smokes run, on a copy of its SaveGames and
	# Config (so the first-launch screen doesn't stop the walk), and put back however they end.
	$Held = "$Saved.friday-hold"
	if (Test-Path $Held) { throw "$Held exists: a previous Friday build didn't put the save back; rename it to Saved by hand" }
	$Holding = Test-Path $Saved
	if ($Holding) {
		Rename-Item $Saved $Held
		New-Item -ItemType Directory -Force $Saved | Out-Null
		foreach ($Sub in 'SaveGames', 'Config') { if (Test-Path (Join-Path $Held $Sub)) { Copy-Item -Recurse (Join-Path $Held $Sub) $Saved } }
	}
	try {
		function Run-Game([string]$GameArgs, [int]$TimeoutS) {
			$P = Start-Process -FilePath $Exe -ArgumentList "-SailingShippingSmoke $GameArgs -windowed -ResX=1920 -ResY=1080 -NoCrashReporter" -PassThru
			if (-not $P.WaitForExit($TimeoutS * 1000)) { throw "The game did not quit within $TimeoutS s ($GameArgs)" }
			return $P.ExitCode
		}
		# Title > Gallery: down to the footer, right past Settings and Controls, Enter; the gallery renders a thumbnail per mesh, then the script quits.
		# Eight waits first (about 20 s): a fresh build's first launch reaches the title later than three gave it (27370bf8's
		# walk started early and reported 0 thumbnails; the same walk with eight rendered all 132).
		Step 'Smoke: Title > Gallery'
		$Thumbs = Join-Path $Saved 'GalleryThumbs'
		Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $Thumbs
		$Walk = ((1..8 | ForEach-Object { 'Wait' }) + (1..20 | ForEach-Object { 'Down' }) + @('Right', 'Right', 'Right', 'Enter') + (1..10 | ForEach-Object { 'Wait' }) + @('Quit')) -join ','
		$GalleryExit = Run-Game "-SailingSlice=0 -SailingUIScript=$Walk" 300
		$ThumbCount = if (Test-Path $Thumbs) { @(Get-ChildItem $Thumbs -Filter *.png).Count } else { 0 }
		$GalleryOk = $GalleryExit -eq 0 -and $ThumbCount -gt 100
		Write-Host "  exit $GalleryExit, $ThumbCount thumbnails: $(if ($GalleryOk) { 'ok' } else { 'FAILED' })"
		# Two Ultra benches on the lake; the second is the number (the first after a cook runs slow).
		$Json = Join-Path $Saved 'Bench\bench.json'
		$Benches = @()
		foreach ($Run in 1..2) {
			Step "Smoke: Ultra Lake bench $Run of 2"
			Remove-Item -Force -ErrorAction SilentlyContinue $Json
			$null = Run-Game "-SailingWorld=Lake -SailingLaunch=1 -SailingBench=$BenchSeconds -SailingShot=friday-$Sha" ($BenchSeconds + 240)
			if (-not (Test-Path $Json)) { throw "Bench $Run wrote no bench.json" }
			$Benches += Get-Content -Raw $Json | ConvertFrom-Json
			Write-Host ("  {0} fps, p99 {1} ms, GPU {2} ms, {3}" -f $Benches[-1].avg_fps, $Benches[-1].p99_ms, $Benches[-1].gpu_frame_ms, $Benches[-1].quality)
		}
		$B = $Benches[1]
	} finally {
		# Only the smokes' own game: a Stop-Process by name would also close a tester zip Bean is playing on this PC
		# (Nov 15 2026 dry run). The Shipping bootstrap and the game both run from this build's folder.
		$Mine = (Resolve-Path $Folder).Path.TrimEnd('\') + '\'
		Get-Process SailingSim*, SailingSim-Win64-Shipping -ErrorAction SilentlyContinue |
			Where-Object { $_.Path -and $_.Path.StartsWith($Mine, [System.StringComparison]::OrdinalIgnoreCase) } |
			Stop-Process -Force -ErrorAction SilentlyContinue
		if ($Holding) {
			Start-Sleep -Seconds 2
			Rename-Item $Saved "Saved.friday-$Sha"   # the smokes' own logs and crashes, kept beside it
			Rename-Item $Held (Split-Path $Saved -Leaf)
			Write-Host "  The PC's own save is back in place (the smokes' Saved is Saved.friday-$Sha)"
		}
	}

	# 4. BUILD.md, and what merged since the last Friday build: -Since, or the newest other BUILD.md's commit. A build
	# from a worktree has an empty Packaged of its own, so the main checkout's Packaged (the parent of the common git dir)
	# is searched too; without it the Nov 17 ecd4ed1c candidate listed "the last 20" instead of the 61 merges since 40226d1c.
	$PrevSha = ''
	if ($Since) {
		$PrevSha = (git rev-parse -q --verify --short=8 "$Since^{commit}")
		if ($LASTEXITCODE -ne 0 -or -not $PrevSha) { throw "-Since ${Since}: not a commit in this repository" }
		$PrevSha = $PrevSha.Trim()
	} else {
		$CommonDir = (git rev-parse --path-format=absolute --git-common-dir)
		$MainPackaged = if ($CommonDir) { Join-Path (Split-Path $CommonDir.Trim() -Parent) 'Packaged' } else { '' }
		$Roots = @($Packaged) + @(if ($MainPackaged -and $MainPackaged -ne $Packaged) { $MainPackaged })
		$Previous = $Roots | Where-Object { Test-Path $_ } |
			ForEach-Object { Get-ChildItem -Path $_ -Filter BUILD.md -Recurse -Depth 1 -ErrorAction SilentlyContinue } |
			Where-Object { $_.DirectoryName -ne $Folder } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
		if ($Previous) {
			$Found = (Select-String -Path $Previous.FullName -Pattern '^- Commit: `([0-9a-f]+)`' | Select-Object -First 1)
			if ($Found) { $PrevSha = $Found.Matches.Groups[1].Value }
		}
		# A build the repository no longer has (a rewritten branch, or a sha from another clone) is no range start.
		if ($PrevSha) { git rev-parse -q --verify "$PrevSha^{commit}" | Out-Null; if ($LASTEXITCODE -ne 0) { $PrevSha = '' } }
	}
	$Merged = if ($PrevSha) { @(git log --first-parent --format='- %s (%h)' "$PrevSha..HEAD") } else { @(git log --first-parent --format='- %s (%h)' -20 HEAD) }
	$SinceText = if ($PrevSha) { "since the last Friday build, ``$PrevSha``" } else { 'the last 20 on main (no earlier Friday build found on this PC: pass -Since <sha>)' }
	$Md = @(
		"# Ready About: Sailing, Friday build $Sha",
		'',
		"- Commit: ``$Sha`` ($Subject)",
		"- Built: $(Get-Date -Format 'yyyy-MM-dd HH:mm') on Bean's RTX 4090 PC, Windows Shipping, full cook",
		"- Zip: ``Packaged\ReadyAbout-$Sha-Win64.zip`` (unzip anywhere, run ``SailingSim.exe``; see TESTER-GUIDE.md inside)",
		"- The title screen's bottom corner reads: Build $Sha, $Date",
		'',
		'## Smoke checks (launch args and a UI script only; gamepad and settings by hand)',
		'',
		"- Title > Gallery: $(if ($GalleryOk) { 'opens' } else { 'FAILED' }) ($ThumbCount thumbnails rendered, game exit $GalleryExit)",
		("- Ultra, Lake, 1920x1080, {0} s: **{1} fps**, p99 {2} ms, GPU {3} ms, game thread {4} ms (second of two runs; the first gave {5} fps)" -f $BenchSeconds, $B.avg_fps, $B.p99_ms, $B.gpu_frame_ms, $B.game_ms, $Benches[0].avg_fps),
		'',
		'## Crash logs',
		'',
		"- Sentry: $(if ($Dsn) { "key staged (release sailing-sim@$Sha, environment tester; reports only once the game has the Sentry plugin)" } else { 'no key in this build' }). $Symbols.",
		'`%LOCALAPPDATA%\SailingSim\Saved\Logs` (the log) and `%LOCALAPPDATA%\SailingSim\Saved\Crashes` (a folder per crash). Zip and send both with a report.',
		'',
		"## Merged $SinceText",
		''
	) + $Merged
	Set-Content -Path (Join-Path $Folder 'BUILD.md') -Value $Md -Encoding UTF8

	# 5. The zip: the game folder, the tester guide and BUILD.md.
	Step "Zipping to $Zip"
	Copy-Item -Force (Join-Path $RepoRoot 'docs\windows\TESTER-GUIDE.md') (Join-Path $Folder 'Windows\TESTER-GUIDE.md')
	Copy-Item -Force (Join-Path $Folder 'BUILD.md') (Join-Path $Folder 'Windows\BUILD.md')
	$Tar = Join-Path $env:SystemRoot 'System32\tar.exe'
	& $Tar -a -c -f $Zip -C (Join-Path $Folder 'Windows') .
	if ($LASTEXITCODE -ne 0) { throw 'tar.exe failed to write the zip' }
	$ZipGb = (Get-Item $Zip).Length / 1GB

	$Result = "Friday build $Sha done in {0:N0} min: {1}, {2:N2} GB; gallery {3}; Ultra {4} fps (second run)" -f ((Get-Date) - $Start).TotalMinutes, $Zip, $ZipGb, $(if ($GalleryOk) { 'ok' } else { 'FAILED' }), $B.avg_fps
	Set-Content -Path (Join-Path $Artifacts "friday-$Sha.txt") -Value $Result
	Write-Host $Result -ForegroundColor Green
	if (-not $GalleryOk) { exit 1 }
} finally {
	# The staged files (version line, Sentry section) must never stay in the tree: a commit would carry the DSN.
	$Left = @(git status --porcelain -- Config Content)
	if ($Left.Count -gt 0) {
		Write-Host ''
		Write-Host '!!! WARNING: friday.ps1 left changes under Config or Content. Restore them before any commit (git checkout -- <file>):' -ForegroundColor Red
		$Left | ForEach-Object { Write-Host "!!!   $_" -ForegroundColor Red }
	}
	Pop-Location
}
