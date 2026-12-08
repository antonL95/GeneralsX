#!/bin/sh
set -eu
export LC_ALL=C

build=${1:?build directory required}
outdir=${2:?output directory required}
name=${3:?output name required}

script_dir=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$outdir"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
printf '40 mouse-thread - - 0\n41 mouse-thread - - 0 dx8\n42 quit - - 0\n' > "$work/commands.txt"
status=0
GENERALSX_TEST_CURSOR_MODE=3 sh "$script_dir/run-windowed-commands.sh" "$build" "$work/commands.txt" "$work/run.log" || status=$?
grep -E '^TEST mouse-thread ' "$work/run.log" > "$outdir/$name.txt" || true
if [ "$(grep -c '^TEST mouse-thread running=0 mode=[012]$' "$outdir/$name.txt")" != 2 ]; then
    tail -40 "$work/run.log" >&2
    cat "$outdir/$name.txt" >&2
    echo "FAIL: expected two lines with running=0 and a mode other than 3 (exit $status)" >&2
    exit 1
fi
cat "$outdir/$name.txt"
