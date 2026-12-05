import re
import sys
from pathlib import Path

render_env = {}

CHECK = re.compile(r"^TEST frame (\d+): check GondorFarm canMake \S+ possible \S+ legal (\d+) order (\d+) ai (\d+) .* at (\S+) (\S+) ", re.MULTILINE)


def results(log):
    return {int(frame): (int(legal), int(order), int(ai)) for frame, legal, order, ai, x, y in CHECK.findall(log)}


def expect(found, frame, legal, label):
    if frame not in found:
        raise RuntimeError(f"no placement check on frame {frame} ({label})")
    if (found[frame][0] == 0) != legal:
        raise RuntimeError(f"{label}: placement legal code {found[frame][0]} on frame {frame}, expected {'legal' if legal else 'blocked'}")
    print(f"{label}: legal code {found[frame][0]}")


def check(log):
    if not re.search(r"^TEST frame 32: busy MenPorter id=\d+ busy=1$", log, re.MULTILINE):
        raise RuntimeError("the own porter did not become busy")
    if not re.search(r"^TEST frame 42: setstatus MenPorter id=\d+ WORKER_REPAIRING 1$", log, re.MULTILINE):
        raise RuntimeError("the enemy porter did not get WORKER_REPAIRING")
    found = results(log)
    expect(found, 30, True, "idle own unit on the footprint")
    expect(found, 36, True, "busy own unit on the footprint")
    expect(found, 40, False, "enemy unit on the footprint")
    expect(found, 46, True, "enemy unit repairing on the footprint")


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
