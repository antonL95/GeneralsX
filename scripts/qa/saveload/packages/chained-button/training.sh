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
    require_line 238 '^TEST hero-ability-press frame=238 .* button=Command_SpecialAbilityBalinSecretWaysI .* accepted=1 mode=pos' secretways-press &&
    require_line 241 '^TEST chained-button-probe frame=241 template=DwarvenBalin .* request=0 .* ModuleTag_StoreObjectsForLevel2TeleportUpdate:active=1,stored=0' secretways-store-before-save &&
    require_line 246 '^TEST chained-button-probe frame=246 template=DwarvenBalin .* request=0 .* ModuleTag_StoreObjectsForLevel2TeleportUpdate:active=1,stored=0' secretways-store-after-save &&
    require_line 248 '^TEST chained-button-target frame=24[78] template=DwarvenBalin request=247 gui=Command_SpecialAbilityBalinSecretWaysII' secretways-targeting &&
    require_line 250 '^TEST chained-button-probe frame=250 template=DwarvenBalin .* ModuleTag_StoreObjectsForLevel2TeleportUpdate:active=0,stored=1 ModuleTag_TeleportStoredObjectsUpdate:active=0' secretways-stored &&
    require_line 250 '^TEST hero-ability-probe frame=250 tag=secretways_store .* ready=1 readyFrame=237 ' secretways-store-no-reload &&
    require_line 250 '^TEST hero-ability-button frame=250 .* button=Command_SpecialAbilityBalinSecretWaysI .* avail=1 enabled=1 ' secretways-button-ready &&
    require_line 270 '^TEST chained-button-click frame=270 template=DwarvenBalin button=Command_SpecialAbilityBalinSecretWaysII accepted=1 canDo=1' secretways-click &&
    require_line 273 '^TEST chained-button-probe frame=273 template=DwarvenBalin .* ModuleTag_TeleportStoredObjectsUpdate:active=1' secretways-teleport-active &&
    require_line 290 '^TEST chained-button-probe frame=290 template=DwarvenGimli pos=1(0[0-9][0-9]|1[0-4][0-9]),19[0-9][0-9] ' secretways-teleported &&
    require_line 300 '^TEST hero-ability-probe frame=300 tag=secretways_teleport_end .* ready=0 readyFrame=5673 ' secretways-teleport-reload &&
    require_line 300 '^TEST hero-ability-probe frame=300 tag=secretways_store_end .* ready=1 readyFrame=237 ' secretways-store-still-ready &&
    require_line 300 '^TEST hero-ability-button frame=300 .* button=Command_SpecialAbilityBalinSecretWaysI .* avail=4 enabled=0 ' secretways-button-follows-chain &&
    require_line 466 '^TEST hero-ability-press frame=466 .* button=Command_SpecialAbilitySharkuManEater .* accepted=1' maneater-press &&
    require_line 500 '^TEST hero-ability-probe frame=500 tag=maneater_500 .* contain=1 .* cond=[^ ]*EATING' maneater-grab &&
    require_line 560 '^TEST hero-ability-probe frame=560 tag=maneater_560 .* contain=1 .* cond=[^ ]*EATING' maneater-chain-waits &&
    require_line 600 '^TEST hero-ability-probe frame=600 tag=maneater_600 .* cond=[^ ]*UNPACKING.* power=SpecialAbilityIsengardSharkuManEaterDrop ready=1 readyFrame=460 active=1' maneater-chain-fling &&
    require_line 620 '^TEST hero-ability-probe frame=620 tag=maneater_620 .* contain=0 .* power=SpecialAbilityIsengardSharkuManEaterDrop ready=0 readyFrame=3315 ' maneater-chain-reload &&
    require_line 680 '^TEST hero-ability-probe frame=680 tag=maneater_grab .* power=SpecialAbilityIsengardSharkuManEaterGrab ready=1 ' maneater-source-ready &&
    require_line 680 '^TEST hero-ability-button frame=680 .* button=Command_SpecialAbilitySharkuManEater .* avail=4 enabled=0 ' maneater-button-follows-chain &&
    require_line 680 '^TEST hero-ability-probe frame=680 tag=maneater_victim_end .* alive=0' maneater-victim
}
