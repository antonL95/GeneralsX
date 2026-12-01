import sys


def load(path):
    steps = []
    with open(path, encoding="ascii") as handle:
        for number, line in enumerate(handle, 1):
            parts = line.split()
            if not parts:
                continue
            if len(parts) != 2:
                sys.exit(f"{path}:{number}: expected 'frame crc', got {line.rstrip()!r}")
            steps.append((int(parts[0]), parts[1].upper()))
    return steps


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: compare_step_crc.py FIRST_LOG SECOND_LOG")
    first = load(sys.argv[1])
    second = load(sys.argv[2])
    for (frame_a, crc_a), (frame_b, crc_b) in zip(first, second):
        if frame_a != frame_b or crc_a != crc_b:
            print(f"DIFFER frame={frame_a} first={crc_a} second_frame={frame_b} second={crc_b}")
            return 1
    if len(first) != len(second):
        common = min(len(first), len(second))
        print(f"DIFFER length first={len(first)} second={len(second)} identical_steps={common}")
        return 1
    last = first[-1] if first else (0, "")
    print(f"IDENTICAL steps={len(first)} last_frame={last[0]} last_crc={last[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
