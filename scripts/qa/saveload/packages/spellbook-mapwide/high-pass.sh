prepare() {
    grep -q ' mapwide-cast ' "$out/commands.txt" || return 0
    for file in start resume; do
        cat >> "$out/$file.gdb" <<'GDB'
set environment GENERALSX_RETAIL_SKIRMISH_AI 1
tbreak GameInfo::closeOpenSlots
commands
    silent
    set variable this->m_slot[1]->m_state = SLOT_PLAYER
    continue
end
GDB
    done
}

unit() {
    covers "$1" || return 0
    grep -Fq "TEST powergap-unit frame=$1 unit=$2 modifier=$3 " "$log" || {
        printf 'spellbook-mapwide: %s should have modifier=%s (%s) at frame %s\n' "$2" "$3" "$4" "$1" >&2
        grep -F "TEST powergap-unit frame=$1 unit=$2 " "$log" >&2
        return 1
    }
}

line() {
    frame=${1#*frame=}
    frame=${frame%% *}
    covers "$frame" || return 0
    grep -Fq "$1" "$log" || {
        printf "spellbook-mapwide: missing %s\n" "$1" >&2
        return 1
    }
}

check() {
    grep -q ' mapwide-cast ' "$out/continue.txt" || return 0
    line 'MAPWIDE power frame=15 button=Command_SpellBookEyeofSauronNew unlocked=0 ' || return 1
    line 'MAPWIDE cast frame=16 player=Player_2 button=Command_SpellBookEyeofSauronNew slot=10 valid=0' || return 1
    line 'MAPWIDE power frame=90 button=Command_SpellBookEyeofSauronNew unlocked=1 ready=1 ' || return 1
    line 'MAPWIDE cast frame=100 player=Player_2 button=Command_SpellBookEyeofSauronNew slot=10 valid=1' || return 1
    line 'MAPWIDE object frame=102 template=EyeOfSauronNew alive=1 pos=2000,2000 lifeLeft=1349' || return 1
    line 'MAPWIDE cast frame=161 player=Player_2 button=Command_SpellBookEyeofSauronNew slot=10 valid=0' || return 1
    line 'MAPWIDE power frame=400 button=Command_SpellBookEyeofSauronNew unlocked=1 ready=0 percent=0.0138 readyIn=21301' || return 1
    line 'MAPWIDE object frame=400 template=EyeOfSauronNew alive=1 pos=2000,2000 lifeLeft=1051' || return 1
    unit 160 MapwideEyeEnemyNear 1 EyeOfSauronFearClose || return 1
    unit 160 MapwideEyeEnemyFar 0 EyeOfSauronFearClose || return 1
    if covers 160; then
        [ "$(grep -c 'TEST powergap-unit frame=160 unit=MapwideEyeEnemyNear modifier=1 ' "$log")" -eq 2 ] || {
            printf 'spellbook-mapwide: near enemy should carry both Eye fears at frame 160\n' >&2
            return 1
        }
        grep -q 'TEST powergap-unit frame=160 unit=MapwideEyeEnemyFar modifier=1 ' "$log" || {
            printf 'spellbook-mapwide: far enemy infantry should carry the map-wide fear at frame 160\n' >&2
            return 1
        }
    fi
    unit 160 MapwideEyeEnemyMachine 0 EyeOfSauronFearFar || return 1
    unit 160 MenFortressCitadel 0 EyeOfSauronFearFar || return 1
    unit 160 MapwideEyeOwnFar 0 'EyeHeroLeadership and EyeOfSauronFearFar' || return 1
    if covers 160; then
        grep -q 'TEST powergap-unit frame=160 unit=MapwideEyeOwnNear modifier=1 ' "$log" &&
            grep -q 'TEST powergap-unit frame=160 unit=MapwideEyeOwnNear modifier=0 ' "$log" || {
            printf 'spellbook-mapwide: near ally should get EyeHeroLeadership and no fear at frame 160\n' >&2
            return 1
        }
        ! grep -q 'TEST powergap-unit frame=160 unit=MapwideEyeOwnFar modifier=1 ' "$log" || {
            printf 'spellbook-mapwide: far ally should get neither leadership nor fear at frame 160\n' >&2
            return 1
        }
    fi

    line 'MAPWIDE power frame=290 button=Command_SpellBookWesternWinds unlocked=1 ready=1 ' || return 1
    line 'TEST weather frame=290 state=0 end=0' || return 1
    line 'MAPWIDE cast frame=300 player=Player_1 button=Command_SpellBookWesternWinds slot=8 valid=1' || return 1
    line 'MAPWIDE power frame=302 button=Command_SpellBookWesternWinds unlocked=1 ready=0 percent=0.0001 readyIn=13499' || return 1
    line 'TEST weather frame=302 state=4 end=1201' || return 1
    line 'MAPWIDE count frame=302 template=WesternWindsSunbeam count=144 minLife=149 maxLife=209 extent=0,0,4000,4000' || return 1
    line 'MAPWIDE cast frame=361 player=Player_1 button=Command_SpellBookWesternWinds slot=8 valid=0' || return 1
    unit 360 MordorMountainTroll 1 SunFlareTrollToStone || return 1
    unit 360 MapwideEyeOwnFar 0 'SunFlareTrollToStone on a non-troll' || return 1
    line 'MAPWIDE power frame=600 button=Command_SpellBookWesternWinds unlocked=1 ready=0 percent=0.0221 readyIn=13201' || return 1
    line 'TEST weather frame=600 state=4 end=1201' || return 1
    line 'MAPWIDE count frame=600 template=WesternWindsSunbeam count=0 ' || return 1

    line 'MAPWIDE cast frame=450 player=Player_2 button=Command_SpellBookCrackOfDoom slot=2 valid=1' || return 1
    line 'MAPWIDE power frame=452 button=Command_SpellBookCrackOfDoom unlocked=1 ready=0 percent=0.0002 readyIn=5399' || return 1
    line 'MAPWIDE object frame=452 template=CrackOfDoom_Ping alive=1 pos=2000,2000 lifeLeft=449' || return 1
    unit 520 MapwideEyeEnemyNear 1 FrozenLandSpeedModifier || return 1
    unit 520 MapwideEyeOwnNear 0 'FrozenLandSpeedModifier on an ally' || return 1
    unit 520 MapwideEyeEnemyFar 0 'FrozenLandSpeedModifier outside 150' || return 1
    if covers 457; then
        grep -Eq '^TEST damage frame=45[0-9] weapon=CrackOfDoomWeapon .* victim=[0-9]+\(MapwideEyeEnemyNear\)' "$log" || {
            printf 'spellbook-mapwide: Crack of Doom should burn the enemy beside the ping\n' >&2
            return 1
        }
        ! grep -Eq '^TEST damage .*weapon=CrackOfDoomWeapon .* victim=[0-9]+\((MapwideEyeOwnNear|MordorFortressCitadel|MenFortressCitadel)\)' "$log" || {
            printf 'spellbook-mapwide: Crack of Doom hit an ally or a structure\n' >&2
            return 1
        }
    fi
}
