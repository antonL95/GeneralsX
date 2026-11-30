import re


render_env = {"PLAYTEST_FACTION": "FactionMirkwood"}


def check(log):
    if not re.search(r"^TEST player 10 Player_1 template=FactionMirkwood ", log, re.MULTILINE):
        raise AssertionError("expected to start as FactionMirkwood")

    def tooltip(frame):
        found = re.search(rf"^TEST tooltip {frame} shown=\d kind=box text=(.*)$", log, re.MULTILINE)
        if not found:
            raise AssertionError(f"no tooltip box logged at frame {frame}")
        return found[1]

    hero = tooltip(34)
    for text in ("Recruit Grimbeorn", "Requires a Beorning Lodge to be built", "Level: "):
        if text not in hero:
            raise AssertionError(f"Grimbeorn tooltip misses {text!r}: {hero}")
    if "Prerequisite missing" in hero:
        raise AssertionError(f"Grimbeorn tooltip still shows the placeholder: {hero}")
    fallen = tooltip(35)
    if "Revive Legolas" not in fallen or "Level: " not in fallen:
        raise AssertionError(f"fallen hero tooltip is not the revive text: {fallen}")
    upgrade = tooltip(44)
    if "Research upgrade at Thranduil" not in upgrade:
        raise AssertionError(f"locked upgrade tooltip misses its authored prerequisite: {upgrade}")
