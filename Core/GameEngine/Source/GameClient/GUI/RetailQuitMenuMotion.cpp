#include "GameClient/RetailQuitMenuMotion.h"

namespace
{
	std::vector<RetailButton> setButtons()
	{
		std::vector<RetailButton> buttons;
		for (const RetailQuitMenuButton &button : RetailQuitMenuMotion::Buttons)
			buttons.push_back({button.path, true, false, false, "_out", "_fadeinDisabled"});
		for (const std::string_view path : {RetailQuitMenuMotion::Yes, RetailQuitMenuMotion::No})
			buttons.push_back({path});
		return buttons;
	}
}

RetailQuitMenuMotion::RetailQuitMenuMotion()
	: m_buttons("quitmenu", setButtons())
{
}

RetailQuitMenuChoice RetailQuitMenuMotion::choiceAt(std::string_view path)
{
	for (size_t i = 0; i < Buttons.size(); ++i)
		if (Buttons[i].path == path)
			return static_cast<RetailQuitMenuChoice>(i);
	return RetailQuitMenuChoice::Count;
}

void RetailQuitMenuMotion::attach(AptPlayer *player)
{
	if (player != m_player)
	{
		m_confirm = RetailQuitMenuConfirm::None;
		m_closing = false;
	}
	m_player = player;
	m_buttons.attach(player);
}

void RetailQuitMenuMotion::openConfirm(RetailQuitMenuConfirm confirm)
{
	if (!m_player || confirm == RetailQuitMenuConfirm::None)
		return;
	m_confirm = confirm;
	m_buttons.setFocus({});
	m_player->play("popup", "_open");
	m_player->play("backdrop", "_open");
}

void RetailQuitMenuMotion::closeConfirm()
{
	if (!m_player || m_confirm == RetailQuitMenuConfirm::None)
		return;
	m_confirm = RetailQuitMenuConfirm::None;
	m_buttons.setFocus({});
	m_player->play("popup", "_close");
	m_player->play("backdrop", "_close");
}

void RetailQuitMenuMotion::close()
{
	if (!m_player || m_closing)
		return;
	m_closing = true;
	m_buttons.setFocus({});
	m_buttons.clearPointer();
	m_player->play("", "_close");
}

bool RetailQuitMenuMotion::finished() const
{
	return m_closing && m_player && !m_player->isPlaying("");
}

bool RetailQuitMenuMotion::reacts(std::string_view path) const
{
	const bool popupButton = path == Yes || path == No;
	return !m_closing && popupButton == (m_confirm != RetailQuitMenuConfirm::None);
}

std::string_view RetailQuitMenuMotion::buttonAt(Real x, Real y, const RetailButtonSet::Bounds &bounds) const
{
	const std::string_view path = m_buttons.buttonAt(x, y, [this, &bounds](std::string_view candidate) {
		return reacts(candidate) ? bounds(candidate) : RetailButtonBox{};
	});
	return path;
}

void RetailQuitMenuMotion::update(const RetailButtonSet::Bounds &bounds)
{
	if (!m_player)
		return;
	m_buttons.update([this, &bounds](std::string_view candidate) {
		return reacts(candidate) ? bounds(candidate) : RetailButtonBox{};
	}, m_closing);
}
