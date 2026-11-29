prepare() {
    grep -q ' cmdtrigger-cast ' "$out/commands.txt" || return 0
    for file in start resume; do
        cat >> "$out/$file.gdb" <<'GDB'
set environment GENERALSX_RETAIL_SKIRMISH_AI 1
tbreak GameInfo::closeOpenSlots
commands
    silent
    set variable this->m_slot[1]->m_state = SLOT_PLAYER
    continue
end
GDB
    done
}

line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Fq "$1" "$log" || {
        printf 'spellbook-command-trigger: missing %s\n' "$1" >&2
        grep -E '^(CMDTRIGGER|TEST powergap)' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' cmdtrigger-cast ' "$out/continue.txt" || return 0
    line 'TEST powergap-objects frame=190 template=CloudBreak_SpeedBonus count=0 ' || return 1
    line 'CMDTRIGGER power frame=190 power=SpellBookCloudBreak_SpeedBonus module=1 ready=1 ' || return 1
    line 'CMDTRIGGER cast frame=200 player=Player_1 button=Command_SpellBookWesternWinds slot=8 valid=1' || return 1
    line 'TEST powergap-objects frame=202 template=CloudBreak_SpeedBonus count=1 remaining=449' || return 1
    line 'CMDTRIGGER power frame=203 power=SpellBookCloudBreak_SpeedBonus module=1 ready=0 readyIn=106 ' || return 1
    line 'CMDTRIGGER power frame=203 power=SpellBookGondorWesternWinds module=1 ready=0 readyIn=13498 ' || return 1
    line 'TEST powergap-unit frame=260 unit=CmdTriggerInfantry modifier=1 ' || return 1
    line 'TEST powergap-unit frame=260 unit=CmdTriggerMachine modifier=0 ' || return 1
    line 'TEST powergap-unit frame=260 unit=CmdTriggerEnemy modifier=0 ' || return 1
    line 'TEST powergap-objects frame=600 template=CloudBreak_SpeedBonus count=1 remaining=51' || return 1
    line 'CMDTRIGGER cast frame=300 player=Player_2 button=Command_SpellBookUntamedAllegiance slot=0 valid=1' || return 1
    line 'CMDTRIGGER power frame=303 power=SpellBookUAProductionEnhancement module=1 ready=0 readyIn=7198 ' || return 1
    line 'CMDTRIGGER power frame=303 power=SpellBookUntamedAllegiance module=1 ready=0 readyIn=7198 ' || return 1
    if covers 302; then
        [ "$(grep -c '^TEST powergap-unit frame=302 unit=GoblinFissure modifier=1 ' "$log")" -eq 1 ] &&
            [ "$(grep -c '^TEST powergap-unit frame=302 unit=GoblinFissure modifier=0 ' "$log")" -eq 1 ] &&
            grep -q '^TEST powergap-unit frame=302 unit=WargLair modifier=0 ' "$log" || {
            printf 'spellbook-command-trigger: Untamed Allegiance should take the lair and its trigger should boost only the fissure within 60 at frame 302\n' >&2
            grep -E '^TEST (powergap-unit frame=302|frame 302)' "$log" >&2
            return 1
        }
    fi
}
