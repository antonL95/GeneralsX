import re
import sys
from pathlib import Path

render_env = {"GENERALSX_TEST_DRAWTRACE": "GondorBarracks,RohanFortressCitadel", "GENERALSX_TEST_PLACEMENTTRACE": "1"}


def ghost_frames(log, template):
    shown = set()
    for frame, model in re.findall(rf"^TEST draw frame (\d+) id \d+ {template} module \S+ model (\S+) ", log, re.MULTILINE):
        if model != "-":
            shown.add(int(frame))
    hidden = {int(frame) for frame in re.findall(
        rf"^TEST draw-visibility frame (\d+) id \d+ {template} module \S+ hidden 1", log, re.MULTILINE)}
    return shown - hidden


def placement(log, frames):
    lines = {int(frame): (screen, ghost, checked, lbc) for frame, screen, ghost, checked, lbc in re.findall(
        r"^TEST placement frame=(\d+) client=\d+ screen=(\S+) world=\S+ ghost=(\S+) back=\S+ checked=(\d) lbc=(\d+)",
        log, re.MULTILINE)}
    return {frame: lines.get(frame) for frame in frames}


def check(log):
    for template, frames in (("GondorBarracks", range(44, 62)), ("RohanFortressCitadel", range(66, 84))):
        drawn = ghost_frames(log, template)
        missing = [frame for frame in frames if frame not in drawn]
        if missing:
            raise RuntimeError(f"{template} placement ghost not drawn with a model on frames {missing}")
        states = placement(log, frames)
        if any(state is None for state in states.values()):
            raise RuntimeError(f"{template} placement update missing on frames {[f for f, s in states.items() if s is None]}")
        results = {(state[1], state[3]) for state in states.values() if state[2] == "1"}
        if len(results) != 1:
            raise RuntimeError(f"{template} placement legality or position changes with a still cursor: {sorted(results)}")
        print(f"{template} ghost drawn on frames {frames.start} to {frames.stop - 1}, position and legality steady {results}")


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
