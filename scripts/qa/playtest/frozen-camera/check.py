import re

FREEZE = 40


def check(log):
    if f"TEST frozen-camera start frame={FREEZE} frozen=1 moving=1" not in log:
        raise RuntimeError("The scripted camera move did not freeze time")
    if not re.search(r"^TEST frozen-camera end frame=75 frozen=0 moving=0 ", log, re.M):
        raise RuntimeError("Time did not continue after the scripted camera move")
    passes = [int(number) for number in re.findall(r"^TEST frozen-pass frame=\d+ pass=(\d+)$", log, re.M)]
    if passes != list(range(1, 30 + 1)):
        raise RuntimeError(f"Expected 30 drawn passes while time was frozen, got {passes}")


render_env = {"PLAYTEST_FROZEN_PASSES": "1", "PLAYTEST_PIN_DYNAMIC_LOD": "1"}
