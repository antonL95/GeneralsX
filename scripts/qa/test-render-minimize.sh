#!/bin/bash
set -euo pipefail
export LC_ALL=C

root=$(cd "${1:?bfme root required}" && pwd)
engine=$(cd "${2:?engine worktree required}" && pwd)
minimize_at=${3:-200}
quit_at=${4:-400}

script_dir=$(cd "$(dirname "$0")" && pwd)
bench_cmds="$script_dir/benchmark/commands-cp1200-men-mordor.txt"
map=$(cat "$script_dir/benchmark/map.txt")

work=$(mktemp -d "${TMPDIR:-/tmp}/render-minimize.XXXXXX")
trap 'rm -rf "$work"' EXIT
awk -v q="$quit_at" '$1 < q && $2 != "quit"' "$bench_cmds" > "$work/commands.txt"
printf '%u quit - - 0\n' "$quit_at" >> "$work/commands.txt"

export GENERALSX_TEST_COMMANDS="$work/commands.txt"
export GENERALSX_TEST_MINIMIZE_AT="$minimize_at"
export GENERALSX_TEST_RENDER_TIME=1
export MAC_LAUNCH_ENGINE="$engine"
export MAC_LAUNCH_MAP="$map"
export MAC_LAUNCH_XRES="${MAC_LAUNCH_XRES:-1600}"
export MAC_LAUNCH_YRES="${MAC_LAUNCH_YRES:-900}"
timeout --signal=INT --kill-after=10 600 "$root/tools/mac_launch.sh"
