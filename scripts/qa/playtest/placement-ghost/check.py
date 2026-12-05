import re
import sys
from pathlib import Path

render_env = {"GENERALSX_TEST_DRAWTRACE": "GondorBarracks", "GENERALSX_TEST_PLACEMENTTRACE": "1"}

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


PIECE = re.compile(
    r"^TEST placement-piece frame=(\d+) template=(\S+) index=(\d+) world=(\S+),(\S+),\S+ distance=(\S+) "
    r"offset=(\S+) hidden=(\d) opacity=(\S+) lbc=(\S+)", re.MULTILINE)


def check_castle_pieces(log, frames):
    pieces = {}
    for frame, template, index, x, y, distance, offset, hidden, opacity, lbc in PIECE.findall(log):
        pieces.setdefault(int(frame), []).append((template, int(index), float(distance), float(offset), hidden, float(opacity), lbc))
    empty = [frame for frame in frames if not pieces.get(frame)]
    if empty:
        raise RuntimeError(f"MenFortress placement shows no castle camp pieces on frames {empty}")
    counts = {len(pieces[frame]) for frame in frames}
    if len(counts) != 1 or counts.pop() < 5:
        raise RuntimeError(f"MenFortress camp piece count is unsteady or too small: {sorted({len(pieces[f]) for f in frames})}")
    for frame in frames:
        for template, index, distance, offset, hidden, opacity, lbc in pieces[frame]:
            if hidden != "0" or opacity <= 0.0:
                raise RuntimeError(f"camp piece {index} {template} invisible on frame {frame}: hidden {hidden} opacity {opacity}")
            if abs(distance - offset) > 2.0:
                raise RuntimeError(f"camp piece {index} {template} at {distance:.1f} from the anchor, authored offset {offset:.1f}")
    print(f"MenFortress placement shows {len(pieces[frames[0]])} camp pieces at their authored offsets on frames {frames[0]} to {frames[-1]}")


def check(log):
    states = placements(log)
    check_ghost(log, states, "GondorBarracks", range(44, 55))
    check_castle_pieces(log, list(range(62, 84)))


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
