check() {
    if covers 450; then
        grep -E '^TEST damage frame=[0-9]+ weapon=GiantBatPlowAttack nugget=0 .*victim=[0-9]+\(GiantBatFixtureFarm\) base=100\.00 scalar=1\.500 amount=150\.00 ' "$log" >/dev/null || return 1
        grep -E '^TEST damage frame=[0-9]+ weapon=GiantBatPlowAttack nugget=1 .*victim=[0-9]+\(GondorFighter\) base=125\.00 scalar=1\.000 amount=125\.00 ' "$log" >/dev/null || return 1
        grep -E '^TEST damage frame=[0-9]+ weapon=GiantBatPlowAttack nugget=0 .*victim=[0-9]+\(GondorFighter\) base=100\.00 scalar=1\.000 amount=100\.00 ' "$log" >/dev/null || return 1
    fi
    awk '
        $1 == "TEST" && $2 == "damage" && $4 ~ /^weapon=GiantBatPlowAttack/ {
            key = $3
            for (i = 5; i <= NF; ++i)
                if ($i ~ /^(nugget|source|victim)=/) key = key " " $i
            if (seen[key]++) { print "Repeated giant bat hit: " key > "/dev/stderr"; failed = 1 }
        }
        END { exit failed }
    ' "$log" || return 1
    if covers 1440; then
        expect 'TEST summon-rules census frame=1440 object=WildGiantBatInterface count=1 contained=0 timed=0 rank=1 health=1500' || return 1
    fi
}
