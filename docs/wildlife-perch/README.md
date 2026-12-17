# Birds on the markers (Dec 17 2026)

`docs/wildlife-2` listed "perched birds on markers and pilings" as still to do. The tables already name the birds: the
species with `perch` among their habitats (Galveston Bay and the Gulf: brown pelicans, terns, cormorants; Ray Hubbard:
cormorants, Forster's terns, ospreys; Marseille: shags).

## What changed

- `FWildBird::bPerches` is read from the table (`perch` still also counts as harbour habitat, as before).
- `FBirdFlocks::SetPerches` takes the places a bird can stand on, `SetWaterLevel` the water's level over their datum.
  `AWildlifeActor` gives it every charted beacon (its piles, top 4.5 m or the light's height; 3 birds) and light
  structure (top 6 m or the light's height; 4 birds), the same tops `ANavaidsActor` draws, and the tide each frame.
  Buoys are left out: they roll, and a bird drawn standing on one would slide.
- A new flock of a perching bird (not a roost flight or a migrant) takes a free perch inside the band it is laid in
  with a chance of `kPerchShare` (0.35), as many birds as the perch holds, standing round its top a body's width apart
  and facing the wind. It counts as a resting flock: it stays its usual time, a boat flushes it at the bird's flush
  distance, and it flies off and settles on the water as a raft does. Its draws are its own (`TripRand`), so the flock
  stream and every bird without the habitat are laid exactly as before; with no perches nothing changes.
- A bird down more than half a metre over the water is drawn standing, never floating (the wave ride would have pulled
  a bird waiting its turn to take off from a perch down onto the waves).

Galveston Bay has 599 beacons and 4 lights, the Gulf passage 241 and 3, the composed coast 682 and 4, Marseille 18 and
42. The marina's timber pilings are perches too, one bird each (`AWildlifeActor::PerchesFor`, mirroring
`AMarinaActor::BuildGeometry`'s row pilings every 9 m at 1.9 m and the finger tips' piles at 1.5 m), so Ray Hubbard,
which has no charted markers, gets its cormorants and terns on the club's piles.

## Checks

`SailingSim.Wildlife.Perches`: a bird without the habitat is laid identically with and without perches; perching birds
stand on a ring of markers at their tops over a 0.4 m tide, never more than a perch holds, every bird standing that high
is on a perch, none floats at a perch's height; a boat sailing at an occupied perch flushes it every time; Galveston Bay
and Ray Hubbard each have perches, nearly all over the water. The rest of
`SailingSim.Wildlife` is unchanged. `-SailingNoPerches` compares; the actor's start line counts the perches.

## Tops and rings (check against the models)

Each perch's top is the surface a bird stands on in the model (`Tools/blender/build_navaids.py`, `AMarinaActor`):

| perch | top | birds | where they stand |
|---|---|---|---|
| beacon (three-pile dolphin) | its charted light height, at least 4.5 m over the datum: the platform | 3 | 0.3 m round the light |
| light, steel tower | 9.1/9.68 of its top (the deck under the lantern) | 4 | 0.45 m round the lantern |
| light, mole tower (IALA A) | 8.5/9.68 of its top (the gallery) | 4 | 1 m round the lantern |
| marina row piling | 2.0 m (1.9 m and its cap) | 1 | on the middle |
| finger tip pile | 1.6 m | 1 | on the middle |

Heights are over the datum; the birds stand at the top less the tide, as the navaids follow the tide.
`-SailingBirdRaft=<bird>,<north>,<east>,<n>` within 3 m of a perch puts a perching bird's flock on it, for stills.
