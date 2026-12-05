prepare() {
    grep -Fq ' create Player_2 FactoryExitNearestBlocked ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create Player_2 FactoryExitNearestBlocked ' "$out/commands.txt" || return 0
    awk '
        FNR == NR && /^TEST frame 125: create FactoryExitNearestForwardBuilder for Player_2 / {
            split($8, id, "=")
            eligible = id[2]
        }
        FNR == NR { next }
        $1 == "AI_FORWARD_BUILD" && $2 >= 184 && $3 == 4 && $4 == "MordorBattleTower" && !builder {
            frame = $2
            builder = $6
        }
        END {
            if (!eligible || builder != eligible) {
                print "Expected eligible forward builder " eligible ", got " builder " at frame " frame
                exit 1
            }
            print "PASS nearest eligible forward builder " builder " at frame " frame
        }
    ' "$out/continue.log" "$log"
}
