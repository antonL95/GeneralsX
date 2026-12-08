#!/bin/sh
set -eu
export LC_ALL=C

build=${1:?build directory required}
outdir=${2:?output directory required}
name=${3:?output name required}
movie=${4:-movieCredits}

script_dir=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$outdir"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
printf '40 video-skip - - 30 %s\n80 quit - - 0\n' "$movie" > "$work/commands.txt"
status=0
sh "$script_dir/run-windowed-commands.sh" "$build" "$work/commands.txt" "$work/run.log" || status=$?

grep -E '^TEST video-skip ' "$work/run.log" > "$outdir/$name.txt" || true
if ! grep -Eq '^TEST video-skip frame=[0-9]+ drawn=0 played=[1-9][0-9]* playing=0$' "$outdir/$name.txt"; then
    tail -40 "$work/run.log" >&2
    echo "FAIL: expected drawn=0, played>0 and playing=0 (exit $status)" >&2
    exit 1
fi
cat "$outdir/$name.txt"
