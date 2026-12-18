#!/bin/bash
# Rig clearance in both helm views. RigClearance alone sails every boat with the helm drawn (the chase view). After
# HR69Platform, whose view presses leave the Helm (cockpit) view remembered in the settings, every boat starts in the
# cockpit view with the helm hidden: the Lacewing's mainsheet tail once ran to the hidden helm's hand, through the hull.
# Both runs must pass; the tests themselves are unchanged. Run after scripts/build.sh, from the repo root.
set -u
cd "$(dirname "$0")/.."
fail=0
echo "== helm drawn: SailingSim.Visual.RigClearance"
scripts/test.sh SailingSim.Visual.RigClearance || fail=1
echo "== helm hidden (remembered cockpit view): SailingSim.Visual.HR69Platform, then SailingSim.Visual.RigClearance"
scripts/test.sh "SailingSim.Visual.HR69Platform+SailingSim.Visual.RigClearance" || fail=1
exit $fail
