prepare() {
    grep -Fq ' create PlyrCivilian ReservedTeamFlag ' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
}

check() {
    grep -Fq ' create PlyrCivilian ReservedTeamFlag ' "$out/commands.txt" || return 0
    awk -F '\t' -v own_build_flag_frame=120 '
        FNR == NR && (/^TEST frame 45: create / || /^TEST frame 135: create / || /^TEST frame 120: create /) {
            split($0, words, " ")
            split(words[8], id, "=")
            if (words[5] == "ReservedTeamFarm") farm = id[2]
            if (words[5] == "ReservedTeamFlag") flag = id[2]
            if (words[5] == "MordorBlackRiderHorde" && words[3] == "45:") reserved[id[2]] = 1
            if (words[5] == "ReservedTeamFlagRecruit") unreserved = id[2]
        }
        FNR == NR {
            if ($1 == "AI_TACTIC_SELECT" && $3 == 4 && $4 == farm && $2 < own_build_flag_frame) {
                tactic = $7
                requestFrame = $2
                draws++
            }
            if ($1 == "AI_TACTIC_REQUEST" && $3 == 4 && $4 == farm && $2 == requestFrame) {
                if ($5 == tactic && $6 == 0 && ((tactic == "SimpleAttack" && $7 >= 3 && $7 <= 5 && $8 == 0) ||
                    (tactic == "FormationAttack" && $7 == 2 && $8 == 6) || (tactic == "FeintAttack" && $7 == 3 && $8 == 6))) first++
                else if ($5 == tactic && tactic == "FeintAttack" && $6 == 1 && $7 == 1 && $8 == 2) second++
                else badRequest++
            }
            if ($1 == "AI_THREAT_ADMIT" && $3 == 4 && $4 == farm && $2 < own_build_flag_frame &&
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
            if (draws != 1 || first != 1 || second != (tactic == "FeintAttack") || badRequest) {
                print "Expected the selected structure tactic to dispatch the correct requests before the flag appeared"
                exit 1
            }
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
