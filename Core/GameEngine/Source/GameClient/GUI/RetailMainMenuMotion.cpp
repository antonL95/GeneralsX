#include "GameClient/RetailMainMenuMotion.h"

#include <algorithm>

namespace
{
	bool isOpenButton(const RetailMainMenuButton &button)
	{
		return button.path.ends_with("/OpenButton");
	}

	std::vector<RetailButton> setButtons()
	{
		std::vector<RetailButton> buttons;
		for (const RetailMainMenuButton &button : RetailMainMenuMotion::Buttons)
			buttons.push_back({button.path, button.available, !isOpenButton(button), isOpenButton(button)});
		return buttons;
	}

	const RetailMainMenuButton *find(std::string_view path)
	{
		for (const RetailMainMenuButton &button : RetailMainMenuMotion::Buttons)
			if (button.path == path)
				return &button;
		return nullptr;
	}
}

RetailMainMenuMotion::RetailMainMenuMotion()
	: m_buttons("mainmenu", setButtons())
{
}

void RetailMainMenuMotion::attach(AptPlayer *player)
{
	if (player != m_player)
		m_open.clear();
	m_player = player;
	m_buttons.attach(player);
}

void RetailMainMenuMotion::updateColumn(const Bounds &bounds, bool closing)
{
	std::string desired = m_open;
	if (closing)
		desired.clear();
	else if (!m_buttons.focus().empty())
	{
		const RetailMainMenuButton *button = find(m_buttons.focus());
		desired = button ? std::string(button->column) : std::string();
	}
	else if (m_buttons.hasPointer())
	{
		const RetailMainMenuButton *button = find(m_buttons.hovered());
		if (button && isOpenButton(*button) && m_buttons.isAvailable(button->path))
			desired = button->column;
		else if (!m_open.empty())
		{
			RetailMainMenuBox strip;
			for (const RetailMainMenuButton &entry : Buttons)
			{
				if (entry.column != m_open || !m_buttons.present(entry.path))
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
			if (strip.valid() && (m_buttons.pointerX() < strip.left || m_buttons.pointerX() >= strip.right))
				desired.clear();
		}
	}

	if (desired == m_open || (!desired.empty() && !m_buttons.present(desired)))
		return;
	if (desired.empty())
		m_buttons.play(m_open, UiMotionEvent::Close, "_close");
	else
		m_buttons.play(desired, UiMotionEvent::Show, "_show");
	m_open = desired;
	m_buttons.reapplyDisabled();
}

void RetailMainMenuMotion::leave()
{
	if (!m_player)
		return;
	for (const RetailMainMenuButton &button : Buttons)
		m_buttons.setShown(button.path, false);
	m_buttons.clearPointer();
	m_buttons.setFocus({});
	if (!m_open.empty())
		m_buttons.play(m_open, UiMotionEvent::Close, "_close");
	m_open.clear();
	m_buttons.updateStates(true);
}

void RetailMainMenuMotion::update(const Bounds &bounds, bool closing)
{
	if (!m_player)
		return;
	m_buttons.updateHover(bounds, closing);
	updateColumn(bounds, closing);
	m_buttons.updateStates(!m_open.empty() && !m_player->isPlaying(m_open));
}
