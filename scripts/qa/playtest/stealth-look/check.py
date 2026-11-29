def rows(log, frame):
    found = []
    for line in log.splitlines():
        parts = line.split()
        if len(parts) < 5 or parts[:2] != ["TEST", "stealth-look-scan"] or parts[2] != str(frame):
            continue
        row = dict(part.split("=", 1) for part in parts[4:] if "=" in part)
        row["template"] = parts[3]
        found.append(row)
    return found


def by_template(found, template):
    return [row for row in found if row["template"] == template]


def check(log):
    crates = by_template(rows(log, 24), "TreasureChestLevelUpMedium")
    if len(crates) < 10:
        raise RuntimeError(f"Expected the map's experience crate grid near the start camera, found {len(crates)}")
    for crate in crates:
        if crate["draw"] != "1" or crate["hidden"] != "0" or crate["look"] != "0":
            raise RuntimeError(f"Experience crate is not drawn as a plain object: {crate}")

    late = rows(log, 99)
    for template in ("ElvenMirkwoodArcherHorde", "LorienStalkerHorde", "GuldurRuinousTower"):
        found = by_template(late, template)
        friendly = [row for row in found if row["look"] == "1"]
        enemy = [row for row in found if row["look"] == "5"]
        if len(friendly) != 1 or len(enemy) != 1:
            raise RuntimeError(f"{template} should be friendly translucent once and enemy invisible once: {found}")
        if friendly[0]["hidden"] != "0" or not 0.0 < float(friendly[0]["opacity"]) <= 1.0:
            raise RuntimeError(f"{template} friendly stealth look is not drawn: {friendly[0]}")
        if enemy[0]["hidden"] != "1":
            raise RuntimeError(f"{template} enemy stealth look is drawn: {enemy[0]}")

    for template in ("GondorPippin", "RohanMerry", "RivendellHobbitFriendsHorde", "RivendellHobbit"):
        opaque = [row for row in by_template(late, template) if row["look"] == "0"]
        if not opaque:
            raise RuntimeError(f"{template} has no friendly unstealthed drawable at frame 99")
        for row in opaque:
            if row["hidden"] != "0" or row["opacity"] != "1.000" or row["second-pass"] != "0.000":
                raise RuntimeError(f"{template} friendly hobbit is not drawn opaque: {row}")
