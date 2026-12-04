prepare() {
    grep -q '^105 ringchain-carrier Player_1 GuldurNecromancer 0$' "$out/commands.txt" || return 0
    printf '%s\n' 'GENERALSX_TEST_SETUP+=slot0.faction=FactionGuldur' >> "$out/start.env"
}

check() {
    grep -q '^105 ringchain-carrier Player_1 GuldurNecromancer 0$' "$out/commands.txt" || return 0
    if covers 106; then
        expect 'TEST hero-unlock-native frame=106 faction=FactionGuldur' || return 1
        expect 'TEST hero-unlock-upgrade frame=106 upgrade=Upgrade_NecromancerRingHero complete=0' || return 1
    fi
    if covers 270; then
        expect 'TEST hero-unlock-upgrade frame=270 upgrade=Upgrade_NecromancerRingHero complete=1' || return 1
        grep -E '^TEST hero-ability-probe frame=270 tag=special template=GuldurNecromancer .*set=GuldurNecromancerCommandSet_RingHero ' "$log" || return 1
    fi
    if covers 310; then
        expect 'TEST hero-unlock-upgrade frame=310 upgrade=Upgrade_NecromancerRingHero complete=0' || return 1
        grep -E '^TEST ringchain frame=310 rings=1 holder=- ' "$log" || return 1
    fi
}
