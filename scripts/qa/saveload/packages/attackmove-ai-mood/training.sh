active() {
    grep -qx '228 ship-unload-probe Player_2 AngmarDarkRanger 0 mood-released' "$out/commands.txt"
}

prepare() {
    active || return 0
    printf '%s\n' 'GENERALSX_TEST_SETUP+=slot1.state=computer' 'GENERALSX_TEST_SETUP+=slot1.faction=FactionAngmar' 'GENERALSX_TEST_NO_VICTORY=1' >> "$out/start.env"
    printf '%s\n' 'GENERALSX_TEST_NO_VICTORY=1' >> "$out/resume.env"
}

check() {
    active || return 0
    grep -qx 'TEST containment frame=204 admitted=1' "$out/continue.log" || return 1
    grep -Eq '^TEST ship-unload-probe frame=228 label=mood-released .* contained_by=0 ' "$out/continue.log" || return 1
    grep -Eq '^TEST pkg12 leash frame=248 source=AngmarDarkRanger .* owner=1$' "$log" || return 1
    awk '
        BEGIN {
            normalLimit = 562
            aggressiveLimit = normalLimit * 1.8
            quarterCavalrySpeed = 105 / (30 * 4)
        }
        function record(points, frame, text, axis, components) {
            split(text, components, ",")
            for (axis = 1; axis <= 3; ++axis)
                points[frame, axis] = components[axis]
        }
        $1 == "PROBE" && $4 == "AngmarDarkRanger" {
            record(source, $2, substr($6, 5))
            attackMove[$2] = $10 == "aistate=30"
        }
        $1 == "PROBE" && $4 == "GondorCavalry" {
            record(target, $2, substr($6, 5))
            facing[$2] = substr($7, 9)
        }
        $1 == "TEST" && $2 == "eagle" && $4 == "bird=AngmarDarkRanger:0" {
            frame = substr($3, 7)
            for (i = 5; i <= NF; ++i) {
                if ($i ~ /^victim=/) victim[frame] = substr($i, 8)
                if ($i ~ /^velocity=/) record(velocity, frame, substr($i, 10))
            }
        }
        function decision(frame, continues, dx, dy, dz, distance, away, speed) {
            if (!((frame, 1) in source) || !((frame, 1) in target) || !(frame in victim) || !attackMove[frame])
                return 0
            dx = target[frame, 1] - source[frame, 1]
            dy = target[frame, 2] - source[frame, 2]
            dz = target[frame, 3] - source[frame, 3]
            distance = sqrt(dx * dx + dy * dy + dz * dz)
            away = dx * cos(facing[frame]) + dy * sin(facing[frame])
            speed = sqrt(velocity[frame, 1]^2 + velocity[frame, 2]^2)
            printf "attackmove-ai-mood: frame=%d separation=%.1f away=%.1f speed=%.2f victim=%s\n", frame, distance, away, speed, victim[frame]
            if (away <= 0 || speed <= quarterCavalrySpeed)
                return 0
            if (continues)
                return distance > normalLimit && distance < aggressiveLimit && victim[frame] == "GondorCavalry"
            return distance > aggressiveLimit && victim[frame] != "GondorCavalry"
        }
        END {
            within = decision(460, 1)
            beyond = decision(565, 0)
            exit !(within && beyond)
        }
    ' "$log"
}
