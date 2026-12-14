# 6 · Local shore response

Start after W05-04. Preserve the existing travel field, shared shore shader and lake run-up tests.

- **W06-01** Sample exposure, fetch, shelter, slope, depth and wind orientation at stable shoreline segments. Incorporate available surface and structure data with manual overrides and a conservative unknown-bank fallback. Smooth neighboring classifications and tile boundaries.
- **W06-02** Drive local wavelets, wetting and return flow from a coherent phase on terrain and water. Compare the same bank from two boat positions. Cover quiet coves, exposed banks, mudflats, marsh attenuation, reeds and stones.
- **W06-03** Give bulkheads vertical rise and reflected ripples. Add piling contact, wake shadows, foam gathering, wet bands and breakwater shelter. Do not let run-up climb vertical land.
- **W06-04** Reuse docs/shore-wash/stills.csv and record motion at the ramp, slips, bridge and bulkheads. Check onshore/offshore reversals, recentering and dry-down.

Exit when shore behavior is independent of observer location, the waterline aligns on land and water and sheltered areas remain quieter than exposed ones.
