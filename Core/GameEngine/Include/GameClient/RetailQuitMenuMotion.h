#pragma once

#include "GameClient/RetailButtonSet.h"

#include <array>
#include <string_view>

enum class RetailQuitMenuChoice { Settings, Save, Load, Restart, Leave, Resume, Count };
enum class RetailQuitMenuConfirm { None, Restart, Leave };

struct RetailQuitMenuButton
{
	std::string_view path;
	std::string_view caption;
	std::string_view fallback;
};

class RetailQuitMenuMotion
{
public:
	static constexpr std::array<RetailQuitMenuButton, size_t(RetailQuitMenuChoice::Count)> Buttons{{
		{"Options", "APT:Settings", "Settings"},
		{"Save", "APT:Save", "Save"},
		{"Load", "APT:Load", "Load"},
		{"Restart", "APT:Restart", "Restart"},
		{"ExitMission", "APT:ExitMission", "Exit"},
		{"Resume", "APT:ResumeGame", "Resume Game"},
	}};
	static constexpr std::string_view Yes = "popup/navSearching/Yes";
	static constexpr std::string_view No = "popup/navSearching/No";

	RetailQuitMenuMotion();

	static std::string_view pathOf(RetailQuitMenuChoice choice) { return Buttons[size_t(choice)].path; }
	static RetailQuitMenuChoice choiceAt(std::string_view path);

	void attach(AptPlayer *player);
	void setAvailable(RetailQuitMenuChoice choice, bool available) { m_buttons.setAvailable(pathOf(choice), available); }
	void setPointer(Real x, Real y) { m_buttons.setPointer(x, y); }
	void setFocus(std::string_view path) { m_buttons.setFocus(path); }
	void setPressed(bool pressed) { m_buttons.setPressed(pressed); }
	void openConfirm(RetailQuitMenuConfirm confirm);
	void closeConfirm();
	void close();
	void update(const RetailButtonSet::Bounds &bounds);

	std::string_view buttonAt(Real x, Real y, const RetailButtonSet::Bounds &bounds) const;
	std::string_view hovered() const { return m_buttons.hovered(); }
	std::string_view focus() const { return m_buttons.focus(); }
	RetailButtonState stateOf(std::string_view path) const { return m_buttons.stateOf(path); }
	RetailQuitMenuConfirm confirm() const { return m_confirm; }
	bool closing() const { return m_closing; }
	bool finished() const;

private:
	bool reacts(std::string_view path) const;

	RetailButtonSet m_buttons;
	AptPlayer *m_player = nullptr;
	RetailQuitMenuConfirm m_confirm = RetailQuitMenuConfirm::None;
	bool m_closing = false;
};
