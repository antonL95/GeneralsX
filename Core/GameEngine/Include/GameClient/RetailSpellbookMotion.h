#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"
#include "Precompiled/BaseTypes.h"

#include <array>
#include <string>
#include <string_view>

class RetailSideColumnMotion
{
public:
	static constexpr Int Slots = 12;

	void reset();
	void setOpen(AptPlayer &player, bool open);
	void setButtonState(AptPlayer &player, Int slot, bool visible, bool passive);
	void setButtonFlash(AptPlayer &player, Int slot, bool active);
	void syncFrames(AptPlayer &player);

	bool isOpen() const { return m_open; }
	bool buttonVisible(Int slot) const;

private:
	struct SlotState
	{
		bool visible = false;
		bool passive = false;
		std::string visLabel;
		std::string frameLabel;
		std::string glassLabel;
		std::string flashLabel;
	};

	static bool validSlot(Int slot);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);
	void triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event, std::string &cache);

	bool m_open = false;
	std::string m_rootLabel;
	std::array<SlotState, Slots> m_slots;
};

enum class RetailSpellColumnSlotState
{
	Unused,
	Disabled,
	ExtraDisabled,
	Static,
	NotReady,
	VisuallyEnabled,
	Up,
	Over,
	Down,
};

class RetailSpellbookColumnMotion
{
public:
	static constexpr Int Slots = 24;

	void attach(AptPlayer &player);
	void reset();
	void setVisibleCount(AptPlayer &player, Int count);
	void setSpellState(AptPlayer &player, Int slot, RetailSpellColumnSlotState state);
	void setSpellFlash(AptPlayer &player, Int slot, bool active);
	void triggerHighlight(AptPlayer &player, Int slot);

	Int visibleCount() const { return m_visibleCount; }

private:
	struct SlotState
	{
		RetailSpellColumnSlotState state = RetailSpellColumnSlotState::Unused;
		std::string spellLabel;
		std::string frameLabel;
		std::string flashLabel;
	};

	static bool validSlot(Int slot);
	static std::string_view stateLabel(RetailSpellColumnSlotState state);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);

	Int m_visibleCount = 0;
	std::string m_rootLabel;
	std::array<SlotState, Slots> m_slots;
};

enum class RetailSpellStoreMode
{
	CampaignGood,
	CampaignEvil,
	Multiplayer,
};

enum class RetailSpellStoreSlotState
{
	Unused,
	Unaffordable,
	DisabledLevel,
	AlreadyPurchased,
	Purchased,
	Available,
};

enum class RetailSpellStoreAction
{
	Accept,
	Reset,
};

class RetailSpellStoreMotion
{
public:
	static constexpr Int Slots = 16;

	void attach(AptPlayer &player);
	void reset();
	void open(AptPlayer &player, RetailSpellStoreMode mode);
	void close(AptPlayer &player);
	void update(AptPlayer &player);

	void setSlotState(AptPlayer &player, Int slot, RetailSpellStoreSlotState state);
	void setSlotHovered(AptPlayer &player, Int slot, bool hovered);
	void setHelpVisible(AptPlayer &player, bool visible);
	void setActionsEnabled(AptPlayer &player, bool enabled);
	void setActionHovered(AptPlayer &player, RetailSpellStoreAction action, bool hovered);
	void setActionPressed(AptPlayer &player, RetailSpellStoreAction action, bool pressed);

	bool isOpen() const { return m_open; }
	bool isClosing() const { return m_closing; }
	RetailSpellStoreSlotState slotState(Int slot) const;

private:
	struct SlotState
	{
		RetailSpellStoreSlotState state = RetailSpellStoreSlotState::Unused;
		bool hovered = false;
		bool revealed = false;
		std::string label;
	};

	struct ActionState
	{
		bool enabled = false;
		bool hovered = false;
		bool pressed = false;
		std::string label;
	};

	static bool validSlot(Int slot);
	static std::string_view slotTargetLabel(RetailSpellStoreSlotState state, bool hovered);
	static Int parseSpellIndex(std::string_view path);
	void applySlotState(AptPlayer &player, Int slot);
	void applyActionState(AptPlayer &player, RetailSpellStoreAction action);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);

	bool m_open = false;
	bool m_closing = false;
	std::string m_rootLabel;
	std::string m_titleLabel;
	std::string m_storeLabel;
	std::string m_helpLabel;
	std::array<SlotState, Slots> m_slots;
	std::array<ActionState, 2> m_actions;
};
