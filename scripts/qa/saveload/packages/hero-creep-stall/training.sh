check() {
    grep -q '^345 hero-ability-probe Player_1 GondorGandalf 0 creep-stall-mounted$' "$out/commands.txt" || return 0
    grep -E '^TEST hero-ability-probe frame=345 tag=creep-stall-mounted .* cond=[^ ]*MOUNTED' "$out/continue.log" || return 1
    hero=$(awk '$1 == "PROBE" && $2 == 354 && $4 == "GondorGandalf" && $10 == "aistate=30" { print $3; exit }' "$out/continue.log")
    [ -n "$hero" ] || return 1
    awk -v hero="$hero" '
        $1 == "TEST" && $2 == "damage" && $4 == "weapon=GondorGandalfSwordMounted" &&
            index($0, " source=" hero " victim=") && /\((MinorSpider_Slaved|SpiderLair)\)/ {
            split($3, frame, "=")
            if (!hit && frame[2] >= 350 && frame[2] <= 600 && match($0, / dealt=[0-9.]+/) &&
                substr($0, RSTART + 7, RLENGTH - 7) + 0 > 0) {
                print
                hit = 1
            }
        }
        $1 == "PROBE" && $2 == 1190 && $3 == hero {
            split($8, health, "=")
            alive = health[2] > 0
        }
        END { exit !(hit && alive) }
    ' "$log"
}
