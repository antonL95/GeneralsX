import re

CLEAR = 1
FOGGED = 3
EXPECTED = {33: FOGGED, 55: CLEAR, 66: FOGGED, 130: FOGGED, 150: CLEAR}


def check(log):
    seen = {
        int(frame): int(status)
        for frame, status in re.findall(r"TEST frame (\d+): seen GondorPippin id=\d+ by \d+ status (\d)", log)
    }
    if seen != EXPECTED:
        raise RuntimeError(f"Fog status is {seen}, expected {EXPECTED}")
