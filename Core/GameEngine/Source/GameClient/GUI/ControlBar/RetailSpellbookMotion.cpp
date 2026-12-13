#include "GameClient/RetailSpellbookMotion.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>
#include <charconv>

namespace
{
	constexpr std::string_view SideScreen = "ingamesidecommandbar";
	constexpr std::string_view SpellbookScreen = "ingamespellbook";
	constexpr std::string_view StoreScreen = "spellstore";

	std::string elementKey(std::string_view screen, std::string_view path)
	{
		return std::string(screen) + ":" + std::string(path);
	}

	std::string sideButtonPath(Int slot)
	{
		return "ButtonSet/Button" + std::to_string(slot);
	}

	std::string sideFlashPath(Int slot)
	{
		return "ButtonSet/flashEffects/Button" + std::to_string(slot);
	}

	std::string spellPath(Int slot)
	{
		return "Spell" + std::to_string(slot + 1);
	}

	std::string spellFramePath(Int slot)
	{
		return "Spell" + std::to_string(slot + 1) + "Frame";
	}

	std::string spellHighlightPath(Int slot)
	{
		return "Spell" + std::to_string(slot + 1) + "Highlight";
	}

	std::string storeSpellPath(Int slot)
	{
		return "SpellStore/Buttons/Spell" + std::to_string(slot + 1);
	}

	std::string_view storeActionPath(RetailSpellStoreAction action)
	{
		return action == RetailSpellStoreAction::Accept
			? "SpellStore/Buttons/ButtonsMain/Accept"
			: "SpellStore/Buttons/ButtonsMain/Reset";
	}
}

bool RetailSideColumnMotion::validSlot(Int slot)
{
	return slot >= 0 && slot < Slots;
}

void RetailSideColumnMotion::reset()
{
	m_open = false;
	m_rootLabel.clear();
	for (SlotState &slot : m_slots)
		slot = SlotState{};
}

void RetailSideColumnMotion::playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache)
{
	if (label.empty() || cache == label)
		return;
	cache = std::string(label);
	player.play(path, label);
}

void RetailSideColumnMotion::triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event, std::string &cache)
{
	const UiMotionTrigger *trigger = UiMotion::find(SideScreen, elementKey(SideScreen, path), event);
	if (!trigger)
		return;
	playIfChanged(player, path, trigger->label, cache);
}

void RetailSideColumnMotion::setOpen(AptPlayer &player, bool open)
{
	if (m_open == open && !m_rootLabel.empty())
		return;
	m_open = open;
	if (open)
	{
		const UiMotionTrigger *trigger = UiMotion::find(SideScreen, elementKey(SideScreen, "."), UiMotionEvent::Show);
		playIfChanged(player, "", trigger ? std::string_view(trigger->label) : std::string_view("_fadeIn"), m_rootLabel);
	}
	else
	{
		playIfChanged(player, "", "_fadeOut", m_rootLabel);
	}
}

void RetailSideColumnMotion::setButtonState(AptPlayer &player, Int slot, bool visible, bool passive)
{
	if (!validSlot(slot))
		return;
	SlotState &state = m_slots[static_cast<size_t>(slot)];
	state.visible = visible;
	state.passive = passive;
	const std::string path = sideButtonPath(slot);
	triggerEvent(player, path, visible ? UiMotionEvent::Show : UiMotionEvent::Hide, state.visLabel);
	if (visible)
	{
		const std::string glass = path + "/ButtonGlass";
		if (player.frameOf(glass) >= 0)
			playIfChanged(player, glass, passive ? "_passive" : "_active", state.glassLabel);
	}
	else
	{
		state.frameLabel.clear();
		state.glassLabel.clear();
	}
}

void RetailSideColumnMotion::setButtonFlash(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	SlotState &state = m_slots[static_cast<size_t>(slot)];
	triggerEvent(player, sideFlashPath(slot), active ? UiMotionEvent::Show : UiMotionEvent::Hide, state.flashLabel);
}

void RetailSideColumnMotion::syncFrames(AptPlayer &player)
{
	for (Int i = 0; i < Slots; ++i)
	{
		SlotState &state = m_slots[static_cast<size_t>(i)];
		if (!state.visible)
			continue;
		const std::string glass = sideButtonPath(i) + "/ButtonGlass";
		if (player.frameOf(glass) >= 0)
			playIfChanged(player, glass, state.passive ? "_passive" : "_active", state.glassLabel);
		const std::string frame = sideButtonPath(i) + "/Frame";
		if (player.frameOf(frame) < 0)
			continue;
		const bool hasAbove = i > 0 && m_slots[static_cast<size_t>(i - 1)].visible;
		const bool hasBelow = i + 1 < Slots && m_slots[static_cast<size_t>(i + 1)].visible;
		std::string_view frameLabel = "_middle";
		if (!hasAbove && !hasBelow)
			frameLabel = "_topbottom";
		else if (!hasAbove)
			frameLabel = "_top";
		else if (!hasBelow)
			frameLabel = "_bottom";
		playIfChanged(player, frame, frameLabel, state.frameLabel);
	}
}

bool RetailSideColumnMotion::buttonVisible(Int slot) const
{
	return validSlot(slot) && m_slots[static_cast<size_t>(slot)].visible;
}

bool RetailSpellbookColumnMotion::validSlot(Int slot)
{
	return slot >= 0 && slot < Slots;
}

std::string_view RetailSpellbookColumnMotion::stateLabel(RetailSpellColumnSlotState state)
{
	switch (state)
	{
		case RetailSpellColumnSlotState::Unused: return "_unused";
		case RetailSpellColumnSlotState::Disabled: return "_disabled";
		case RetailSpellColumnSlotState::ExtraDisabled: return "_extraDisabled";
		case RetailSpellColumnSlotState::Static: return "_static";
		case RetailSpellColumnSlotState::NotReady: return "_notReady";
		case RetailSpellColumnSlotState::VisuallyEnabled: return "_visuallyEnabled";
		case RetailSpellColumnSlotState::Up: return "_up";
		case RetailSpellColumnSlotState::Over: return "_over";
		case RetailSpellColumnSlotState::Down: return "_down";
	}
	return "_unused";
}

void RetailSpellbookColumnMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([] {
		return UiMotionState{};
	}));
}

void RetailSpellbookColumnMotion::reset()
{
	m_visibleCount = 0;
	m_rootLabel.clear();
	for (SlotState &slot : m_slots)
		slot = SlotState{};
}

void RetailSpellbookColumnMotion::playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache)
{
	if (label.empty() || cache == label)
		return;
	cache = std::string(label);
	player.play(path, label);
}

void RetailSpellbookColumnMotion::setVisibleCount(AptPlayer &player, Int count)
{
	const Int clamped = std::clamp(count, 0, Slots);
	m_visibleCount = clamped;
	const UiMotionEvent rootEvent = clamped > 0 ? UiMotionEvent::Show : UiMotionEvent::Hide;
	const UiMotionTrigger *rootTrigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, "."), rootEvent);
	playIfChanged(player, "", rootTrigger ? std::string_view(rootTrigger->label) : (clamped > 0 ? "_show" : "_hide"), m_rootLabel);
	for (Int i = 0; i < Slots; ++i)
	{
		SlotState &slot = m_slots[static_cast<size_t>(i)];
		const bool visible = i < clamped;
		const std::string frame = spellFramePath(i);
		const UiMotionTrigger *frameTrigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, frame),
			visible ? UiMotionEvent::Show : UiMotionEvent::Hide);
		playIfChanged(player, frame, frameTrigger ? std::string_view(frameTrigger->label) : (visible ? "_show" : "_hide"), slot.frameLabel);
		if (!visible)
			setSpellState(player, i, RetailSpellColumnSlotState::Unused);
	}
}

void RetailSpellbookColumnMotion::setSpellState(AptPlayer &player, Int slot, RetailSpellColumnSlotState state)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	entry.state = state;
	playIfChanged(player, spellPath(slot), stateLabel(state), entry.spellLabel);
}

void RetailSpellbookColumnMotion::setSpellFlash(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	const std::string path = spellPath(slot) + "/FlashEffect";
	const UiMotionTrigger *trigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, path),
		active ? UiMotionEvent::Show : UiMotionEvent::Hide);
	playIfChanged(player, path, trigger ? std::string_view(trigger->label) : (active ? "_show" : "_hide"), entry.flashLabel);
}

void RetailSpellbookColumnMotion::triggerHighlight(AptPlayer &player, Int slot)
{
	if (!validSlot(slot))
		return;
	player.play(spellPath(slot) + "/HighlightOverlay", "_go");
	player.play(spellHighlightPath(slot), "_go");
}

bool RetailSpellStoreMotion::validSlot(Int slot)
{
	return slot >= 0 && slot < Slots;
}

std::string_view RetailSpellStoreMotion::slotTargetLabel(RetailSpellStoreSlotState state, bool hovered)
{
	switch (state)
	{
		case RetailSpellStoreSlotState::Unused: return "_unused";
		case RetailSpellStoreSlotState::Unaffordable: return "_disabled";
		case RetailSpellStoreSlotState::DisabledLevel: return "_disabled_level";
		case RetailSpellStoreSlotState::AlreadyPurchased: return "_already_purchased";
		case RetailSpellStoreSlotState::Purchased: return "_purchased";
		case RetailSpellStoreSlotState::Available: return hovered ? "_active_over" : "_active";
	}
	return "_unused";
}

Int RetailSpellStoreMotion::parseSpellIndex(std::string_view path)
{
	constexpr std::string_view prefix = "SpellStore/Buttons/Spell";
	if (!path.starts_with(prefix))
		return -1;
	std::string_view suffix = path.substr(prefix.size());
	Int value = 0;
	const auto [ptr, ec] = std::from_chars(suffix.data(), suffix.data() + suffix.size(), value);
	if (ec != std::errc{} || ptr != suffix.data() + suffix.size())
		return -1;
	return value - 1;
}

void RetailSpellStoreMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([this](std::string_view path) {
		UiMotionState state;
		const Int slot = parseSpellIndex(path);
		if (validSlot(slot))
		{
			SlotState &entry = m_slots[static_cast<size_t>(slot)];
			entry.revealed = true;
			const std::string_view target = slotTargetLabel(entry.state, entry.hovered);
			entry.label = std::string(target);
			state.label = target;
		}
		return state;
	}));
}

void RetailSpellStoreMotion::reset()
{
	m_open = false;
	m_closing = false;
	m_rootLabel.clear();
	m_titleLabel.clear();
	m_storeLabel.clear();
	m_helpLabel.clear();
	for (SlotState &slot : m_slots)
		slot = SlotState{};
	for (ActionState &action : m_actions)
		action = ActionState{};
}

void RetailSpellStoreMotion::playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache)
{
	if (label.empty() || cache == label)
		return;
	cache = std::string(label);
	player.play(path, label);
}

void RetailSpellStoreMotion::open(AptPlayer &player, RetailSpellStoreMode mode)
{
	m_open = true;
	m_closing = false;
	m_rootLabel.clear();
	m_titleLabel.clear();
	m_storeLabel.clear();
	m_helpLabel.clear();
	for (SlotState &slot : m_slots)
	{
		slot.hovered = false;
		slot.revealed = false;
		slot.label.clear();
	}
	for (ActionState &action : m_actions)
	{
		action.hovered = false;
		action.pressed = false;
		action.label.clear();
	}

	const UiMotionTrigger *openTrigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, "."), UiMotionEvent::Open);
	playIfChanged(player, "", openTrigger ? std::string_view(openTrigger->label) : std::string_view("_open"), m_rootLabel);

	const UiMotionTrigger *titleTrigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, "Title"), UiMotionEvent::Open);
	playIfChanged(player, "Title", titleTrigger ? std::string_view(titleTrigger->label) : std::string_view("_open"), m_titleLabel);

	std::string_view modeLabel = "_multiplayer";
	if (mode == RetailSpellStoreMode::CampaignGood)
		modeLabel = "_campaignGood";
	else if (mode == RetailSpellStoreMode::CampaignEvil)
		modeLabel = "_campaignEvil";
	playIfChanged(player, "SpellStore", modeLabel, m_storeLabel);

	player.play("SpellStore/Buttons", "_hide");
	player.play("SpellStore/Buttons/ButtonsMain", "_open");
	playIfChanged(player, "SpellStore/SpellHelpText", "_off", m_helpLabel);
	for (Int i = 0; i < Slots; ++i)
		player.gotoAndStop(storeSpellPath(i), "_unused");
	applyActionState(player, RetailSpellStoreAction::Accept);
	applyActionState(player, RetailSpellStoreAction::Reset);
}

void RetailSpellStoreMotion::close(AptPlayer &player)
{
	if (!m_open || m_closing)
		return;
	m_closing = true;
	const UiMotionTrigger *closeTrigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, "."), UiMotionEvent::Close);
	playIfChanged(player, "", closeTrigger ? std::string_view(closeTrigger->label) : std::string_view("_close"), m_rootLabel);
	const UiMotionTrigger *titleClose = UiMotion::find(StoreScreen, elementKey(StoreScreen, "Title"), UiMotionEvent::Close);
	playIfChanged(player, "Title", titleClose ? std::string_view(titleClose->label) : std::string_view("_close"), m_titleLabel);
}

void RetailSpellStoreMotion::update(AptPlayer &player)
{
	if (m_closing && !player.isPlaying(""))
	{
		m_closing = false;
		m_open = false;
	}
}

void RetailSpellStoreMotion::applySlotState(AptPlayer &player, Int slot)
{
	if (!validSlot(slot) || !m_open)
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	if (!entry.revealed)
		return;
	const std::string path = storeSpellPath(slot);
	if (entry.state == RetailSpellStoreSlotState::Available)
	{
		if (entry.hovered)
			playIfChanged(player, path, "_active_over", entry.label);
		else if (entry.label == "_active_over")
			playIfChanged(player, path, "_active_out", entry.label);
		else if (entry.label != "_active_out")
			playIfChanged(player, path, "_active", entry.label);
		return;
	}
	playIfChanged(player, path, slotTargetLabel(entry.state, false), entry.label);
}

void RetailSpellStoreMotion::setSlotState(AptPlayer &player, Int slot, RetailSpellStoreSlotState state)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	if (entry.state == state && entry.revealed)
		return;
	entry.state = state;
	if (state != RetailSpellStoreSlotState::Available)
		entry.hovered = false;
	applySlotState(player, slot);
}

void RetailSpellStoreMotion::setSlotHovered(AptPlayer &player, Int slot, bool hovered)
{
	if (!validSlot(slot))
		return;
	SlotState &entry = m_slots[static_cast<size_t>(slot)];
	const bool effective = hovered && entry.state == RetailSpellStoreSlotState::Available;
	if (entry.hovered == effective)
		return;
	entry.hovered = effective;
	applySlotState(player, slot);
}

void RetailSpellStoreMotion::setHelpVisible(AptPlayer &player, bool visible)
{
	if (!m_open)
		return;
	playIfChanged(player, "SpellStore/SpellHelpText", visible ? "_on" : "_off", m_helpLabel);
}

void RetailSpellStoreMotion::applyActionState(AptPlayer &player, RetailSpellStoreAction action)
{
	if (!m_open)
		return;
	ActionState &state = m_actions[action == RetailSpellStoreAction::Accept ? 0 : 1];
	const std::string_view path = storeActionPath(action);
	if (!state.enabled)
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Disable);
		playIfChanged(player, path, trigger ? std::string_view(trigger->label) : std::string_view("_disabled"), state.label);
		return;
	}
	if (state.pressed)
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Press);
		playIfChanged(player, path, trigger ? std::string_view(trigger->label) : std::string_view("_down"), state.label);
		return;
	}
	if (state.hovered)
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Enter);
		playIfChanged(player, path, trigger ? std::string_view(trigger->label) : std::string_view("_over"), state.label);
		return;
	}
	if (state.label == "_over" || state.label == "_down")
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Leave);
		playIfChanged(player, path, trigger ? std::string_view(trigger->label) : std::string_view("_rollout"), state.label);
		return;
	}
	playIfChanged(player, path, "_up", state.label);
}

void RetailSpellStoreMotion::setActionsEnabled(AptPlayer &player, bool enabled)
{
	for (Int i = 0; i < 2; ++i)
	{
		m_actions[static_cast<size_t>(i)].enabled = enabled;
		if (!enabled)
			m_actions[static_cast<size_t>(i)].pressed = false;
	}
	applyActionState(player, RetailSpellStoreAction::Accept);
	applyActionState(player, RetailSpellStoreAction::Reset);
}

void RetailSpellStoreMotion::setActionHovered(AptPlayer &player, RetailSpellStoreAction action, bool hovered)
{
	ActionState &state = m_actions[action == RetailSpellStoreAction::Accept ? 0 : 1];
	state.hovered = hovered;
	if (!hovered)
		state.pressed = false;
	applyActionState(player, action);
}

void RetailSpellStoreMotion::setActionPressed(AptPlayer &player, RetailSpellStoreAction action, bool pressed)
{
	ActionState &state = m_actions[action == RetailSpellStoreAction::Accept ? 0 : 1];
	state.pressed = state.enabled && pressed;
	applyActionState(player, action);
}

RetailSpellStoreSlotState RetailSpellStoreMotion::slotState(Int slot) const
{
	return validSlot(slot) ? m_slots[static_cast<size_t>(slot)].state : RetailSpellStoreSlotState::Unused;
}
