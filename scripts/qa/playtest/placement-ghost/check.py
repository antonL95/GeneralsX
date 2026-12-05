import re
import sys
from pathlib import Path

render_env = {"GENERALSX_TEST_DRAWTRACE": "GondorBarracks,MenFortress", "GENERALSX_TEST_PLACEMENTTRACE": "1"}

PLACEMENT = re.compile(
    r"^TEST placement frame=(\d+) client=\d+ template=(\S+) id=\d+ screen=\S+ world=\S+ ghost=(\S+) back=\S+ "
    r"hidden=(\d) opacity=\S+ lbc=(\S+)", re.MULTILINE)


def ghost_frames(log, template):
    shown = set()
    for frame, model in re.findall(rf"^TEST draw frame (\d+) id \d+ {template} module \S+ model (\S+) ", log, re.MULTILINE):
        if model != "-":
            shown.add(int(frame))
    hidden = {int(frame) for frame in re.findall(
        rf"^TEST draw-visibility frame (\d+) id \d+ {template} module \S+ hidden 1", log, re.MULTILINE)}
    return shown - hidden


def placements(log):
    found = {}
    for frame, template, ghost, hidden, lbc in PLACEMENT.findall(log):
        found[int(frame)] = (template, ghost, hidden, lbc)
    return found


def check_ghost(log, states, template, frames):
    drawn = ghost_frames(log, template)
    missing = [frame for frame in frames if frame not in drawn]
    if missing:
        raise RuntimeError(f"{template} placement ghost not drawn with a model on frames {missing}")
    absent = [frame for frame in frames if states.get(frame, ("",))[0] != template]
    if absent:
        raise RuntimeError(f"{template} placement not active on frames {absent}")
    results = {(states[frame][1], states[frame][3]) for frame in frames if states[frame][3] != "-"}
    if len(results) != 1:
        raise RuntimeError(f"{template} placement legality or position changes with a still anchor: {sorted(results)}")
    print(f"{template} ghost drawn on frames {frames.start} to {frames.stop - 1}, steady {results}")


def check(log):
    states = placements(log)
    check_ghost(log, states, "GondorBarracks", range(44, 52))
    after_escape = sorted(frame for frame in states if 55 <= frame < 64)
    if after_escape:
        raise RuntimeError(f"Esc did not end the placement: placement still active on frames {after_escape}")
    print("Esc ended the placement")
    check_ghost(log, states, "MenFortress", range(66, 84))


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
