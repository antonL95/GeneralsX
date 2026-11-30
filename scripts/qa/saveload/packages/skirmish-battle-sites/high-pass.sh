prepare() {
    if grep -q '^83 ai-powers-mount-team Player_2 BattleSiteFighter 0 BattleSiteTeam$' "$out/commands.txt"; then
        printf '%s\n' 'set environment GENERALSX_RETAIL_SKIRMISH_AI brutal' >> "$out/start.gdb"
    fi
}

check() {
    grep -q '^83 ai-powers-mount-team Player_2 BattleSiteFighter 0 BattleSiteTeam$' "$out/continue.txt" || return 0
    if covers 128; then
        grep -Eq '^TEST skirmish-rows sites frame=128 count=1 (12[0-8]):(19|20)[0-9][0-9],(29|30)[0-9][0-9]$' "$log" || {
            printf 'Missing fresh battle site at the fight at frame 128 (%s)\n' "$phase"
            return 1
        }
    fi
    if covers 160; then
        grep -Eq '^TEST skirmish-rows sites frame=160 count=1 (1[0-2][0-9]):' "$log" || {
            printf 'Battle site not retained 30 frames after its target died (%s)\n' "$phase"
            return 1
        }
    fi
    if covers 260; then
        expect 'TEST skirmish-rows sites frame=260 count=0' || return 1
    fi
}
