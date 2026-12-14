#include "GameClient/RetailCommandRingMotion.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>

namespace
{
	constexpr std::string_view ScreenName = "palantir";

	std::string elementKey(std::string_view path)
	{
		return std::string(ScreenName) + ":" + std::string(path);
	}

	std::string glassPath(Int slot)
	{
		return "CommandButtons/glass" + std::to_string(slot);
	}

	std::string autoPath(Int slot)
	{
		return "AutoAbilityOverlays/" + std::to_string(slot);
	}

	std::string flashPath(Int slot)
	{
		return "CommandButtons/FlashEffects/" + std::to_string(slot);
	}

	std::string toggleFlashPath(Int anchor)
	{
		return "CommandButtons/toggleFlash" + std::to_string(anchor);
	}

	std::string subMenuPath(Int anchor)
	{
		return "CommandButtons/subMenu" + std::to_string(anchor);
	}

	std::string traySlotPath(Int anchor, Int choice)
	{
		return subMenuPath(anchor) + "/trays/" + std::to_string(choice);
	}
}

bool RetailCommandRingMotion::validSlot(Int slot)
{
	return slot >= 0 && slot < RingSlots;
}

bool RetailCommandRingMotion::validAnchor(Int anchor)
{
	return anchor >= 0 && anchor < TrayAnchors;
}

bool RetailCommandRingMotion::validTrayChoice(Int choice)
{
	return choice >= 0 && choice < TraySlots;
}

void RetailCommandRingMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([this] {
		UiMotionState state;
		state.count = m_openTrayCount;
		return state;
	}));
}

void RetailCommandRingMotion::reset()
{
	m_open = false;
	m_initialized = false;
	m_openTrayAnchor = -1;
	m_openTrayCount = 0;
	for (ButtonState &btn : m_buttons)
		btn = ButtonState{};
}

void RetailCommandRingMotion::triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event)
{
	const UiMotionTrigger *trigger = UiMotion::find(ScreenName, elementKey(path), event);
	if (!trigger)
		return;
	player.playState(path, trigger->label);
}

void RetailCommandRingMotion::hideIdleChildren(AptPlayer &player)
{
	for (Int anchor = 0; anchor < TrayAnchors; ++anchor)
	{
		if (anchor == m_openTrayAnchor)
			continue;
		const std::string path = subMenuPath(anchor);
		player.gotoAndStop(path, "_hide");
	}
	for (Int slot = 0; slot < RingSlots; ++slot)
	{
		ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
		if (!btn.autoAbility && player.requestedLabel(autoPath(slot)).empty())
			player.gotoAndStop(autoPath(slot), "_hide");
		if (!btn.flash && player.requestedLabel(flashPath(slot)).empty())
			player.gotoAndStop(flashPath(slot), "_hide");
		if (player.requestedLabel(glassPath(slot)).empty())
			player.gotoAndStop(glassPath(slot), btn.passive ? "_passive" : "_active");
	}
}

void RetailCommandRingMotion::setOpen(AptPlayer &player, bool open)
{
	m_open = open;
	const UiMotionEvent event = open ? UiMotionEvent::Show : UiMotionEvent::Hide;
	triggerEvent(player, "CommandBackground", event);
	triggerEvent(player, "CommandButtons", event);
	triggerEvent(player, "CommandUI", event);
	if (open && !m_initialized)
	{
		m_initialized = true;
		hideIdleChildren(player);
	}
	if (!open)
	{
		m_initialized = false;
		closeTray(player, true);
		for (Int i = 0; i < RingSlots; ++i)
		{
			m_buttons[static_cast<size_t>(i)].hovered = false;
			m_buttons[static_cast<size_t>(i)].pressed = false;
			setAutoAbility(player, i, false);
			setFlash(player, i, false);
		}
	}
}

void RetailCommandRingMotion::setButtonVisible(AptPlayer &player, Int slot, bool visible)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.visible = visible;
	if (!visible)
	{
		btn.hovered = false;
		btn.pressed = false;
		setAutoAbility(player, slot, false);
		setFlash(player, slot, false);
	}
}

void RetailCommandRingMotion::setButtonEnabled(AptPlayer &, Int slot, bool enabled)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.enabled = enabled;
	if (!enabled)
		btn.pressed = false;
}

void RetailCommandRingMotion::setButtonHovered(AptPlayer &, Int slot, bool hovered)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.hovered = hovered;
	if (!hovered)
		btn.pressed = false;
}

void RetailCommandRingMotion::setButtonPressed(AptPlayer &, Int slot, bool pressed)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.pressed = btn.enabled && pressed;
}

void RetailCommandRingMotion::setButtonPassive(AptPlayer &player, Int slot, bool passive)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.passive = passive;
	player.playState(glassPath(slot), passive ? "_passive" : "_active");
}

void RetailCommandRingMotion::setAutoAbility(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.autoAbility = active;
	triggerEvent(player, autoPath(slot), active ? UiMotionEvent::Show : UiMotionEvent::Hide);
}

void RetailCommandRingMotion::setFlash(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	ButtonState &btn = m_buttons[static_cast<size_t>(slot)];
	btn.flash = active;
	triggerEvent(player, flashPath(slot), active ? UiMotionEvent::Show : UiMotionEvent::Hide);
}

void RetailCommandRingMotion::triggerToggleFlash(AptPlayer &player, Int anchor)
{
	if (!validAnchor(anchor))
		return;
	const std::string path = toggleFlashPath(anchor);
	const UiMotionTrigger *trigger = UiMotion::find(ScreenName, elementKey(path), UiMotionEvent::Open);
	if (trigger)
		player.play(path, trigger->label);
}

void RetailCommandRingMotion::openTray(AptPlayer &player, Int anchor, Int count)
{
	if (!validAnchor(anchor))
		return;
	const Int clamped = std::clamp(count, 1, TraySlots);
	if (m_openTrayAnchor == anchor && m_openTrayCount == clamped)
		return;
	if (m_openTrayAnchor >= 0 && m_openTrayAnchor != anchor)
		closeTray(player, false);
	m_openTrayAnchor = anchor;
	m_openTrayCount = clamped;
	const std::string menu = subMenuPath(anchor);
	const UiMotionTrigger *showTrigger = UiMotion::find(ScreenName, elementKey(menu), UiMotionEvent::Show);
	if (showTrigger)
		player.play(menu, showTrigger->label);
	player.play(menu + "/trays", "_" + std::to_string(clamped));
	for (Int i = 0; i < clamped; ++i)
	{
		const std::string slot = traySlotPath(anchor, i);
		const UiMotionTrigger *openTrigger = UiMotion::find(ScreenName, elementKey(slot), UiMotionEvent::Open);
		if (openTrigger)
			player.play(slot, openTrigger->label);
		player.gotoAndStop(slot + "/flashEffect", "_hide");
	}
}

void RetailCommandRingMotion::closeTray(AptPlayer &player, bool immediate)
{
	if (!validAnchor(m_openTrayAnchor))
		return;
	const Int anchor = m_openTrayAnchor;
	const Int count = m_openTrayCount;
	m_openTrayAnchor = -1;
	m_openTrayCount = 0;
	for (Int i = 0; i < count; ++i)
	{
		const std::string slot = traySlotPath(anchor, i);
		const UiMotionTrigger *closeTrigger = UiMotion::find(ScreenName, elementKey(slot), UiMotionEvent::Close);
		if (closeTrigger)
			player.play(slot, closeTrigger->label);
	}
	const std::string menu = subMenuPath(anchor);
	if (immediate)
		player.playState(menu, "_hide");
	else
		triggerEvent(player, menu, UiMotionEvent::Hide);
}

void RetailCommandRingMotion::setTrayButtonFlash(AptPlayer &player, Int anchor, Int choice, bool active)
{
	if (!validAnchor(anchor) || !validTrayChoice(choice))
		return;
	const std::string path = traySlotPath(anchor, choice) + "/flashEffect";
	triggerEvent(player, path, active ? UiMotionEvent::Show : UiMotionEvent::Hide);
}

void RetailCommandRingMotion::setRankVisible(AptPlayer &player, bool visible, bool showProgress)
{
	triggerEvent(player, "CommandUI/RankUI", visible ? UiMotionEvent::Show : UiMotionEvent::Hide);
	triggerEvent(player, "CommandUI/RankUI/Progress", (visible && showProgress) ? UiMotionEvent::Show : UiMotionEvent::Hide);
}

void RetailCommandRingMotion::setCostModifierVisible(AptPlayer &player, bool visible)
{
	triggerEvent(player, "CommandUI/CostModifierUpgradeUI", visible ? UiMotionEvent::Show : UiMotionEvent::Hide);
}

bool RetailCommandRingMotion::buttonVisible(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].visible;
}

bool RetailCommandRingMotion::buttonEnabled(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].enabled;
}

bool RetailCommandRingMotion::buttonHovered(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].hovered;
}

bool RetailCommandRingMotion::buttonPressed(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].pressed;
}

bool RetailCommandRingMotion::buttonPassive(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].passive;
}

bool RetailCommandRingMotion::autoAbilityActive(Int slot) const
{
	return validSlot(slot) && m_buttons[static_cast<size_t>(slot)].autoAbility;
}
