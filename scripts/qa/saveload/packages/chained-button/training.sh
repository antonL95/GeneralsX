require_line() {
    frame=$1
    pattern=$2
    label=$3
    if ! covers "$frame"; then
        return 0
    fi
    line=$(grep -E "$pattern" "$log" | tail -n 1)
    if [ -z "$line" ]; then
        printf 'FAIL [%s] frame=%s missing pattern=%s\n' "$label" "$frame" "$pattern" >&2
        return 1
    fi
    printf 'PASS [%s] %s\n' "$label" "$line"
}

check() {
    require_line 206 '^TEST hero-ability-press frame=206 .* button=Command_SpecialAbilitySharkuManEater .* accepted=1' maneater-press &&
    require_line 240 '^TEST hero-ability-probe frame=240 tag=maneater_240 .* contain=1 .* cond=[^ ]*EATING' maneater-grab-before-save &&
    require_line 260 '^TEST hero-ability-probe frame=260 tag=maneater_260 .* contain=1 .* cond=[^ ]*EATING.* power=SpecialAbilityIsengardSharkuManEaterDrop ready=1 ' maneater-grab-after-save &&
    require_line 300 '^TEST hero-ability-probe frame=300 tag=maneater_300 .* hp=1269\.0/2769\.0 .* contain=1 ' maneater-chain-waits &&
    require_line 340 '^TEST hero-ability-probe frame=340 tag=maneater_340 .* cond=[^ ]*UNPACKING.* power=SpecialAbilityIsengardSharkuManEaterDrop ready=1 readyFrame=200 active=1' maneater-chain-fling &&
    require_line 360 '^TEST hero-ability-probe frame=360 tag=maneater_360 .* hp=2099\.8/2769\.0 .* contain=0 .* power=SpecialAbilityIsengardSharkuManEaterDrop ready=0 readyFrame=3055 ' maneater-chain-heal &&
    require_line 420 '^TEST hero-ability-probe frame=420 tag=maneater_grab .* power=SpecialAbilityIsengardSharkuManEaterGrab ready=1 ' maneater-source-ready &&
    require_line 420 '^TEST hero-ability-button frame=420 .* button=Command_SpecialAbilitySharkuManEater .* avail=4 enabled=0 ' maneater-button-follows-chain &&
    require_line 420 '^TEST hero-ability-probe frame=420 tag=maneater_victim_end .* alive=0' maneater-victim
}
