# Water-stutter clips (wst2): per-frame motion of two water patches, frame gaps, repeated frames, periodicity.
import json, subprocess, sys
import numpy as np

D = 'D:/dev/ss-fix/Artifacts/bench/wst2/'
PATCHES = [(500, 380, 352, 176), (1250, 400, 304, 192)]  # x, y, w, h (open water left and right of the boat)
tags = sys.argv[1:] or ['A-asis', 'B-nomotionblur', 'C-velocitypass0-cooked', 'D-maxfps30', 'E-maxfps40', 'A-stopped',
                        'A-uncooked', 'C-velocitypass0-uncooked', 'pr868-sailing', 'pr868-classic-sailing',
                        'pr868-still', 'pr868-classic-still']


def pts(path):
    o = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'frame=pts_time',
                        '-of', 'csv=p=0', path], capture_output=True, text=True).stdout.split()
    return np.array([float(x) for x in o if x and x != 'N/A'])


def patch_frames(path, x, y, w, h):
    cmd = ['ffmpeg', '-v', 'error', '-i', path, '-vf', f'crop={w}:{h}:{x}:{y},format=gray', '-f', 'rawvideo', '-']
    raw = subprocess.run(cmd, capture_output=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, h, w).astype(np.float32)


out = {}
for t in tags:
    p = D + t + '.mkv'
    ts = pts(p)
    dt = np.diff(ts) * 1000
    diffs = []
    for (x, y, w, h) in PATCHES:
        f = patch_frames(p, x, y, w, h)
        diffs.append(np.abs(np.diff(f, axis=0)).mean(axis=(1, 2)))
    n = min(len(dt), *(len(d) for d in diffs))
    dt = dt[:n]; d = np.mean([dd[:n] for dd in diffs], axis=0)
    t0 = ts[1:n + 1] - ts[0]
    rep = d < 0.05                      # a repeated frame: nothing moved in either patch
    med = np.median(d[~rep]) if (~rep).any() else 0
    # motion per ms of capture time: a jump after a stall shows as a large step over a long gap
    rate = d / np.maximum(dt, 1)
    rmed = np.median(rate[~rep])
    spikes = np.where((~rep) & (d > 2.5 * med))[0]
    gaps = np.where(dt > 40)[0]
    # periodicity of the motion series (autocorrelation, 0.5-4 s)
    fps = 1000 / np.median(dt)
    s = d - d.mean()
    ac = np.correlate(s, s, 'full')[len(s) - 1:]; ac /= ac[0]
    lo, hi = int(0.5 * fps), min(int(4 * fps), len(ac) - 1)
    k = lo + int(np.argmax(ac[lo:hi])) if hi > lo else 0
    out[t] = dict(frames=int(n + 1), seconds=round(float(ts[-1] - ts[0]), 2), capture_fps=round(float(fps), 1),
                  repeated=int(rep.sum()), gaps_over_40ms=int(len(gaps)), longest_gap_ms=round(float(dt.max()), 1),
                  median_motion=round(float(med), 3), spikes=int(len(spikes)),
                  spike_times=[round(float(t0[i]), 2) for i in spikes[:40]],
                  spike_sizes=[round(float(d[i] / med), 1) for i in spikes[:40]],
                  gap_times=[round(float(t0[i]), 2) for i in gaps[:40]],
                  ac_peak_s=round(k / fps, 2), ac_peak=round(float(ac[k]), 3) if k else 0)
    np.savetxt(D + t + '.motion.csv', np.c_[t0, dt, d, rep], delimiter=',', fmt='%.4f',
               header='t_s,dt_ms,patch_motion,repeated', comments='')
    print(t, json.dumps(out[t]), flush=True)
json.dump(out, open(D + 'motion-summary.json', 'w'), indent=1)
