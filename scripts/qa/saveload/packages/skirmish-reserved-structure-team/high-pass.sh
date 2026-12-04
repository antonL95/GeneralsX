prepare() {
    grep -Fq ' create PlyrCivilian ReservedTeamFlag ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create PlyrCivilian ReservedTeamFlag ' "$out/commands.txt" || return 0
    awk -F '\t' '
        FNR == NR && (/^TEST frame 45: create / || /^TEST frame 135: create / || /^TEST frame 120: create /) {
            split($0, words, " ")
            split(words[8], id, "=")
            if (words[5] == "ReservedTeamFarm") farm = id[2]
            if (words[5] == "ReservedTeamFlag") flag = id[2]
            if (words[5] == "MordorFighterHorde" && words[3] == "45:") reserved[id[2]] = 1
            if (words[5] == "ReservedTeamFlagRecruit") unreserved = id[2]
        }
        FNR == NR {
            if ($1 == "AI_THREAT_ADMIT" && $3 == 4 && $4 == farm && $2 < 120 &&
                $5 == 0 && $7 == 5) held++
            next
        }
        $1 == "AI_FLAG_CAPTURE" && $3 == 4 && $5 == flag {
            split($9, squad, ",")
            for (i = 1; i <= $7; i++)
                if (reserved[squad[i]]) stolen = squad[i]
            if ($7 == 1 && squad[1] == unreserved) captured++
        }
        $1 == "AI_TARGET" && $3 == 4 && $4 == "attack" && $6 == farm && $2 >= 200 {
            if (reserved[$5]) released[$5] = 1
            else unexpected = $5
        }
        END {
            if (!held) print "No threat-held structure request with five recruits before the flag appeared"
            if (stolen) print "Flag squad took unit " stolen " from the pending structure request"
            if (!captured) print "No flag squad made solely of the unreserved recruit"
            for (memberID in released) count++
            if (count != 5) print "Expected the five reserved units to attack when the threat was removed"
            if (unexpected) print "Structure team took the flag recruit " unexpected
            if (!held || stolen || !captured || count != 5 || unexpected) exit 1
            print "PASS threat-held structure team keeps its five recruits through flag recruitment and releases them"
        }
    ' "$out/continue.log" "$log"
}
