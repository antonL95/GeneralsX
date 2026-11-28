check() {
    if covers 231; then
        grep -E '^PW skill frame=231 rank=146 points=[0-9]+ skirmish=1 mp=1 limit=[0-9]+ factionMP=146$' "$log" || return 1
    fi
    if covers 300; then
        grep -E '^PW skill frame=300 rank=146 points=[0-9]+ skirmish=1 mp=1 limit=[0-9]+ factionMP=146$' "$log" || return 1
    fi
    if grep -q '^232 pw-skill' "$out/commands.txt" && covers 232; then
        grep -E '^PW skill frame=232 rank=146 points=150 skirmish=1 mp=1 ' "$log" || return 1
    fi
}
