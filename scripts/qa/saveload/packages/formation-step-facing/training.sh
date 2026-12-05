check() {
    covers 246 && covers 308 || return 0
    awk '
        $1 == "TEST" && $2 == "horde-turn" && $4 == "FormationStepFacingHorde" &&
            $5 == 2 && $7 == 0 && $8 > 1.5707 && $8 < 1.5709 {
            settled[$3] = 1
        }
        $1 == "TEST" && $2 == "all" && $5 ~ /^FormationStepFacing(Outside|Inside)$/ && $12 == 0 {
            key = $3 SUBSEP $5
            yaw[key] = $9
            position[key] = $6 "," $7 "," $8
        }
        function staysAtSlot(actor, start, minimum, maximum, before, after) {
            before = 246 SUBSEP actor
            after = 308 SUBSEP actor
            if (yaw[before] < start - 0.0001 || yaw[before] > start + 0.0001 ||
                yaw[after] < minimum || yaw[after] > maximum || position[before] != position[after]) {
                printf "FAIL %s yaw %s to %s, slot %s to %s\n", actor, yaw[before], yaw[after], position[before], position[after]
                return 0
            }
            printf "PASS %s yaw %s to %s at the same slot\n", actor, yaw[before], yaw[after]
            return 1
        }
        END {
            if (!settled[246] || !settled[308]) {
                print "FAIL expected both riders on their slots before and after the yaw checks"
                exit 1
            }
            outside = staysAtSlot("FormationStepFacingOutside", 0.785398, 1.5707, 1.5709)
            inside = staysAtSlot("FormationStepFacingInside", 1.553343, 1.5532, 1.5535)
            exit !(outside && inside)
        }
    ' "$log"
}
