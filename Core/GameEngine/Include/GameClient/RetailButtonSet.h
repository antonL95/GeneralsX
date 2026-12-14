#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct RetailButtonBox
{
	Real left = 0.0f;
	Real top = 0.0f;
	Real right = 0.0f;
	Real bottom = 0.0f;

	bool valid() const { return right > left && bottom > top; }
	bool contains(Real x, Real y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct RetailButton
{
	std::string_view path;
	bool available = true;
	bool releases = true;
	bool reapplies = false;
	std::string_view leaveLabel = "_rollOut";
	std::string_view disabledLabel = "_disabled";
};

enum class RetailButtonState { Up, Over, Down, Disabled, Hidden };

class RetailButtonSet
{
public:
	using Bounds = std::function<RetailButtonBox(std::string_view path)>;

	using HitShape = std::function<std::optional<RetailButtonBox>(const AptResolved &placement)>;

	RetailButtonSet(std::string screen, std::vector<RetailButton> buttons);

	static RetailButtonBox hitArea(const std::vector<AptResolved> &list, std::string_view path, const HitShape &shape);
	static RetailButtonBox hitArea(const AptPlayer &player, std::string_view path, const HitShape &shape);

	void attach(AptPlayer *player);
	void setAvailable(std::string_view path, bool available);
	void setShown(std::string_view path, bool shown);
	void setPointer(Real x, Real y);
	void clearPointer();
	void setFocus(std::string_view path);
	void setHeld(std::string_view path) { m_held = path; }
	void setPressed(bool pressed);
	void reapplyDisabled() { m_reapplyDisabled = true; }
	void updateHover(const Bounds &bounds, bool closing);
	void updateStates(bool settled);
	void update(const Bounds &bounds, bool closing);

	std::string_view buttonAt(Real x, Real y, const Bounds &bounds) const;
	std::string_view hovered() const { return m_hovered; }
	std::string_view focus() const { return m_focus; }
	bool hasPointer() const { return m_hasPointer; }
	Real pointerX() const { return m_x; }
	Real pointerY() const { return m_y; }
	bool present(std::string_view path) const;
	bool isAvailable(std::string_view path) const;
	bool isShown(std::string_view path) const;
	RetailButtonState stateOf(std::string_view path) const;
	const std::vector<RetailButton> &buttons() const { return m_buttons; }
	void play(std::string_view path, UiMotionEvent event, std::string_view fallbackLabel);

private:
	void updateButton(const RetailButton &button);

	std::string m_screen;
	std::vector<RetailButton> m_buttons;
	AptPlayer *m_player = nullptr;
	std::map<std::string, RetailButtonState, std::less<>> m_states;
	std::map<std::string, bool, std::less<>> m_available;
	std::map<std::string, bool, std::less<>> m_shown;
	std::string m_hovered;
	std::string m_focus;
	std::string m_held;
	Real m_x = 0.0f;
	Real m_y = 0.0f;
	bool m_hasPointer = false;
	bool m_pressed = false;
	bool m_reapplyDisabled = false;
};
