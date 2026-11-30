prepare() {
    if grep -Fq ' create Player_2 SkirmishOmniHealCaster ' "$out/commands.txt"; then
        printf '%s\n' 'GENERALSX_RETAIL_SKIRMISH_AI=brutal' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/start.env"
        printf '%s\n' 'GENERALSX_SKIRMISH_AI_TRACE=1' >> "$out/resume.env"
        printf '%s pkg67-load-levels - - 0 %s/levels.ini\n' 45 "$package_dir" "$save_frame" "$package_dir"
    fi
}

check() {
    grep -Fq ' create Player_2 SkirmishOmniHealCaster ' "$out/commands.txt" || return 0
    if covers 200; then
        awk -F '\t' '
            /^TEST skirmish-rows heal frame=110 / { split($0, word, " held="); split(word[2], held, "/"); target = held[3] }
            /^TEST skirmish-rows heal frame=200 / { split($0, word, " held="); split(word[2], held, "/"); kept = held[3] }
            $1 == "AI_TARGET" && $4 == "SkirmishOmniHealPower" { casts++; cast = $6 }
            END {
                if (!target || casts != 1 || cast != target || kept != target) {
                    printf "Held area heal cast: held=%s casts=%d cast=%s kept=%s\n", target, casts, cast, kept
                    exit 1
                }
            }
        ' "$log" || return 1
        printf 'PASS heal spell casts at the held area heal entry and keeps it (%s)\n' "$phase"
    fi
    if covers 230; then
        expect 'TEST skirmish-omni former-member frame=230 contained=0 member=1 uncounted=1' || return 1
    fi
    if covers 290; then
        expect 'TEST skirmish-omni castle frame=252 before=500 queued=1' || return 1
        expect 'TEST skirmish-omni castle frame=290 threat=0 upgraded=1' || return 1
    fi
    if covers 450; then
        awk -F '\t' '
            $1 == "AI_FLAG_CAPTURE" { captures++; captured = $2; accepted = $6 }
            $1 == "AI_FLAG_REORDER" && captured && !reordered { reordered = $2 }
            END {
                if (captures != 1 || accepted != 0 || !reordered || reordered - captured < 90) {
                    printf "Refused flag squad: captures=%d captured=%s accepted=%s reordered=%s\n", captures, captured, accepted, reordered
                    exit 1
                }
            }
        ' "$log" || return 1
        printf 'PASS refused flag squad is held and ordered again (%s)\n' "$phase"
    fi
    if covers 590; then
        expect 'TEST skirmish-omni team frame=241 ai=1' || return 1
        expect 'TEST skirmish-omni ranked frame=590 team=SkirmishOmniRankedTeam rank=3 threatRank=3 first=1 second=1' || return 1
    fi
}
