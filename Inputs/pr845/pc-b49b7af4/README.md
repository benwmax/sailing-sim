# PR #845 (Wildlife Phase 1: birds keep their own instances, previous transforms) at b49b7af4 on the PC, Nov 29 2026

Head b49b7af4 = the Mac's rebuilt `Content/Wildlife/Birds` (make-birds.sh, M_BirdMid's previous-frame wing) over f2a11118.
Read-only: the reused worktree detached there, LFS pulled.

- **MSVC build:** Succeeded, 0 project warnings, 0 errors.
- **`SailingSim.Wildlife`:** 11/11 pass, no warnings (`wildlife-report.json`).
- **`SailingSim.Smoke`:** 38/38 pass; the one warning is main's usual AsyncPhysicsMatchesSync audio-sample lookup
  (`smoke-warning.txt`, `smoke-report.json`).
- **Package:** `Packaged\Windows-pr845-b49b7af4` (Development), warmed.

## Near-raft pelican stills, #845 against main 8768dacc (`raft/`)

4K Ultra at 100%, the W20b raft set-up (Lake, start 3000 N -550 E, demo at TWA 160, 10 kn, 16:30, a placed American
white pelican raft at 3233 N -492 E) with the tripod at the take's place but an 8 deg lens (W20b's was 25), deterministic
(`-benchmark -fps=60`, seed 7): stills 3, 8 and 13 s after a 58 s warm-up. The two builds' boat telemetry is byte-identical
at every time, so the frames match. 1920-wide WebP of each, plus lossless full-resolution crops of the pelicans (top #845,
bottom main).

| Time | SSIM #845 vs main (whole frame) |
|---|---|
| t+3 s | 0.9983 |
| t+8 s | 0.9977 |
| t+13 s | 0.9966 |

**Read:** no visible smear on the pelicans in either build in these three frames, and the crops look the same. The
raft had not lifted: the log reads 0 flushes up to the last still, and 1 flush only as it ends. So these frames don't
test the case #845 fixes (birds moving fast under TSR). **The fix is not confirmed by this pair.** A take across the
flush itself (a film-mode recording through the lift, as W20b's) is what would show it.
