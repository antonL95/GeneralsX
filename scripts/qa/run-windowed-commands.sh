#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
commands=${2:?commands file required}
log=${3:?log file required}
shift 3

aotr=/game-install/aotr
bfme2=/game-install/bfme2
map="$aotr/maps/map mp druwaith iaur/map mp druwaith iaur.map"

state=$(mktemp -d "$build/windowed.XXXXXX")
trap 'rm -rf "$state"' EXIT
export HOME="$state/home" XDG_DATA_HOME="$state/data" XDG_CONFIG_HOME="$state/config" XDG_CACHE_HOME="$state/cache" XDG_RUNTIME_DIR="$state/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"
export SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy LP_NUM_THREADS=3
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
export LD_LIBRARY_PATH=$(find "$build" -path "$build/bench" -prune -o -path "$build/match" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)
export GENERALSX_TEST_COMMANDS="$commands"

cd /game-install/rotwk
status=0
timeout --signal=INT --kill-after=10 "${WINDOWED_TIMEOUT:-300}" xvfb-run -a -s "-screen 0 1280x720x24" \
    "$build/GeneralsMD/GeneralsXZH" -win -xres 1280 -yres 720 -noFPSLimit -noaudio -nomusic -noshellmap \
    -mod "$aotr" -bfme2 "$bfme2" -logicRate "${LOGIC_RATE:-30}" -file "$map" "$@" > "$log" 2>&1 || status=$?
exit "$status"
