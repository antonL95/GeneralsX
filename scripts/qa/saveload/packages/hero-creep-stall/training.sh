check() {
    grep -q '^345 hero-ability-probe Player_1 GondorGandalf 0 creep-stall-mounted$' "$out/commands.txt" || return 0
    grep -E '^TEST hero-ability-probe frame=345 tag=creep-stall-mounted .* cond=[^ ]*MOUNTED' "$log" || return 1
    awk -F '\t' '
        $1 == "PROBE" && $2 == 354 && $4 == "GondorGandalf" && $10 == "aistate=30" { ordered = 1 }
        $1 == "PROBE" && $2 == 1190 && $4 == "GondorGandalf" {
            split($6, pos, "[=,]")
            split($8, health, "=")
            distance = sqrt((pos[2] - 780)^2 + (pos[3] - 550)^2)
            printf "hero-creep-stall: final position %.1f,%.1f, %.1f from goal, health %.1f, %s\n", pos[2], pos[3], distance, health[2], $10
            arrived = health[2] > 0 && distance < 65 && $10 == "aistate=0"
        }
        END { exit !(ordered && arrived) }
    ' "$log"
}
