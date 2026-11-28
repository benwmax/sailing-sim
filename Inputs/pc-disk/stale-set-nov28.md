# Stale set removed on the PC, Nov 28 2026

On Bean's typed "delete stale set" (22:15 UTC). Same method as clear-old: the exact list with sizes written first
(`Artifacts\bench\stale-set-nov28.txt`), re-read from disk, each path resolved and asserted under its root and against a
keep list of exact paths, then removed alone with `-LiteralPath` (no wildcards). Worktrees: checked for tracked changes
and commits on no remote first; the crew junction (`Content\Crew\MetaHumans`) unlinked with `rmdir` (link only) and the
real MetaHumans folder counted before and after (541 files, unchanged); then `git worktree remove --force` from
`D:\dev\sailing-sim` and `git worktree prune`.

## Removed: 316.9 GB

| Kind | Folder | GB |
|---|---|---|
| reel | saturday-Windows-d8f2a3dc (superseded 4K rehearsal) | 93.47 |
| reel | dryrun | 14.44 |
| reel | saturday-Windows-83aa7652 | 13.77 |
| reel | pr837 | 13.22 |
| reel | rehearsal-6630fe1e | 6.86 |
| reel | saturday-Windows-8ae5a0b1, saturday-Windows-02eea166, dvm-4dccf304, pr828-4dccf304, pr828-89ec83ed, pr827-d07fcfc8, reelfix-d8f2a3dc, reelfix2, reelfix3, reelfix-pr838, phase3, pr839-bowpath, pr839-abeam, pr839-a60bfc49 | 7.24 |
| worktree | ss-fix-wt\pr839, pr834, pr846-d35690a0, main-a3f81854, main-95220b32 | 86.13 |
| worktree | ss-fix-wt\main-8ae5a0b1, main-580e5270, pr845-b7b07fc2, main-20f03152 | 39.11 |
| tester-unzip | ss-fix\Artifacts\tester-unzip, tester-unzip-8b8c786a | 42.70 |

D: free after: **1039.8 GB** (722 before; Bean freed the ~595 GB outside D:\dev himself earlier).

## Kept

- reel\saturday-Windows-2479e9cf (the Saturday capture's masters) and **saturday-Windows-2479e9cf-lofix** and
  lofix-2479e9cf: the lighting-only P1 reshoot belongs to that set, so it was not treated as a test folder.
- Every bird take (w20side, w20aa, w20raft*) and both lowsun folders, as asked; all of reel-test\ (46 GB, not in the list).
- Worktrees pr852-30b9ea2f (reused for PR checks) and friday-2479e9cf (freeze).
- **Three stale worktrees kept because they hold local work** (Bean's call):
  - `fw`: branch pc/allow-firewall with commit bb0014a7 (scripts/windows/allow-firewall.ps1) on no remote, 0.5 GB.
  - `phase3`: two Bow wave 3 commits (merged to main rebased via #843) plus modified M_BowWave/M_WaterV4, 11.9 GB.
  - `pr842`: 1,035 modified frigate .uasset files over a5b48ecf (#842 merged), 17.3 GB.
- No packages, Shipping builds, zips, c2-stills or ss6 touched.
