# #830 Hobie stern-water fix check at 21834067 (PC, Nov 30 2026)

21834067 ("Wake grid: the second softening only near narrow hulls"), on top of 6660505e. Built in `hobie16-006967a0`
(detached there, nothing pushed): build succeeded, 0 project warnings. Dev package `Windows-pr830-21834067`, warmed
once. Before = `Windows-pr830-7353ba53-hero`. Each shot is one 15 s bench, Ultra 3840x2160, no HUD, crew off, Lake,
10 kn TWA 90 held, 14:00. Exit 0 and Bean's Saved 7B5CA7BE after every run (`status.txt`, `args.txt`).

| Shot | Camera | PSNR fix vs before (full / stern crop) |
|---|---|---|
| h16-a-astern | photo cam -5.6,0,1.5,0,-22 (stern2 a) | 31.4 / 29.4 dB |
| h16-c-tack-astern | same cam, `-SailingDemo -SailingCrudeTackAt=10` (stern2 c) | 21.2 / 18.8 dB |
| j22-chase | default chase camera | 32.9 / 32.5 dB |

Stills are 1920 wide; `compare-*` stack before (top) over fix (bottom).

**Faceted planes: not gone.** In both Hobie shots the straight-edged translucent patches behind and between the sterns
are still there on 21834067, in the same places and at the same size as before.

**White streaks: not gone.** The bright bands with the cellular texture trailing each transom are still there in the
astern shot, about the same. Mid-tack the foam patch behind the hulls is a little smaller and less bright on the fix
(the bigger PSNR gap there), but the same streaks and planes are in it. Part of that gap is the tack's own motion,
since the two runs aren't frame-matched.

**J/22: no visible change.** Its stern wake (foam width, length and brightness) looks the same; the small PSNR
difference is wave phase between runs. That fits a softening limited to narrow hulls.

So the extra softening at 21834067 doesn't remove either Hobie artefact in these shots. From switches2: only
`-SailingClassicWater` removes both, and `-SailingHideBoat` keeps both. Both come from the V4 water/foam path, and the
wake grid's pressure term on its own isn't enough to clear them.
