def rows(log, frame, template):
    found = []
    for line in log.splitlines():
        parts = line.split()
        if len(parts) < 5 or parts[:2] != ["TEST", "stealth-look-scan"] or parts[2] != str(frame) or parts[3] != template:
            continue
        found.append(dict(part.split("=", 1) for part in parts[4:] if "=" in part))
    return sorted(found, key=lambda row: float(row["x"]))


def shown(row):
    count, total = row["unhidden-modules"].split("/")
    return int(count), int(total)


def check(log):
    for frame in (260, 330):
        walls = rows(log, frame, "RohanCastleUpgrade")
        if len(walls) != 2:
            raise RuntimeError(f"Expected two wall upgrades at frame {frame}: {walls}")
    for row in rows(log, 260, "RohanCastleUpgrade"):
        if row["look"] != "0" or row["render-hidden"] != "0" or shown(row)[0] != shown(row)[1]:
            raise RuntimeError(f"Wall upgrade is not fully drawn before concealment: {row}")
    plain, concealed = rows(log, 330, "RohanCastleUpgrade")
    if plain["look"] != "0" or shown(plain)[0] != shown(plain)[1]:
        raise RuntimeError(f"Control wall upgrade changed: {plain}")
    if concealed["look"] != "5" or concealed["hidden"] != "1" or concealed["render-hidden"] != "0":
        raise RuntimeError(f"Concealed wall upgrade does not keep its unaffected pieces: {concealed}")
    count, total = shown(concealed)
    if not 0 < count < total:
        raise RuntimeError(f"Only the pieces affected by stealth should be hidden: {concealed}")
    archers = [row for row in rows(log, 330, "ElvenMirkwoodArcherHorde") if row["look"] == "5"]
    if not archers:
        raise RuntimeError("The enemy archer horde is not under look 5 at frame 330")
    for row in archers:
        if row["hidden"] != "1" or row["render-hidden"] != "1" or shown(row)[0] != 0:
            raise RuntimeError(f"An ordinary stealthed unit is drawn under look 5: {row}")
