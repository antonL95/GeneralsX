check() {
    if covers 304; then
        awk -v phase="$phase" '
            FNR == NR && /^TEST frame 95: create Pkg46DefenseAnchor for Player_2 / {
                split($8, id, "=")
                anchor[id[2]] = 1
            }
            FNR == NR && /^TEST frame 125: create Pkg46ForwardBuilder for Player_2 / {
                split($8, id, "=")
                builder = id[2]
            }
            FNR == NR { next }
            $1 == "AI_FORWARD_BUILD" && $2 >= 184 && $3 == 4 && $4 == "MordorBattleTower" &&
            $5 in anchor && $6 == builder {
                dx = $7 - $10
                dy = $8 - $11
                dz = $9 - $12
                distance = sqrt(dx * dx + dy * dy + dz * dz)
                if (distance <= 0 || distance > 1500) next
                ex = $13 - ($10 + 200 * dx / distance)
                ey = $14 - ($11 + 200 * dy / distance)
                if (ex * ex + ey * ey < 0.001) found = 1
            }
            END {
                if (!found) print "Missing targetless forward building 200 units toward home in " phase " from frame 184 for builder " builder
                exit !found
            }
        ' "$out/continue.log" "$log" || return 1
        printf 'PASS targetless forward building 200 units toward home (%s)\n' "$phase"
    fi
    if covers 64; then
        awk '
            /^TEST frame 45: create GondorFarm for Player_1 .*2180.0, 3050.0/ {
                split($8, id, "=")
                target = id[2]
            }
            $1 == "AI_TACTIC_SELECT" && $2 == 64 && $3 == 4 && $4 == target && $7 == "FeintAttack" { feint++ }
            $1 == "AI_TACTIC_REQUEST" && $2 == 64 && $3 == 4 && $4 == target && $5 == "FeintAttack" {
                if ($6 == 0 && $7 == 3 && $8 == 6) mainRequest++
                if ($6 == 1 && $7 == 1 && $8 == 2) flankRequest++
            }
            $1 == "AI_TEAM_HOLD" && $2 == 64 && $3 == 4 && $4 == target && $5 == 0 { held[$6]++ }
            $1 == "AI_WAVE" && $3 == 4 && $4 == "structure" && $6 == target { sent[$2]++ }
            END {
                if (target && sent[64] == 1) exit 0
                if (target && !sent[64] && feint == 1 && mainRequest == 1 && flankRequest == 1 &&
                    held[3] == 1 && held[1] == 1 && sent[184] == 1) exit 0
                print "Expected an offensive wave at frame 64 or two held Feint requests followed by a wave at frame 184 for target " target
                exit 1
            }
        ' "$log" || return 1
    fi
}

compare() {
    ini="$out/data/GeneralsX/GeneralsZH/Maps/map mp high pass/map.ini"
    expiry=0
    if [ -f "$ini" ] && grep -Fq '    SecondsTillTargetsCanExpire = 4' "$ini"; then
        expiry=184
    fi
    for phase in continue resume; do
        set -- "$out/continue.log"
        begin=0
        if [ "$phase" = resume ]; then
            begin=$save_frame
            set -- "$@" "$out/resume.log"
        fi
        awk -v begin="$begin" -v end="$end" -v expiry="$expiry" -v prefix="$out/continue.log" '
            function covered(frame) { return begin <= frame && frame <= end }
            FILENAME == prefix && /^TEST frame 45: create GondorFarm for Player_1 .*2180.0, 3050.0/ {
                split($8, id, "=")
                target = id[2]
            }
            FILENAME == prefix && /^TEST frame 95: create Pkg46DefenseAnchor/ {
                split($8, id, "=")
                anchor[id[2]] = 1
            }
            FILENAME == prefix && /^TEST frame 100: create Pkg46DefenseArcherHorde/ {
                split($8, id, "=")
                attacker = id[2]
            }
            FILENAME != prefix || ARGC == 2 {
                if ($1 == "AI_DEFENSE" && $2 == 124 && $3 == 4 && $4 in anchor && $5 == attacker && $6 == 2 && $8 > 0)
                    defended = 1
                if ($1 == "AI_THREAT_ADMIT" && $2 == 124 && $3 == 4 && $4 == attacker)
                    admitted = 1
                if ($1 == "AI_TARGET_EXPIRE" && $2 == expiry && $3 == 4 && $5 == target)
                    expired = 1
            }
            END {
                if (covered(124) && !defended) {
                    print "Missing medium defense response at frame 124 against " attacker
                    bad = 1
                }
                if (covered(124) && admitted) {
                    print "Defense response at frame 124 went through threat admission, which retail skips for DEFENSIVE requests"
                    bad = 1
                }
                if (expiry && covered(expiry) && !expired) {
                    print "Missing target " target " expiry at frame " expiry
                    bad = 1
                }
                exit bad
            }
        ' "$@" || return 1
    done
}
