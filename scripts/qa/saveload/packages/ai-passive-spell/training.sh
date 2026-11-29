prepare() {
    grep -q ' SCIENCE_BountifulHarvest' "$out/commands.txt" || return 0
    for file in start resume; do
        cat >> "$out/$file.gdb" <<'GDB'
set environment GENERALSX_RETAIL_SKIRMISH_AI brutal
tbreak GameInfo::closeOpenSlots
commands
    silent
    set variable this->m_slot[1]->m_state = SLOT_RETAIL_BRUTAL_AI
    continue
end
GDB
    done
}

line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Eq "^$1" "$log" || {
        printf 'ai-passive-spell: missing %s\n' "$1" >&2
        grep '^BUTTONTRIGGER' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' SCIENCE_BountifulHarvest' "$out/commands.txt" || return 0
    if covers 5; then
        grep -Eq '^TEST player 5 Player_2 template=FactionMordor .* spellBook=RohanSpellBook ' "$log" || {
            printf 'ai-passive-spell: Player_2 does not use the Rohan spell book\n' >&2
            return 1
        }
    fi
    for expected in \
        'BUTTONTRIGGER book frame=25 power=SpellBookBountifulHarvest module=1 unlocked=0 accepted=0 granted=0 ' \
        'BUTTONTRIGGER book frame=31 power=SpellBookBountifulHarvest module=1 unlocked=1 accepted=0 granted=0 ' \
        'BUTTONTRIGGER book frame=60 power=SpellBookBountifulHarvest module=1 unlocked=1 accepted=0 granted=0 ' \
        'BUTTONTRIGGER book frame=120 power=SpellBookBountifulHarvest module=1 unlocked=1 accepted=1 granted=1 ' \
        'BUTTONTRIGGER book frame=300 power=SpellBookBountifulHarvest module=1 unlocked=1 accepted=[01] granted=1 '
    do
        line "$expected" || return 1
    done
}
