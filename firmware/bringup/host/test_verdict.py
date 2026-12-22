"""verdict.classify() on synthetic plug-ins at two timebases (100 us and
20 us per point):  python3 test_verdict.py"""
import verdict


def capture(dt, stuck):
    t = [i * dt for i in range(round(0.07 / dt))]
    on = [x >= 0.01 for x in t]  # plug-in 10 ms into the record
    sda = [4.8 * o * (not stuck or (x - 0.01) % 0.0064 < 0.0029) for x, o in zip(t, on)]
    return {"dt": dt, "waves": {"1": [4.8 * o for o in on], "2": [1.8 * o for o in on], "3": sda,
                                "4": [0.0 if stuck else 4.8 * o for o in on]}}


for dt in (1e-4, 2e-5):
    assert verdict.classify(capture(dt, True)).startswith("STUCK"), dt
    assert verdict.classify(capture(dt, False)).startswith("ok"), dt
print("ok")
