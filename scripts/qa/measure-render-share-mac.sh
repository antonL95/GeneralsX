#!/bin/bash
set -euo pipefail
export LC_ALL=C

root=$(cd "${1:?bfme root required}" && pwd)
engine=$(cd "${2:?engine worktree required}" && pwd)
runs=${3:-3}
out=game/analysis/agent-scratch/render-share-mac

script_dir=$(cd "$(dirname "$0")" && pwd)
bench="$script_dir/benchmark"
map=$(cat "$bench/map.txt")
mkdir -p "$root/$out"

for run in $(seq 1 "$runs"); do
    for scene in stress firstuse cp; do
        unset GENERALSX_RETAIL_SKIRMISH_AI
        case $scene in
            stress) cmds="$bench/commands.txt"; export GENERALSX_RETAIL_SKIRMISH_AI=1 ;;
            firstuse) cmds="$bench/commands-firstuse-men-mordor.txt" ;;
            cp) cmds="$bench/commands-cp1200-men-mordor.txt" ;;
        esac
        GENERALSX_TEST_COMMANDS="$cmds" GENERALSX_TEST_RENDER_TIME=1 MAC_LAUNCH_ENGINE="$engine" MAC_LAUNCH_MAP="${map#aotr/}" \
            MAC_LAUNCH_XRES="${MAC_LAUNCH_XRES:-1600}" MAC_LAUNCH_YRES="${MAC_LAUNCH_YRES:-900}" \
            timeout --signal=INT --kill-after=10 900 "$root/tools/mac_launch.sh" || echo "run $run $scene exit $?" >&2
        (cd "$root" && COMPOSE_PROGRESS=quiet devbox run --build=false tools sh -c \
            "grep -E '^TEST (render-time|layer-skin|map-load|asset-load|frame 616)' /app/game/analysis/mac-launch.log > /app/$out/$scene-$run.log" </dev/null)
    done
done
cd "$root"
COMPOSE_PROGRESS=quiet devbox run --build=false tools sh -c \
    "sh /app/engine/$(basename "$engine")/scripts/qa/summarize-render-share.sh /app/$out/*.log" </dev/null
