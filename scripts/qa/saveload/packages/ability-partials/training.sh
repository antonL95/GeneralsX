check() {
    grep -Fq 'PartialsOnceKillWeapon' "$out/commands.txt" || return 0
    while IFS= read -r line; do
        frame=${line#*frame=}
        frame=${frame%% *}
        if covers "$frame"; then
            expect "$line" > /dev/null || return 1
        fi
    done <<'EOF'
TEST hero-ability-world frame=242 tag=once_first template=LesserWight living=1 total=1
TEST hero-ability-world frame=252 tag=once_blocked template=LesserWight living=1 total=1
TEST hero-ability-world frame=252 tag=once_victims_blocked template=PartialsOnceVictim living=1 total=1
TEST hero-ability-world frame=282 tag=once_later template=LesserWight living=2 total=2
TEST hero-ability-world frame=282 tag=once_victims_later template=PartialsOnceVictim living=0 total=0
TEST hero-ability-world frame=320 tag=gone_victim_before template=PartialsVictim living=1 total=1
TEST hero-ability-world frame=340 tag=gone_victim_after template=PartialsVictim living=0 total=0
TEST hero-ability-world frame=340 tag=gone_converted template=BarrowWight_Summoned living=0 total=0
TEST hero-ability-press frame=402 template=DwarvenBalin button=Command_SpecialAbilityBalinSecretWaysI avail=1 enabled=1 accepted=1 mode=pos
TEST chained-button-target frame=412 template=DwarvenBalin request=411 gui=Command_SpecialAbilityBalinSecretWaysII selected=2
TEST hero-ability-press frame=471 template=DwarvenBalin button=Command_SpecialAbilityBalinSecretWaysI avail=1 enabled=1 accepted=1 mode=pos
TEST chained-button-target frame=481 template=DwarvenBalin request=480 gui=Command_SpecialAbilityBalinSecretWaysII selected=0
EOF
}

compare() {
    for phase in continue resume; do
        awk -v first="$save_frame" '$1 == "TEST" && ($2 == "hero-ability-world" || $2 == "chained-button-target") { split($3, f, "="); if (f[2] + 0 >= first) print }' \
            "$out/$phase.log" > "$out/ability-partials-$phase.txt"
    done
    diff -u "$out/ability-partials-continue.txt" "$out/ability-partials-resume.txt"
}
