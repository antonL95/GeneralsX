check() {
    covers 900 || return 0
    awk '
        $1 == "TEST" && $2 == "damage" && /weapon=GiantBat(Claw|Plow)Attack / {
            claw = /weapon=GiantBatClawAttack /
            if (/\(BatClawTroll\)/) {
                troll[claw]++
                if (!claw && troll[1]) late++
            }
            if (/\(BatClawHero\)/) hero[claw]++
        }
        END {
            printf "bat-claw troll claw=%d plow=%d plow_after_claw=%d hero claw=%d plow=%d\n", troll[1], troll[0], late, hero[1], hero[0]
            exit !(troll[1] && troll[0] <= 2 && !late && hero[0] && !hero[1])
        }
    ' "$log"
}
