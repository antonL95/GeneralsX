#!/bin/sh
set -eu
export LC_ALL=C

build=$(cd "${1:?build directory required}" && pwd)
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=$(mktemp -d "$build/client-time-5hz.XXXXXX")
trap 'rm -rf "$out"' EXIT

cat > "$out/commands-30.txt" <<'COMMANDS'
6 create Player_1 SpellBookDragonStrikeDragon 0 3030,525,0
12 camera Player_1 MenPorter 0 - 3030 525 0.65
30 particle-fx - - 0 FX_DwarvenCatapultFlamingProjectileExplosion 3000 480 0
36 particle-ages - - 0 FWDragonExplosion
36 particle-ages - - 0 FWDragonExplosionGlow
36 particle-ages - - 0 CatapultProjNewExpFire
42 particle-ages - - 0 FWDragonExplosion
42 particle-ages - - 0 FWDragonExplosionGlow
42 particle-ages - - 0 CatapultProjNewExpFire
48 particle-ages - - 0 FWDragonExplosion
48 particle-ages - - 0 FWDragonExplosionGlow
48 particle-ages - - 0 CatapultProjNewExpFire
54 particle-ages - - 0 FWDragonExplosion
54 particle-ages - - 0 FWDragonExplosionGlow
54 particle-ages - - 0 CatapultProjNewExpFire
60 particle-ages - - 0 FWDragonExplosion
60 particle-ages - - 0 FWDragonExplosionGlow
60 particle-ages - - 0 CatapultProjNewExpFire
72 particle-ages - - 0 FWDragonExplosion
72 particle-ages - - 0 FWDragonExplosionGlow
72 particle-ages - - 0 CatapultProjNewExpFire
90 particle-ages - - 0 FWDragonExplosion
90 particle-ages - - 0 FWDragonExplosionGlow
90 particle-ages - - 0 CatapultProjNewExpFire
120 particle-ages - - 0 FWDragonExplosion
120 particle-ages - - 0 FWDragonExplosionGlow
120 particle-ages - - 0 CatapultProjNewExpFire
150 particle-ages - - 0 FWDragonExplosion
150 particle-ages - - 0 FWDragonExplosionGlow
150 particle-ages - - 0 CatapultProjNewExpFire
162 physics-xform - - 0 SpellBookDragonStrikeDragon
168 physics-xform - - 0 SpellBookDragonStrikeDragon
174 physics-xform - - 0 SpellBookDragonStrikeDragon
180 physics-xform - - 0 SpellBookDragonStrikeDragon
186 physics-xform - - 0 SpellBookDragonStrikeDragon
192 physics-xform - - 0 SpellBookDragonStrikeDragon
198 physics-xform - - 0 SpellBookDragonStrikeDragon
204 physics-xform - - 0 SpellBookDragonStrikeDragon
210 physics-xform - - 0 SpellBookDragonStrikeDragon
216 physics-xform - - 0 SpellBookDragonStrikeDragon
240 physics-xform - - 0 SpellBookDragonStrikeDragon
270 physics-xform - - 0 SpellBookDragonStrikeDragon
300 physics-xform - - 0 SpellBookDragonStrikeDragon
330 physics-xform - - 0 SpellBookDragonStrikeDragon
336 quit - - 0
COMMANDS
awk '{ $1 = $1 / 6; print }' "$out/commands-30.txt" > "$out/commands-5.txt"

for rate in 30 5; do
    substeps=$((30 / rate))
    GENERALSX_TEST_FIXED_CLOCK=0 GENERALSX_TEST_RENDER_SUBSTEPS=$substeps LOGIC_RATE=$rate \
        sh "$here/run-windowed-commands.sh" "$build" "$out/commands-$rate.txt" "$out/run-$rate.log"
    grep -Fxq "TEST frame $((336 * rate / 30)): quit" "$out/run-$rate.log"
done

python3 - "$out/run-30.log" "$out/run-5.log" <<'PY'
import sys

def samples(path, rate):
    found = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        parts = line.split()
        if len(parts) < 3 or parts[0] != "TEST" or parts[1] not in ("particle-ages", "physics-xform"):
            continue
        fields = dict(item.split("=", 1) for item in parts[2:] if "=" in item)
        seconds = round(int(fields["frame"]) / rate, 3)
        who = fields.get("name") or fields["template"]
        index = 0
        while (parts[1], seconds, who, index) in found:
            index += 1
        found[(parts[1], seconds, who, index)] = fields
    return found

BURST_SYSTEMS = {"FWDragonExplosion", "FWDragonExplosionGlow"}
thirty = samples(sys.argv[1], 30)
five = samples(sys.argv[2], 5)
failures = 0
live_particles = 0
moving_xform = 0
worst = {"yaw": 0.0, "pitch": 0.0}
for key in sorted(thirty):
    kind, seconds, who, index = key
    a = thirty[key]
    b = five.get(key)
    if b is None:
        print(f"FAIL {kind} t={seconds} {who}: missing at 5 Hz")
        failures += 1
        continue
    if kind == "particle-ages":
        exact = ("age-min", "age-max") + (("particles", "age-sum") if who in BURST_SYSTEMS else ())
        same = all(a[name] == b[name] for name in exact)
        live_particles += int(a["particles"]) > 0
        print(f"{'PASS' if same else 'FAIL'} particles t={seconds} {who} "
              + " ".join(f"{name}={a[name]}/{b[name]}" for name in ("particles", "age-min", "age-max", "age-sum")))
        failures += not same
    else:
        diffs = {name: abs(float(a[name]) - float(b[name])) for name in worst}
        for name, value in diffs.items():
            worst[name] = max(worst[name], value)
        moving_xform += any(abs(float(a[name])) > 1e-4 for name in worst)
        ok = all(value <= 0.005 for value in diffs.values())
        print(f"{'PASS' if ok else 'FAIL'} xform t={seconds} {who}#{index} "
              + " ".join(f"{name}={a[name]}/{b[name]}" for name in worst))
        failures += not ok
if live_particles == 0 or moving_xform == 0:
    print(f"FAIL vacuous: live particle samples {live_particles}, moving transform samples {moving_xform}")
    failures += 1
print(f"CLIENT_TIME_5HZ failures={failures} samples={len(thirty)} live_particles={live_particles} moving_xform={moving_xform} "
      + " ".join(f"worst_{name}={value:.6f}" for name, value in worst.items()))
sys.exit(1 if failures else 0)
PY
