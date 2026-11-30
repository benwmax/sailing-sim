# PR #832 (hydrofoil Moth) at bd020230: the import job on the PC, and the content push (Nov 30 2026)

Fresh worktree `D:\dev\ss-fix-wt\moth-bd020230` (detached at bd020230, LFS pulled, crew junction). bpy from the existing
`D:\dev\frigate\venv` (present; nothing installed).

1. **MSVC build: Succeeded, 0 project warnings, 0 errors.** Then `run-python.ps1 make_materials.py`: exit 0.
2. **`make-moth.ps1 -DryExport`: exit 0** (`make-moth-dryexport.txt`). It ran in about 1 min: build_moth and light_moth
   finished well under the ~8 min estimate.
3. **`make-moth.ps1`: exit 0**, export and import to `/Game/Boats/Moth` (`make-moth.txt`, `mothgame-lines.txt` = the
   MothGame lines of `Artifacts\moth-export.log`, `imported-lines.txt`). **18 assets: the 9 SM_Moth_* parts and their 9
   SM_Moth_*_Light**, every one "Imported" (Hull 16 sockets Nanite, Mast 5, Boom 4, Rudder 3, Wand 1, Elevator, Flap,
   Rigging, Lines; each Light with its switch screen size). **No Python errors** (no Traceback or LogPython error in the
   dry run, the export or the editor's import log). One note from the export: `split sides with nothing on them:
   {'SM_Moth_Boom': ['MOTH_Fittings:boom']}`.
4. **Against the cloud's numbers:**

| | PC | cloud |
|---|---|---|
| triangles | **126,500** | 126,500 |
| far copies (twins) | **12,834** (10.1%) | ~13,300 (± a few a run) |
| hull canoe length | **3.355 m** | 3.355 m |
| beam | **0.3804 m** | 0.380 m |
| draft | **0.1936 m** | 0.194 m |

   Everything matches except the far copies: about 470 fewer here (3.5%), more than "a few".
5. **Tests on the import, all pass, 0 failed:** `SailingSim.Visual` 111 (107 clean, 4 with warnings) and `SailingSim.Fleet`
   19 (10 clean, 9 with warnings) (`test-*.json`). The warnings are all ones main has on this PC (audio samples,
   J22HeroMesh's volume note, an optional `.detail`, HTTP-probe timeouts); none names the Moth.
6. **Pushed on Bean's "push 832":** the 18 `Content/Boats/Moth/*.uasset` (LFS, 5.4 MB uploaded) as one commit **7f6fab1b**
   on top of bd020230, to `claude/project-thread-tbk5fw` as a fast-forward (the branch was still at bd020230; no force).
   Nothing else in it.
7. **Gallery stills: NOT yet.** The first try passed `-SailingGallery=SM_Moth_Hull` etc.; the gallery matches only the
   key, the full package path or its display name, logged `Gallery: no asset SM_Moth_Hull; showing the first`, and drew
   another asset (a block) in all three. Queued again with `-SailingGallery=/Game/Boats/Moth/SM_Moth_<Part>`; they'll be
   added here as `gallery2-*.webp`.

## Gallery redo (Nov 29, full asset paths)

The first gallery pass fell back to its first asset because the short names did not resolve. This redo uses the full
paths (`-SailingGallery=/Game/Boats/Moth/SM_Moth_<Part>`) on the same package. Each log confirms the requested part:

| Still | Part | Load | Triangles | Bounds (m) |
|---|---|---|---|---|
| gallery2-SM_Moth_Hull.webp | hull, wings, foils | 43 ms | 93,626 (Nanite), 4 materials | 4.04 x 2.26 x 1.78 |
| gallery2-SM_Moth_Mast.webp | mast with spreaders | 10 ms | 2,904, 2 materials | 1.11 x 0.66 x 5.01 |
| gallery2-SM_Moth_Rudder.webp | rudder, gantry, tiller extension | 10 ms | 9,696 (Nanite), 2 materials | 1.95 x 1.02 x 1.99 |

Stills are 3840x2160 renders saved as WebP (quality 88).
