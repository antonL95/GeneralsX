check() {
    covers 244 && covers 247 || return 0
    awk '
        $1 == "TEST" && $2 == "attack-move-mood-clock" {
            if (!($5 in ordinal))
                ordinal[$5] = actors++
            actor = ordinal[$5]
            id[actor] = $5
            deadline[$3, actor] = $6
            target[$3, actor] = $7
        }
        END {
            ok = actors == 2
            for (actor = 0; actor <= 1; actor++) {
                if (deadline[244, actor] != 246 || deadline[246, actor] != 246 || target[246, actor] != "-") {
                    printf "horde-mood-deadline: actor %d lost deadline 246 or acquired early\n", actor
                    ok = 0
                }
                expected = actor == 0 ? "HordeMoodDeadlineBait" : "-"
                expectedDeadline = actor == 0 ? 264 : 252
                if (deadline[247, actor] != expectedDeadline || target[247, actor] != expected) {
                    printf "horde-mood-deadline: actor %d id %d phase %d scanned incorrectly (deadline %s expected %d, target %s)\n",
                        actor, id[actor], (246 + id[actor]) % 8, deadline[247, actor], expectedDeadline, target[247, actor]
                    ok = 0
                }
            }
            exit !ok
        }
    ' "$log"
}
