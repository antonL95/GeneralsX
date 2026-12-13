#pragma once

#include "GameClient/AptScene.h"
#include "GameClient/RetailShellFrameMotion.h"
#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

#include <cstdint>
#include <functional>
#include <memory>

class RetailShellFrame
{
public:
	RetailShellFrame();
	~RetailShellFrame();

	static std::shared_ptr<RetailShellFrame> shared();

	void show(RetailShellScreen screen, const UnicodeString &pageTitle);
	void update();
	void open(RetailShellScreen screen, bool reshow = false);
	void advance(UnsignedInt elapsedMs);
	void close(std::function<void()> onClosed) { m_motion.close(std::move(onClosed)); }
	void draw(Int width, Int height) const;
	bool valid() const { return m_motion.hasTitlePlayer() || m_motion.hasBottomPlayer(); }
	const RetailShellFrameMotion &motion() const { return m_motion; }
	AptScene *screenScene() { return m_screenScene.get(); }
	AptPlayer *screenPlayer() { return m_motion.screenPlayer(); }

private:
	void ensureBottomLoaded();
	void loadTitleFor(RetailShellScreen screen);

	std::unique_ptr<AptScene> m_titleScene;
	std::unique_ptr<AptScene> m_bottomScene;
	std::unique_ptr<AptScene> m_screenScene;
	RetailShellScreen m_titleLoadedFor = RetailShellScreen::None;
	RetailShellFrameMotion m_motion;
	UnicodeString m_pageTitle;
	uint64_t m_clockTick = 0;
};
