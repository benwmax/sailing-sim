# #885 demo irons fix at e4cf163b + main on the PC (Dec 4 2026, 10:14-12:00 local)

**Source:** branch `claude/demo-irons-1796394941` tip e4cf163b (with the multihull demo beat), merged locally with origin/main b0ef20c34. Not pushed. The earlier run on d5bab0b5 was stopped after its build (clean) when the head moved.

| Step | Result |
|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors**; no C4251/shadowing/link lines |
| `SailingSim.Physics` | 105: 95 clean, 10 with warnings, **0 failed** (101 min) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

**`SailingSim.Physics.DemoIrons`** (passes):
- Hobie 16 at 10 kn: sailing after 14.5 s, moving 88% (without the fix: 0%, TWA 3, -1.5 kn).
- Hobie 16 at 14 kn: sailing after 10.5 s, moving 91% (without: 0%, TWA 1, -2.1 kn).
- J/22 at 10 kn: sailing after 21.3 s (without: 26.4 s).
- Hobie 16 demo beat:
  - 8 kn: in irons 0%, 5.5 kn (12 s legs at 45: 24% in irons, 1.6 kn).
  - 12 kn: in irons 0%, 8.7 kn (12 s legs at 45: 0%, 5.6 kn).

**`SailingSim.Physics.EasyMode`** (passes):
- 15 kn beam reach: max heel 13.2 (cap 24.7), course within 1.7 deg, 6.19 kn.
- 22 kn, 30% gusts: max heel 21.4 on Easy, 35.1 on Realistic.
- ILCA 7, 22 kn gusty, Easy: max heel 13.7 (cap 15.2).
- Irons at 10 kn: Easy is sailing after 21.1 s (TWA -48, 5.6 kn); Realistic stays at TWA -9, -1.8 kn.
- Crude tack on Easy:
  - 6 kn: TWA -43, 3.7 kn, heel 5.3.
  - 10 kn: TWA -43, 5.2 kn, heel 7.6.
  - 15 kn: TWA -42, 5.5 kn, heel 14.5.

**`SailingSim.Physics.EasyHeelCapAground`** passes. Lagoon lines are left out (the Lagoon is withdrawn).

The 30 min Hobie soak on #885 was dropped in the trimmed schedule.
