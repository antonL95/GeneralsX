#pragma once

#include "GameClient/AptScene.h"
#include "GameClient/RetailShellFrameMotion.h"
#include "Lib/BaseType.h"

#include <functional>
#include <memory>

class UnicodeString;

class RetailShellFrame
{
public:
	RetailShellFrame();
	~RetailShellFrame();

	void open(RetailShellScreen screen, bool reshow = false);
	void close(std::function<void()> onClosed = {});
	void advance(UnsignedInt elapsedMs);
	void draw(Int width, Int height, const UnicodeString &pageTitle) const;
	bool valid() const { return m_motion.hasTitlePlayer() || m_motion.hasBottomPlayer(); }
	const RetailShellFrameMotion &motion() const { return m_motion; }

private:
	void ensureBottomLoaded();
	void loadTitleFor(RetailShellScreen screen);

	std::unique_ptr<AptScene> m_titleScene;
	std::unique_ptr<AptScene> m_bottomScene;
	std::unique_ptr<AptScene> m_screenScene;
	RetailShellScreen m_titleLoadedFor = RetailShellScreen::None;
	RetailShellFrameMotion m_motion;
	mutable UnicodeString m_pageTitle;
};
