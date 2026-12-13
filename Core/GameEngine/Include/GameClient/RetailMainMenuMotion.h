#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"

#include <array>
#include <functional>
#include <map>
#include <string>
#include <string_view>

struct RetailMainMenuBox
{
	Real left = 0.0f;
	Real top = 0.0f;
	Real right = 0.0f;
	Real bottom = 0.0f;

	bool valid() const { return right > left && bottom > top; }
	bool contains(Real x, Real y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct RetailMainMenuButton
{
	std::string_view path;
	std::string_view column;
	std::string_view caption;
	std::string_view fallback;
	bool available;
};

enum class RetailMainMenuButtonState { Up, Over, Down, Disabled, Hidden };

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

	void attach(AptPlayer *player);
	void setAvailable(std::string_view path, bool available);
	void setShown(std::string_view path, bool shown);
	void setPointer(Real x, Real y);
	void clearPointer();
	void setFocus(std::string_view path);
	void setPressed(bool pressed);
	void update(const Bounds &bounds, bool closing);

	std::string_view buttonAt(Real x, Real y, const Bounds &bounds) const;
	std::string_view openColumn() const { return m_open; }
	std::string_view hovered() const { return m_hovered; }
	RetailMainMenuButtonState stateOf(std::string_view path) const;

private:
	bool present(std::string_view path) const;
	bool isAvailable(std::string_view path) const;
	bool isShown(std::string_view path) const;
	void play(std::string_view path, UiMotionEvent event, std::string_view fallbackLabel);
	void updateColumn(const Bounds &bounds, bool closing);
	void updateButton(const RetailMainMenuButton &button);

	AptPlayer *m_player = nullptr;
	std::map<std::string, RetailMainMenuButtonState, std::less<>> m_states;
	std::map<std::string, bool, std::less<>> m_available;
	std::map<std::string, bool, std::less<>> m_shown;
	std::string m_open;
	std::string m_hovered;
	std::string m_focus;
	Real m_x = 0.0f;
	Real m_y = 0.0f;
	bool m_hasPointer = false;
	bool m_pressed = false;
	bool m_reapplyDisabled = false;
};
