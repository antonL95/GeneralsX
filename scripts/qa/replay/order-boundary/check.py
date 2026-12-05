import argparse
from pathlib import Path


def load_steps(path):
    with path.open(encoding="ascii") as stream:
        return [(int(frame), crc) for frame, crc in map(str.split, stream)]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("recording", type=Path)
    parser.add_argument("playback", type=Path)
    args = parser.parse_args()

    record_log = (args.recording / "run.log").read_text(errors="replace").splitlines()
    playback_log = (args.playback / "run.log").read_text(errors="replace").splitlines()
    for frame in (3445, 3454, 3501):
        prefix = f"TEST snapshot queue frame={frame} "
        if not any(row.startswith(prefix) for row in record_log):
            raise SystemExit(f"Missing recorded production queue at frame {frame}")
    for row in playback_log:
        if "REPLAY_CRC_MISMATCH" in row:
            raise SystemExit(row)

    window = range(3603)
    recorded_steps = load_steps(args.recording / "steps.crc")
    replayed_steps = load_steps(args.playback / "steps.crc")
    for steps in (recorded_steps, replayed_steps):
        if [frame for frame, _ in steps] != list(window):
            raise SystemExit("Expected one CRC per frame from 0 through 3602")
    for (frame, recorded), (_, replayed) in zip(recorded_steps, replayed_steps):
        if recorded != replayed:
            raise SystemExit(f"Frame {frame}: recorded CRC {recorded}, replayed CRC {replayed}")
    recorded_snapshots = [row for row in record_log if row.startswith("TEST snapshot ")]
    replayed_snapshots = [row for row in playback_log if row.startswith("TEST snapshot ")]
    if recorded_snapshots != replayed_snapshots:
        raise SystemExit("Recorded and replayed snapshots differ")
    print(f"PASS replay order boundary, {len(window)} steps and {len(recorded_snapshots)} snapshot rows")


if __name__ == "__main__":
    main()
