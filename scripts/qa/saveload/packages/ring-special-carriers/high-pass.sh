active() {
    grep -q '^45 ringchain-gollum Player_1 RingSpecialGollum 0$' "$out/commands.txt"
}

load_case() {
    case_name=${RING_SPECIAL_CASE:-saruman}
    if ! case_line=$(awk -v name="$case_name" '$1 == name {print; found = 1} END {exit !found}' "$package_dir/cases.txt"); then
        printf 'Unknown special Ring carrier %s\n' "$case_name" >&2
        return 1
    fi
    read -r case_name faction carrier command_set drops_ring condition <<EOF_CASE
$case_line
EOF_CASE
}

prepare() {
    active || return 0
    load_case || return 1
    printf '%s\n' "GENERALSX_TEST_SETUP+=slot0.faction=$faction" >> "$out/start.env"
    printf '%s\n' "107 ringchain-carrier Player_1 $carrier 0" \
        "110 ringchain-pickup Player_1 $carrier 0" \
        "270 hero-ability-probe Player_1 $carrier 0 special-ring" \
        "275 kill Player_1 $carrier 0 -"
}

check() {
    active || return 0
    load_case || return 1
    if covers 100; then
        expect 'TEST ringchain frame=100 rings=1 holder=- upgrade=0 fortress-upgrade=0 fortress-flag=0 recruitable=0 hero=0' &&
        expect "TEST hero-unlock-native frame=106 faction=$faction" &&
        expect 'TEST hero-unlock-upgrade frame=106 upgrade=Upgrade_NecromancerRingHero complete=0' || return 1
    fi
    if [ "$condition" != - ]; then
        grep -E "^TEST hero-ability-probe frame=270 tag=special-ring template=$carrier .* cond=([^ ]*,)?$condition(,| )" "$log" || return 1
    fi
    expect 'TEST hero-unlock-upgrade frame=270 upgrade=Upgrade_NecromancerRingHero complete=1' &&
    grep -E "^TEST hero-ability-probe frame=270 tag=special-ring template=$carrier alive=1 .* set=$command_set " "$log" &&
    expect "TEST ringchain frame=340 rings=$drops_ring holder=- upgrade=0 fortress-upgrade=0 fortress-flag=0 recruitable=0 hero=0" &&
    expect 'TEST hero-unlock-upgrade frame=340 upgrade=Upgrade_NecromancerRingHero complete=0'
}
