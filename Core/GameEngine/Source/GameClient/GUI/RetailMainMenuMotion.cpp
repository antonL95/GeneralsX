#include "GameClient/RetailMainMenuMotion.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>

namespace
{
	bool isOpenButton(const RetailMainMenuButton &button)
	{
		return button.path.ends_with("/OpenButton");
	}

	const RetailMainMenuButton *find(std::string_view path)
	{
		for (const RetailMainMenuButton &button : RetailMainMenuMotion::Buttons)
			if (button.path == path)
				return &button;
		return nullptr;
	}
}

void RetailMainMenuMotion::attach(AptPlayer *player)
{
	if (player == m_player)
		return;
	m_player = player;
	m_states.clear();
	m_open.clear();
	m_hovered.clear();
	m_pressed = false;
	m_reapplyDisabled = false;
	if (!m_player)
		return;
	m_player->setScriptedHook(UiMotionHandlers::hookFor([this](std::string_view path) {
		UiMotionState state;
		state.selected = true;
		state.hovered = !m_hovered.empty() && path == m_hovered;
		return state;
	}));
}

void RetailMainMenuMotion::setAvailable(std::string_view path, bool available)
{
	m_available[std::string(path)] = available;
}

void RetailMainMenuMotion::setShown(std::string_view path, bool shown)
{
	m_shown[std::string(path)] = shown;
}

void RetailMainMenuMotion::setPointer(Real x, Real y)
{
	m_x = x;
	m_y = y;
	m_hasPointer = true;
	m_focus.clear();
}

void RetailMainMenuMotion::clearPointer()
{
	m_hasPointer = false;
}

void RetailMainMenuMotion::setFocus(std::string_view path)
{
	m_focus = path;
	m_hasPointer = false;
}

void RetailMainMenuMotion::setPressed(bool pressed)
{
	m_pressed = pressed;
}

bool RetailMainMenuMotion::present(std::string_view path) const
{
	if (!m_player)
		return false;
	const std::vector<AptResolved> &list = m_player->displayList();
	return std::any_of(list.begin(), list.end(), [path](const AptResolved &p) { return p.instancePath == path; });
}

bool RetailMainMenuMotion::isAvailable(std::string_view path) const
{
	const auto found = m_available.find(path);
	if (found != m_available.end())
		return found->second;
	const RetailMainMenuButton *button = find(path);
	return button && button->available;
}

bool RetailMainMenuMotion::isShown(std::string_view path) const
{
	const auto found = m_shown.find(path);
	return found == m_shown.end() || found->second;
}

std::string_view RetailMainMenuMotion::buttonAt(Real x, Real y, const Bounds &bounds) const
{
	for (const RetailMainMenuButton &button : Buttons)
		if (isShown(button.path) && present(button.path) && bounds(button.path).contains(x, y))
			return button.path;
	return {};
}

RetailMainMenuButtonState RetailMainMenuMotion::stateOf(std::string_view path) const
{
	const auto found = m_states.find(path);
	return found == m_states.end() ? RetailMainMenuButtonState::Up : found->second;
}

void RetailMainMenuMotion::play(std::string_view path, UiMotionEvent event, std::string_view fallbackLabel)
{
	const UiMotionTrigger *trigger = UiMotion::find("mainmenu", std::string("mainmenu:") + std::string(path), event);
	m_player->play(path, trigger ? std::string_view(trigger->label) : fallbackLabel);
}

void RetailMainMenuMotion::updateColumn(const Bounds &bounds, bool closing)
{
	std::string desired = m_open;
	if (closing)
		desired.clear();
	else if (!m_focus.empty())
	{
		const RetailMainMenuButton *button = find(m_focus);
		desired = button ? std::string(button->column) : std::string();
	}
	else if (m_hasPointer)
	{
		const RetailMainMenuButton *button = find(m_hovered);
		if (button && isOpenButton(*button) && isAvailable(button->path))
			desired = button->column;
		else if (!m_open.empty())
		{
			RetailMainMenuBox strip;
			for (const RetailMainMenuButton &entry : Buttons)
			{
				if (entry.column != m_open || !present(entry.path))
					continue;
				const RetailMainMenuBox box = bounds(entry.path);
				if (!box.valid())
					continue;
				if (!strip.valid())
					strip = box;
				else
				{
					strip.left = std::min(strip.left, box.left);
					strip.right = std::max(strip.right, box.right);
				}
			}
			if (strip.valid() && (m_x < strip.left || m_x >= strip.right))
				desired.clear();
		}
	}

	if (desired == m_open || (!desired.empty() && !present(desired)))
		return;
	if (desired.empty())
		play(m_open, UiMotionEvent::Close, "_close");
	else
		play(desired, UiMotionEvent::Show, "_show");
	m_open = desired;
	m_reapplyDisabled = true;
}

void RetailMainMenuMotion::updateButton(const RetailMainMenuButton &button)
{
	if (!present(button.path))
	{
		m_states.erase(std::string(button.path));
		return;
	}
	RetailMainMenuButtonState next = RetailMainMenuButtonState::Up;
	if (!isShown(button.path))
		next = RetailMainMenuButtonState::Hidden;
	else if (!isAvailable(button.path))
		next = RetailMainMenuButtonState::Disabled;
	else if (m_hovered == button.path || m_focus == button.path)
		next = m_pressed ? RetailMainMenuButtonState::Down : RetailMainMenuButtonState::Over;

	const auto found = m_states.find(button.path);
	const bool appeared = found == m_states.end();
	const RetailMainMenuButtonState previous = appeared ? RetailMainMenuButtonState::Up : found->second;
	m_states[std::string(button.path)] = next;

	if (next == RetailMainMenuButtonState::Hidden)
	{
		if (appeared || previous != next)
			play(button.path, UiMotionEvent::State, "_hidden");
		return;
	}
	if (next == RetailMainMenuButtonState::Disabled)
	{
		if (appeared || previous != next || (m_reapplyDisabled && isOpenButton(button)))
			play(button.path, UiMotionEvent::Disable, "_disabled");
		return;
	}
	if (next == previous)
		return;
	switch (next)
	{
		case RetailMainMenuButtonState::Over:
			if (previous == RetailMainMenuButtonState::Down && !isOpenButton(button))
				play(button.path, UiMotionEvent::Release, "_release");
			else
				play(button.path, UiMotionEvent::Enter, "_over");
			break;
		case RetailMainMenuButtonState::Down:
			play(button.path, UiMotionEvent::Press, "_down");
			break;
		default:
			if (previous == RetailMainMenuButtonState::Disabled || previous == RetailMainMenuButtonState::Hidden)
				play(button.path, UiMotionEvent::Enable, "_up");
			else
				play(button.path, UiMotionEvent::Leave, "_rollOut");
			break;
	}
}

void RetailMainMenuMotion::update(const Bounds &bounds, bool closing)
{
	if (!m_player)
		return;
	if (!m_focus.empty())
		m_hovered = m_focus;
	else
		m_hovered = m_hasPointer && !closing ? std::string(buttonAt(m_x, m_y, bounds)) : std::string();
	updateColumn(bounds, closing);
	const bool settled = !m_open.empty() && !m_player->isPlaying(m_open);
	for (const RetailMainMenuButton &button : Buttons)
		updateButton(button);
	if (settled)
		m_reapplyDisabled = false;
}
