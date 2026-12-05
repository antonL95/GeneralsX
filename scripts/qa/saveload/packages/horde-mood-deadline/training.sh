check() {
    covers 244 && covers 247 || return 0
    awk '
        $1 == "TEST" && $2 == "attack-move-mood-clock" {
            id[$4] = $5
            deadline[$3, $4] = $6
            target[$3, $4] = $7
        }
        END {
            ok = 1
            for (actor = 0; actor <= 1; actor++) {
                if (deadline[244, actor] != 246 || deadline[246, actor] != 246 || target[246, actor] != "-") {
                    printf "horde-mood-deadline: actor %d lost deadline 246 or acquired early\n", actor
                    ok = 0
                }
                expected = actor == 0 ? "HordeMoodDeadlineBait" : "-"
                if (deadline[247, actor] <= 246 || target[247, actor] != expected) {
                    printf "horde-mood-deadline: actor %d id %d phase %d missed due update 246 (deadline %s, target %s)\n",
                        actor, id[actor], (246 + id[actor]) % 8, deadline[247, actor], target[247, actor]
                    ok = 0
                }
            }
            exit !ok
        }
    ' "$log"
}
