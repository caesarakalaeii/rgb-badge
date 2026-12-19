"""Ripple of CH1 in captures taken AC coupled: ripple.py cap_*.json

Prints peak to peak (all points, and 1st to 99th percentile, which leaves
out single spikes), rms, and the spacing of upward zero crossings, then the
trace in 70 averaged steps, in mV.
"""
import json, sys, statistics as st

for path in sys.argv[1:]:
    d = json.load(open(path))
    dt, v = d["dt"], d["waves"]["1"]
    n, mean = len(v), st.mean(v)
    a = sorted(x - mean for x in v)
    ups = [i for i in range(1, n) if v[i - 1] < mean <= v[i]]
    gaps = [(q - p) * dt for p, q in zip(ups, ups[1:])]
    period = f", crossings {st.median(gaps) * 1e6:.1f} us apart" if len(gaps) > 2 else ""
    print(f"{path}: {dt * 1e6:g} us per point, {n * dt * 1e3:g} ms, p-p {(a[-1] - a[0]) * 1e3:.0f} mV, "
          f"1-99 % {(a[int(n * .99)] - a[int(n * .01)]) * 1e3:.0f} mV, rms {st.pstdev(a) * 1e3:.1f} mV{period}")
    k = n // 70
    print("   " + " ".join(f"{(st.mean(v[i:i + k]) - mean) * 1e3:+.0f}" for i in range(0, n, k)))
