active() {
    grep -q '^45 ringchain-gollum Player_1 RingRosterGollum 0$' "$out/commands.txt"
}

load_case() {
    case_name=${RING_ROSTER_CASE:-rohan}
    if ! case_line=$(awk -v name="$case_name" '$1 == name {print; found = 1} END {exit !found}' "$package_dir/cases.txt"); then
        printf 'Unknown Ring roster case %s\n' "$case_name" >&2
        return 1
    fi
    read -r case_name faction fortress hero build_frames era <<EOF_CASE
$case_line
EOF_CASE
    roster='RingHeroBilbo RingHeroFrodo MordorSauron_RingHero WildSmaug HaradZigur_RingHero'
    alive_frame=$((1110 + build_frames + 240))
    death_frame=$((alive_frame + 10))
    return_frame=$((death_frame + 50))
    delivery_only=${RING_ROSTER_DELIVERY_ONLY:-0}
    if [ "$hero" = - ] || [ "$delivery_only" = 1 ]; then
        last_probe=1100
    else
        last_probe=$return_frame
    fi
}

prepare() {
    active || return 0
    load_case || return 1
    if [ "$save_frame" -ne 240 ] || [ "$end" -lt "$last_probe" ]; then
        printf 'Ring roster case %s requires save frame 240 and end frame at least %s\n' "$case_name" "$last_probe" >&2
        return 1
    fi
    printf '%s\n' "GENERALSX_TEST_SETUP+=slot0.faction=$faction" >> "$out/start.env"
    if [ "$era" != - ]; then
        printf '%s\n' "350 research Player_1 $fortress 0 $era" \
            "400 hero-unlock-upgrade Player_1 - 0 $era"
    fi
    for candidate in $roster; do
        printf '%s\n' "100 hero-unlock-state Player_1 $fortress 0 $candidate" \
            "1100 hero-unlock-state Player_1 $fortress 0 $candidate"
    done
    if [ "$delivery_only" = 1 ]; then
        printf '%s\n' 'GENERALSX_TEST_TRACE_FX_OBJECT=ring-roster:410-1100' >> "$out/start.env"
        printf '%s\n' 'GENERALSX_TEST_TRACE_FX_OBJECT=ring-roster:410-1100' >> "$out/resume.env"
        printf '%s\n' "401 pkg20-fx-list Player_1 $fortress 0 FX_OneRingFlare" "401 list Player_1 - 0"
    fi
    if [ "$hero" != - ] && [ "$delivery_only" != 1 ]; then
        printf '%s\n' "1110 queue Player_1 $fortress 0 $hero" \
            "1120 hero-unlock-state Player_1 $fortress 0 $hero" \
            "$alive_frame hero-unlock-state Player_1 $fortress 0 $hero" \
            "$alive_frame hero-ability-world - - 0 roster|$hero" \
            "$death_frame kill Player_1 $hero 0 -" \
            "$return_frame ringchain-state Player_1 - 0"
    fi
}

state() {
    covers "$1" || return 0
    expect "TEST ringchain frame=$1 rings=$2 holder=$3 upgrade=$4 fortress-upgrade=$4 fortress-flag=$4 recruitable=$5 hero=0"
}

check() {
    active || return 0
    load_case || return 1
    if covers 26; then
        expect "TEST hero-unlock-native frame=26 faction=$faction" || return 1
        expect 'TEST hero-ability-world frame=60 tag=roster template=RingRosterGollum living=1 total=1' || return 1
        expect 'TEST ringchain-order frame=110 target=ring command=pickup' || return 1
    fi
    state 100 1 - 0 0 &&
    state 240 1 RingRosterCarrier 0 0 &&
    state 270 1 - 0 0 &&
    state 400 1 RingRosterCarrier 0 0 || return 1
    expect 'TEST ringchain-order frame=410 target=fortress command=enter' || return 1
    if [ "$era" != - ]; then
        expect "TEST hero-unlock-upgrade frame=400 upgrade=$era complete=1" || return 1
    fi
    first_hero_offered=0
    if [ "$hero" != - ] && [ "$era" != Upgrade_LotRErebor ]; then
        first_hero_offered=1
    fi
    state 1100 0 - 1 "$first_hero_offered" || return 1
    for candidate in $roster; do
        offered=0
        [ "$candidate" != "$hero" ] || offered=1
        if covers 100; then
            grep -E "^TEST hero-unlock frame=100 .* hero=$candidate .* recruitable=0 " "$log" || return 1
        fi
        grep -E "^TEST hero-unlock frame=1100 .* hero=$candidate .* recruitable=$offered " "$log" || return 1
    done
    if [ "$delivery_only" = 1 ]; then
        awk -v fortress="$fortress" '
            $1 == "TEST" && $2 == "list" && $3 == 401 && $4 == "Player_1" && $5 == fortress && $6 == 0 { id = $7 }
            $1 == "TEST" && $2 == "pkg20" && $3 == "fx-list" && $4 == "name=FX_OneRingFlare" { address = $5 }
            $1 == "TEST" && $2 == "ring-roster" && $3 == "fx-object" { hits[$5, $6]++; frames[$5, $6] = $4 }
            END {
                if (!id || address !~ /^address=0x[0-9a-fA-F]+$/ || !hits[address, id]) exit 1
                print "PASS fortress Ring flare " fortress, id, frames[address, id]
            }
        ' "$log" || return 1
    fi
    if [ "$hero" != - ] && [ "$delivery_only" != 1 ]; then
        grep -E "^TEST hero-unlock frame=1120 .* hero=$hero .* queued=1$" "$log" || return 1
        expect "TEST hero-ability-world frame=$alive_frame tag=roster template=$hero living=1 total=1" || return 1
        state "$return_frame" 1 - 0 0 || return 1
    fi
}
