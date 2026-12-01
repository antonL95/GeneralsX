import re


def systems(log, frame, name):
    found = re.findall(rf"^TEST particle-systems frame={frame} name={name} systems=(\d+) ", log, re.MULTILINE)
    if len(found) != 1:
        raise RuntimeError(f"Missing particle-systems line for {name} at frame {frame}")
    return int(found[0])


def stealth_model(log, frame):
    found = re.findall(rf"^TEST stealth-look {frame} IsengardWormTongue .*\bstealth-model=(\d)", log, re.MULTILINE)
    if len(found) != 1:
        raise RuntimeError(f"Missing stealth-look line for IsengardWormTongue at frame {frame}")
    return found[0] == "1"


def expect(name, actual, wanted):
    if actual != wanted:
        raise RuntimeError(f"{name}: expected {wanted}, found {actual}")


def check(log):
    if systems(log, 42, "GandalfBlastRipple") < 1:
        raise RuntimeError("The authored spell smudge GandalfBlastRipple was not created")
    expect("Predator on unstealthed GondorPippin and IsengardWormTongue (Persist:HOLD)", systems(log, 60, "Predator"), 0)
    expect("Predator02 on unstealthed IsengardWormTongue (Persist:HOLD)", systems(log, 60, "Predator02"), 0)
    expect("Forge level 2 fire, PersistID 103 is KILL and 108 starts", systems(log, 60, "AngForgeWorksFireV2"), 1)
    expect("Forge level 2 has no level 3 fire", systems(log, 60, "AngForgeWorksFireV3"), 0)
    expect("A forge that passes level 2 first kills every level 2 fire, so only the level 2 forge and the forge that skipped level 2 (unmatched KILL 108 starts) keep one", systems(log, 100, "AngForgeWorksFireV2"), 2)
    expect("Both level 3 forges start their level 3 fire", systems(log, 100, "AngForgeWorksFireV3"), 2)
    if not stealth_model(log, 170):
        raise RuntimeError("IsengardWormTongue is not in INVISIBLE_STEALTH at frame 170")
    expect("Predator on stealthed IsengardWormTongue (Persist:SPAWN)", systems(log, 170, "Predator"), 1)
    expect("Predator02 on stealthed IsengardWormTongue (Persist:SPAWN)", systems(log, 170, "Predator02"), 1)
    if stealth_model(log, 260):
        raise RuntimeError("IsengardWormTongue is still in INVISIBLE_STEALTH at frame 260")
    expect("Predator after IsengardWormTongue leaves stealth (Persist:HOLD)", systems(log, 260, "Predator"), 0)
    expect("Predator02 after IsengardWormTongue leaves stealth (Persist:HOLD)", systems(log, 260, "Predator02"), 0)
