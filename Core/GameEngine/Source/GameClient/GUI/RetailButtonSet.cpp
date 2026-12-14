#include "GameClient/RetailButtonSet.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>
#include <cstdlib>

RetailButtonSet::RetailButtonSet(std::string screen, std::vector<RetailButton> buttons)
	: m_screen(std::move(screen)), m_buttons(std::move(buttons))
{
}

RetailButtonBox RetailButtonSet::hitArea(const std::vector<AptResolved> &list, std::string_view path, const HitShape &shape)
{
	struct Direct
	{
		Int depth = 0;
		Int count = 0;
		RetailButtonBox box;
	};
	const auto directButtons = [&](std::string_view parent) {
		Direct direct;
		const std::string prefix = std::string(parent) + "/";
		for (const AptResolved &placement : list)
		{
			const std::string_view instance = placement.instancePath;
			if (!instance.starts_with(prefix) || instance.find('/', prefix.size()) != std::string_view::npos)
				continue;
			const std::optional<RetailButtonBox> box = shape(placement);
			if (!box)
				continue;
			++direct.count;
			const Int depth = std::atoi(placement.depthPath.c_str() + placement.depthPath.rfind('/') + 1);
			if (direct.count == 1 || depth > direct.depth)
			{
				direct.depth = depth;
				direct.box = *box;
			}
		}
		return direct;
	};

	const std::string openButton = std::string(path) + "/OpenButton";
	if (std::any_of(list.begin(), list.end(), [&](const AptResolved &p) { return p.instancePath == openButton; }))
	{
		const Direct direct = directButtons(path);
		return direct.count > 1 ? direct.box : RetailButtonBox{};
	}

	RetailButtonBox total;
	const std::string prefix = std::string(path) + "/";
	for (const AptResolved &placement : list)
	{
		if (!placement.instancePath.starts_with(prefix))
			continue;
		const std::optional<RetailButtonBox> box = shape(placement);
		if (!box)
			continue;
		if (!total.valid())
			total = *box;
		else
			total = {std::min(total.left, box->left), std::min(total.top, box->top),
				std::max(total.right, box->right), std::max(total.bottom, box->bottom)};
	}
	const size_t slash = path.rfind('/');
	if (total.valid() || slash == std::string_view::npos)
		return total;
	const Direct direct = directButtons(path.substr(0, slash));
	return direct.count == 1 ? direct.box : RetailButtonBox{};
}

RetailButtonBox RetailButtonSet::hitArea(const AptPlayer &player, std::string_view path, const HitShape &shape)
{
	const RetailButtonBox live = hitArea(player.displayList(), path, shape);
	if (live.valid())
		return live;
	if (const std::optional<Int> rest = player.restFrameOf(path))
	{
		const RetailButtonBox box = hitArea(player.displayListAtFrame(path, *rest), path, shape);
		if (box.valid())
			return box;
	}
	for (const std::string_view label : {"_up", "_over"})
	{
		if (const std::optional<Int> frame = player.labelFrameOf(path, label))
		{
			const RetailButtonBox box = hitArea(player.displayListAtFrame(path, *frame), path, shape);
			if (box.valid())
				return box;
		}
	}
	return {};
}

void RetailButtonSet::attach(AptPlayer *player)
{
	if (player == m_player)
		return;
	m_player = player;
	m_states.clear();
	m_hovered.clear();
	m_held.clear();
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

void RetailButtonSet::setAvailable(std::string_view path, bool available)
{
	m_available[std::string(path)] = available;
}

void RetailButtonSet::setShown(std::string_view path, bool shown)
{
	m_shown[std::string(path)] = shown;
}

void RetailButtonSet::setPointer(Real x, Real y)
{
	m_x = x;
	m_y = y;
	m_hasPointer = true;
	m_focus.clear();
}

void RetailButtonSet::clearPointer()
{
	m_hasPointer = false;
}

void RetailButtonSet::setFocus(std::string_view path)
{
	m_focus = path;
	m_hasPointer = false;
}

void RetailButtonSet::setPressed(bool pressed)
{
	m_pressed = pressed;
}

bool RetailButtonSet::present(std::string_view path) const
{
	if (!m_player)
		return false;
	const std::vector<AptResolved> &list = m_player->displayList();
	return std::any_of(list.begin(), list.end(), [path](const AptResolved &p) { return p.instancePath == path; });
}

bool RetailButtonSet::isAvailable(std::string_view path) const
{
	const auto found = m_available.find(path);
	if (found != m_available.end())
		return found->second;
	for (const RetailButton &button : m_buttons)
		if (button.path == path)
			return button.available;
	return false;
}

bool RetailButtonSet::isShown(std::string_view path) const
{
	const auto found = m_shown.find(path);
	return found == m_shown.end() || found->second;
}

std::string_view RetailButtonSet::buttonAt(Real x, Real y, const Bounds &bounds) const
{
	for (const RetailButton &button : m_buttons)
		if (isShown(button.path) && present(button.path) && bounds(button.path).contains(x, y))
			return button.path;
	return {};
}

RetailButtonState RetailButtonSet::stateOf(std::string_view path) const
{
	const auto found = m_states.find(path);
	return found == m_states.end() ? RetailButtonState::Up : found->second;
}

void RetailButtonSet::play(std::string_view path, UiMotionEvent event, std::string_view fallbackLabel)
{
	const UiMotionTrigger *trigger = UiMotion::find(m_screen, m_screen + ":" + std::string(path), event);
	m_player->play(path, trigger ? std::string_view(trigger->label) : fallbackLabel);
}

void RetailButtonSet::updateHover(const Bounds &bounds, bool closing)
{
	if (!m_focus.empty())
		m_hovered = m_focus;
	else
		m_hovered = m_hasPointer && !closing ? std::string(buttonAt(m_x, m_y, bounds)) : std::string();
}

void RetailButtonSet::updateStates(bool settled)
{
	if (!m_player)
		return;
	for (const RetailButton &button : m_buttons)
		updateButton(button);
	if (settled)
		m_reapplyDisabled = false;
}

void RetailButtonSet::update(const Bounds &bounds, bool closing)
{
	updateHover(bounds, closing);
	updateStates(true);
}

void RetailButtonSet::updateButton(const RetailButton &button)
{
	if (!present(button.path))
	{
		m_states.erase(std::string(button.path));
		return;
	}
	RetailButtonState next = RetailButtonState::Up;
	if (!isShown(button.path))
		next = RetailButtonState::Hidden;
	else if (!isAvailable(button.path))
		next = RetailButtonState::Disabled;
	else if (m_hovered == button.path || m_focus == button.path)
		next = m_pressed ? RetailButtonState::Down : RetailButtonState::Over;
	else if (m_held == button.path)
		next = RetailButtonState::Over;

	const auto found = m_states.find(button.path);
	const bool appeared = found == m_states.end();
	const RetailButtonState previous = appeared ? RetailButtonState::Up : found->second;
	m_states[std::string(button.path)] = next;

	if (next == RetailButtonState::Hidden)
	{
		if (appeared || previous != next)
			play(button.path, UiMotionEvent::State, "_hidden");
		return;
	}
	if (next == RetailButtonState::Disabled)
	{
		if (appeared || previous != next || (m_reapplyDisabled && button.reapplies))
			play(button.path, UiMotionEvent::Disable, button.disabledLabel);
		return;
	}
	if (next == previous)
		return;
	switch (next)
	{
		case RetailButtonState::Over:
			if (previous == RetailButtonState::Down && button.releases)
				play(button.path, UiMotionEvent::Release, "_release");
			else
				play(button.path, UiMotionEvent::Enter, "_over");
			break;
		case RetailButtonState::Down:
			play(button.path, UiMotionEvent::Press, "_down");
			break;
		default:
			if (previous == RetailButtonState::Disabled || previous == RetailButtonState::Hidden)
				play(button.path, UiMotionEvent::Enable, "_up");
			else
				play(button.path, UiMotionEvent::Leave, button.leaveLabel);
			break;
	}
}
