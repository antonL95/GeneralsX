prepare() {
    if grep -q '^83 ai-powers-mount-team Player_2 MordorMountainTroll 0 AreaHealTeam$' "$out/commands.txt"; then
        printf '%s\n' 'set environment GENERALSX_RETAIL_SKIRMISH_AI brutal' >> "$out/start.gdb"
    fi
}

check() {
    grep -q '^83 ai-powers-mount-team Player_2 MordorMountainTroll 0 AreaHealTeam$' "$out/continue.txt" || return 0
    covers 110 || return 0
    grep -Eq '^TEST skirmish-rows heal frame=110 team=1a/0/([0-9]+) held=1a/0/\1$' "$log" || {
        printf 'Heavy team loss did not move a priority 0 area heal request to the AI (%s)\n' "$phase"
        return 1
    }
    grep -Eq '^TEST skirmish-rows heal frame=110 team=11/255/[0-9]+ held=1a/0/[0-9]+$' "$log" || {
        printf 'Moderate team loss did not keep its unit heal request on the team (%s)\n' "$phase"
        return 1
    }
    printf 'PASS area heal request held by the AI and unit heal request kept on the team (%s)\n' "$phase"
}
