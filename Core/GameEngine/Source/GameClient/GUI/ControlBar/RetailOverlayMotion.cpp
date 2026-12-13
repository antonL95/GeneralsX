#include "GameClient/RetailOverlayMotion.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>

namespace
{
	constexpr std::string_view HelpBoxScreen = "ingamehelpbox";
	constexpr std::string_view HelpBoxElement = "ingamehelpbox:box";
	constexpr std::string_view NotifScreen = "ingamenotificationbox";
	constexpr std::string_view NotifBoxElement = "ingamenotificationbox:box";
	constexpr std::string_view NotifCloseElement = "ingamenotificationbox:box/closeButton";
	constexpr Real GlowAlphaStart = 100.0f;
	constexpr Real GlowAlphaStep = 18.0f;

	std::string_view triggerOr(std::string_view screen, std::string_view element, UiMotionEvent event, std::string_view fallback)
	{
		const UiMotionTrigger *trigger = UiMotion::find(screen, element, event);
		return trigger ? std::string_view(trigger->label) : fallback;
	}
}

void RetailTooltipMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([]() {
		return UiMotionState{};
	}));
	if (player.frameOf("box") < 0)
		player.advance(33);
}

void RetailTooltipMotion::reset()
{
	m_visible = false;
	m_elapsedMs = 0;
}

void RetailTooltipMotion::show(AptPlayer &player, bool replace)
{
	if (m_visible && !replace)
		return;
	m_visible = true;
	m_elapsedMs = 0;
	player.setVariable("box", "alphaNum", GlowAlphaStart);
	player.setVariable("box", "alphaFactor", GlowAlphaStep);
	player.play("box", triggerOr(HelpBoxScreen, HelpBoxElement, UiMotionEvent::Show, "_show"));
}

void RetailTooltipMotion::hide(AptPlayer &player)
{
	if (!m_visible)
		return;
	m_visible = false;
	m_elapsedMs = 0;
	player.setVariable("box", "alphaNum", 0.0f);
	player.play("box", triggerOr(HelpBoxScreen, HelpBoxElement, UiMotionEvent::Hide, "_hide"));
}

void RetailTooltipMotion::advance(AptPlayer &player, UnsignedInt elapsedMs)
{
	if (elapsedMs > 0)
		player.advance(elapsedMs);
	if (m_visible)
		m_elapsedMs += elapsedMs;
}

Real RetailTooltipMotion::frameAlpha() const
{
	if (!m_visible)
		return 0.0f;
	return std::min(1.0f, static_cast<Real>(m_elapsedMs) / static_cast<Real>(FrameEaseMs));
}

Real RetailTooltipMotion::textAlpha() const
{
	if (!m_visible || m_elapsedMs <= FrameEaseMs)
		return 0.0f;
	return std::min(1.0f, static_cast<Real>(m_elapsedMs - FrameEaseMs) / static_cast<Real>(TextEaseMs));
}

Real RetailTooltipMotion::glowAlpha(const AptPlayer &player) const
{
	if (!m_visible)
		return 0.0f;
	return std::clamp(player.variable("box", "alphaNum").value_or(0.0f) / GlowAlphaStart, 0.0f, 1.0f);
}

void RetailNotificationMotion::attach(AptPlayer &player)
{
	player.setScriptedHook(UiMotionHandlers::hookFor([]() {
		return UiMotionState{};
	}));
	if (player.frameOf("box") < 0)
		player.advance(33);
}

void RetailNotificationMotion::reset()
{
	m_phase = RetailNotificationPhase::Hidden;
	m_closeState = RetailCloseButtonState::Up;
	m_closeLabel.clear();
	m_elapsedMs = 0;
}

void RetailNotificationMotion::open(AptPlayer &player, bool replace)
{
	if (m_phase != RetailNotificationPhase::Hidden && !replace)
		return;
	m_phase = RetailNotificationPhase::Opening;
	m_closeState = RetailCloseButtonState::Up;
	m_closeLabel.clear();
	m_elapsedMs = 0;
	player.setVariable("box", "alphaNum", GlowAlphaStart);
	player.setVariable("box", "alphaFactor", GlowAlphaStep);
	player.play("box", triggerOr(NotifScreen, NotifBoxElement, UiMotionEvent::Open, "_open"));
}

void RetailNotificationMotion::close(AptPlayer &player)
{
	if (m_phase != RetailNotificationPhase::Opening && m_phase != RetailNotificationPhase::Showing)
		return;
	m_phase = RetailNotificationPhase::Closing;
	player.play("box", triggerOr(NotifScreen, NotifBoxElement, UiMotionEvent::Close, "_close"));
}

void RetailNotificationMotion::hideImmediate(AptPlayer &player)
{
	m_phase = RetailNotificationPhase::Hidden;
	m_closeState = RetailCloseButtonState::Up;
	m_closeLabel.clear();
	m_elapsedMs = 0;
	player.setVariable("box", "alphaNum", 0.0f);
	player.play("box", triggerOr(NotifScreen, NotifBoxElement, UiMotionEvent::Hide, "_hide"));
}

std::string_view RetailNotificationMotion::resolveCloseLabel(RetailCloseButtonState state)
{
	switch (state)
	{
		case RetailCloseButtonState::Disabled:
			return triggerOr(NotifScreen, NotifCloseElement, UiMotionEvent::Disable, "_disable");
		case RetailCloseButtonState::Up:
			return triggerOr(NotifScreen, NotifCloseElement, UiMotionEvent::Enable, "_up");
		case RetailCloseButtonState::Over:
			return triggerOr(NotifScreen, NotifCloseElement, UiMotionEvent::Enter, "_over");
		case RetailCloseButtonState::RollOut:
			return triggerOr(NotifScreen, NotifCloseElement, UiMotionEvent::Leave, "_rollOut");
		case RetailCloseButtonState::Down:
			return triggerOr(NotifScreen, NotifCloseElement, UiMotionEvent::Press, "_down");
	}
	return "_up";
}

void RetailNotificationMotion::syncCloseButton(AptPlayer &player)
{
	if (player.frameOf("box/closeButton") < 0)
		return;
	const std::string_view label = resolveCloseLabel(m_closeState);
	if (label.empty() || m_closeLabel == label)
		return;
	m_closeLabel = std::string(label);
	player.play("box/closeButton", label);
}

void RetailNotificationMotion::setCloseButton(AptPlayer &player, bool enabled, bool hovered, bool pressed)
{
	RetailCloseButtonState target = RetailCloseButtonState::Up;
	if (!enabled)
		target = RetailCloseButtonState::Disabled;
	else if (pressed)
		target = RetailCloseButtonState::Down;
	else if (hovered)
		target = RetailCloseButtonState::Over;
	else if (m_closeState == RetailCloseButtonState::Over || m_closeState == RetailCloseButtonState::Down)
		target = RetailCloseButtonState::RollOut;
	m_closeState = target;
	syncCloseButton(player);
}

void RetailNotificationMotion::advance(AptPlayer &player, UnsignedInt elapsedMs)
{
	if (elapsedMs > 0)
		player.advance(elapsedMs);
	if (m_phase == RetailNotificationPhase::Opening)
	{
		m_elapsedMs += elapsedMs;
		if (!player.isPlaying("box") || player.frameOf("box") >= 16)
			m_phase = RetailNotificationPhase::Showing;
	}
	else if (m_phase == RetailNotificationPhase::Showing)
	{
		m_elapsedMs += elapsedMs;
	}
	else if (m_phase == RetailNotificationPhase::Closing)
	{
		if (!player.isPlaying("box") && player.frameOf("box") <= 1)
		{
			m_phase = RetailNotificationPhase::Hidden;
			m_elapsedMs = 0;
			m_closeLabel.clear();
		}
	}
	if (m_phase != RetailNotificationPhase::Hidden)
		syncCloseButton(player);
}

Real RetailNotificationMotion::boxOpacity(const AptPlayer &player) const
{
	switch (m_phase)
	{
		case RetailNotificationPhase::Hidden:
			return 0.0f;
		case RetailNotificationPhase::Opening:
			return std::min(1.0f, static_cast<Real>(m_elapsedMs) / static_cast<Real>(OpenEaseMs));
		case RetailNotificationPhase::Showing:
			return 1.0f;
		case RetailNotificationPhase::Closing:
			return std::clamp(player.variable("box", "alphaNum").value_or(GlowAlphaStart) / GlowAlphaStart, 0.0f, 1.0f);
	}
	return 0.0f;
}

Real RetailNotificationMotion::glowAlpha(const AptPlayer &player) const
{
	if (m_phase != RetailNotificationPhase::Opening)
		return 0.0f;
	return std::clamp(player.variable("box", "alphaNum").value_or(0.0f) / GlowAlphaStart, 0.0f, 1.0f);
}

void RetailClockMotion::reset()
{
	m_visible = false;
	m_seconds = 0;
	m_uiElapsedMs = 0;
	m_digits = {'0', '0', ':', '0', '0'};
}

void RetailClockMotion::setVisible(bool visible)
{
	m_visible = visible;
}

void RetailClockMotion::setElapsedSeconds(UnsignedInt seconds)
{
	m_seconds = seconds;
	const UnsignedInt minutes = (seconds / 60u) % 100u;
	const UnsignedInt secs = seconds % 60u;
	m_digits[0] = static_cast<char>('0' + (minutes / 10u));
	m_digits[1] = static_cast<char>('0' + (minutes % 10u));
	m_digits[2] = ':';
	m_digits[3] = static_cast<char>('0' + (secs / 10u));
	m_digits[4] = static_cast<char>('0' + (secs % 10u));
}

void RetailClockMotion::advance(AptPlayer &player, UnsignedInt elapsedMs)
{
	if (!m_visible || elapsedMs == 0)
		return;
	player.advance(elapsedMs);
	m_uiElapsedMs += elapsedMs;
}

char RetailClockMotion::digitFor(std::string_view instance) const
{
	if (instance == "time4")
		return m_digits[0];
	if (instance == "time3")
		return m_digits[1];
	if (instance == "doubledot")
		return m_digits[2];
	if (instance == "time2")
		return m_digits[3];
	if (instance == "time1")
		return m_digits[4];
	return '\0';
}
