#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
rotwk=${PKGS1_ROTWK_DATA:-/game-install/rotwk}
aotr=${PKGS1_AOTR_DATA:-/game-install/aotr}
bfme2=${PKGS1_BFME2_DATA:-/game-install/bfme2}
engine="$build/GeneralsMD/GeneralsXZH"

out=$(mktemp -d "$build/cirdan-levelup.XXXXXX")
trap 'rm -rf "$out"' EXIT

export HOME="$out/home" XDG_DATA_HOME="$out/data" XDG_CONFIG_HOME="$out/config" XDG_CACHE_HOME="$out/cache" XDG_RUNTIME_DIR="$out/runtime"
mkdir -p -m 700 "$HOME" "$XDG_DATA_HOME" "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME" "$XDG_RUNTIME_DIR"

userdata="$XDG_DATA_HOME/GeneralsX/GeneralsZH"
package="$aotr/UserData/Maps/AotR Training Grounds"
mapdir="$userdata/Maps/aotr training grounds"
mkdir -p "$mapdir"
cp "$package/AotR Training Grounds.map" "$mapdir/aotr training grounds.map"
cp "$package/map.ini" "$mapdir/"
[ ! -f "$package/map.str" ] || cp "$package/map.str" "$mapdir/"

cat > "$out/commands.txt" <<'EOF'
2 create Player_1 ElvenCirdanDefault 0 2500,1000,0
2 create Player_1 ElvenElrond 0 2540,1000,0
2 create Player_1 RivendellGilGalad 0 2580,1000,0
5 xpstate Player_1 ElvenElrond 0
5 xpstate Player_1 ElvenCirdanDefault 0
5 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
6 select Player_1 ElvenCirdanDefault 0
7 power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
8 aim Player_1 ElvenCirdanDefault 0 Player_1:ElvenCirdanDefault:0
10 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
11 power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
12 aim Player_1 ElvenCirdanDefault 0 Player_1:RivendellPorter:0
14 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
15 power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
16 aim Player_1 ElvenCirdanDefault 0 Player_1:RivendellGilGalad:0
18 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
19 power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
20 aim Player_1 ElvenCirdanDefault 0 Player_1:ElvenElrond:0
25 xpstate Player_1 ElvenElrond 0
25 xpstate Player_1 ElvenCirdanDefault 0
25 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
1220 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
1221 buttontrigger-power Player_1 ElvenCirdanDefault 0 SpecialAbilityCirdanNowe
1225 quit - - 0
EOF

export SDL_AUDIO_DRIVER=dummy GENERALSX_TEST_FIXED_CLOCK=0
export GENERALSX_TEST_SETUP="slot0.faction=FactionArnor"
export GENERALSX_TEST_COMMANDS="$out/commands.txt"
export LD_LIBRARY_PATH=$(find "$build" -path "$out" -prune -o -path "$build/check" -prune -o -name '*.so*' -printf '%h\n' | sort -u | paste -sd :)

cd "$rotwk"
timeout --signal=INT --kill-after=10 120 "$engine" -headless -noFPSLimit -noaudio -nomusic -novideo -noshellmap \
	-mod "$aotr" -bfme2 "$bfme2" -file "$mapdir/aotr training grounds.map" > "$out/session.log" 2>&1

require_line() {
	if ! grep -Eq "$1" "$out/session.log"; then
		echo "FAIL: missing expected line matching: $1" >&2
		grep -E 'xp-state|BUTTONTRIGGER|TEST level.*ElvenElrond|TEST frame [0-9]+: (select|power|aim)' "$out/session.log" >&2 || true
		exit 1
	fi
}

require_line '^TEST xp-state frame=5 object=[0-9]+ ElvenElrond rank=1 max=10 xp=1\.000 '
require_line '^BUTTONTRIGGER power frame=10 power=SpecialAbilityCirdanNowe module=1 ready=1 accepted=0$'
require_line '^BUTTONTRIGGER power frame=14 power=SpecialAbilityCirdanNowe module=1 ready=1 accepted=0$'
require_line '^BUTTONTRIGGER power frame=18 power=SpecialAbilityCirdanNowe module=1 ready=1 accepted=0$'
require_line '^TEST level 21 object [0-9]+ ElvenElrond level ElrondLevel2 granted Upgrade_ObjectLevel2$'
require_line '^TEST xp-state frame=25 object=[0-9]+ ElvenElrond rank=2 max=10 xp=140\.000 '
require_line '^TEST xp-state frame=25 object=[0-9]+ ElvenCirdanDefault rank=1 max=10 xp=1\.000 '
require_line '^BUTTONTRIGGER power frame=25 power=SpecialAbilityCirdanNowe module=1 ready=0 accepted=1$'
require_line '^BUTTONTRIGGER power frame=1220 power=SpecialAbilityCirdanNowe module=1 ready=0 accepted=1$'
require_line '^BUTTONTRIGGER power frame=1221 power=SpecialAbilityCirdanNowe module=1 ready=1 accepted=1$'

echo "PASS: test-cirdan-levelup"
