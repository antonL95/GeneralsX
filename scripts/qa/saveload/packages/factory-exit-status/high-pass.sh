prepare() {
    grep -Fq '75 production-exit-queue Player_2 FactoryStatusFlagFactory ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
    awk 'BEGIN {
        for (frame = 107; frame <= 300; ++frame)
            print frame, "factory-exit-status Player_2 FactoryStatusFlagFactory 0"
    }'
}

check() {
    grep -Fq '75 production-exit-queue Player_2 FactoryStatusFlagFactory ' "$out/commands.txt" || return 0
    awk '
        $1 == "TEST" && $2 == "factory-exit-status" && $4 == "FactoryStatusFlagFactory" && $6 == "anchor" {
            anchor = $5
            if ($7) marked = 1
        }
        /^AI_FLAG_CAPTURE\t/ {
            split($0, capture, "\t")
            if (capture[3] != 4) next
            split(capture[9], squad, ",")
            for (i = 1; i <= capture[7]; ++i) {
                if (squad[i] == anchor) {
                    recruited = capture[2]
                }
            }
        }
        END {
            if (!anchor || marked || !recruited) {
                print "Expected the unmarked produced anchor to join the AI flag squad, anchor=" anchor ", marked=" marked
                exit 1
            }
            print "PASS AI flag squad recruits unmarked produced anchor " anchor " at frame " recruited
        }
    ' "$log"
}
