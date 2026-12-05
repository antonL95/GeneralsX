prepare() {
    grep -Fq '101 capture Player_1 MordorFighterHorde 1 Player_2' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq '101 capture Player_1 MordorFighterHorde 1 Player_2' "$out/commands.txt" || return 0
    awk -F '\t' '
        FNR == NR && /^TEST frame 100: create MordorFighterHorde for Player_1 / {
            split($0, words, " ")
            split(words[8], id, "=")
            created[++count] = id[2]
        }
        FNR == NR { next }
        $1 == "AI_FLAG_CAPTURE" && $3 == 4 && !squad { size = $7; squad = $9; line = $0 }
        END {
            expected = created[2]
            if (size == 2) expected = expected "," created[1]
            if (count != 2 || size < 1 || size > 2 || squad != expected) {
                if (line) print line
                print "Expected the same-frame acquisition prefix " expected ", got " squad
                exit 1
            }
            print "PASS flag squad follows same-frame acquisition order " squad
        }
    ' "$out/continue.log" "$log"
}
