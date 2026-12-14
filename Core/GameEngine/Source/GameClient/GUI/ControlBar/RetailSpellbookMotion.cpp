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
	for (SlotState &slot : m_slots)
		slot = SlotState{};
}

void RetailSideColumnMotion::triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event)
{
	const UiMotionTrigger *trigger = UiMotion::find(SideScreen, elementKey(SideScreen, path), event);
	if (!trigger)
		return;
	player.playState(path, trigger->label);
}

void RetailSideColumnMotion::setOpen(AptPlayer &player, bool open)
{
	if (m_open == open && !player.requestedLabel("").empty())
		return;
	m_open = open;
	if (open)
	{
		const UiMotionTrigger *trigger = UiMotion::find(SideScreen, elementKey(SideScreen, "."), UiMotionEvent::Show);
		player.playState("", trigger ? std::string_view(trigger->label) : std::string_view("_fadeIn"));
	}
	else
	{
		player.playState("", "_fadeOut");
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
	triggerEvent(player, path, visible ? UiMotionEvent::Show : UiMotionEvent::Hide);
	if (visible)
	{
		const std::string glass = path + "/ButtonGlass";
		if (player.frameOf(glass) >= 0)
			player.playState(glass, passive ? "_passive" : "_active");
	}
}

void RetailSideColumnMotion::setButtonFlash(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	triggerEvent(player, sideFlashPath(slot), active ? UiMotionEvent::Show : UiMotionEvent::Hide);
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
			player.playState(glass, state.passive ? "_passive" : "_active");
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
		player.playState(frame, frameLabel);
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
	for (SlotState &slot : m_slots)
		slot = SlotState{};
}

void RetailSpellbookColumnMotion::setVisibleCount(AptPlayer &player, Int count)
{
	const Int clamped = std::clamp(count, 0, Slots);
	m_visibleCount = clamped;
	const UiMotionEvent rootEvent = clamped > 0 ? UiMotionEvent::Show : UiMotionEvent::Hide;
	const UiMotionTrigger *rootTrigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, "."), rootEvent);
	player.playState("", rootTrigger ? std::string_view(rootTrigger->label) : (clamped > 0 ? "_show" : "_hide"));
	for (Int i = 0; i < Slots; ++i)
	{
		const bool visible = i < clamped;
		const std::string frame = spellFramePath(i);
		const UiMotionTrigger *frameTrigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, frame),
			visible ? UiMotionEvent::Show : UiMotionEvent::Hide);
		player.playState(frame, frameTrigger ? std::string_view(frameTrigger->label) : (visible ? "_show" : "_hide"));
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
	player.playState(spellPath(slot), stateLabel(state));
}

void RetailSpellbookColumnMotion::setSpellFlash(AptPlayer &player, Int slot, bool active)
{
	if (!validSlot(slot))
		return;
	const std::string path = spellPath(slot) + "/FlashEffect";
	const UiMotionTrigger *trigger = UiMotion::find(SpellbookScreen, elementKey(SpellbookScreen, path),
		active ? UiMotionEvent::Show : UiMotionEvent::Hide);
	player.playState(path, trigger ? std::string_view(trigger->label) : (active ? "_show" : "_hide"));
}

void RetailSpellbookColumnMotion::triggerHighlight(AptPlayer &player, Int slot)
{
	if (!validSlot(slot))
		return;
	player.play(spellPath(slot) + "/HighlightOverlay", "_go");
	player.play(spellHighlightPath(slot), "_go");
}

bool RetailSpellStoreMotion::drawsPlacement(std::string_view instancePath)
{
	return !instancePath.starts_with("SpellStoreBackground");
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
			state.label = target;
		}
		return state;
	}));
}

void RetailSpellStoreMotion::reset()
{
	m_open = false;
	m_closing = false;
	for (SlotState &slot : m_slots)
		slot = SlotState{};
	for (ActionState &action : m_actions)
		action = ActionState{};
}

void RetailSpellStoreMotion::open(AptPlayer &player, RetailSpellStoreMode mode)
{
	m_open = true;
	m_closing = false;
	for (SlotState &slot : m_slots)
	{
		slot.hovered = false;
		slot.revealed = false;
	}
	for (ActionState &action : m_actions)
	{
		action.hovered = false;
		action.pressed = false;
	}

	const UiMotionTrigger *openTrigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, "."), UiMotionEvent::Open);
	player.play("", openTrigger ? std::string_view(openTrigger->label) : std::string_view("_open"));

	const UiMotionTrigger *titleTrigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, "Title"), UiMotionEvent::Open);
	player.play("Title", titleTrigger ? std::string_view(titleTrigger->label) : std::string_view("_open"));

	std::string_view modeLabel = "_multiplayer";
	if (mode == RetailSpellStoreMode::CampaignGood)
		modeLabel = "_campaignGood";
	else if (mode == RetailSpellStoreMode::CampaignEvil)
		modeLabel = "_campaignEvil";
	player.play("SpellStore", modeLabel);

	player.play("SpellStore/Buttons", "_hide");
	player.play("SpellStore/Buttons/ButtonsMain", "_open");
	player.play("SpellStore/SpellHelpText", "_off");
	for (Int i = 0; i < Slots; ++i)
		if (player.frameOf(storeSpellPath(i)) >= 0)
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
	player.playState("", closeTrigger ? std::string_view(closeTrigger->label) : std::string_view("_close"));
	const UiMotionTrigger *titleClose = UiMotion::find(StoreScreen, elementKey(StoreScreen, "Title"), UiMotionEvent::Close);
	player.playState("Title", titleClose ? std::string_view(titleClose->label) : std::string_view("_close"));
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
			player.playState(path, "_active_over");
		else if (player.requestedLabel(path) == "_active_over")
			player.playState(path, "_active_out");
		else if (player.requestedLabel(path) != "_active_out")
			player.playState(path, "_active");
		return;
	}
	player.playState(path, slotTargetLabel(entry.state, false));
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
	player.playState("SpellStore/SpellHelpText", visible ? "_on" : "_off");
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
		player.playState(path, trigger ? std::string_view(trigger->label) : std::string_view("_disabled"));
		return;
	}
	if (state.pressed)
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Press);
		player.playState(path, trigger ? std::string_view(trigger->label) : std::string_view("_down"));
		return;
	}
	if (state.hovered)
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Enter);
		player.playState(path, trigger ? std::string_view(trigger->label) : std::string_view("_over"));
		return;
	}
	if (player.requestedLabel(path) == "_over" || player.requestedLabel(path) == "_down")
	{
		const UiMotionTrigger *trigger = UiMotion::find(StoreScreen, elementKey(StoreScreen, path), UiMotionEvent::Leave);
		player.playState(path, trigger ? std::string_view(trigger->label) : std::string_view("_rollout"));
		return;
	}
	player.playState(path, "_up");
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
