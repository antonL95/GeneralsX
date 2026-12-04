prepare() {
    if grep -q ' create Player_2 StrategicBiasArcher ' "$out/commands.txt"; then
        printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' >> "$out/start.env"
    fi
}

check() {
    if ! grep -q ' create Player_2 StrategicBiasArcher ' "$out/continue.txt"; then
        return 0
    fi
    if covers 150; then
        awk '$1 == "TEST" && $2 == "damage" && /victim=[0-9]+\(StrategicBiasFar\)/ {
            split($3, f, "=")
            if (f[2] + 0 <= 150 && $4 != "weapon=GondorArcherEliteBowWarhead") {
                print "StrategicBiasFar was hit by another source before frame 150:", $0
                bad = 1
            }
        }
        END { exit bad }' "$log" || return 1
        expect "TEST ai-target frame=150 source=StrategicBiasArcher skirmishAI=1 target=StrategicBiasFar targetOwner=Player_1" || return 1
        expect "TEST ai-target frame=150 source=StrategicBiasArcher skirmishAI=0 target=StrategicBiasNear targetOwner=PlyrCreeps" || return 1
    fi
    printf 'PASS skirmish AI prefers its strategic enemy within the 100 unit bias across reload (%s)\n' "$phase"
}
