# #855 at e3316597 (f3cb42f5 + the Mac's M_Spray rebuild): film2, the chase-camera spray A/B, PC, Nov 29 2026

The pr855 worktree detached to e3316597 and rebuilt: **MSVC build Succeeded, 0 project warnings, 0 errors**. Dev package
`Packaged\Windows-pr855-e3316597`, warmed. Takes exactly as `../film/`: `rec.ps1` film mode, 3840x2160 Ultra, Gulf
launch 2, Mistral with `-SailingWindFrom=315`, demo at TWA +65 (about 250 T), the default chase camera, 8 s warm-up then
120 frames at 1/30 s. Into the sun and sun behind (`-SailingCamYaw=180`) at `-SailingHour=16.5`, each **fix** (as is) /
`-SailingClassicSprayLight` / `-SailingNoSpray`; plus a **midday pair** at `-SailingHour=12`, fix and classic. The three
versions line up frame for frame (boat, waves, clouds in the same places), as in film/.

## Numbers (frame 60, the water band: rows 1100-2160 of the 4K frame)

| View | mean luma: no spray | classic | fix | spray's added light, classic -> fix | mean abs. difference from no spray, classic -> fix |
|---|---|---|---|---|---|
| Into the sun | 60.85 | 63.86 | 62.54 | +3.01 -> **+1.69** | 4.35 -> **3.51** |
| Sun behind | 62.03 | 66.25 | 64.88 | +4.23 -> **+2.85** | 8.66 -> **6.87** |

| Midday (12:00) | fix | classic |
|---|---|---|
| mean luma, frames 30 / 60 / 90 | 51.03 / 51.71 / 45.09 | 50.77 / 51.40 / 44.91 |

## Read

- **The blotches are still there with the fix**, same places and sizes (`zoom2x-sun-behind-...`: fix top, classic middle,
  no spray bottom; `zoom2x-into-sun-...`). **They are dimmer and a little greyer**: the light the spray adds to the water
  drops by about a third (into the sun 3.0 -> 1.7, sun behind 4.2 -> 2.9 luma), and its total difference from the no-spray
  frame by about a fifth. Into the sun the heaviest tan streaks low on the left are mostly gone; fainter streaks remain
  to the right.
- **They're still spray**: `-SailingNoSpray` removes them in both views, as in film/.
- **Midday isn't dimmer with the fix**: slightly brighter (+0.2 to +0.3 luma) at frames 30, 60 and 90
  (`crop-midday-f060-fix-top-classic-bottom`, `midday-f060-*`).

So e3316597 softens the backlit blotches but doesn't remove them. The 8 takes' PNGs are kept until the queue's end,
then encoded with film/'s (PNGs removed on a pass).
