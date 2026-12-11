# Sea in the cabin after a knockdown (Dec 6 2026)

## What was wrong

On the Mac, in the Ocean gale at 45 kn (`-SailingOceanGale -SailingWind=45`, J/22, High, helm view), foam showed inside
the cabin through the companionway. The foam had dark cells and white edges. The Mac's telemetry gave the reason:

- She had been knocked down to 73.7 deg.
- At the still she was sailing on at 54.6 deg.
- `-SailingNoHullClip` gave the same picture.

Capsize water (docs/capsize-water/) turns the hull clip off past 60 deg of tilt. Lying on her side, the clip had dug a
trench in the sea beside her deck. It turned the clip back on only under 50 deg. Between the two, the sea was drawn
straight through her hull, so its foam showed in the cabin. The clip was off, which is why `-SailingNoHullClip`
changed nothing.

## The change

`FHullClipOverSwitch` (`HullClip.h`) still turns the clip off past 60 deg. It turns it back on once she has been under
57 deg for 1.5 s. Under 60 deg the clip does what it always does for a boat that never went that far over.
The 1.5 s hold, not a wide band, keeps the edge from flickering. A roll back over 57 restarts the hold, so a gale
rolling her between 52 and 62 deg leaves the clip off rather than popping it on and off each roll. A boat swap resets it.

- Code only (`HullClip.h`, `WaterSurface.cpp/.h`), no material change.
- Test: `SailingSim.Visual.HullClipOverSwitch`. The log has `Hull clip off|on at tilt X deg` at each change.
- Past 60 deg, and for 1.5 s after she comes back under 57, the sea still shows through her hull, as before. A real cure is a clip that knows her cabin trunk and
  drops only water inside her. That is a change to `M_WaterV4`, which needs the material queue.

## Checks

1. Mac: `scripts/build.sh` and `scripts/test.sh SailingSim.Visual`.
2. Mac: the same 45 kn gale helm still as the bug. After the knockdown, at about 55 deg, the cabin should show no foam.
   Count the `Hull clip off|on` log lines.
3. Mac: the 32 kn card. No trench beside the deck while she is far over.
4. PC: MSVC build and `SailingSim.Visual`.
