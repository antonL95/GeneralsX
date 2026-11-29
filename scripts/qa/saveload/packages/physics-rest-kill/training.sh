line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Fq "RESTKILL state $1" "$log" || {
        printf 'physics-rest-kill: missing %s\n' "$1" >&2
        grep '^RESTKILL' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' restkill-drop ' "$out/commands.txt" || return 0
    for expected in \
        'frame=241 template=RestKillProbe ordinal=0 exists=1 dead=0 height=0' \
        'frame=241 template=RestKillProbe ordinal=1 exists=1 dead=0 height=300' \
        'frame=300 template=RestKillProbe ordinal=0 exists=1 dead=0 height=0' \
        'frame=300 template=RestKillProbe ordinal=1 exists=1 dead=0 height=174' \
        'frame=360 template=RestKillProbe ordinal=1 exists=1 dead=0 height=52' \
        'frame=480 template=RestKillProbe ordinal=1 exists=1 dead=1 ' \
        'frame=600 template=RestKillProbe ordinal=0 exists=1 dead=0 height=0' \
        'frame=600 template=RestKillProbe ordinal=1 exists=0 '
    do
        line "$expected" || return 1
    done
}
