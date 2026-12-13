#include "GameClient/RetailPalantirMotion.h"

#include "GameClient/UiMotionHandlers.h"

namespace
{
	constexpr std::string_view ScreenName = "palantir";
	constexpr std::string_view PlayerMagicClip = "PalantirButtons/Buttons/PlayerMagic/ButtonClip";
	constexpr std::string_view PlayerMagicHighlight = "PalantirButtons/Buttons/PlayerMagic/ButtonClip/HighlightOverlay";
	constexpr std::string_view ObjectivesClip = "PalantirButtons/Buttons/Objectives/ButtonClip";
	constexpr std::string_view ObjectivesHighlight = "PalantirButtons/Buttons/Objectives/ButtonClip/Highlight";
	constexpr std::string_view MessengerClip = "messengerButton";

	std::string elementKey(std::string_view path)
	{
		return std::string(ScreenName) + ":" + std::string(path);
	}
}

size_t RetailPalantirMotion::rimIndex(RetailPalantirRim rim)
{
	return static_cast<size_t>(rim);
}

std::string_view RetailPalantirMotion::rimPath(RetailPalantirRim rim)
{
	switch (rim)
	{
		case RetailPalantirRim::PlayerMagic:
			return PlayerMagicClip;
		case RetailPalantirRim::Objectives:
			return ObjectivesClip;
		case RetailPalantirRim::Messenger:
			return MessengerClip;
	}
	return {};
}

void RetailPalantirMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([this] {
		UiMotionState state;
		const RimState &magic = m_rims[rimIndex(RetailPalantirRim::PlayerMagic)];
		state.hovered = magic.hovered;
		state.pressed = magic.pressed;
		state.enabled = magic.enabled;
		state.selected = magic.highlighted;
		return state;
	}));
}

void RetailPalantirMotion::reset()
{
	for (RimState &rim : m_rims)
		rim = RimState{};
	m_backLabel.clear();
	m_frameLabel.clear();
	m_glassLabel.clear();
	m_buttonsContainerLabel.clear();
	m_buttonsLayoutLabel.clear();
	m_magicThemeLabel.clear();
	m_objectivesThemeLabel.clear();
	m_powerCapThemeLabel.clear();
	m_objectivesHighlightLabel.clear();
	m_magicHighlightLabel.clear();
	m_resourceIconLabel.clear();
	m_factionIconLabel.clear();
	m_magicLevelBgLabel.clear();
	m_magicLevelFgLabel.clear();
	m_magicFlashLabel.clear();
}

void RetailPalantirMotion::playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache)
{
	if (label.empty() || cache == label)
		return;
	cache = std::string(label);
	player.play(path, label);
}

void RetailPalantirMotion::triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event, std::string &cache)
{
	const UiMotionTrigger *trigger = UiMotion::find(ScreenName, elementKey(path), event);
	if (!trigger)
		return;
	playIfChanged(player, path, trigger->label, cache);
}

void RetailPalantirMotion::setTheme(AptPlayer &player, bool evil, bool doubleGlobe, bool hasSpellStore)
{
	const std::string_view frameLabel = evil ? (doubleGlobe ? "_evil" : "_evilSingle") : (doubleGlobe ? "_good" : "_goodSingle");
	const std::string_view glassLabel = doubleGlobe ? "_double" : "_single";
	const std::string_view factionLabel = evil ? "_ring" : "_evenstar";
	const std::string_view magicLabel = hasSpellStore ? factionLabel : "_blank";

	playIfChanged(player, "PalantirBack", frameLabel, m_backLabel);
	playIfChanged(player, "PalantirFrame", frameLabel, m_frameLabel);
	playIfChanged(player, "PalantirSpectralHighlight", glassLabel, m_glassLabel);
	playIfChanged(player, "PalantirButtons", "_show", m_buttonsContainerLabel);
	const bool layoutChanged = m_buttonsLayoutLabel != glassLabel;
	if (player.frameOf("PalantirButtons/Buttons/PlayerMagic") < 0)
		player.placeAtRest("PalantirButtons/Buttons/PlayerMagic");
	playIfChanged(player, "PalantirButtons/Buttons", glassLabel, m_buttonsLayoutLabel);
	playIfChanged(player, "PalantirButtons/Buttons/PlayerMagic", magicLabel, m_magicThemeLabel);
	playIfChanged(player, "PalantirButtons/Buttons/Objectives", factionLabel, m_objectivesThemeLabel);
	playIfChanged(player, "PalantirButtons/Buttons/PlayerPowerCap", factionLabel, m_powerCapThemeLabel);

	if (layoutChanged)
	{
		m_rims[rimIndex(RetailPalantirRim::PlayerMagic)].activeLabel.clear();
		m_rims[rimIndex(RetailPalantirRim::Objectives)].activeLabel.clear();
		syncRim(player, RetailPalantirRim::PlayerMagic);
		syncRim(player, RetailPalantirRim::Objectives);
		m_magicLevelBgLabel = "_stop";
		m_magicLevelFgLabel = "_stop";
		m_magicFlashLabel = "_hide";
		player.gotoAndStop("PalantirButtons/Buttons/PlayerMagic/LevelUpBackground", "_stop");
		player.gotoAndStop("PalantirButtons/Buttons/PlayerMagic/LevelUpForeground", "_stop");
		player.gotoAndStop("PalantirButtons/Buttons/playerMagicFlashEffect", "_hide");
		player.gotoAndStop("PalantirButtons/Buttons/objectivesFlashEffect", "_hide");
	}
}

void RetailPalantirMotion::syncRim(AptPlayer &player, RetailPalantirRim rim)
{
	RimState &state = m_rims[rimIndex(rim)];
	const std::string_view path = rimPath(rim);
	const std::string key = elementKey(path);
	UiMotionEvent event = UiMotionEvent::Enable;
	if (!state.enabled)
	{
		if (UiMotion::find(ScreenName, key, UiMotionEvent::Disable))
			event = UiMotionEvent::Disable;
		else
			event = UiMotionEvent::Enable;
	}
	else if (state.pressed)
	{
		event = UiMotionEvent::Press;
	}
	else if (state.hovered)
	{
		event = UiMotionEvent::Enter;
	}
	else if (state.wasHovered && UiMotion::find(ScreenName, key, UiMotionEvent::Leave))
	{
		event = UiMotionEvent::Leave;
	}
	state.wasHovered = state.hovered;
	triggerEvent(player, path, event, state.activeLabel);

	if (rim == RetailPalantirRim::Objectives)
		triggerEvent(player, ObjectivesHighlight, state.highlighted ? UiMotionEvent::Show : UiMotionEvent::Hide, m_objectivesHighlightLabel);
	else if (rim == RetailPalantirRim::PlayerMagic)
		triggerEvent(player, PlayerMagicHighlight, state.highlighted ? UiMotionEvent::Show : UiMotionEvent::Hide, m_magicHighlightLabel);
}

void RetailPalantirMotion::setRimEnabled(AptPlayer &player, RetailPalantirRim rim, bool enabled)
{
	RimState &state = m_rims[rimIndex(rim)];
	if (state.enabled == enabled)
		return;
	state.enabled = enabled;
	if (!enabled)
		state.pressed = false;
	syncRim(player, rim);
}

void RetailPalantirMotion::setRimHovered(AptPlayer &player, RetailPalantirRim rim, bool hovered)
{
	RimState &state = m_rims[rimIndex(rim)];
	if (state.hovered == hovered)
		return;
	state.hovered = hovered;
	if (!hovered)
		state.pressed = false;
	syncRim(player, rim);
}

void RetailPalantirMotion::setRimPressed(AptPlayer &player, RetailPalantirRim rim, bool pressed)
{
	RimState &state = m_rims[rimIndex(rim)];
	if (state.pressed == pressed)
		return;
	state.pressed = pressed;
	syncRim(player, rim);
}

void RetailPalantirMotion::setRimHighlighted(AptPlayer &player, RetailPalantirRim rim, bool highlighted)
{
	RimState &state = m_rims[rimIndex(rim)];
	if (state.highlighted == highlighted)
		return;
	state.highlighted = highlighted;
	syncRim(player, rim);
}

void RetailPalantirMotion::setCountersVisible(AptPlayer &player, bool showResources, bool showFactionIcon)
{
	triggerEvent(player, "ResourceBar/ResourceIcon", showResources ? UiMotionEvent::Show : UiMotionEvent::Hide, m_resourceIconLabel);
	triggerEvent(player, "ResourceBar/PlayerFactionIcon", showFactionIcon ? UiMotionEvent::Show : UiMotionEvent::Hide, m_factionIconLabel);
}

void RetailPalantirMotion::setPowerPointsFlash(AptPlayer &player, bool active)
{
	triggerEvent(player, "PalantirButtons/Buttons/playerMagicFlashEffect", active ? UiMotionEvent::Show : UiMotionEvent::Hide, m_magicFlashLabel);
}

void RetailPalantirMotion::triggerPowerLevelUp(AptPlayer &player)
{
	m_magicLevelBgLabel = "_go";
	m_magicLevelFgLabel = "_go";
	player.play("PalantirButtons/Buttons/PlayerMagic/LevelUpBackground", "_go");
	player.play("PalantirButtons/Buttons/PlayerMagic/LevelUpForeground", "_go");
}

void RetailPalantirMotion::setPowerProgress(AptPlayer &player, Real fraction)
{
	player.setProgress("PalantirButtons/Buttons/PlayerMagic/ProgressBar", fraction);
}

void RetailPalantirMotion::triggerCommandPointsFlash(AptPlayer &player)
{
	player.play("CommandPointsFlash", "_go");
}

std::vector<AptAction> RetailPalantirMotion::advance(AptPlayer &player, UnsignedInt elapsedMs)
{
	player.advance(elapsedMs);
	return player.takeEvents();
}

bool RetailPalantirMotion::rimHovered(RetailPalantirRim rim) const
{
	return m_rims[rimIndex(rim)].hovered;
}

bool RetailPalantirMotion::rimPressed(RetailPalantirRim rim) const
{
	return m_rims[rimIndex(rim)].pressed;
}

bool RetailPalantirMotion::rimEnabled(RetailPalantirRim rim) const
{
	return m_rims[rimIndex(rim)].enabled;
}
