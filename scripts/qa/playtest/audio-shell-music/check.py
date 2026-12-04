import re
import sys
from pathlib import Path


def check(log):
    for frame, cue in ((20, "ShellLowLOD01"), (30, "ShellLowLODNew2")):
        if f"AUDIO MISC frame={frame} shell shown=1" not in log:
            raise RuntimeError(f"The return menu did not open at frame {frame}")
        events = re.findall(rf"AUDIO TRACE frame={frame} kind=music-queue owner=\d+ handle=\d+ event=(\S+)", log)
        expected = [cue, "Shell2Music", cue]
        if events != expected:
            raise RuntimeError(f"Frame {frame} queued {events}, expected {expected}")
        print(f"Frame {frame} queued {events}")


if __name__ == "__main__":
    check(Path(sys.argv[1]).read_text(errors="replace"))
