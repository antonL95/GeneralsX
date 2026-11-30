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
    "TargetObjectWithSpecialPowerSound": "TargetObject",
    "ScoreScreenMusic": "ScoreScreenMusic",
}
SUB_MENU_MUSIC = "Shell2Music"


def queued(log, event):
    return len(re.findall(r"AUDIO TRACE frame=\d+ kind=sound-queue owner=\d+ handle=\d+ event=" + re.escape(event) + r"\b", log))


def check(log):
    parsed = dict(re.findall(r"AUDIO MISC field=(\S+) event=(\S*)", log))
    if parsed != FIELDS:
        raise RuntimeError(f"MiscAudio fields {parsed} expected {FIELDS}")
    if "target-power sent=1" not in log:
        raise RuntimeError("The object targeted special power was not issued")
    if "broke money=0" not in log:
        raise RuntimeError("The broke build did not empty the treasury")
    fades = re.findall(r"AUDIO TRACE kind=resume-faded affect=\d+ ms=(\d+)", log)
    if fades != ["2000"]:
        raise RuntimeError(f"Unfrozen sounds faded over {fades} ms, expected TimeToFadeAudio 2000")
    if "disabled-click hit-parent=1" not in log:
        raise RuntimeError("The disabled child window did not reject the click")
    counts = {event: queued(log, event) for event in ("PlaceBuilding", "RallyPointSet", "GUIClickDisabled", "UnableToSetRallyPoint", "TargetObject")}
    expected = {"PlaceBuilding": 3, "RallyPointSet": 1, "GUIClickDisabled": 1, "UnableToSetRallyPoint": 0, "TargetObject": 1}
    if counts != expected:
        raise RuntimeError(f"Queued MiscAudio events {counts} expected {expected}")
    if queued(log, "GUIMessageReceived") != 1:
        raise RuntimeError("The incoming chat notification was not queued from MiscAudio")
    if "score-screen shown=1" not in log:
        raise RuntimeError("The results screen was not shown")
    music = re.findall(r"AUDIO TRACE frame=\d+ kind=music-queue owner=\d+ handle=\d+ event=ScoreScreenMusic\b", log)
    if len(music) != 1:
        raise RuntimeError(f"ScoreScreenMusic queued {len(music)} times on the results screen, expected once")
    if "score-screen continue=1" not in log:
        raise RuntimeError("The results screen did not accept the continue key")
    sub_menu = re.findall(r"AUDIO TRACE frame=\d+ kind=music-queue owner=\d+ handle=\d+ event=" + SUB_MENU_MUSIC + r"\b", log)
    if len(sub_menu) != 1:
        raise RuntimeError(f"FullScreenSubMenuMusic queued {len(sub_menu)} times in the skirmish lobby, expected once")
