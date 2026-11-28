# PR #850 at ded1fe22 on the PC (Nov 28 2026)

**Head:** ded1fe22 "build_coast.py hands a 'compose' world to compose_world.py", parent ccec01a1. Its changes are tools,
world json, docs and CLAUDE.md, with no game source. The reused worktree (`D:\dev\ss-fix-wt\pr852-30b9ea2f`, detached at
ded1fe22). Nothing pushed to the PR branch, and none of its Python tools were run (the coast bakes are the Mac's).

- **MSVC editor build:** Succeeded, 0 project warnings, 0 errors.
- **Full `SailingSim`:** 482 tests, 446 passed, 36 with warnings, **0 failed**, 0 not run (153 min;
  `sailingsim-tests.json`). The warnings are the PC's usual set: missing optional `.detail` files, the HTTP connectivity
  probe, `Geo.SaveFallback`, the audio samples, the U+2190 glyph and the J22 hero's canoe volume.
