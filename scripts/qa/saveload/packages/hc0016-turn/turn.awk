function abs(value) { return value < 0 ? -value : value }
function angularError(a, b, delta) {
    delta = abs(a - b)
    while (delta > 2*pi) delta -= 2*pi
    return delta > pi ? 2*pi - delta : delta
}
function require(condition, message) {
    if (!condition) {
        print message
        failed = 1
    }
}
function scene(name, order, last, role, mounted,    frame, rest, worst, worstFrame, dx, dy, gx, gy, err, checked, reversed) {
    for (frame = order - 10; frame <= last; ++frame)
        if (!((name, frame) in x)) {
            print "Incomplete " name " trace at frame " frame
            failed = 1
            return
        }
    require(kind[name] == role, name " expected role " role)
    if (mounted) require(mountedFrames[name] == samples[name], name " was not mounted for the whole trace")
    require(angularError(yaw[name, order - 1], 0) < 0.2 && x[name, order - 1] - x[name, order - 5] > 1,
        name " was not travelling east before the reversal")
    rest = last
    while (rest > order && moving[name, rest] == 0) --rest
    require(rest < last - 5, name " did not arrive before frame " last)
    for (frame = order - 10; frame <= rest; ++frame) {
        if (!hasGoal[name, frame]) continue
        dx = x[name, frame] - x[name, frame - 1]
        dy = y[name, frame] - y[name, frame - 1]
        gx = goalX[name, frame] - x[name, frame - 1]
        gy = goalY[name, frame] - y[name, frame - 1]
        if (dx*dx + dy*dy < 0.01 || gx*gx + gy*gy < 0.01) continue
        if (frame > order && dx < 0) reversed = 1
        err = angularError(atan2(dy, dx), atan2(gy, gx))
        ++checked
        if (err > worst) { worst = err; worstFrame = frame }
    }
    require(reversed, name " never travelled back west")
    require(checked > 20, name " has too few moving frames with a path goal")
    require(worst <= 0.01, sprintf("%s logic step left the goal heading by %.4f rad at frame %d", name, worst, worstFrame))
    printf "%s: %d steps, worst goal heading error %.5f rad at frame %d, arrived at frame %d\n", name, checked, worst, worstFrame, rest
}

BEGIN { pi = atan2(0, -1) }

$1 == "TEST" && $2 == "hc0016-turn" {
    frame = $3
    name = frame < 525 ? "mounted" : frame < 755 ? "foot" : "horde"
    kind[name] = $4
    x[name, frame] = $6
    y[name, frame] = $7
    yaw[name, frame] = $8
    if ($10) ++mountedFrames[name]
    moving[name, frame] = $11
    goalX[name, frame] = $12
    goalY[name, frame] = $13
    hasGoal[name, frame] = $14
    ++samples[name]
}

END {
    scene("mounted", 320, 520, "unit", 1)
    scene("foot", 595, 750, "unit", 0)
    scene("horde", 850, 1050, "anchor", 0)
    exit failed
}
