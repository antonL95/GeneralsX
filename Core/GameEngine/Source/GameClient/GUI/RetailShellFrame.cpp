#include "PreRTS.h"

#include "GameClient/RetailShellFrame.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/UiClock.h"

#include <algorithm>
#include <string>

namespace
{
	const char *titleMovieAsset(RetailShellScreen screen)
	{
		switch (screen)
		{
			case RetailShellScreen::Options: return "Options";
			case RetailShellScreen::SaveLoad: return "SaveLoad";
			case RetailShellScreen::LoadScreen: return "LoadScreen";
			case RetailShellScreen::CampaignMenu: return "CampaignMenu";
			default: return "Skirmish";
		}
	}

	const char *screenMovieAsset(RetailShellScreen screen)
	{
		switch (screen)
		{
			case RetailShellScreen::MainMenu: return "MainMenu";
			case RetailShellScreen::Skirmish: return "Skirmish";
			case RetailShellScreen::Options: return "Options";
			case RetailShellScreen::SaveLoad: return "SaveLoad";
			case RetailShellScreen::LoadScreen: return "LoadScreen";
			case RetailShellScreen::CampaignMenu: return "CampaignMenu";
			default: return nullptr;
		}
	}

	std::string titleScreenKey(RetailShellScreen screen)
	{
		switch (screen)
		{
			case RetailShellScreen::Options: return "options";
			case RetailShellScreen::SaveLoad: return "saveload";
			case RetailShellScreen::LoadScreen: return "loadscreen";
			case RetailShellScreen::CampaignMenu: return "campaignmenu";
			default: return "skirmish";
		}
	}
}

RetailShellFrame::RetailShellFrame() = default;
RetailShellFrame::~RetailShellFrame() = default;

void RetailShellFrame::ensureBottomLoaded()
{
	if (m_bottomScene)
		return;
	auto scene = std::make_unique<AptScene>("Skirmish", AptScene::PlayerMovie{});
	if (!scene->valid())
		return;
	auto player = scene->createPlayer();
	if (!player)
		return;
	m_bottomScene = std::move(scene);
	m_motion.attachBottomPlayer(std::move(player));
}

void RetailShellFrame::loadTitleFor(RetailShellScreen screen)
{
	const std::string key = titleScreenKey(screen);
	if (m_titleScene && m_titleLoadedFor == screen)
		return;
	auto scene = std::make_unique<AptScene>(titleMovieAsset(screen), AptScene::PlayerMovie{});
	if (!scene->valid())
		scene = std::make_unique<AptScene>("Skirmish", AptScene::PlayerMovie{});
	if (!scene->valid())
	{
		m_titleScene.reset();
		m_motion.attachTitlePlayer(nullptr, key, key);
		return;
	}
	auto player = scene->createPlayer();
	if (!player)
	{
		m_titleScene.reset();
		m_motion.attachTitlePlayer(nullptr, key, key);
		return;
	}
	scene->setContent("Title/Title_Text", [this](const AptResolved &placement, Real x, Real y, Real scale) {
		if (m_pageTitle.isEmpty())
			return;
		const Real alpha = std::clamp(placement.mul[3], 0.0f, 1.0f);
		if (alpha <= 0.01f)
			return;
		GameFont *font = TheFontLibrary->getFontPixels("Omnia LT Std", std::max(1, Int(30.0f * scale + 0.5f)), FALSE);
		if (!font)
			font = TheFontLibrary->getFontPixels("Albertus MT", std::max(1, Int(30.0f * scale + 0.5f)), FALSE);
		if (!font)
			return;
		DisplayString *ds = TheDisplayStringManager->newDisplayString();
		if (!ds)
			return;
		ds->setFont(font);
		ds->setText(m_pageTitle);
		Int textW = 0, textH = 0;
		ds->getSize(&textW, &textH);
		const Real centerX = x + placement.translate[0] * scale;
		const Real topY = y + (placement.translate[1] + 18.0f) * scale;
		const Real boxH = 60.0f * scale;
		const Int drawX = Int(centerX - textW * 0.5f + 0.5f);
		const Int drawY = Int(topY + std::max(0.0f, (boxH - textH) * 0.5f) + 0.5f);
		const Int a = static_cast<Int>(alpha * 255.0f + 0.5f);
		const Int shadowA = static_cast<Int>(alpha * 230.0f + 0.5f);
		ds->draw(drawX, drawY, GameMakeColor(179, 203, 213, a), GameMakeColor(0, 0, 0, shadowA));
		TheDisplayStringManager->freeDisplayString(ds);
	});
	m_titleScene = std::move(scene);
	m_titleLoadedFor = screen;
	m_motion.attachTitlePlayer(std::move(player), key, key);
}

void RetailShellFrame::open(RetailShellScreen screen, bool reshow)
{
	ensureBottomLoaded();
	loadTitleFor(screen);
	m_screenScene.reset();
	if (const char *asset = screenMovieAsset(screen))
	{
		auto scene = std::make_unique<AptScene>(asset, AptScene::PlayerMovie{});
		if (scene->valid())
		{
			if (auto player = scene->createPlayer())
			{
				m_screenScene = std::move(scene);
				m_motion.attachScreenPlayer(screen, std::move(player));
			}
			else
				m_motion.attachScreenPlayer(screen, nullptr);
		}
		else
			m_motion.attachScreenPlayer(screen, nullptr);
	}
	else
	{
		m_motion.attachScreenPlayer(screen, nullptr);
	}
	m_motion.open(screen, reshow);
}

std::shared_ptr<RetailShellFrame> RetailShellFrame::shared()
{
	static std::weak_ptr<RetailShellFrame> current;
	std::shared_ptr<RetailShellFrame> frame = current.lock();
	if (!frame)
	{
		frame = std::make_shared<RetailShellFrame>();
		current = frame;
	}
	return frame;
}

void RetailShellFrame::show(RetailShellScreen screen, const UnicodeString &pageTitle)
{
	const RetailShellScreen previous = m_motion.activeScreen();
	const RetailShellScreen next = m_motion.request(screen);
	if (next != RetailShellScreen::None)
		open(next, next == RetailShellScreen::MainMenu && previous != RetailShellScreen::None);
	if (m_motion.activeScreen() == screen && !m_motion.isClosing())
		m_pageTitle = pageTitle;
}

void RetailShellFrame::update()
{
	const uint64_t tick = UiClock::instance().tickCount();
	if (tick == m_clockTick)
		return;
	m_clockTick = tick;
	advance(UiClock::instance().elapsedSinceLastTick());
}

void RetailShellFrame::advance(UnsignedInt elapsedMs)
{
	m_motion.advance(elapsedMs);
	for (const AptAction &event : m_motion.takeEvents())
	{
		if (event.kind == AptAction::Kind::Sound && !event.name.empty() && TheAudio)
		{
			AudioEventRTS sound(event.name.c_str());
			TheAudio->addAudioEvent(&sound);
		}
	}
}

void RetailShellFrame::draw(Int width, Int height) const
{
	const RetailShellTileLayout layout = RetailShellFrameMotion::computeLayout(width, height);
	if (m_titleScene && m_motion.titlePlayer())
	{
		for (Int tile = layout.firstTile; tile <= layout.lastTile; ++tile)
		{
			if (tile == 0)
				continue;
			const Real tileX = layout.centerX + tile * layout.tileWidth;
			m_titleScene->drawPlayer(*m_motion.titlePlayer(), tileX, layout.topY, layout.scale, layout.scale, 1.0f,
				[](const AptResolved &p) -> Bool {
					return RetailShellFrameMotion::isTitleBandPlacement(p.instancePath, p.depthPath);
				});
		}
		m_titleScene->drawPlayer(*m_motion.titlePlayer(), layout.centerX, layout.topY, layout.scale, layout.scale, 1.0f,
			[](const AptResolved &p) -> Bool {
				return RetailShellFrameMotion::isTitlePlacement(p.instancePath) &&
					!RetailShellFrameMotion::isTitleTextPath(p.instancePath);
			});
	}
	if (m_bottomScene && m_motion.bottomPlayer())
	{
		for (Int tile = layout.firstTile; tile <= layout.lastTile; ++tile)
		{
			const Real tileX = layout.centerX + tile * layout.tileWidth;
			m_bottomScene->drawPlayer(*m_motion.bottomPlayer(), tileX, layout.bottomY, layout.scale, layout.scale, 1.0f,
				[](const AptResolved &p) -> Bool {
					return RetailShellFrameMotion::isBottomPlacement(p.instancePath);
				});
		}
	}
}
