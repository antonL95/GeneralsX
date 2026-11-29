check() {
    if covers 604; then
        grep -q 'TEST collapse-site frame=604 .* owned=1 tile=obstacle' "$log" || { echo "ring is not a pathfind obstacle at frame 604" >&2; return 1; }
    fi
    if covers 1200; then
        grep -F 'TEST health 1200 PlyrCreeps GondorFighter ' "$log" | awk '
            { for (i = 1; i <= NF; i++) if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); x[$6] = p[1]; y[$6] = p[2] } }
            END {
                near = x[1] - 1400
                blocked = 2900 - y[2]
                if (!(near > 385 && near < 415)) { print "frame 1200: near attacker should wait where it stood (400 from the target), got " near; bad = 1 }
                if (!(blocked > 315 && blocked < 345)) { print "frame 1200: attacker with no reachable cell on its line should wait where it stood (330 from the target), got " blocked; bad = 1 }
                exit bad
            }
        ' >&2 || { grep -F 'TEST health 1200 PlyrCreeps GondorFighter ' "$log" >&2; return 1; }
    fi
    if covers 1300; then
        grep -F 'TEST health 1300 PlyrCreeps GondorFighter 0 ' "$log" | awk '
            { for (i = 1; i <= NF; i++) if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); far = 1400 - p[1] } }
            END {
                if (!(far > 780 && far < 885)) { print "frame 1300: far attacker should stand back about 830 from the target, got " far; exit 1 }
            }
        ' >&2 || { grep -F 'TEST health 1300 PlyrCreeps GondorFighter 0 ' "$log" >&2; return 1; }
    fi
}
