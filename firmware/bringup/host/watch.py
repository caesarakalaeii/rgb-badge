"""Watch U2's own I2C pins on cc:d8 and log its state every 5 s, with the
probes as placed on 2026-12-17 17:00: CH1 U2's SDA pin, CH2 U2's SCL pin
(both cut free of the bus). Stuck = the SDA pin toggles (6.4 ms loop).

    python3 watch.py             # until killed
    python3 watch.py 6 480       # until 6 power-ups or 480 s
    python3 watch.py check       # self-check of the classification, no scope

Polls in AUTO mode, so it needs no trigger and cannot miss a state, only
the first milliseconds of a start-up (capture.py records those). The two
channels of one poll come from acquisitions about 2.5 s apart. Leave the
board at least 15 s in each state. Records that are neither plain healthy
nor off are saved as <state>_<HHMMSS>.json in the current directory.
"""
import json, statistics as st, sys, time


def classify(sda, scl):
    edges = sum(1 for i in range(len(sda) - 1) if (sda[i] > 2.4) != (sda[i + 1] > 2.4))
    lo = [scl[i] for i in range(len(sda)) if sda[i] < 1.0]
    hi = [scl[i] for i in range(len(sda)) if sda[i] > 4.0]
    if max(sda) < 1.5 and max(scl) < 1.5:
        state = "off"
    elif edges > 4 and lo and hi:
        state = "STUCK"
    elif min(sda) > 4 and min(scl) > 4:
        state = "healthy"
    else:  # a record across a plug or unplug, or SCL held low by hand
        state = "other"
    msg = f"{state:7s} SDA {min(sda):.2f}..{max(sda):.2f} V edges {edges}, SCL {min(scl):.2f}..{max(scl):.2f} V"
    if state == "STUCK":
        msg += f", SCL while SDA low {st.mean(lo):.2f} V, while SDA high {st.mean(hi):.2f} V"
    return state, msg


def selfcheck():
    loop = [0.0 if (i // 32) % 2 else 4.8 for i in range(700)]
    assert classify(loop, [4.76] * 700)[0] == "STUCK" and "SDA low 4.76" in classify(loop, [4.76] * 700)[1]
    assert "SDA low 0.00" in classify(loop, [0.0] * 700)[1]
    assert classify([4.76] * 700, [4.76] * 700)[0] == "healthy"
    assert classify([0.0] * 700, [0.02] * 700)[0] == "off"
    unplug = [4.8 - i * 0.004 + (0.1 if i % 2 else -0.1) for i in range(700)]  # noisy ramp, never below 1 V
    assert classify(unplug, unplug)[0] == "other"
    assert classify([0.0] * 300 + [4.8] * 400, [0.0] * 300 + [4.8] * 400)[0] == "other"
    assert classify([4.76] * 700, [0.0] * 700)[0] == "other"


if __name__ == "__main__":
    selfcheck()
    if sys.argv[1:] == ["check"]:
        sys.exit(print("ok"))
    import scope
    want = int(sys.argv[1]) if len(sys.argv) > 1 else float("inf")
    limit = float(sys.argv[2]) if len(sys.argv) > 2 else float("inf")
    for c in (":RUN", ":TRIGger:SWEep AUTO", ":TRIGger:SOURce CHANnel1", ":TRIGger:EDGE:SLOPe NEGative",
              ":TRIGger:LEVel 0.2", ":TIM:SCAL 0.005", ":TIM:OFFS 0.025"):
        scope.write(c)
        time.sleep(0.25)
    t0, ups, prev = time.time(), 0, None
    while ups < want and time.time() - t0 < limit:
        try:
            dt, sda = scope.wave(1)
            dt, scl = scope.wave(2)
            state, msg = classify(sda, scl)
            if state in ("STUCK", "other"):
                with open(f"{state}_{time.strftime('%H%M%S')}.json", "w") as f:
                    json.dump({"dt": dt, "waves": {1: sda, 2: scl}}, f)
        except Exception as e:  # a lost poll costs 5 s, a dead watcher costs the replugs done meanwhile
            print(time.strftime("%T"), "poll failed", repr(e), flush=True)
            time.sleep(0.5)
            continue
        if prev == "off" and state != "off":
            ups += 1
            msg += f"   <- power-up {ups}"
        print(time.strftime("%T"), msg, flush=True)
        prev = state
