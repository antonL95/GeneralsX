import re


def check(log):
    def portraits(frame):
        return sorted(set(re.findall(rf"TEST roster {frame} slot=\d+ GondorBoromir builders=0 alive=(\d)", log)))

    if portraits(28) != ["1"]:
        raise AssertionError(f"living hero portrait missing before the kill: {portraits(28)}")
    if portraits(70) != ["0"]:
        raise AssertionError(f"fallen portrait missing while the body remains: {portraits(70)}")
    if portraits(360):
        raise AssertionError(f"fallen portrait still listed after the body was removed: {portraits(360)}")
    if not re.search(r"TEST hero 360 Player_1 \d+ GondorBoromir state=revivable alive=0", log):
        raise AssertionError("hero is not revivable after the portrait left")
