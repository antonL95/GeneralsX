line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Eq "^DOOMKEEP $1" "$log" || {
        printf 'crack-of-doom-keep: missing %s\n' "$1" >&2
        grep '^DOOMKEEP' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' doomkeep-cast ' "$out/commands.txt" || return 0
    for expected in \
        'power frame=29 power=SpellBookCrackOfDoom module=1 unlocked=1 ready=1$' \
        'object frame=29 template=MordorFortressCitadel alive=1 pos=1700,2700$' \
        'cast frame=30 button=Command_SpellBookCrackOfDoom book=MordorSpellBook slot=2 usable=1 target=1 valid=1$' \
        'power frame=33 power=SpellBookCrackOfDoom module=1 unlocked=1 ready=0$' \
        'object frame=33 template=CrackOfDoom_Ping alive=1 pos=1900,1300$' \
        'object frame=300 template=CrackOfDoom_Ping alive=1 pos=1900,1300$' \
        'object frame=500 template=CrackOfDoom_Ping alive=0 pos=0,0$'
    do
        line "$expected" || return 1
    done
}
