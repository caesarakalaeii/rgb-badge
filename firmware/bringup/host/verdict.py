"""Classify plug-in captures from capture.py, with the probes as soldered on
cc:d8: CH1 VCC (C5), CH2 V18 (C7), CH3 U2's own SDA pin (cut free, 10k to
V5V), CH4 VIN (C47 +). Stuck = U2's SDA pin keeps toggling after start-up.

    python3 verdict.py [HHMMSS]   # captures from that time on
"""
import glob, json, sys, statistics as st


def classify(j):
    w = {int(ch): v for ch, v in j["waves"].items()}
    n = len(w[1])
    start = next((i for i in range(n) if w[2][i] > 1.5), None)  # V18 up = U2 powered
    if start is None:
        return "U2 never powered in window (an unplug can trigger too)"
    tail = range(start + round(0.01 / j["dt"]), n)  # from 10 ms after start-up
    sda_edges = sum(1 for i in tail[:-1] if (w[3][i] > 2.4) != (w[3][i + 1] > 2.4))
    m = st.median(w[2][i] for i in tail)
    v18_steps = sum(1 for i in tail[:-1] if (w[2][i] > m + 0.04) != (w[2][i + 1] > m + 0.04))
    return (f"{'STUCK' if sda_edges > 4 else 'ok   '} SDA-pin edges {sda_edges}, V18 steps {v18_steps}, "
            f"VIN before {w[4][0]:.2f} V after {w[4][-1]:.2f} V, SDA pin now {w[3][-1]:.2f} V")


if __name__ == "__main__":
    since = sys.argv[1] if len(sys.argv) > 1 else "000000"
    for f in sorted(glob.glob("cap_*.json")):
        if f[4:10] >= since:
            print(f[4:10], classify(json.load(open(f))))
