check() {
    grep -Fq '180 create-leaving-factory Player_1 FactoryExitMovementProbe ' "$out/commands.txt" || return 0
    failed=0
    expect 'TEST map-unit-ops teleport frame=211 moved=1 missing=1' || failed=1
    expect 'TEST map-unit-ops teleport idle source frame=211 leaving=1 source=2 idle=1' || failed=1
    expect 'TEST map-unit-ops teleport frame=251 moved=1 missing=1' || failed=1
    expect 'TEST map-unit-ops teleport idle source frame=251 leaving=0 source=0 idle=1' || failed=1
    if [ "$failed" -eq 0 ]; then
        printf 'PASS factory-exit teleport idle sources (%s)\n' "$phase"
    fi

    awk '
        /^TEST mods 215 .*\(FactoryExitMovementProbe\)/ { pending = 1; early = index($0, "FactoryExitBattleModifier") > 0 }
        /^TEST mods 216 .*\(FactoryExitMovementProbe\)/ { control = index($0, "FactoryExitBattleModifier") > 0 }
        /^TEST mods 245 .*\(FactoryExitMovementProbe\)/ { cleared = 1; appliedBeforeUpdate = index($0, "FactoryExitBattleModifier") > 0 }
        /^TEST mods 246 .*\(FactoryExitMovementProbe\)/ { ready = index($0, "FactoryExitBattleModifier") > 0 }
        END {
            if (!pending || early || !control || !cleared || appliedBeforeUpdate || !ready) {
                print "Expected stance initialization on the first update after factory exit, pending=" pending ", early=" early ", control=" control ", cleared=" cleared ", appliedBeforeUpdate=" appliedBeforeUpdate ", ready=" ready
                exit 1
            }
            print "PASS stance waits for factory exit"
        }
    ' "$log" || failed=1
    return "$failed"
}
