"""Plug-in recorder: arm a single shot, wait for the trigger, save all four
channels as cap_<HHMMSS>.json, re-arm. Runs until killed, or once.

    python3 capture.py           # 700 points per channel, 100 us apart at 5 ms/div
    python3 capture.py --shots   # plus a screenshot per capture
    python3 capture.py --force   # trigger at once: a check without a plug-in
    python3 capture.py --once    # stop after the first capture

A screenshot costs about 10 s, long enough to miss a quick replug.

Set up the trigger and the timebase first (see scope.py), e.g. CH1 = VCC
(C5) rising through 3 V, 5 ms/div for the whole start-up or 20 us/div for
the edge itself:
    python3 scope.py ':TRIGger:SOURce CHANnel1' ':TRIGger:LEVel 0.3' ':TIM:SCAL 0.005'
"""
import json, os, sys, time
import scope

while True:
    scope.write(":RUN")  # a scope left in STOP does not arm (seen on 2026-12-19)
    scope.write(":TRIG:SWE SING")
    time.sleep(0.5)
    if "--force" in sys.argv:
        scope.wait_for("READY")
        scope.write(":TRIGger:FORCe")
    scope.wait_for("STOP", timeout=float("inf"))  # not TRIGED: the record is still being stored then
    stamp = time.strftime("%H%M%S")
    waves = {}
    for _ in range(10):
        time.sleep(0.5)
        try:
            for ch in (1, 2, 3, 4):
                dt, waves[ch] = scope.wave(ch)
            break
        except IOError as e:
            err = e
    else:  # a lost capture must not end the recorder
        print(f"lost {stamp}: {err}", flush=True)
        continue
    with open("cap.tmp", "w") as f:  # rename when complete: a kill must not leave half a capture
        json.dump({"dt": dt, "waves": waves}, f)
    os.replace("cap.tmp", f"cap_{stamp}.json")
    if "--shots" in sys.argv:
        scope.screenshot(f"cap_{stamp}.png")
    print(f"captured {stamp}", flush=True)
    if "--once" in sys.argv:
        break
