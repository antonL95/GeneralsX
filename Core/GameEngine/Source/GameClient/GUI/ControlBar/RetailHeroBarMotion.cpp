#include "GameClient/RetailHeroBarMotion.h"

#include "GameClient/UiMotionHandlers.h"

namespace
{
	constexpr std::string_view HeroBarScreen = "ingameheroselect";
	constexpr std::string_view SelectAllPath = "SelectAllHeroesBttn";
	constexpr std::string_view SelectAllImagesPath = "SelectAllHeroesBttn/Images";
	constexpr std::string_view SelectAllInnerPath = "SelectAllHeroesBttn/Images/Images";

	std::string elementKey(std::string_view path)
	{
		return std::string(HeroBarScreen) + ":" + std::string(path);
	}

	std::string heroPath(Int slot)
	{
		return "Hero" + std::to_string(slot + 1);
	}

	std::string flashEffectPath(Int slot)
	{
		return "FlashEffect" + std::to_string(slot + 1);
	}
}

bool RetailHeroBarMotion::validSlot(Int slot)
{
	return slot >= 0 && slot < Slots;
}

std::string RetailHeroBarMotion::factionLabelFor(std::string_view side)
{
	if (side.empty() || side == "Gondor")
		return "_Men";
	if (side == "Lothlorien")
		return "_Elves";
	if (side.front() == '_')
		return std::string(side);
	return "_" + std::string(side);
}

std::string_view RetailHeroBarMotion::slotStateLabel(RetailHeroSlotState state)
{
	switch (state)
	{
		case RetailHeroSlotState::Unused: return "_unused";
		case RetailHeroSlotState::Disabled: return "_disabled";
		case RetailHeroSlotState::Up: return "_up";
		case RetailHeroSlotState::Over: return "_over";
		case RetailHeroSlotState::Down: return "_down";
	}
	return "_unused";
}

std::string_view RetailHeroBarMotion::resolveSlotLabel(std::string_view path, RetailHeroSlotState state)
{
	const UiMotionTrigger *trigger = nullptr;
	switch (state)
	{
		case RetailHeroSlotState::Disabled:
			trigger = UiMotion::find(HeroBarScreen, elementKey(path), UiMotionEvent::Disable);
			break;
		case RetailHeroSlotState::Up:
			trigger = UiMotion::find(HeroBarScreen, elementKey(path), UiMotionEvent::Enable);
			break;
		case RetailHeroSlotState::Over:
			trigger = UiMotion::find(HeroBarScreen, elementKey(path), UiMotionEvent::Enter);
			break;
		case RetailHeroSlotState::Down:
			trigger = UiMotion::find(HeroBarScreen, elementKey(path), UiMotionEvent::Press);
			break;
		case RetailHeroSlotState::Unused:
			trigger = UiMotion::find(HeroBarScreen, elementKey(path), UiMotionEvent::State);
			break;
	}
	return trigger ? std::string_view(trigger->label) : slotStateLabel(state);
}

void RetailHeroBarMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([this](std::string_view path) {
		UiMotionState state;
		if (path == SelectAllPath)
			state.label = std::string(slotStateLabel(m_selectAllState));
		return state;
	}));
}

void RetailHeroBarMotion::reset()
{
	m_visible = false;
	m_rootLabel.clear();
	m_factionLabel = "_Men";
	m_appliedFactionLabel.clear();
	m_selectAllState = RetailHeroSlotState::Unused;
	m_selectAllLabel.clear();
	m_selectAllImageLabel.clear();
	for (SlotState &slot : m_slots)
		slot = SlotState{};
}

void RetailHeroBarMotion::playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache)
{
	if (label.empty() || cache == label)
		return;
	cache = std::string(label);
	player.play(path, label);
}

void RetailHeroBarMotion::setVisible(AptPlayer &player, bool visible)
{
	if (m_visible == visible && !m_rootLabel.empty())
		return;
	m_visible = visible;
	if (visible)
	{
		const UiMotionTrigger *trigger = UiMotion::find(HeroBarScreen, elementKey("."), UiMotionEvent::Show);
		playIfChanged(player, "", trigger ? std::string_view(trigger->label) : std::string_view("_fadein"), m_rootLabel);
	}
}

void RetailHeroBarMotion::setFaction(AptPlayer &player, std::string_view side)
{
	const std::string label = factionLabelFor(side);
	if (m_factionLabel == label && m_appliedFactionLabel == label)
		return;
	m_factionLabel = label;
	syncSelectAll(player);
}

void RetailHeroBarMotion::setSelectAllState(AptPlayer &player, bool visible, bool hovered, bool pressed)
{
	RetailHeroSlotState target = RetailHeroSlotState::Unused;
	if (visible)
	{
		if (pressed)
			target = RetailHeroSlotState::Down;
		else if (hovered)
			target = RetailHeroSlotState::Over;
		else
			target = RetailHeroSlotState::Up;
	}
	m_selectAllState = target;
	playIfChanged(player, SelectAllPath, resolveSlotLabel(SelectAllPath, target), m_selectAllLabel);
	syncSelectAll(player);
}

void RetailHeroBarMotion::syncSelectAll(AptPlayer &player)
{
	if (player.frameOf(SelectAllImagesPath) >= 0 && m_appliedFactionLabel != m_factionLabel)
	{
		m_appliedFactionLabel = m_factionLabel;
		m_selectAllImageLabel.clear();
		player.play(SelectAllImagesPath, m_factionLabel);
	}
	if (player.frameOf(SelectAllInnerPath) >= 0)
		playIfChanged(player, SelectAllInnerPath, resolveSlotLabel(SelectAllInnerPath, m_selectAllState), m_selectAllImageLabel);
}

void RetailHeroBarMotion::setHeroSlot(AptPlayer &player, Int slot, const RetailHeroSlotInput &input)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	RetailHeroSlotState target = RetailHeroSlotState::Unused;
	if (input.present)
	{
		if (!input.alive)
			target = RetailHeroSlotState::Disabled;
		else if (input.pressed)
			target = RetailHeroSlotState::Down;
		else if (input.hovered)
			target = RetailHeroSlotState::Over;
		else
			target = RetailHeroSlotState::Up;
	}
	const std::string path = heroPath(slot);
	entry.state = target;
	entry.alive = input.present && input.alive;
	entry.selected = input.present && input.alive && input.selected;
	entry.attacked = input.present && input.alive && input.attacked;
	playIfChanged(player, path, resolveSlotLabel(path, target), entry.heroLabel);
	if (!input.present)
	{
		entry.selectedLabel.clear();
		entry.attackedActive = false;
		entry.levelUpPending = false;
		return;
	}
	syncSlotChildren(player, slot);
}

void RetailHeroBarMotion::syncSlotChildren(AptPlayer &player, Int slot)
{
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	if (entry.state == RetailHeroSlotState::Unused)
		return;
	const std::string base = heroPath(slot);
	const std::string selectedPath = base + "/SelectedHighlight";
	if (player.frameOf(selectedPath) >= 0)
	{
		const UiMotionTrigger *trigger = UiMotion::find(HeroBarScreen, elementKey(selectedPath),
			entry.selected ? UiMotionEvent::Show : UiMotionEvent::Hide);
		playIfChanged(player, selectedPath,
			trigger ? std::string_view(trigger->label) : (entry.selected ? "_show" : "_hide"), entry.selectedLabel);
	}
	const std::string attackedPath = base + "/AttackedFlash";
	if (player.frameOf(attackedPath) >= 0)
	{
		if (entry.attacked)
		{
			player.setVariable(attackedPath, "count", 1.0f);
			if (!entry.attackedActive || !player.isPlaying(attackedPath))
			{
				entry.attackedActive = true;
				player.play(attackedPath, "_go");
			}
		}
		else if (entry.attackedActive)
		{
			entry.attackedActive = false;
			if (!entry.alive)
			{
				player.setVariable(attackedPath, "count", 0.0f);
				player.play(attackedPath, "_stop");
			}
		}
	}
	const std::string levelUpPath = base + "/LevelUpFlash";
	if (entry.levelUpPending && player.frameOf(levelUpPath) >= 0)
	{
		entry.levelUpPending = false;
		player.play(levelUpPath, "_go");
	}
}

void RetailHeroBarMotion::triggerLevelUp(AptPlayer &player, Int slot)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	entry.levelUpPending = true;
	const std::string levelUpPath = heroPath(slot) + "/LevelUpFlash";
	if (player.frameOf(levelUpPath) >= 0)
	{
		entry.levelUpPending = false;
		player.play(levelUpPath, "_go");
	}
}

void RetailHeroBarMotion::setFlashEffect(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	const std::string path = flashEffectPath(slot);
	const UiMotionTrigger *trigger = UiMotion::find(HeroBarScreen, elementKey(path),
		active ? UiMotionEvent::Show : UiMotionEvent::Hide);
	playIfChanged(player, path,
		trigger ? std::string_view(trigger->label) : (active ? "_show" : "_hide"), entry.flashLabel);
}

void RetailHeroBarMotion::syncChildren(AptPlayer &player)
{
	syncSelectAll(player);
	for (Int i = 0; i < Slots; ++i)
		syncSlotChildren(player, i);
}

RetailHeroSlotState RetailHeroBarMotion::slotState(Int slot) const
{
	return validSlot(slot) ? m_slots[static_cast<size_t>(slot)].state : RetailHeroSlotState::Unused;
}
