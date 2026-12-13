#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"
#include "Precompiled/BaseTypes.h"

#include <array>
#include <string>
#include <string_view>

class RetailTooltipMotion
{
public:
	static constexpr UnsignedInt FrameEaseMs = 120;
	static constexpr UnsignedInt TextEaseMs = 100;

	void attach(AptPlayer &player);
	void reset();
	void show(AptPlayer &player, bool replace = false);
	void hide(AptPlayer &player);
	void advance(AptPlayer &player, UnsignedInt elapsedMs);

	bool isVisible() const { return m_visible; }
	UnsignedInt elapsedMs() const { return m_elapsedMs; }
	Real frameAlpha() const;
	Real textAlpha() const;
	Real glowAlpha(const AptPlayer &player) const;

private:
	bool m_visible = false;
	UnsignedInt m_elapsedMs = 0;
};

enum class RetailNotificationPhase
{
	Hidden,
	Opening,
	Showing,
	Closing,
};

enum class RetailCloseButtonState
{
	Disabled,
	Up,
	Over,
	RollOut,
	Down,
};

class RetailNotificationMotion
{
public:
	static constexpr UnsignedInt OpenEaseMs = 200;

	void attach(AptPlayer &player);
	void reset();
	void open(AptPlayer &player, bool replace = false);
	void close(AptPlayer &player);
	void hideImmediate(AptPlayer &player);
	void setCloseButton(AptPlayer &player, bool enabled, bool hovered, bool pressed);
	void advance(AptPlayer &player, UnsignedInt elapsedMs);

	RetailNotificationPhase phase() const { return m_phase; }
	bool isVisible() const { return m_phase != RetailNotificationPhase::Hidden; }
	bool isClosing() const { return m_phase == RetailNotificationPhase::Closing; }
	RetailCloseButtonState closeButtonState() const { return m_closeState; }
	Real boxOpacity(const AptPlayer &player) const;
	Real glowAlpha(const AptPlayer &player) const;

private:
	static std::string_view resolveCloseLabel(RetailCloseButtonState state);
	void syncCloseButton(AptPlayer &player);

	RetailNotificationPhase m_phase = RetailNotificationPhase::Hidden;
	RetailCloseButtonState m_closeState = RetailCloseButtonState::Up;
	std::string m_closeLabel;
	UnsignedInt m_elapsedMs = 0;
};

class RetailClockMotion
{
public:
	void reset();
	void setVisible(bool visible);
	void setElapsedSeconds(UnsignedInt seconds);
	void advance(AptPlayer &player, UnsignedInt elapsedMs);

	bool isVisible() const { return m_visible; }
	UnsignedInt elapsedSeconds() const { return m_seconds; }
	UnsignedInt uiElapsedMs() const { return m_uiElapsedMs; }
	char digitFor(std::string_view instance) const;

private:
	bool m_visible = false;
	UnsignedInt m_seconds = 0;
	UnsignedInt m_uiElapsedMs = 0;
	std::array<char, 5> m_digits = {'0', '0', ':', '0', '0'};
};
