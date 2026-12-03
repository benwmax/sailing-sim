# Evenness of the water's motion between successive new frames (repeats dropped), per clip.
import json
import numpy as np
D = 'D:/dev/ss-fix/Artifacts/bench/wst2/'
s = json.load(open(D + 'motion-summary.json'))
res = {}
for t in s:
    a = np.loadtxt(D + t + '.motion.csv', delimiter=',', skiprows=1)
    tt, dt, d, rep = a[:, 0], a[:, 1], a[:, 2], a[:, 3] > 0
    # merge a repeat's capture time into the next new frame: that frame carries the game's whole step
    m, gap, acc = [], [], 0.0
    for i in range(len(d)):
        acc += dt[i]
        if not rep[i]:
            m.append(d[i]); gap.append(acc); acc = 0.0
    m = np.array(m); gap = np.array(gap)
    med = np.median(m); r = m / med
    # run-to-run ratio: a step much smaller then much larger than its neighbour is a held-then-caught-up texture
    nb = m[1:] / np.maximum(m[:-1], 1e-6)
    res[t] = dict(new_frames=len(m), game_fps=round(1000 / np.mean(gap), 1),
                  frame_ms_p50=round(float(np.median(gap)), 1), frame_ms_p99=round(float(np.percentile(gap, 99)), 1),
                  under_half=round(100 * float((r < 0.5).mean()), 1), over_1_5x=round(100 * float((r > 1.5).mean()), 1),
                  motion_cv=round(float(m.std() / m.mean()), 3),
                  neighbour_jump_pct=round(100 * float(((nb > 1.8) | (nb < 1 / 1.8)).mean()), 1))
    print(t, res[t])
json.dump(res, open(D + 'evenness.json', 'w'), indent=1)
