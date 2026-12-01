# #854 (5984a5a5) merged with #832 (18de159b), SailingSim.Visual (PC, Dec 1 2026)

**Setup:**
- New worktree `D:\dev\ss-fix-wt\pr854-832-merge` at 5984a5a5.
- Local `git merge --no-ff 18de159b`: clean, no conflicts. The merge is ad7c5d0d, parents 5984a5a56 and 18de159bf.
- Nothing pushed, nothing else committed.
- LFS pulled after the merge, so the Moth meshes are real assets.
- MSVC build succeeded, 0 project warnings.

**What #832 adds:** 124 files, all content and tools (`merge-diffstat.txt`): `/Game/Boats/Moth` meshes, `Tools/shipkit/moth/*`, `make-moth` scripts. It has **no files under `Source/`**.

## SailingSim.Visual: 111 tests, 107 passed, 3 with warnings, 1 failed (14 min)

**CrewFeet still fails, with the same numbers:**

```
Lacewing 11, Helm crew 0 (stance 1, starboard tack, hike 0.0): left foot stands on the floor tilted: heel -0.40 m, toe -0.33 m
```

That's identical to #854 alone (`../pr854-5984a5a5/`).

**Nothing else changed.** Every other test has the same state and the same warnings as #854 alone. The only difference is the worktree path in TreeSpecies' missing `.detail` file warning.

## So it's not the missing Moth model

- `CrewFeet` (`VisualTests.cpp:1006`) loads only `SK_Sailor` and the MetaHumans. It places every stance from the boat config's geometry (`CrewFloorZ`, `CrewInsideBoat`, the placement `UpdateCrewFigures` uses). It never loads a boat mesh.
- #832 brings the Moth's meshes but no code or sockets the test reads.

So the tilted foot comes from #854's own crew geometry for the Lacewing. The floor under the helm's left foot at stance 1, starboard tack, sitting up, falls 7 cm from toe to heel. My earlier guess (the missing model) was wrong.

Files: `test-Visual.json`, `merge-diffstat.txt`, `status.txt`.
