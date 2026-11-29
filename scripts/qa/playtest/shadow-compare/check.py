import runpy
import sys
from pathlib import Path
import re


render_env = {"GENERALSX_TRACE_RETAIL_SHADOWS": "1"}
check_footprint = runpy.run_path(str(Path(__file__).resolve().parent.parent / "shadow_footprint.py"))["check_footprint"]


def check(log):
    passes = [dict(re.findall(r"(\w+)=(\S+)", line))
              for line in log.splitlines() if line.startswith("[Retail Shadow] pass=")]
    if not passes:
        raise RuntimeError("No retail shadow pass ran")
    if any(entry["target"] != "00000000" or entry["clear"] != "00000000" or entry["failures"] != "0"
           for entry in passes):
        raise RuntimeError("A shadow caster pass failed to render")
    check_footprint(log, [30, 31, 32], [42, 43], (1434.0, 805.0), (789.0, 443.0))
    print(f"Retail shadow passes {len(passes)}", file=sys.stderr)
