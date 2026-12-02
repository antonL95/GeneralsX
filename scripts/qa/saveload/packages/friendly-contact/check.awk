function fail(text) {
    print "Friendly contact: " text
    failed = 1
}
function absolute(value) {
    return value < 0 ? -value : value
}
$1 == "TEST" && $2 == "friendly-contact" {
    for (i = 6; i <= NF; i++) {
        split($i, pair, "=")
        field[pair[1]] = pair[2] + 0
    }
    name = substr($4, 16)
    if (name == "Victim" && (!victimFull || field["health"] > victimFull))
        victimFull = field["health"]
    if (name == "Victim" && (!seen || field["health"] / victimFull < victimLow)) {
        seen = 1
        victimLow = field["health"] / victimFull
    }
    if (FNR == NR) {
        if ($3 == 154) {
            startX[name] = field["x"]
            startY[name] = field["y"]
        }
        if (field["blocked"] > worst[name])
            worst[name] = field["blocked"]
        if (field["stuck"])
            stuck[name]++
        if (field["yield"])
            yield[name]++
        side = absolute(field["y"] - startY[name])
        if (side > drift[name])
            drift[name] = side
        if (name == "Foe" && $3 <= 260 && side > foeDrift)
            foeDrift = side
        if (name == "Knights" && ($3 <= 286) && field["x"] > knightReach)
            knightReach = field["x"]
        travel = absolute(field["x"] - startX[name])
        if (travel > moved[name])
            moved[name] = travel
    }
    endX[name] = field["x"]
    samples[name]++
}
END {
    count = split("West East Hero Parked Knights Pikes StackA StackB Rider Charger Foe", names, " ")
    for (i = 1; i <= count; i++) {
        name = names[i]
        printf "friendly-contact %s samples=%d blocked=%d stuck=%d yield=%d drift=%.2f moved=%.2f end=%.2f\n",
            name, samples[name], worst[name], stuck[name], yield[name], drift[name], moved[name], endX[name]
        if (!samples[name])
            fail(name " has no samples")
        if (name == "Rider" || name == "Charger" || name == "Foe")
            continue
        if (worst[name] || stuck[name])
            fail(name " was blocked by an ally")
        if (yield[name])
            fail(name " made way for an ally")
    }
    if (absolute(endX["West"] - 2510) > 10 || absolute(endX["East"] - 2040) > 10)
        fail("a crossing horde did not arrive")
    if (drift["West"] > 10 || drift["East"] > 10)
        fail("a crossing horde left its lane")
    if (absolute(endX["Hero"] - 2150) > 10)
        fail("the hero did not arrive")
    if (drift["Hero"] < 15)
        fail("the hero walked over the parked horde")
    if (knightReach < 1960)
        fail("the knights never reached the pikes")
    if (drift["Knights"] > 20)
        fail("the knights went around the pikes")
    if (moved["Parked"] > 1 || drift["Parked"] > 1)
        fail("the parked horde moved")
    if (moved["Pikes"] > 1 || drift["Pikes"] > 1)
        fail("the pikes moved")
    if (absolute(endX["Knights"] - 1800) > 10)
        fail("the knights did not turn away")
    if (foeDrift < 30)
        fail("the enemy rider did not steer around the rider")
    if (victimLow >= 1)
        fail("the charging rider did not hurt the enemy in its way")
    if (moved["StackA"] > 1 || drift["StackA"] > 1 || moved["StackB"] > 1 || drift["StackB"] > 1)
        fail("stacked parked hordes scattered")
    exit failed
}
