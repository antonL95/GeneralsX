#pragma once

#include "GameClient/AptPlayer.h"
#include "GameClient/UiMotion.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

enum class RetailShellScreen
{
	None,
	MainMenu,
	Skirmish,
	Options,
	SaveLoad,
	LoadScreen,
	CampaignMenu,
};

struct RetailShellLayout
{
	Real scale = 1.0f;
	Real centerX = 0.0f;
	Real bottomY = 0.0f;
};

struct RetailStageFit
{
	Real sx = 1.0f;
	Real sy = 1.0f;
};

class RetailShellFrameMotion
{
public:
	static RetailShellLayout computeLayout(Int width, Int height);
	static RetailStageFit screenStage(Int width, Int height);
	static std::string_view screenName(RetailShellScreen screen);
	static std::string_view movieName(RetailShellScreen screen);
	static bool isTitlePlacement(std::string_view instancePath);
	static bool isTitleBandPlacement(std::string_view instancePath, std::string_view depthPath);
	static bool isBottomPlacement(std::string_view instancePath);
	static bool isTitleTextPath(std::string_view instancePath);
	static bool drawsShellFrame(RetailShellScreen screen);

	void attachTitlePlayer(std::unique_ptr<AptPlayer> player, std::string screen, std::string movie);
	void attachBottomPlayer(std::unique_ptr<AptPlayer> player);
	void attachScreenPlayer(RetailShellScreen screen, std::unique_ptr<AptPlayer> player);
	void clear();

	bool hasTitlePlayer() const { return m_titlePlayer != nullptr; }
	bool hasBottomPlayer() const { return m_bottomPlayer != nullptr; }
	bool hasScreenPlayer() const { return m_screenPlayer != nullptr; }
	const AptPlayer *titlePlayer() const { return m_titlePlayer.get(); }
	const AptPlayer *bottomPlayer() const { return m_bottomPlayer.get(); }
	const AptPlayer *screenPlayer() const { return m_screenPlayer.get(); }
	AptPlayer *screenPlayer() { return m_screenPlayer.get(); }
	RetailShellScreen activeScreen() const { return m_screen; }
	bool isOpen() const { return m_open; }
	bool isClosing() const { return m_closing; }
	Real fallbackOpacity() const { return m_fallbackOpacity; }
	const std::string &background() const { return m_background; }

	RetailShellScreen request(RetailShellScreen desired);
	void open(RetailShellScreen screen, bool reshow = false);
	void close(std::function<void()> onClosed = {});
	void advance(UnsignedInt elapsedMs);
	std::vector<AptAction> takeEvents();

private:
	void trigger(AptPlayer *player, std::string_view screen, std::string_view element, UiMotionEvent event, std::string_view fallbackLabel);
	void installHook(AptPlayer *player);

	std::unique_ptr<AptPlayer> m_titlePlayer;
	std::string m_titleScreen = "skirmish";
	std::string m_titleMovie = "skirmish";
	std::unique_ptr<AptPlayer> m_bottomPlayer;
	std::unique_ptr<AptPlayer> m_screenPlayer;
	RetailShellScreen m_screen = RetailShellScreen::None;
	bool m_open = false;
	bool m_closing = false;
	Real m_fallbackOpacity = 0.0f;
	std::function<void()> m_onClosed;
	std::string m_background;
};
