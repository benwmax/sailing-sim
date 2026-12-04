# Lagoon 42: getting out of irons

From rest in 12 kn, the Lagoon 42 rounds up into the wind within 20 to 30 seconds. She then falls back at about 2 kn
and stays there. It happens on main and after slice 12 (#856), with the trimmer's hands on or off, and the autopilot
can't stop it. The fix in this PR is a crew technique for the Lagoon only, called `FIronsGuard`. Her physics is
unchanged.

## Words used here

- **In irons:** head to wind with no way on. The sails can't drive her and the rudders can't steer her.
- **Backing the jib:** holding the jib on the windward side, so the wind pushes the bow off.
- **Centre of effort / lateral resistance:** where the sails' side force acts, and where the water resists it. With the
  sails' centre well aft of the resistance, the sails turn her into the wind.

## Why she gets stuck

These were measured with a standalone driver: autopilot plus the trimmer, 12 kn of wind on flat water, 180 s.

- **Her balance.** Below about 2 kn her sails turn her into the wind faster than her rudders can answer. Her rig's
  centre of effort (about x -0.8) is well aft of her keels' centre of pressure (+0.93 since #856, +0.3 before). Her two
  rudders are 0.47 m² each on a 15.5 t boat, and their force grows with the square of her speed. Even at speed she
  carries 7 to 10° of weather helm upwind.
- **Her sideways slide.** She first slides sideways at 40 to 45° of leeway at under 1 kn. The keels stall, and she
  never builds speed.
- **The trimmer.** At low speed it sheets both sails in, which drives her further up. With the main eased instead, the
  jib alone at 47° from the wind barely beats her windage (30 m² CdA), so she sits at about 0.8 kn.

Changing the physics (her keels' balance point, her hull's side area) clears the irons. But it breaks her tacks, which
lean on that weather helm today. That is a bigger job, planned for Dec 18.

## The fix: `FIronsGuard`

`FIronsGuard` (`Source/SailingPhysics/Public/IronsGuard.h`) does what a crew does. It sits after the helm and the trim,
and works on a copy of their controls. Only a boat whose `FBoatConfig::IronsGuard.bEnabled` is set uses it, and today
that is the Lagoon 42 alone. Every other boat's controls pass through untouched. It works in four phases:

1. **Watch.** When she is slow, it acts. Slow means under a quarter of the true wind's speed, and never under 1.5 kn.
   - Slow but still more than 40° off the wind (from rest, or coming out of a tack): it goes straight to building way.
   - Slow and inside 40° of the wind for 2 s, or going astern faster than 0.3 kn: it recovers first.
2. **Recover.** It backs the jib, lets the main run and puts the helm hard over, reversed while she goes astern. This
   lasts until the wind is 70° off the bow, on the tack the jib pushes her onto.
3. **Build.** Its own helm holds a close reach at 80°, or her course if that is wider. The main is held off at least
   0.6. It ends once she has made 4 kn for 3 s.
4. **Head up.** It brings her up to the helm's course at 1.5° a second, then hands back. If she slows below the
   threshold on the way up, it goes back to Build.

It never acts while the engine runs. In Easy mode it is called with no course and yields to the player's tiller:
once she is moving it hands back without heading up, and it gives the boat back as soon as the player moves the
tiller.

Its settings are in `FIronsGuardConfig` in `BoatModel.h`. The defaults are the Lagoon's.

## Measured (standalone, 12 kn, flat water)

Each case starts from rest and runs 180 s. Shares are of the time after the first 30 s.

| start TWA | course | without the guard | with the guard |
|---|---|---|---|
| 60 | 45 | irons 100%, 1.95 kn astern | irons 0%, astern 0%, ends at 37° and 4.1 kn |
| 60 | 60 | irons 100%, astern | irons 0%, astern 0%, ends at 55° and 5.5 kn |
| 90 | 45 | irons 100%, astern | irons 0%, astern 0%, ends at 36° and 3.7 kn |
| 90 | 60 | irons 100%, astern | irons 0%, astern 0%, ends at 55° and 5.5 kn |

**A tack at speed.** At 5 kn on a 60° course, the helm tacks her at 90 s. Without the guard she ended in irons, at
2 kn astern. With the guard she goes through, is never astern afterwards, and ends at -55° and 5.5 kn.

**Holding a 45° course.** On a 45° course the autopilot holds her at about 37°. Her rudders sit at the autopilot's
limit against her weather helm. That is the balance problem above, not the guard.

## Tests

`SailingSim.Physics.LagoonIronsGuard` (`Source/SailingSimTests/Private/LagoonIronsTests.cpp`) checks:

- the Lagoon carries the guard, and no other boat does;
- without the guard she lies in irons;
- from rest at 60° and 90° to courses of 45° and 60°, she is never astern after the first 30 s, under 5% in irons,
  sailing at 3 kn or more at the end, and within 12° of her course;
- a tack at speed ends on the new tack and is never astern afterwards;
- motoring never triggers it;
- another boat's controls pass through untouched.

## Hook-up

The game calls the guard from `BoatPhysicsTask.cpp`, once per physics step. That hook goes in a follow-up after the
perf thread's #885, which reworks the same lines:

- In Easy mode it runs after `FEasyHelm`, with no course and yielding to the player.
- In the demo it runs in place of `FDemoIrons`. `FDemoIrons::AppliesTo` returns false for a boat with the guard, so the
  Lagoon has one controller.

This PR is the guard, its config, its test and this page.
