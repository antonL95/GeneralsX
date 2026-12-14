#include "GameClient/RetailShellFrameMotion.h"

#include "GameClient/UiMotionHandlers.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr Real kStageWidth = 1024.0f;
	constexpr Real kStageHeight = 768.0f;
	constexpr Real kFallbackDurationMs = 330.0f;

	bool matchesPrefix(std::string_view path, std::string_view prefix)
	{
		return path == prefix || (path.size() > prefix.size() && path.starts_with(prefix) && path[prefix.size()] == '/');
	}
}

RetailShellTileLayout RetailShellFrameMotion::computeLayout(Int width, Int height)
{
	RetailShellTileLayout layout;
	if (width <= 0 || height <= 0)
		return layout;
	const Real sx = static_cast<Real>(width) / kStageWidth;
	const Real sy = static_cast<Real>(height) / kStageHeight;
	layout.scale = std::min(sx, sy);
	if (layout.scale <= 0.0f)
		layout.scale = 1.0f;
	layout.tileWidth = kStageWidth * layout.scale;
	layout.centerX = (static_cast<Real>(width) - layout.tileWidth) * 0.5f;
	layout.topY = 0.0f;
	layout.bottomY = static_cast<Real>(height) - kStageHeight * layout.scale;
	if (layout.centerX > 0.5f && layout.tileWidth > 0.5f)
	{
		const Int sideTiles = static_cast<Int>(std::ceil(layout.centerX / layout.tileWidth));
		layout.firstTile = -sideTiles;
		layout.lastTile = sideTiles;
	}
	return layout;
}

RetailStageFit RetailShellFrameMotion::screenStage(Int width, Int height)
{
	if (width <= 0 || height <= 0)
		return {};
	return {static_cast<Real>(width) / kStageWidth, static_cast<Real>(height) / kStageHeight};
}

Int RetailShellFrameMotion::sideOf(Real stageX)
{
	if (stageX < kStageWidth * 0.25f)
		return -1;
	return stageX > kStageWidth * 0.75f ? 1 : 0;
}

Real RetailShellFrameMotion::sideOriginX(const RetailShellTileLayout &layout, Int side, Int width)
{
	return side < 0 ? 0.0f : static_cast<Real>(width) - layout.tileWidth;
}

std::vector<RetailShellRun> RetailShellFrameMotion::anchorRuns(const std::vector<AptResolved> &placements,
	const std::function<std::optional<RetailShellAnchor>(const AptResolved &)> &anchorOf)
{
	std::vector<RetailShellRun> runs;
	for (const AptResolved &placement : placements)
	{
		const std::optional<RetailShellAnchor> anchor = anchorOf(placement);
		if (!anchor)
			continue;
		if (runs.empty() || runs.back().anchor != *anchor)
			runs.push_back({*anchor, {}});
		runs.back().depthPaths.push_back(placement.depthPath);
	}
	return runs;
}

std::string_view RetailShellFrameMotion::screenName(RetailShellScreen screen)
{
	switch (screen)
	{
		case RetailShellScreen::MainMenu: return "mainmenu";
		case RetailShellScreen::Skirmish: return "skirmish";
		case RetailShellScreen::Options: return "options";
		case RetailShellScreen::SaveLoad: return "saveload";
		case RetailShellScreen::LoadScreen: return "loadscreen";
		case RetailShellScreen::CampaignMenu: return "campaignmenu";
		default: return {};
	}
}

std::string_view RetailShellFrameMotion::movieName(RetailShellScreen screen)
{
	return screenName(screen);
}

bool RetailShellFrameMotion::isTitlePlacement(std::string_view instancePath)
{
	return matchesPrefix(instancePath, "Title");
}

bool RetailShellFrameMotion::isTitleBandPlacement(std::string_view instancePath, std::string_view depthPath)
{
	if (!isTitlePlacement(instancePath))
		return false;
	const size_t slash = depthPath.find('/');
	if (slash == std::string_view::npos)
		return false;
	const std::string_view rest = depthPath.substr(slash + 1);
	return rest == "1" || rest.starts_with("1/");
}

bool RetailShellFrameMotion::isBottomPlacement(std::string_view instancePath)
{
	return matchesPrefix(instancePath, "patternShell");
}

bool RetailShellFrameMotion::drawsShellFrame(RetailShellScreen screen)
{
	return screen != RetailShellScreen::MainMenu;
}

bool RetailShellFrameMotion::isTitleTextPath(std::string_view instancePath)
{
	return instancePath == "Title/Title_Text/Text";
}

void RetailShellFrameMotion::installHook(AptPlayer *player)
{
	if (!player)
		return;
	player->setScriptedHook(UiMotionHandlers::hookFor([](std::string_view) {
		UiMotionState state;
		state.selected = true;
		return state;
	}));
}

void RetailShellFrameMotion::attachTitlePlayer(std::unique_ptr<AptPlayer> player, std::string screen, std::string movie)
{
	m_titlePlayer = std::move(player);
	m_titleScreen = std::move(screen);
	m_titleMovie = std::move(movie);
	installHook(m_titlePlayer.get());
}

void RetailShellFrameMotion::attachBottomPlayer(std::unique_ptr<AptPlayer> player)
{
	m_bottomPlayer = std::move(player);
	installHook(m_bottomPlayer.get());
}

void RetailShellFrameMotion::attachScreenPlayer(RetailShellScreen screen, std::unique_ptr<AptPlayer> player)
{
	m_screen = screen;
	m_screenPlayer = std::move(player);
	installHook(m_screenPlayer.get());
}

void RetailShellFrameMotion::clear()
{
	m_titlePlayer.reset();
	m_bottomPlayer.reset();
	m_screenPlayer.reset();
	m_screen = RetailShellScreen::None;
	m_open = false;
	m_closing = false;
	m_fallbackOpacity = 0.0f;
	m_onClosed = {};
}

void RetailShellFrameMotion::trigger(AptPlayer *player, std::string_view screen, std::string_view element, UiMotionEvent event, std::string_view fallbackLabel)
{
	if (!player)
		return;
	const size_t colon = element.find(':');
	const std::string_view path = colon == std::string_view::npos ? std::string_view{} : element.substr(colon + 1);
	const std::string_view target = path == "." ? std::string_view{} : path;
	if (const UiMotionTrigger *found = UiMotion::instance().find(screen, element, event))
	{
		player->play(target, found->label);
		return;
	}
	if (!fallbackLabel.empty())
		player->play(target, fallbackLabel);
}

RetailShellScreen RetailShellFrameMotion::request(RetailShellScreen desired)
{
	if (desired == m_screen)
		return m_closing || !m_open ? desired : RetailShellScreen::None;
	if (!m_open)
		return desired;
	if (!m_closing)
		close();
	return RetailShellScreen::None;
}

void RetailShellFrameMotion::open(RetailShellScreen screen, bool reshow)
{
	m_screen = screen;
	m_background = screen == RetailShellScreen::MainMenu ? "fadein" : "off";
	m_open = true;
	m_closing = false;
	m_onClosed = {};
	if (!m_titlePlayer && !m_bottomPlayer && !m_screenPlayer)
		m_fallbackOpacity = 0.0f;
	else
		m_fallbackOpacity = 1.0f;

	if (m_titlePlayer)
	{
		m_titlePlayer->placeAtRest("Title");
		const std::string element = m_titleMovie + ":Title";
		trigger(m_titlePlayer.get(), m_titleScreen, element, UiMotionEvent::Open, "_open");
	}
	if (m_bottomPlayer)
	{
		m_bottomPlayer->placeAtRest("patternShell");
		trigger(m_bottomPlayer.get(), "skirmish", "skirmish:patternShell", UiMotionEvent::Open, "_open");
	}
	if (m_screenPlayer)
	{
		const std::string_view name = screenName(screen);
		const std::string rootElement = std::string(name) + ":.";
		if (screen == RetailShellScreen::MainMenu)
		{
			if (reshow)
				m_screenPlayer->play("", "_reshow");
			else
				trigger(m_screenPlayer.get(), name, rootElement, UiMotionEvent::Show, "_show");
		}
		else if (screen == RetailShellScreen::LoadScreen)
		{
			m_screenPlayer->play("", "_internetAdv");
		}
		else
		{
			trigger(m_screenPlayer.get(), name, rootElement, UiMotionEvent::Open, "_open");
		}
	}
	for (AptPlayer *player : {m_titlePlayer.get(), m_bottomPlayer.get(), m_screenPlayer.get()})
		if (player)
			player->step();
}

void RetailShellFrameMotion::close(std::function<void()> onClosed)
{
	m_closing = true;
	m_onClosed = std::move(onClosed);
	if (m_titlePlayer)
	{
		const std::string element = m_titleMovie + ":Title";
		trigger(m_titlePlayer.get(), m_titleScreen, element, UiMotionEvent::Close, "_close");
	}
	if (m_bottomPlayer)
		trigger(m_bottomPlayer.get(), "skirmish", "skirmish:patternShell", UiMotionEvent::Close, "_close");
	if (m_screenPlayer)
	{
		const std::string_view name = screenName(m_screen);
		const std::string rootElement = std::string(name) + ":.";
		trigger(m_screenPlayer.get(), name, rootElement, UiMotionEvent::Close, "_close");
	}
}

void RetailShellFrameMotion::advance(UnsignedInt elapsedMs)
{
	if (m_titlePlayer)
		m_titlePlayer->advance(elapsedMs);
	if (m_bottomPlayer)
		m_bottomPlayer->advance(elapsedMs);
	if (m_screenPlayer)
		m_screenPlayer->advance(elapsedMs);

	if (!m_titlePlayer && !m_bottomPlayer && !m_screenPlayer)
	{
		const Real delta = static_cast<Real>(elapsedMs) / kFallbackDurationMs;
		if (m_closing)
		{
			m_fallbackOpacity = std::max(0.0f, m_fallbackOpacity - delta);
			if (m_fallbackOpacity <= 0.0f)
			{
				m_open = false;
				m_closing = false;
				if (m_onClosed)
				{
					auto callback = std::move(m_onClosed);
					m_onClosed = {};
					callback();
				}
			}
		}
		else if (m_open)
		{
			m_fallbackOpacity = std::min(1.0f, m_fallbackOpacity + delta);
		}
		return;
	}

	if (m_closing)
	{
		const bool titleBusy = m_titlePlayer && m_titlePlayer->isPlaying("Title");
		const bool bottomBusy = m_bottomPlayer && m_bottomPlayer->isPlaying("patternShell");
		const bool rootBusy = m_screenPlayer && m_screenPlayer->isPlaying("");
		if (!titleBusy && !bottomBusy && !rootBusy)
		{
			m_open = false;
			m_closing = false;
			if (m_onClosed)
			{
				auto callback = std::move(m_onClosed);
				m_onClosed = {};
				callback();
			}
		}
	}
}

std::vector<AptAction> RetailShellFrameMotion::takeEvents()
{
	std::vector<AptAction> out;
	const auto append = [&](AptPlayer *player) {
		if (!player)
			return;
		auto events = player->takeEvents();
		out.insert(out.end(), std::make_move_iterator(events.begin()), std::make_move_iterator(events.end()));
	};
	append(m_titlePlayer.get());
	append(m_bottomPlayer.get());
	append(m_screenPlayer.get());
	for (const AptAction &event : out)
		if (event.kind == AptAction::Kind::EngineCall && event.name == "SetBackground")
			m_background = event.label;
	return out;
}
