#include "GameClient/RetailQuitMenuMotion.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{
	enum { FadeIn, Up, Over, Down, Out, FadeInDisabled };

	AptPlace quitPlace(Int depth, Int character, const char *name)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.flags = 2u | 4u | 32u;
		return p;
	}

	void quitAdd(AptFrame &frame, const AptPlace &p)
	{
		frame.order.push_back(static_cast<Int>(frame.places.size()));
		frame.places.push_back(p);
	}

	void quitStop(AptFrame &frame)
	{
		AptAction action;
		action.kind = AptAction::Kind::Stop;
		frame.actions.push_back(action);
	}

	AptTimeline quitClip(std::vector<AptFrame> frames, const std::vector<std::pair<std::string, Int>> &labels)
	{
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
		timeline.setMovieName("quitmenu");
		return timeline;
	}

	std::vector<AptFrame> stoppedFrames(size_t count)
	{
		std::vector<AptFrame> frames(count);
		for (AptFrame &frame : frames)
			quitStop(frame);
		return frames;
	}

	struct QuitMenu
	{
		AptTimeline button;
		AptTimeline popupButton;
		AptTimeline popup;
		AptTimeline nav;
		AptTimeline backdrop;
		AptTimeline root;
		std::unique_ptr<AptPlayer> player;
		RetailQuitMenuMotion motion;

		QuitMenu()
		{
			button = quitClip(stoppedFrames(6), {{"__fadein", FadeIn}, {"_up", Up}, {"_over", Over}, {"_down", Down},
				{"_out", Out}, {"_fadeinDisabled", FadeInDisabled}});
			popupButton = quitClip(stoppedFrames(6), {{"_reveal", 0}, {"_up", Up}, {"_over", Over}, {"_down", Down},
				{"_release", Out}, {"_rollOut", Out}, {"_disabled", FadeInDisabled}});

			std::vector<AptFrame> navFrames = stoppedFrames(1);
			quitAdd(navFrames[0], quitPlace(1, 5, "Yes"));
			quitAdd(navFrames[0], quitPlace(2, 5, "No"));
			nav = quitClip(std::move(navFrames), {});

			std::vector<AptFrame> popupFrames = stoppedFrames(3);
			quitAdd(popupFrames[1], quitPlace(1, 4, "navSearching"));
			popup = quitClip(std::move(popupFrames), {{"_open", 1}, {"_close", 2}});

			backdrop = quitClip(stoppedFrames(3), {{"_open", 1}, {"_close", 2}});

			std::vector<AptFrame> rootFrames(5);
			Int depth = 1;
			for (const RetailQuitMenuButton &entry : RetailQuitMenuMotion::Buttons)
				quitAdd(rootFrames[0], quitPlace(depth++, 1, entry.path.data()));
			quitAdd(rootFrames[0], quitPlace(depth++, 3, "backdrop"));
			quitAdd(rootFrames[0], quitPlace(depth++, 2, "popup"));
			quitStop(rootFrames[2]);
			quitStop(rootFrames[4]);
			root = quitClip(std::move(rootFrames), {{"_close", 3}});

			player = std::make_unique<AptPlayer>(root, [this](Int character) -> const AptTimeline * {
				switch (character)
				{
					case 1: return &button;
					case 2: return &popup;
					case 3: return &backdrop;
					case 4: return &nav;
					case 5: return &popupButton;
					default: return nullptr;
				}
			});
			motion.attach(player.get());
		}

		static RetailButtonBox bounds(std::string_view path)
		{
			Real top = 0.0f;
			for (const RetailQuitMenuButton &entry : RetailQuitMenuMotion::Buttons)
			{
				if (entry.path == path)
					return {0.0f, top, 100.0f, top + 40.0f};
				top += 50.0f;
			}
			if (path == RetailQuitMenuMotion::Yes)
				return {0.0f, 400.0f, 100.0f, 440.0f};
			if (path == RetailQuitMenuMotion::No)
				return {200.0f, 400.0f, 300.0f, 440.0f};
			return {};
		}

		void tick()
		{
			player->step();
			motion.update(bounds);
			player->step();
		}

		Int frame(std::string_view path) const { return player->frameOf(path); }
	};
}

TEST(RetailQuitMenuMotion, UnavailableButtonsFadeInDisabledAndHoverPlaysOverThenOut)
{
	QuitMenu menu;
	menu.motion.setAvailable(RetailQuitMenuChoice::Restart, false);
	menu.tick();
	EXPECT_EQ(menu.frame("Restart"), FadeInDisabled);
	EXPECT_EQ(menu.frame("Save"), FadeIn);

	menu.motion.setPointer(10, 60);
	menu.tick();
	EXPECT_EQ(menu.motion.hovered(), "Save");
	EXPECT_EQ(menu.frame("Save"), Over);

	menu.motion.setPointer(500, 500);
	menu.tick();
	EXPECT_EQ(menu.frame("Save"), Out);
}

TEST(RetailQuitMenuMotion, ConfirmingOpensThePopupAndOnlyItsButtonsReact)
{
	QuitMenu menu;
	menu.tick();
	menu.motion.openConfirm(RetailQuitMenuConfirm::Leave);
	menu.tick();
	EXPECT_EQ(menu.frame("popup"), 1);
	EXPECT_EQ(menu.frame("backdrop"), 1);
	EXPECT_EQ(menu.motion.buttonAt(10, 10, QuitMenu::bounds), "");
	EXPECT_EQ(menu.motion.buttonAt(10, 410, QuitMenu::bounds), RetailQuitMenuMotion::Yes);

	menu.motion.setPointer(210, 410);
	menu.tick();
	EXPECT_EQ(menu.motion.hovered(), RetailQuitMenuMotion::No);

	menu.motion.closeConfirm();
	menu.tick();
	EXPECT_EQ(menu.frame("popup"), 2);
	EXPECT_EQ(menu.motion.buttonAt(10, 10, QuitMenu::bounds), "Options");
}

TEST(RetailQuitMenuMotion, ClosingFinishesOnlyAfterTheCloseSegmentStops)
{
	QuitMenu menu;
	menu.tick();
	EXPECT_FALSE(menu.motion.finished());

	menu.motion.close();
	EXPECT_TRUE(menu.motion.closing());
	EXPECT_FALSE(menu.motion.finished());
	menu.player->step();
	menu.player->step();
	EXPECT_EQ(menu.frame(""), 4);
	EXPECT_TRUE(menu.motion.finished());
}

TEST(RetailQuitMenuMotion, HitAreaMatchesRestOnUpOverAndDownForEveryButtonAndPopup)
{
	constexpr Int HitButton = 12;
	constexpr Int ButtonDepth = 19;

	auto placeAt = [](Int depth, Int character, const char *name, Real tx, Real ty) {
		AptPlace p = quitPlace(depth, character, name);
		p.translate[0] = tx;
		p.translate[1] = ty;
		return p;
	};

	auto makeButtonTimeline = [&](const std::vector<std::pair<std::string, Int>> &labels) {
		std::vector<AptFrame> frames(6);
		quitAdd(frames[Up], quitPlace(ButtonDepth, HitButton, "TheButton"));
		quitStop(frames[Up]);
		quitStop(frames[Over]);
		frames[Down].removals.push_back(ButtonDepth);
		frames[Down].order.push_back(~0);
		quitStop(frames[Down]);
		quitStop(frames[Out]);
		quitStop(frames[FadeInDisabled]);
		return quitClip(std::move(frames), labels);
	};

	AptTimeline button = makeButtonTimeline({{"__fadein", FadeIn}, {"_up", Up}, {"_over", Over}, {"_down", Down},
		{"_out", Out}, {"_fadeinDisabled", FadeInDisabled}});
	AptTimeline popupButton = makeButtonTimeline({{"_reveal", FadeIn}, {"_up", Up}, {"_over", Over}, {"_down", Down},
		{"_release", Out}, {"_rollOut", Out}, {"_disabled", FadeInDisabled}});

	std::vector<AptFrame> navFrames = stoppedFrames(1);
	quitAdd(navFrames[0], placeAt(1, 5, "Yes", 350.0f, 420.0f));
	quitAdd(navFrames[0], placeAt(2, 5, "No", 550.0f, 420.0f));
	AptTimeline nav = quitClip(std::move(navFrames), {});

	std::vector<AptFrame> popupFrames = stoppedFrames(3);
	quitAdd(popupFrames[1], quitPlace(1, 4, "navSearching"));
	AptTimeline popup = quitClip(std::move(popupFrames), {{"_open", 1}, {"_close", 2}});

	AptTimeline backdrop = quitClip(stoppedFrames(3), {{"_open", 1}, {"_close", 2}});

	std::vector<AptFrame> rootFrames(5);
	Int depth = 1;
	Real y = 200.0f;
	for (const RetailQuitMenuButton &entry : RetailQuitMenuMotion::Buttons)
	{
		quitAdd(rootFrames[0], placeAt(depth++, 1, entry.path.data(), 400.0f, y));
		y += 56.0f;
	}
	quitAdd(rootFrames[0], quitPlace(depth++, 3, "backdrop"));
	quitAdd(rootFrames[0], quitPlace(depth++, 2, "popup"));
	quitStop(rootFrames[2]);
	quitStop(rootFrames[4]);
	AptTimeline root = quitClip(std::move(rootFrames), {{"_close", 3}});

	AptPlayer player(root, [&](Int character) -> const AptTimeline * {
		switch (character)
		{
			case 1: return &button;
			case 2: return &popup;
			case 3: return &backdrop;
			case 4: return &nav;
			case 5: return &popupButton;
			default: return nullptr;
		}
	});
	player.step();
	player.step();

	const auto shape = [](const AptResolved &p) -> std::optional<RetailButtonBox> {
		if (p.character != HitButton)
			return std::nullopt;
		return RetailButtonBox{p.translate[0], p.translate[1], p.translate[0] + 220.0f, p.translate[1] + 40.0f};
	};

	const auto checkButton = [&](std::string_view path) {
		const RetailButtonBox rest = RetailButtonSet::hitArea(player, path, shape);
		ASSERT_TRUE(rest.valid()) << path;
		for (std::string_view label : {"_up", "_over", "_down"})
		{
			player.play(path, label);
			player.step();
			const RetailButtonBox box = RetailButtonSet::hitArea(player, path, shape);
			EXPECT_TRUE(box.valid()) << path << " on " << label;
			EXPECT_FLOAT_EQ(box.left, rest.left) << path << " on " << label;
			EXPECT_FLOAT_EQ(box.top, rest.top) << path << " on " << label;
			EXPECT_FLOAT_EQ(box.right, rest.right) << path << " on " << label;
			EXPECT_FLOAT_EQ(box.bottom, rest.bottom) << path << " on " << label;
		}
	};

	for (const RetailQuitMenuButton &entry : RetailQuitMenuMotion::Buttons)
		checkButton(entry.path);

	player.play("popup", "_open");
	player.step();
	player.step();
	checkButton(RetailQuitMenuMotion::Yes);
	checkButton(RetailQuitMenuMotion::No);
}
