#pragma once

#include "GameClient/RetailButtonSet.h"

#include <array>
#include <string>
#include <string_view>

struct RetailMainMenuButton
{
	std::string_view path;
	std::string_view column;
	std::string_view caption;
	std::string_view fallback;
	bool available;
};

using RetailMainMenuBox = RetailButtonBox;
using RetailMainMenuButtonState = RetailButtonState;

class RetailMainMenuMotion
{
public:
	using Bounds = std::function<RetailMainMenuBox(std::string_view path)>;

	static constexpr std::array<RetailMainMenuButton, 16> Buttons{{
		{"SoloPlayNav/OpenButton", "SoloPlayNav", "APT:SoloPlay", "Single Player", true},
		{"SoloPlayNav/Skirmish", "SoloPlayNav", "APT:Skirmish", "Skirmish", true},
		{"SoloPlayNav/WarOfTheRing", "SoloPlayNav", "APT:WarOfTheRing", "War of the Ring", false},
		{"SoloPlayNav/Expansion1Campaign", "SoloPlayNav", "APT:Expansion1Campaign", "Campaign", false},
		{"SoloPlayNav/BonusCampaign", "SoloPlayNav", "GUI:PlayAgain", "Play Again", true},
		{"SoloPlayNav/LoadGame", "SoloPlayNav", "APT:LoadGame", "Load", true},
		{"MultiPlayNav/OpenButton", "MultiPlayNav", "APT:Multiplayer", "Multiplayer", false},
		{"MultiPlayNav/Online", "MultiPlayNav", "APT:Online", "Online", false},
		{"MultiPlayNav/LocalNetwork", "MultiPlayNav", "APT:Network", "Network", false},
		{"MultiPlayNav/Replay", "MultiPlayNav", "APT:Replays", "Replays", false},
		{"OptionsNav/OpenButton", "OptionsNav", "APT:Options", "Options", true},
		{"OptionsNav/Settings", "OptionsNav", "APT:Settings", "Settings", true},
		{"OptionsNav/AdvancedSettings", "OptionsNav", "APT:AdvancedSettings", "Advanced Settings", false},
		{"OptionsNav/Credits", "OptionsNav", "APT:Credits", "Credits", false},
		{"MyHeroes", "", "APT:CreateAHero", "Create a Hero", true},
		{"QuitMainMenu", "", "APT:ExitGame", "Exit Game", true},
	}};

	RetailMainMenuMotion();

	void attach(AptPlayer *player);
	void setAvailable(std::string_view path, bool available) { m_buttons.setAvailable(path, available); }
	void setShown(std::string_view path, bool shown) { m_buttons.setShown(path, shown); }
	void setPointer(Real x, Real y) { m_buttons.setPointer(x, y); }
	void clearPointer() { m_buttons.clearPointer(); }
	void setFocus(std::string_view path) { m_buttons.setFocus(path); }
	void setPressed(bool pressed) { m_buttons.setPressed(pressed); }
	void update(const Bounds &bounds, bool closing);
	void leave();

	std::string_view buttonAt(Real x, Real y, const Bounds &bounds) const { return m_buttons.buttonAt(x, y, bounds); }
	std::string_view openColumn() const { return m_open; }
	std::string_view hovered() const { return m_buttons.hovered(); }
	RetailMainMenuButtonState stateOf(std::string_view path) const { return m_buttons.stateOf(path); }

private:
	void updateColumn(const Bounds &bounds, bool closing);

	RetailButtonSet m_buttons;
	AptPlayer *m_player = nullptr;
	std::string m_open;
};
