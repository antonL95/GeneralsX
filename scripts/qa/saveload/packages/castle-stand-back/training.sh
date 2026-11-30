check() {
    if covers 564; then
        grep -q 'TEST collapse-site frame=564 .* owned=1 tile=obstacle' "$log" || { echo "ring is not a pathfind obstacle at frame 564" >&2; return 1; }
    fi
    if covers 1150; then
        grep -F 'TEST health 1150 PlyrCreeps GondorFighter ' "$log" | awk '
            { for (i = 1; i <= NF; i++) if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); x[$6] = p[1]; y[$6] = p[2] } }
            END {
                near = x[1] - 1400
                blocked = 2900 - y[2]
                if (!(near > 385 && near < 415)) { print "frame 1150: near attacker should wait where it stood (400 from the target), got " near; bad = 1 }
                if (!(blocked > 315 && blocked < 345)) { print "frame 1150: attacker with no reachable cell on its line should wait where it stood (330 from the target), got " blocked; bad = 1 }
                exit bad
            }
        ' >&2 || { grep -F 'TEST health 1150 PlyrCreeps GondorFighter ' "$log" >&2; return 1; }
    fi
    if covers 1150; then
        grep -F 'TEST health 1150 PlyrCreeps GondorFighter 0 ' "$log" | awk '
            { for (i = 1; i <= NF; i++) if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); far = 1400 - p[1] } }
            END {
                if (!(far > 780 && far < 885)) { print "frame 1150: far attacker should stand back about 830 from the target, got " far; exit 1 }
            }
        ' >&2 || { grep -F 'TEST health 1150 PlyrCreeps GondorFighter 0 ' "$log" >&2; return 1; }
    fi
    if covers 960; then
        grep -F "TEST castle-stand-back-enter frame=960 name=CastleStandBackRider:0 " "$log" | grep -q " standback=1 .* state=15$" ||
            { echo "frame 960: the far rider should be walking to its stand back point in the enter state" >&2; return 1; }
        grep -F "TEST castle-stand-back-enter frame=960 name=CastleStandBackRider:1 pos=1400.0,3550.0 contained=0 wait=" "$log" | grep -vq " wait=0 " ||
            { echo "frame 960: the near rider should wait where it stood" >&2; return 1; }
    fi
    if covers 1150; then
        grep -F "TEST castle-stand-back-enter frame=1150 name=CastleStandBackRider:0 " "$log" | awk '
            { for (i = 1; i <= NF; i++) { if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); back = p[1] - 1400 } if ($i ~ /^contained=/) held = substr($i, 11) } }
            END { if (!(back > 780 && back < 830) || held != 0) { print "frame 1150: far rider should stand back about 803 from the shelter outside it, got " back " contained " held; exit 1 } }
        ' >&2 || return 1
        grep -F "TEST castle-stand-back-enter frame=1150 name=CastleStandBackRider:2 " "$log" | grep -vq " contained=0 " ||
            { echo "frame 1150: the control rider should be inside its reachable shelter" >&2; return 1; }
    fi
    if covers 1000; then
        grep -F "TEST castle-stand-back-enter frame=1000 name=GondorFighter:0 " "$log" | awk '
            { for (i = 1; i <= NF; i++) { if ($i ~ /^pos=/) { split(substr($i, 5), p, ","); x = p[1] } if ($i ~ /^wait=/) w = substr($i, 6) } }
            END { if (!(x > 560 && x < 580) || w == 0) { print "frame 1000: far attacker should wait at its stand back point after arriving, got x " x " wait " w; exit 1 } }
        ' >&2 || return 1
    fi
    if covers 1185; then
        expect "TEST castle-stand-back-enter frame=1185 name=CastleStandBackRider:1 pos=1400.0,3550.0 contained=0 wait=0 standback=0 moving=0 path=0 state=0" ||
            { echo "frame 1185: the near rider should have failed the enter after its ten second wait" >&2; return 1; }
    fi
}
