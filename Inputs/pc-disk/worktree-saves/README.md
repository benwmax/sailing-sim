# Saves of the three worktrees with local work (PC, Nov 28 2026)

On Bean's "save and remove, but make sure you do not lose anything valuable there" (22:20 UTC).
**Saved and verified, then removed** (after Bean's words reached the PC): the crew junction unlinked first (the real
MetaHumans folder still 541 files), `git worktree remove --force`, `git worktree prune`. Freed 29.5 GB (fw 0.48, phase3
11.83, pr842 17.23); D: 1069.1 GB free. Worktrees left: pr852-30b9ea2f, friday-2479e9cf. The branch `pc/allow-firewall`
(bb0014a7) is still in the repo.

| Worktree | What was there | Where it went |
|---|---|---|
| fw (0.5 GB) | branch `pc/allow-firewall`, 1 commit not on any remote: bb0014a7 `scripts/windows/allow-firewall.ps1` (adds one inbound firewall rule for a Dev package's exe). No other changes. | `fw/0001-...patch` here; the branch and commit also stay in the repo (`D:\dev\sailing-sim`) after the worktree goes |
| phase3 (11.9 GB) | detached at 841a7f08, 2 commits on no remote (Bow wave 3: ae9970f9 wake crests, 841a7f08 bow crest breaks white). Main has them rebased (94cd8174 etc., via #843). Plus 2 modified assets: `Content/Materials/M_BowWave.uasset`, `M_WaterV4.uasset` (neither matches main's LFS blob) | patches `phase3/0001..0002`; the two assets, `Artifacts/` and `Saved/{Logs,Config,...}` copied to `D:\dev\archive\phase3-nov28\` (38 files, 1.9 MB) |
| pr842 (17.3 GB) | detached at a5b48ecf (#842, merged), 1,035 modified frigate `.uasset` files under `Content/Boats/Frigate`; **none matches main's LFS blob** (sha256 against the pointer oid) | all 1,035, plus `Artifacts/` and `Saved/{Logs,Config,Automation,Autosaves,...}`, copied to `D:\dev\archive\pr842-nov28\` (1,101 files, 291 MB) |

Each archive has `manifest-sha256.txt` (path, sha256, and the copy re-hashed: 0 mismatches); copies of the two manifests
and each worktree's `git status` list are here. Binary assets stay on the PC, not in git. Not kept, since they rebuild:
`Intermediate`, `Binaries`, `DerivedDataCache`, `Build`, `Saved/{Cooked,StagedBuilds,Shaders,ShaderDebugInfo,Temp}`.
The crew folder in each worktree is a junction to the main checkout's MetaHumans, to be unlinked (never followed)
when the worktree is removed. Removing all three frees about 29.7 GB.
