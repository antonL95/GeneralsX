#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
outdir=${2:?output directory required}
name=${3:?output name required}

script_dir=$(cd "$(dirname "$0")" && pwd)
bench_cmds="$script_dir/benchmark/commands-cp1200-men-mordor.txt"
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"
engine="$build/GeneralsMD/GeneralsXZH"

mkdir -p "$outdir"
out=$(mktemp -d "$build/logic-events-order.XXXXXX")
trap 'rm -rf "$out"' EXIT
export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_AUDIO_DRIVER=dummy
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

awk '$1 <= 300' "$bench_cmds" > "$out/commands.txt"
for frame in 30 60 90 120 150 180 210 240 270 300; do
    printf '%u client-state - - 0\n' "$frame" >> "$out/commands.txt"
done
printf '300 quit - - 0\n' >> "$out/commands.txt"

run_engine() {
    log=$1
    cmd=$2
    shift 2
    export GENERALSX_TEST_COMMANDS="$cmd"
    export GENERALSX_TEST_TRACE_AUDIO_EVENTS=1
    timeout --signal=INT --kill-after=10 180 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
        -mod "$aotr" -bfme2 "$bfme2" "$@" > "$log" 2>&1
}

cd "$rotwk"
run_engine "$out/run.log" "$out/commands.txt" -file "$map"

grep -E '^TEST (client-state|audio-event) ' "$out/run.log" > "$outdir/$name.txt" || true

if ! grep -q '^TEST client-state frame=300 ' "$outdir/$name.txt"; then
    echo "FAIL: missing client-state output at frame 300 in $outdir/$name.txt" >&2
    exit 1
fi
