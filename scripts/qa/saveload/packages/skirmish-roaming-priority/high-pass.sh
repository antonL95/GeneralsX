prepare() {
    grep -Fq ' create Player_2 SkirmishRoamingPriorityFarm ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=1' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_2 SkirmishRoamingPriorityFarm ' "$out/continue.txt" || return 0
    awk '
        $1 == "AI_ROAMING_DEFENSE" && $2 == 184 && $3 == 4 { roam = NR }
        $1 == "AI_WAVE" && $2 == 184 && $3 == 4 && $4 == "structure" { offense = NR }
        END {
            if (!offense || !roam || roam >= offense) {
                printf "FAIL f184 expected roaming before accepted structure order (roam row %d, order row %d)\n", roam, offense
                exit 1
            }
            print "PASS f184 roaming precedes accepted structure order"
        }
    ' "$log"
}
