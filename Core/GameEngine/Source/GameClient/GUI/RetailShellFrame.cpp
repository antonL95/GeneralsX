#include "PreRTS.h"

#include "GameClient/RetailShellFrame.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "GameClient/UiClock.h"
#include "GameClient/RetailMenuPainter.h"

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
	const AptScene rest(scene->valid() ? titleMovieAsset(screen) : "Skirmish");
	AptScene::Text field{};
	rest.draw([](const std::string &path) { return RetailMenuPainter::childOf(path, "_root.Title.Title_Text"); },
		[&](const std::string &, const AptScene::Text &label) {
			if (label.value == "$PAGETITLE")
				field = label;
		});
	const Coord2D anchor = rest.position("_root.Title.Title_Text", {0.0f, 0.0f});
	scene->setContent("Title/Title_Text", [this, field, anchor](const AptResolved &placement, Real x, Real y, Real scale) {
		const Real alpha = std::clamp(placement.mul[3], 0.0f, 1.0f);
		if (alpha <= 0.0f || !field.box.valid())
			return;
		const Real dx = x / scale + placement.translate[0] - anchor.x;
		const Real dy = y / scale + placement.translate[1] - anchor.y;
		const AptScene::Box box{field.box.left + dx, field.box.top + dy, field.box.right + dx, field.box.bottom + dy};
		const RetailMenuPainter::Painter painter(scale, scale);
		painter.text(m_pageTitle, box, field.size, GameMakeColor(179, 203, 213, Int(alpha * 255.0f + 0.5f)),
			field.font.c_str(), field.alignment == 2, FALSE, GameMakeColor(0, 0, 0, Int(alpha * 230.0f + 0.5f)));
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
	if (!RetailShellFrameMotion::drawsShellFrame(m_motion.activeScreen()))
		return;
	const RetailShellTileLayout layout = RetailShellFrameMotion::computeLayout(width, height);
	const auto sideAnchor = [](const AptResolved &p) {
		const Int side = RetailShellFrameMotion::sideOf(p.translate[0]);
		return side < 0 ? RetailShellAnchor::Left : (side > 0 ? RetailShellAnchor::Right : RetailShellAnchor::Tiled);
	};
	const auto drawRuns = [&](const AptScene &scene, const AptPlayer &player, Real y,
		const std::function<std::optional<RetailShellAnchor>(const AptResolved &)> &anchorOf) {
		for (const RetailShellRun &run : RetailShellFrameMotion::anchorRuns(player.displayList(), anchorOf))
		{
			const auto inRun = [&run](const AptResolved &p) -> Bool {
				return std::find(run.depthPaths.begin(), run.depthPaths.end(), p.depthPath) != run.depthPaths.end();
			};
			const auto drawAt = [&](Real x) {
				scene.drawPlayer(player, x, y, layout.scale, layout.scale, 1.0f, inRun);
			};
			if (run.anchor == RetailShellAnchor::Tiled)
			{
				for (Int tile = layout.firstTile; tile <= layout.lastTile; ++tile)
					drawAt(layout.centerX + tile * layout.tileWidth);
			}
			else if (run.anchor == RetailShellAnchor::Once)
				drawAt(layout.centerX);
			else
				drawAt(RetailShellFrameMotion::sideOriginX(layout, run.anchor == RetailShellAnchor::Left ? -1 : 1, width));
		}
	};
	if (m_titleScene && m_motion.titlePlayer())
	{
		drawRuns(*m_titleScene, *m_motion.titlePlayer(), layout.topY, [&](const AptResolved &p) -> std::optional<RetailShellAnchor> {
			if (RetailShellFrameMotion::isTitleBandPlacement(p.instancePath, p.depthPath))
				return sideAnchor(p);
			if (RetailShellFrameMotion::isTitlePlacement(p.instancePath) && !RetailShellFrameMotion::isTitleTextPath(p.instancePath))
				return RetailShellAnchor::Once;
			return std::nullopt;
		});
	}
	if (m_bottomScene && m_motion.bottomPlayer())
	{
		drawRuns(*m_bottomScene, *m_motion.bottomPlayer(), layout.bottomY, [&](const AptResolved &p) -> std::optional<RetailShellAnchor> {
			if (RetailShellFrameMotion::isBottomPlacement(p.instancePath))
				return sideAnchor(p);
			return std::nullopt;
		});
	}
}
