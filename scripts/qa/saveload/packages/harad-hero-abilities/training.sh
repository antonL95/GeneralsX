trace_active() {
    grep -q '^274 pkg20-fx-list Player_1 HaradCaranLambar 0 FX_CaranShatterhammer$' "$out/commands.txt"
}

give_nothing_control() {
    grep -q '^805 paused-ocl-probe Player_1 HaradBurodapan 0 Command_GiveNothingBack 2370 2560$' "$out/commands.txt"
}

prepare() {
    trace_active || return 0
    for run_phase in start resume; do
        printf '%s\n' 'GENERALSX_TEST_TRACE_FX_POSITION=harad1514:270-400' >> "$out/$run_phase.env"
        if give_nothing_control; then
            printf '%s\n' 'GENERALSX_TEST_TRACE_FX_OBJECT=harad1514:825-940' >> "$out/$run_phase.env"
        fi
    done
}

require_fx() {
    covers "$3" || return 0
    awk -v name="name=$1" -v kind="fx-$2" -v frame="frame=$3" '
        $1 == "TEST" && $2 == "pkg20" && $3 == "fx-list" && $4 == name { address = $5 }
        $1 == "TEST" && $2 == "harad1514" && $3 == kind && $4 == frame && $5 == address { fired = 1 }
        END { exit !(address ~ /^address=0x[0-9a-fA-F]+$/ && fired) }
    ' "$log" || {
        printf 'FAIL [%s] missing %s dispatch at frame %s\n' "$phase" "$1" "$3" >&2
        return 1
    }
    printf 'PASS [%s] %s dispatch at frame %s\n' "$phase" "$1" "$3"
}

check_breaker_fx() {
    trace_active || return 0
    require_line 274 '^TEST hero-ability-probe frame=274 tag=breaker_before .* hp=1500\.0/1500\.0 ' caran-breaker-full-health &&
    require_line 310 '^TEST hero-ability-probe frame=310 tag=breaker_mid .* cond=[^ ]*SPECIAL_WEAPON_ONE[^ ]*UNPACKING' caran-breaker-animation &&
    require_fx FX_CaranShatterhammer position 311
}

check_give_nothing_back() {
    give_nothing_control || return 0
    require_line 805 '^TEST paused-ocl-probe frame=805 ready=1 allowed=0 target=0 water=1$' buro-givenothing-water-rejected &&
    require_line 806 '^TEST hero-ability-press frame=806 .* button=Command_GiveNothingBack .* accepted=1' buro-givenothing-water-order &&
    require_line 825 '^TEST hero-ability-probe frame=825 tag=givenothing_water .* power=SpecialAbilityGiveNothingBack ready=1 .* active=0$' buro-givenothing-water-still-ready &&
    require_line 827 '^TEST paused-ocl-probe frame=827 ready=1 allowed=1 target=1 water=0$' buro-givenothing-land-allowed &&
    require_line 907 '^TEST damage frame=907 weapon=BurodapanGiveNothingBackWeaponWarhead .* victim=[0-9]+\(GondorFighter\) .* health=350\.00->[0-2][0-9][0-9]\.' buro-givenothing-warhead-damage &&
    require_line 910 '^TEST hero-ability-probe frame=910 tag=givenothing_caster .* cond=[^ ]*PACKING[^ ]*SPECIAL_WEAPON_ONE' buro-givenothing-animation &&
    require_fx FX_BurodapanGiveNothingBack object 907
}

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
    require_line 263 '^TEST hero-ability-button frame=263 .* button=Command_MadChieftain in_set=1 .* passive=1' caran-rank1-passive &&
    require_line 263 '^TEST hero-ability-button frame=263 .* button=Command_SpecialAbilityBreakerofStone .* enabled=0' caran-rank1-breaker-locked &&
    require_line 263 '^TEST hero-ability-button frame=263 .* button=Command_SpecialAbilityDerangement .* enabled=0' caran-rank1-derangement-locked &&
    require_line 263 '^TEST hero-ability-button frame=263 .* button=Command_SpecialAbilityCaranLambarPull .* enabled=0' caran-rank1-pull-locked &&
    require_line 270 '^TEST hero-ability-button frame=270 .* button=Command_SpecialAbilityBreakerofStone .* enabled=1 .* ready=1' caran-rank10-breaker-btn &&
    require_line 270 '^TEST hero-ability-button frame=270 .* button=Command_SpecialAbilityDerangement .* enabled=1 .* ready=1' caran-rank10-derangement-btn &&
    require_line 270 '^TEST hero-ability-button frame=270 .* button=Command_SpecialAbilityDireStraits in_set=1 .* passive=1' caran-rank10-direstraits-passive &&
    require_line 270 '^TEST hero-ability-button frame=270 .* button=Command_SpecialAbilityCaranLambarPull .* enabled=1 .* ready=1' caran-rank10-pull-btn &&
    require_line 275 '^TEST hero-ability-press frame=275 .* button=Command_SpecialAbilityBreakerofStone .* accepted=1' caran-breaker-press &&
    require_line 395 '^TEST hero-ability-probe frame=395 tag=breaker_end .* ready=0' caran-breaker-recharge &&
    require_line 395 '^TEST hero-ability-probe frame=395 tag=breaker_tower .* hp=(1[0-4][0-9]{2}|[0-9]{1,3})\.' caran-breaker-damage &&
    check_breaker_fx &&
    require_line 405 '^TEST hero-ability-press frame=405 .* button=Command_SpecialAbilityDerangement .* accepted=1' caran-derangement-press &&
    require_line 490 '^TEST hero-ability-probe frame=490 tag=derangement_end .* ready=0' caran-derangement-recharge &&
    require_line 560 '^TEST hero-ability-press frame=560 .* button=Command_SpecialAbilityCaranLambarPull .* accepted=1' caran-pull-press &&
    require_line 580 '^TEST hero-ability-probe frame=580 tag=pull_early .* mods=.*CaranLambarSlayer' caran-pull-slayer &&
    require_line 670 '^TEST hero-ability-probe frame=670 tag=pull_end .* mods=CaranLambarSlayer' caran-pull-weapon-fired &&
    require_line 698 '^TEST hero-ability-button frame=698 .* button=Command_BurodapanFakeLeadership in_set=1 .* passive=1' buro-rank1-passive &&
    require_line 698 '^TEST hero-ability-button frame=698 .* button=Command_SpecialAbilityDominateEnemyBurodapan .* enabled=0' buro-rank1-dominate-locked &&
    require_line 705 '^TEST hero-ability-button frame=705 .* button=Command_SpecialAbilityDominateEnemyBurodapan .* enabled=1 .* ready=1' buro-rank10-dominate-btn &&
    require_line 705 '^TEST hero-ability-button frame=705 .* button=Command_GiveNothingBack .* enabled=1 .* ready=1' buro-rank10-givenothing-btn &&
    require_line 705 '^TEST hero-ability-button frame=705 .* button=Command_SpecialAbilityWateryGraves .* enabled=1 .* ready=1' buro-rank10-watery-btn &&
    require_line 705 '^TEST hero-ability-button frame=705 .* button=Command_SpecialAbilityHornofKarna .* enabled=1 .* ready=1' buro-rank10-horn-btn &&
    require_line 710 '^TEST hero-ability-press frame=710 .* button=Command_SpecialAbilityDominateEnemyBurodapan .* accepted=1' buro-dominate-press &&
    require_line 770 '^TEST hero-ability-probe frame=770 tag=dominate_caster .* ready=0' buro-dominate-recharge &&
    require_line 770 '^TEST hero-ability-probe frame=770 tag=dominate_converted .* alive=1 .* team=Player_1' buro-dominate-converted &&
    require_line 830 '^TEST hero-ability-press frame=830 .* button=Command_GiveNothingBack .* accepted=1' buro-givenothing-press &&
    require_line 910 '^TEST hero-ability-probe frame=910 tag=givenothing_caster .* ready=0' buro-givenothing-recharge &&
    require_line 885 '^TEST hero-ability-world frame=885 tag=givenothing_fx template=BurodapanGiveNothingBackFX .* total=[1-9]' buro-givenothing-fx &&
    check_give_nothing_back &&
    require_line 990 '^TEST hero-ability-press frame=990 .* button=Command_SpecialAbilityWateryGraves .* accepted=1' buro-watery-press &&
    require_line 1060 '^TEST hero-ability-probe frame=1060 tag=watery_caster .* ready=0' buro-watery-recharge &&
    require_line 1060 '^TEST hero-ability-probe frame=1060 tag=watery_after .* mods=BurodapanWateryGravesStructureWeapon' buro-watery-mod &&
    require_line 1070 '^TEST hero-ability-press frame=1070 .* button=Command_SpecialAbilityHornofKarna .* accepted=1' buro-horn-press &&
    require_line 1110 '^TEST hero-ability-probe frame=1110 tag=horn_caster .* ready=0' buro-horn-recharge &&
    require_line 1110 '^TEST hero-ability-world frame=1110 tag=horn_spawn template=HaradHornofKarna .* total=[1-9]' buro-horn-spawn
}
