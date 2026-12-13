#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"
#include "Precompiled/BaseTypes.h"

#include <array>
#include <string>
#include <string_view>

enum class RetailHeroSlotState
{
	Unused,
	Disabled,
	Up,
	Over,
	Down,
};

struct RetailHeroSlotInput
{
	bool present = false;
	bool alive = false;
	bool selected = false;
	bool hovered = false;
	bool pressed = false;
	bool attacked = false;
};

class RetailHeroBarMotion
{
public:
	static constexpr Int Slots = 16;

	void attach(AptPlayer &player);
	void reset();
	void setVisible(AptPlayer &player, bool visible);
	void setFaction(AptPlayer &player, std::string_view side);
	void setSelectAllState(AptPlayer &player, bool visible, bool hovered, bool pressed);
	void setHeroSlot(AptPlayer &player, Int slot, const RetailHeroSlotInput &input);
	void triggerLevelUp(AptPlayer &player, Int slot);
	void setFlashEffect(AptPlayer &player, Int slot, bool active);
	void syncChildren(AptPlayer &player);

	bool isVisible() const { return m_visible; }
	RetailHeroSlotState slotState(Int slot) const;
	RetailHeroSlotState selectAllState() const { return m_selectAllState; }

private:
	struct SlotState
	{
		RetailHeroSlotState state = RetailHeroSlotState::Unused;
		bool alive = false;
		bool selected = false;
		bool attacked = false;
		bool attackedActive = false;
		bool levelUpPending = false;
		std::string heroLabel;
		std::string selectedLabel;
		std::string flashLabel;
	};

	static bool validSlot(Int slot);
	static std::string factionLabelFor(std::string_view side);
	static std::string_view slotStateLabel(RetailHeroSlotState state);
	static std::string_view resolveSlotLabel(std::string_view path, RetailHeroSlotState state);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);
	void syncSelectAll(AptPlayer &player);
	void syncSlotChildren(AptPlayer &player, Int slot);

	bool m_visible = false;
	std::string m_rootLabel;
	std::string m_factionLabel = "_Men";
	std::string m_appliedFactionLabel;
	RetailHeroSlotState m_selectAllState = RetailHeroSlotState::Unused;
	std::string m_selectAllLabel;
	std::string m_selectAllImageLabel;
	std::array<SlotState, Slots> m_slots;
};
