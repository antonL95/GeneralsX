line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Fq "$1" "$log" || {
        printf 'unit-command-trigger: missing %s\n' "$1" >&2
        grep -E '^(UNITTRIGGER|TEST powergap)' "$log" >&2
        return 1
    }
}

check() {
    grep -q ' unittrigger-cast ' "$out/continue.txt" || return 0
    line 'UNITTRIGGER power frame=99 power=SpecialAbilityDenethorFailingRuleEnemies module=1 ready=1 ' || return 1
    line 'UNITTRIGGER cast frame=100 button=Command_SpecialAbilityDenethorPalantir issued=1' || return 1
    line 'UNITTRIGGER power frame=102 power=SpecialAbilityDenethorPalantir module=1 ready=0 readyIn=3599' || return 1
    line 'UNITTRIGGER power frame=102 power=SpecialAbilityDenethorFailingRuleEnemies module=1 ready=0 readyIn=3599' || return 1
    line 'UNITTRIGGER power frame=102 power=SpecialAbilityDenethorFailingRuleAllies module=1 ready=0 readyIn=3599' || return 1
    line 'TEST powergap-unit frame=110 unit=UnitTriggerAlly modifier=1 ' || return 1
    line 'TEST powergap-unit frame=110 unit=UnitTriggerEnemy modifier=1 ' || return 1
    line 'TEST powergap-unit frame=110 unit=UnitTriggerAllyFar modifier=0 ' || return 1
    line 'TEST powergap-unit frame=110 unit=UnitTriggerHero modifier=0 ' || return 1
    line 'UNITTRIGGER power frame=299 power=SpecialAbilityAragornHeroesBuff module=1 ready=1 ' || return 1
    line 'UNITTRIGGER cast frame=300 button=Command_SpecialAbility202ElessarAthelas issued=1' || return 1
    line 'TEST powergap-unit frame=360 unit=UnitTriggerHeroNear modifier=1 taint=- hurt=0' || return 1
    line 'TEST powergap-unit frame=360 unit=UnitTriggerSoldierNear modifier=0 ' || return 1
    line 'TEST powergap-unit frame=360 unit=GondorElessar modifier=0 ' || return 1
    line 'UNITTRIGGER power frame=360 power=SpecialAbility202ElessarAthelas module=1 ready=0 readyIn=7149' || return 1
    line 'UNITTRIGGER power frame=360 power=SpecialAbilityAragornHeroesBuff module=1 ready=0 readyIn=243' || return 1
}
