# #878 round 4 at 833ee1e9 + main on the PC: TackFaceAhead on SampleAhead/SampleExact (Dec 3 2026, 14:38-15:18 local)

**Source:** branch `claude/project-thread-4vo2cu` tip 833ee1e9, merged with origin/main ce4566af5. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| Package | `Packaged\Windows-pr878-833ee1e9`, warm-up exit 0 |
| Traced Gulf run | 30 min, exit 0; the same args and trace window as rounds 2 and 3; 872 MB trace |
| Ticks analysed | 16,318 (after the trace's first 2 s) |

## Result: no tick over 40 ms

**0 ticks over 40 ms.** Round 3 had 9: 7 demo pilot and 2 AI boat, all in `Sailing_Phys_PilotTackFaceAhead` at 23-30 ms. So there are no phases to list this round, and no `PilotTackFaceAhead` spike reaches 40 ms.

The longest ticks in the window (game-thread `FEngineLoop::Tick`, ms): **29.6**, 28.7, 28.2, 27.5, 27.2, 27.2, 27.1, 26.5, 25.6. Median 18.3, p99 21.4. One open-ended row at the trace's end is skipped.

These sub-40 ticks weren't broken down by phase: the analysis only splits ticks over 40 ms. Say if you want the top ten split the same way.
