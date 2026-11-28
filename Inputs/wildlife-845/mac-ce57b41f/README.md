# #845 at ce57b41f, near-raft TSR check on the Mac (Nov 28 2026): NOT A VALID TEST

`scripts/make-birds.sh` failed on this head before the stills: `import_birds.py` line 218, `build_mid()`,
`connect(wpo, "", frame, "CurrentFrame")` raised `connect failed: MaterialExpressionCustom_0. -> MaterialExpressionPreviousFrameSwitch_0.CurrentFrame`.
The script had already deleted `Content/Wildlife/Birds/M_BirdMid.uasset` and never rebuilt it, so the pr845-* frames
draw the mid birds without their material. M_BirdFar was rewritten but the script stopped before reporting
has_pixel_animation. Nothing was committed to the branch.

Scene (as mac-near-b7b07fc2): lake, start 630,-560 heading 70, pelican raft at 649,-508 (55 m ahead), demo TWA 110,
hour 16, High, chase camera 8 m. Flush at about 1 s; frames at 1 s, 3 s (+2) and 5 s (+4).

- `pr845-tsr-*`: ce57b41f, TSR (-SailingAA=4); `pr845-aaoff-*`: ce57b41f, AA off; `pr845-mv-3s`: ce57b41f,
  TSR with `ShowFlag.VisualizeMotionVectors 1` (the visualiser works on the Mac Development build).
- `main-tsr-*`: main 8768dacc, TSR.

Rerun after the connect in import_birds.py is fixed (the editor's connect call likely wants the input's display name).
