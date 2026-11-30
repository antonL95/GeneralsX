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
}
