# Draft PR #867 bird flight fixes on the PC, head ec2e5f9 (Dec 2 2026)

**The tree:**
- ec2e5f94, the PR tip as briefed.
- `git merge origin/main` (88ddd68a5) had nothing to add: main is already in the branch (HEAD ec2e5f94, parent 88ddd68a5).
- Nothing was pushed.
- New worktree `D:\dev\ss-fix-wt\pr867-ec2e5f94`.

| Step | Result | Time |
|---|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors** | 3.5 min |
| SailingSim.Wildlife | 13 tests, **13 pass**, 0 with warnings, 0 failed | 1 min |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed | 1 min |

**No MSVC-only errors.**
- The build log's 53 `warning C4996` lines are all deprecations in engine headers (`UE_5.8\Engine\Source\...`), none in the project (`build-msvc-warnings-summary.txt`). The same 53 appear on every build here.
- Smoke's one warning is the PC's missing audio samples: `S_Wind`, `S_GustRumble`, `S_SailFlog`, `S_Telltales`.

Files: `test-Wildlife.json`, `test-Smoke.json`, `status.txt`.
