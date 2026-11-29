import re

FIELDS = {
    "RallyPointSet": "RallyPointSet",
    "UnableToSetRallyPoint": "UnableToSetRallyPoint",
    "BuildingPlacementSound": "PlaceBuilding",
    "BadBuildingPlacementSound": "NoCanDoSound",
    "WallPlacementSound": "PlaceBuilding",
    "EnabledHotKeyPressed": "Gui_EnabledHotkeyPressed",
    "DisabledHotKeyPressed": "Gui_DisabledHotkeyPressed",
    "DisabledButtonClicked": "GUIClickDisabled",
    "ComboBoxClick": "GUIComboBoxClick",
    "BeaconPlacementFailed": "",
}


def queued(log, event):
    return len(re.findall(r"AUDIO TRACE frame=\d+ kind=sound-queue owner=\d+ handle=\d+ event=" + re.escape(event) + r"\b", log))


def check(log):
    parsed = dict(re.findall(r"AUDIO MISC field=(\S+) event=(\S*)", log))
    if parsed != FIELDS:
        raise RuntimeError(f"MiscAudio fields {parsed} expected {FIELDS}")
    if "disabled-click hit-parent=1" not in log:
        raise RuntimeError("The disabled child window did not reject the click")
    counts = {event: queued(log, event) for event in ("PlaceBuilding", "RallyPointSet", "GUIClickDisabled", "UnableToSetRallyPoint")}
    expected = {"PlaceBuilding": 2, "RallyPointSet": 1, "GUIClickDisabled": 1, "UnableToSetRallyPoint": 0}
    if counts != expected:
        raise RuntimeError(f"Queued MiscAudio events {counts} expected {expected}")
