#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"
#include "Precompiled/BaseTypes.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

enum class RetailPalantirRim
{
	PlayerMagic = 0,
	Objectives = 1,
	Messenger = 2,
};

class RetailPalantirMotion
{
public:
	void attach(AptPlayer &player);
	void reset();

	void setTheme(AptPlayer &player, bool evil, bool doubleGlobe, bool hasSpellStore);
	void setRimEnabled(AptPlayer &player, RetailPalantirRim rim, bool enabled);
	void setRimHovered(AptPlayer &player, RetailPalantirRim rim, bool hovered);
	void setRimPressed(AptPlayer &player, RetailPalantirRim rim, bool pressed);
	void setRimHighlighted(AptPlayer &player, RetailPalantirRim rim, bool highlighted);
	void setCountersVisible(AptPlayer &player, bool showResources, bool showFactionIcon);
	void setPowerPointsFlash(AptPlayer &player, bool active);
	void triggerPowerLevelUp(AptPlayer &player);
	void setPowerProgress(AptPlayer &player, Real fraction);
	void triggerCommandPointsFlash(AptPlayer &player);
	std::vector<AptAction> advance(AptPlayer &player, UnsignedInt elapsedMs);

	bool rimHovered(RetailPalantirRim rim) const;
	bool rimPressed(RetailPalantirRim rim) const;
	bool rimEnabled(RetailPalantirRim rim) const;

private:
	struct RimState
	{
		bool enabled = true;
		bool hovered = false;
		bool pressed = false;
		bool highlighted = false;
		bool wasHovered = false;
		std::string activeLabel;
	};

	static size_t rimIndex(RetailPalantirRim rim);
	static std::string_view rimPath(RetailPalantirRim rim);
	void playIfChanged(AptPlayer &player, std::string_view path, std::string_view label, std::string &cache);
	void triggerEvent(AptPlayer &player, std::string_view path, UiMotionEvent event, std::string &cache);
	void syncRim(AptPlayer &player, RetailPalantirRim rim);

	std::array<RimState, 3> m_rims;
	std::string m_backLabel;
	std::string m_frameLabel;
	std::string m_glassLabel;
	std::string m_buttonsContainerLabel;
	std::string m_buttonsLayoutLabel;
	std::string m_magicThemeLabel;
	std::string m_objectivesThemeLabel;
	std::string m_powerCapThemeLabel;
	std::string m_objectivesHighlightLabel;
	std::string m_magicHighlightLabel;
	std::string m_resourceIconLabel;
	std::string m_factionIconLabel;
	std::string m_magicLevelBgLabel;
	std::string m_magicLevelFgLabel;
	std::string m_magicFlashLabel;
};
