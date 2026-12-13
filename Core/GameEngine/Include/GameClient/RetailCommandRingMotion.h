#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"
#include "Precompiled/BaseTypes.h"

#include <array>
#include <string>
#include <string_view>

class RetailCommandRingMotion
{
public:
	static constexpr Int RingSlots = 6;
	static constexpr Int TrayAnchors = 4;
	static constexpr Int TraySlots = 3;

	void attach(AptPlayer &player);
	void reset();

	void setOpen(AptPlayer &player, bool open);
	void setButtonVisible(AptPlayer &player, Int slot, bool visible);
	void setButtonEnabled(AptPlayer &player, Int slot, bool enabled);
	void setButtonHovered(AptPlayer &player, Int slot, bool hovered);
	void setButtonPressed(AptPlayer &player, Int slot, bool pressed);
	void setButtonPassive(AptPlayer &player, Int slot, bool passive);
	void setAutoAbility(AptPlayer &player, Int slot, bool active);
	void setFlash(AptPlayer &player, Int slot, bool active);
	void triggerToggleFlash(AptPlayer &player, Int anchor);

	void openTray(AptPlayer &player, Int anchor, Int count);
	void closeTray(AptPlayer &player, bool immediate = false);
	void setTrayButtonFlash(AptPlayer &player, Int anchor, Int choice, bool active);

	void setRankVisible(AptPlayer &player, bool visible, bool showProgress);
	void setCostModifierVisible(AptPlayer &player, bool visible);

	bool isOpen() const { return m_open; }
	bool buttonVisible(Int slot) const;
	bool buttonEnabled(Int slot) const;
	bool buttonHovered(Int slot) const;
	bool buttonPressed(Int slot) const;
	bool buttonPassive(Int slot) const;
	bool autoAbilityActive(Int slot) const;
	Int openTrayAnchor() const { return m_openTrayAnchor; }
	Int openTrayCount() const { return m_openTrayCount; }

private:
	struct ButtonState
	{
		bool visible = false;
		bool enabled = true;
		bool hovered = false;
		bool pressed = false;
		bool passive = false;
		bool autoAbility = false;
		bool flash = false;
		std::string glassLabel;
		std::string autoLabel;
		std::string flashLabel;
	};

	static bool validSlot(Int slot);
	static bool validAnchor(Int anchor);
	static bool validTrayChoice(Int choice);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);
	void triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event, std::string &cache);
	void hideIdleChildren(AptPlayer &player);

	bool m_open = false;
	bool m_initialized = false;
	Int m_openTrayAnchor = -1;
	Int m_openTrayCount = 0;
	std::array<ButtonState, RingSlots> m_buttons;
	std::array<std::string, TrayAnchors> m_subMenuLabel;
	std::array<std::array<std::string, TraySlots>, TrayAnchors> m_trayFlashLabel;
	std::string m_backgroundLabel;
	std::string m_buttonsLabel;
	std::string m_commandUiLabel;
	std::string m_rankUiLabel;
	std::string m_rankProgressLabel;
	std::string m_costModifierLabel;
};
