#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Common/NameKeyGenerator.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/View.h"
#include "GameLogic/Object.h"

namespace
{
void pushKind(Mouse::SyntheticMouseKind kind, Real x, Real y)
{
	if (!TheMouse)
		return;
	Mouse::setTestTraceEnabled(TRUE);
	TheMouse->pushSyntheticEvent(kind, x, y);
}

void scheduleAfter(Int delay, std::function<void()> fn)
{
	if (delay <= 0)
	{
		fn();
		return;
	}
	RetailTestCommands::watchClientFrames([left = delay, action = std::move(fn)]() mutable {
		if (left-- > 0)
			return true;
		action();
		return false;
	});
}

void sdlMouseCommand(const RetailTestCommands::Context &ctx)
{
	if (!TheMouse)
		return;
	Mouse::setTestTraceEnabled(TRUE);
	const Real x = ctx.position.x;
	const Real y = ctx.position.y;
	const Int delay = ctx.ordinal;

	if (std::strcmp(ctx.argument, "click") == 0)
	{
		Int step = 0;
		Int wait = delay;
		RetailTestCommands::watchClientFrames([x, y, step, wait]() mutable {
			if (wait > 0)
			{
				--wait;
				return true;
			}
			if (step == 0)
			{
				pushKind(Mouse::SyntheticMouseKind::Move, x, y);
				step = 1;
				wait = 6;
				return true;
			}
			if (step == 1)
			{
				pushKind(Mouse::SyntheticMouseKind::Down, x, y);
				step = 2;
				wait = 6;
				return true;
			}
			pushKind(Mouse::SyntheticMouseKind::Up, x, y);
			return false;
		});
		return;
	}

	Mouse::SyntheticMouseKind kind = Mouse::SyntheticMouseKind::Move;
	if (std::strcmp(ctx.argument, "move") == 0)
		kind = Mouse::SyntheticMouseKind::Move;
	else if (std::strcmp(ctx.argument, "down") == 0)
		kind = Mouse::SyntheticMouseKind::Down;
	else if (std::strcmp(ctx.argument, "up") == 0)
		kind = Mouse::SyntheticMouseKind::Up;
	else if (std::strcmp(ctx.argument, "double") == 0)
		kind = Mouse::SyntheticMouseKind::DoubleClick;
	else
	{
		std::fprintf(stderr, "TEST sdl-mouse unknown kind=%s\n", ctx.argument);
		std::fflush(stderr);
		return;
	}

	scheduleAfter(delay, [kind, x, y]() { pushKind(kind, x, y); });
}

const char *windowNameOf(GameWindow *win)
{
	if (!win)
		return "none";
	const AsciiString &name = win->winGetInstanceData()->m_decoratedNameString;
	return name.isEmpty() ? "unnamed" : name.str();
}

void collectWindows(GameWindow *win, std::vector<GameWindow *> &out)
{
	for (GameWindow *cur = win; cur; cur = cur->winGetNext())
	{
		if (cur->winIsHidden())
			continue;
		out.push_back(cur);
		if (GameWindow *child = cur->winGetChild())
			collectWindows(child, out);
	}
}

void measureReactBox(GameWindow *target, Int x, Int y, Int w, Int h, Int dispW, Int dispH,
	Int &rx0, Int &ry0, Int &rx1, Int &ry1, Int &hits)
{
	rx0 = dispW;
	ry0 = dispH;
	rx1 = -1;
	ry1 = -1;
	hits = 0;
	const Int minX = std::max(0, x - 64);
	const Int maxX = std::min(dispW - 1, x + w + 64);
	const Int minY = std::max(0, y - 64);
	const Int maxY = std::min(dispH - 1, y + h + 64);
	for (Int py = minY; py <= maxY; py += 2)
	{
		for (Int px = minX; px <= maxX; px += 2)
		{
			if (TheWindowManager->getWindowUnderCursor(px, py) == target)
			{
				rx0 = std::min(rx0, px);
				ry0 = std::min(ry0, py);
				rx1 = std::max(rx1, px);
				ry1 = std::max(ry1, py);
				++hits;
			}
		}
	}
}

void edgeSolidCommand(const RetailTestCommands::Context &)
{
	if (!TheWindowManager || !TheDisplay)
		return;
	const Int step = 4;
	const Int dispW = TheDisplay->getWidth();
	const Int dispH = TheDisplay->getHeight();
	Int solid = 0, open = 0, blockedOnly = 0, usedOnly = 0;
	for (Int y = 0; y < dispH; y += step)
	{
		for (Int x = 0; x < dispW; x += step)
		{
			ICoord2D point{x, y};
			const Bool blocked = TheWindowManager->isWorldPickBlocked(x, y);
			const Bool used = TheWindowManager->winProcessMouseEvent(GWM_MOUSE_POS, &point, nullptr) == WIN_INPUT_USED;
			solid += blocked && used;
			open += !blocked && !used;
			blockedOnly += blocked && !used;
			usedOnly += !blocked && used;
			if (blocked != used)
				std::fprintf(stderr, "TEST edge-solid-differs %d,%d win=%s blocked=%d used=%d\n", x, y,
					windowNameOf(TheWindowManager->getWindowUnderCursor(x, y)), blocked ? 1 : 0, used ? 1 : 0);
		}
	}
	std::fprintf(stderr, "TEST edge-solid res=%dx%d solid=%d open=%d blockedOnly=%d usedOnly=%d\n",
		dispW, dispH, solid, open, blockedOnly, usedOnly);
	std::fflush(stderr);
}

void edgeHudCommand(const RetailTestCommands::Context &ctx)
{
	if (!TheWindowManager || !TheDisplay)
		return;
	const Int dispW = TheDisplay->getWidth();
	const Int dispH = TheDisplay->getHeight();
	std::vector<GameWindow *> windows;
	collectWindows(TheWindowManager->winGetWindowList(), windows);
	for (GameWindow *win : windows)
	{
		if (BitIsSet(win->winGetStatus(), WIN_STATUS_NO_INPUT))
			continue;
		Int x = 0, y = 0, w = 0, h = 0;
		win->winGetScreenPosition(&x, &y);
		win->winGetSize(&w, &h);
		if (w <= 0 || h <= 0)
			continue;
		if (w >= dispW - 4 && h >= dispH - 4)
			continue;
		const Int cx = std::clamp(x + w / 2, 0, dispW - 1);
		const Int cy = std::clamp(y + h / 2, 0, dispH - 1);
		GameWindow *centerWin = TheWindowManager->getWindowUnderCursor(cx, cy);
		Int rx0, ry0, rx1, ry1, hits;
		measureReactBox(win, x, y, w, h, dispW, dispH, rx0, ry0, rx1, ry1, hits);
		std::fprintf(stderr, "TEST edge-hud res=%dx%d name=%s en=%d see=%d drawn=%d,%d,%d,%d center=%d,%d centerHit=%s react=%d,%d,%d,%d hits=%d\n",
			dispW, dispH, windowNameOf(win), win->winGetEnabled() ? 1 : 0,
			BitIsSet(win->winGetStatus(), WIN_STATUS_SEE_THRU) ? 1 : 0,
			x, y, w, h, cx, cy, windowNameOf(centerWin),
			hits ? rx0 : -1, hits ? ry0 : -1, hits ? rx1 : -1, hits ? ry1 : -1, hits);
	}
	std::fflush(stderr);
	(void)ctx;
}

void edgeGridCommand(const RetailTestCommands::Context &ctx)
{
	if (!TheDisplay || !TheTacticalView || !TheMouse || !TheWindowManager)
		return;
	const Int w = TheDisplay->getWidth();
	const Int h = TheDisplay->getHeight();
	struct GridPoint
	{
		std::string label;
		Int x;
		Int y;
	};
	std::vector<GridPoint> points;
	points.push_back({"center", w / 2, h / 2});
	const Int distances[] = {2, 8, 20, 40, 80, 160};
	for (Int d : distances)
	{
		points.push_back({"L" + std::to_string(d), d, h / 2});
		points.push_back({"R" + std::to_string(d), w - 1 - d, h / 2});
		points.push_back({"T" + std::to_string(d), w / 2, d});
		points.push_back({"B" + std::to_string(d), w / 2, h - 1 - d});
		points.push_back({"TL" + std::to_string(d), d, d});
		points.push_back({"TR" + std::to_string(d), w - 1 - d, d});
		points.push_back({"BL" + std::to_string(d), d, h - 1 - d});
		points.push_back({"BR" + std::to_string(d), w - 1 - d, h - 1 - d});
	}

	size_t idx = 0;
	Int phase = 0;
	Int wait = ctx.ordinal;
	RetailTestCommands::watchClientFrames([points = std::move(points), idx, phase, wait, w, h]() mutable {
		if (wait > 0)
		{
			--wait;
			return true;
		}
		if (idx >= points.size())
			return false;
		const GridPoint &pt = points[idx];
		if (phase == 0)
		{
			TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Move, Real(pt.x), Real(pt.y));
			phase = 1;
			wait = 1;
			return true;
		}
		if (phase == 1)
		{
			TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Down, Real(pt.x), Real(pt.y));
			phase = 2;
			wait = 1;
			return true;
		}
		if (phase == 2)
		{
			TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Up, Real(pt.x), Real(pt.y));
			phase = 3;
			wait = 1;
			return true;
		}
		const ICoord2D mpos = TheMouse->getMouseStatus()->pos;
		const ICoord2D screen{pt.x, pt.y};
		Coord3D terrain{0, 0, 0};
		const Bool hasTerrain = TheTacticalView->screenToTerrain(&screen, &terrain);
		ICoord2D rt{0, 0};
		const View::WorldToScreenReturn wts = hasTerrain ? TheTacticalView->worldToScreenTriReturn(&terrain, &rt) : View::WTS_INVALID;
		GameWindow *win = TheWindowManager->getWindowUnderCursor(pt.x, pt.y);
		std::fprintf(stderr, "TEST edge-grid res=%dx%d pt=%s sdl=%d,%d mouse=%d,%d locked=%d scroll=%d win=%s terrain=%d rt=%d,%d err=%d,%d\n",
			w, h, pt.label.c_str(), pt.x, pt.y, mpos.x, mpos.y,
			TheTacticalView->isMouseLocked() ? 1 : 0,
			TheInGameUI && TheInGameUI->isScrolling() ? 1 : 0,
			windowNameOf(win), hasTerrain ? 1 : 0,
			rt.x, rt.y,
			wts != View::WTS_INVALID ? rt.x - pt.x : -9999,
			wts != View::WTS_INVALID ? rt.y - pt.y : -9999);
		std::fflush(stderr);
		++idx;
		phase = 0;
		return idx < points.size();
	});
}

void aimObjectAtScreen(const Coord3D &objPos, Int targetX, Int targetY)
{
	TheTacticalView->lookAt(&objPos);
	const Int w = TheDisplay->getWidth();
	const Int h = TheDisplay->getHeight();
	const ICoord2D centerScreen{w / 2, h / 2};
	const ICoord2D targetScreen{targetX, targetY};
	Coord3D centerTerrain{0, 0, 0};
	Coord3D targetTerrain{0, 0, 0};
	if (TheTacticalView->screenToTerrain(&centerScreen, &centerTerrain) &&
		TheTacticalView->screenToTerrain(&targetScreen, &targetTerrain))
	{
		Coord3D shifted = objPos;
		shifted.x += centerTerrain.x - targetTerrain.x;
		shifted.y += centerTerrain.y - targetTerrain.y;
		TheTacticalView->lookAt(&shifted);
	}
}

void edgeRadialCommand(const RetailTestCommands::Context &ctx)
{
	Object *obj = ctx.requireObject();
	if (!obj || !TheDisplay || !TheTacticalView || !TheWindowManager || !TheControlBar)
		return;
	ctx.selectObject(obj);
	const Int w = TheDisplay->getWidth();
	const Int h = TheDisplay->getHeight();
	const Int parsed = std::atoi(ctx.argument);
	const Int margin = std::max(40, parsed > 0 ? parsed : 40);
	struct Spot
	{
		const char *name;
		Int x;
		Int y;
	};
	const std::vector<Spot> spots = {
		{"center", w / 2, h / 2},
		{"left", margin, h / 2},
		{"right", w - margin, h / 2},
		{"top", w / 2, margin},
		{"bottom", w / 2, h - margin},
		{"TL", margin, margin},
		{"TR", w - margin, margin},
		{"BL", margin, h - margin},
		{"BR", w - margin, h - margin},
	};
	const Coord3D objPos = *obj->getPosition();
	const Real halfHeight = obj->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
	size_t idx = 0;
	Int phase = 0;
	RetailTestCommands::watchClientFrames([spots, objPos, halfHeight, idx, phase, w, h]() mutable {
		if (idx >= spots.size())
			return false;
		const Spot &spot = spots[idx];
		if (phase == 0)
		{
			aimObjectAtScreen(objPos, spot.x, spot.y);
			phase = 1;
			return true;
		}
		if (phase == 1)
		{
			phase = 2;
			return true;
		}
		Coord3D center = objPos;
		center.z += halfHeight;
		ICoord2D proj{0, 0};
		TheTacticalView->worldToScreenTriReturn(&center, &proj);
		GameWindow *group = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:RadialMenu"));
		Int gx = 0, gy = 0, gw = 0, gh = 0;
		if (group)
		{
			group->winGetScreenPosition(&gx, &gy);
			group->winGetSize(&gw, &gh);
		}
		std::fprintf(stderr, "TEST edge-radial-spot res=%dx%d spot=%s target=%d,%d proj=%d,%d group=%d,%d,%d,%d hidden=%d\n",
			w, h, spot.name, spot.x, spot.y, proj.x, proj.y, gx, gy, gw, gh, group ? (group->winIsHidden() ? 1 : 0) : -1);
		for (Int i = 0; i < 12; ++i)
		{
			AsciiString name;
			name.format("ControlBar.wnd:RadialButton%02d", i + 1);
			GameWindow *btn = TheWindowManager->winGetWindowFromId(group, TheNameKeyGenerator->nameToKey(name));
			if (!btn || btn->winIsHidden())
				continue;
			Int bx = 0, by = 0, bw = 0, bh = 0;
			btn->winGetScreenPosition(&bx, &by);
			btn->winGetSize(&bw, &bh);
			const Int cx = std::clamp(bx + bw / 2, 0, w - 1);
			const Int cy = std::clamp(by + bh / 2, 0, h - 1);
			GameWindow *under = TheWindowManager->getWindowUnderCursor(cx, cy);
			GameWindow *child = group ? group->winPointInChild(cx, cy) : nullptr;
			const Bool overRadial = TheControlBar->isOverRetailRadial(cx, cy);
			Int rx0, ry0, rx1, ry1, hits;
			measureReactBox(btn, bx, by, bw, bh, w, h, rx0, ry0, rx1, ry1, hits);
			const Int rcx = hits ? (rx0 + rx1) / 2 : -1;
			const Int rcy = hits ? (ry0 + ry1) / 2 : -1;
			std::fprintf(stderr, "TEST edge-radial res=%dx%d spot=%s btn=%02d drawn=%d,%d,%d,%d center=%d,%d under=%s child=%s over=%d react=%d,%d,%d,%d rcenter=%d,%d delta=%d,%d\n",
				w, h, spot.name, i + 1, bx, by, bw, bh, cx, cy, windowNameOf(under), windowNameOf(child),
				overRadial ? 1 : 0, hits ? rx0 : -1, hits ? ry0 : -1, hits ? rx1 : -1, hits ? ry1 : -1,
				rcx, rcy, hits ? rcx - cx : -9999, hits ? rcy - cy : -9999);
		}
		std::fflush(stderr);
		++idx;
		phase = 0;
		return idx < spots.size();
	});
}

void edgeWorldCommand(const RetailTestCommands::Context &ctx)
{
	Object *obj = ctx.requireObject();
	if (!obj || !TheDisplay || !TheTacticalView || !TheWindowManager || !TheInGameUI)
		return;
	const Int w = TheDisplay->getWidth();
	const Int h = TheDisplay->getHeight();
	const Int parsed = std::atoi(ctx.argument);
	const Int margin = std::max(20, parsed > 0 ? parsed : 40);
	struct Spot
	{
		const char *name;
		Int x;
		Int y;
	};
	const std::vector<Spot> spots = {
		{"center", w / 2, h / 2},
		{"left", margin, h / 2},
		{"right", w - margin, h / 2},
		{"top", w / 2, margin},
		{"bottom", w / 2, h - margin},
		{"TL", margin, margin},
		{"TR", w - margin, margin},
		{"BL", margin, h - margin},
		{"BR", w - margin, h - margin},
	};
	const ObjectID objId = obj->getID();
	const std::string tmpl = obj->getTemplate()->getName().str();
	const Coord3D objPos = *obj->getPosition();
	const Real halfHeight = obj->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
	size_t idx = 0;
	Int phase = 0;
	ICoord2D proj{0, 0};
	RetailTestCommands::watchClientFrames([spots, objId, tmpl, objPos, halfHeight, idx, phase, proj, w, h]() mutable {
		if (idx >= spots.size())
			return false;
		const Spot &spot = spots[idx];
		if (phase == 0)
		{
			TheInGameUI->deselectAllDrawables();
			aimObjectAtScreen(objPos, spot.x, spot.y);
			phase = 1;
			return true;
		}
		if (phase == 1)
		{
			Coord3D center = objPos;
			center.z += halfHeight;
			TheTacticalView->worldToScreenTriReturn(&center, &proj);
			if (proj.x >= 0 && proj.x < w && proj.y >= 0 && proj.y < h)
				TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Move, Real(proj.x), Real(proj.y));
			phase = 2;
			return true;
		}
		if (phase == 2)
		{
			if (proj.x >= 0 && proj.x < w && proj.y >= 0 && proj.y < h)
				TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Down, Real(proj.x), Real(proj.y));
			phase = 3;
			return true;
		}
		if (phase == 3)
		{
			if (proj.x >= 0 && proj.x < w && proj.y >= 0 && proj.y < h)
				TheMouse->pushSyntheticEvent(Mouse::SyntheticMouseKind::Up, Real(proj.x), Real(proj.y));
			phase = 4;
			return true;
		}
		if (phase == 4)
		{
			phase = 5;
			return true;
		}
		Drawable *picked = TheTacticalView->pickDrawable(&proj, FALSE, PICK_TYPE_SELECTABLE);
		const ObjectID pickedId = picked && picked->getObject() ? picked->getObject()->getID() : INVALID_ID;
		const Drawable *selected = TheInGameUI->getFirstSelectedDrawable();
		const ObjectID selectedId = selected && selected->getObject() ? selected->getObject()->getID() : INVALID_ID;
		Coord3D terrain{0, 0, 0};
		const Bool hasTerrain = TheTacticalView->screenToTerrain(&proj, &terrain);
		const Real dist = hasTerrain ? std::hypot(terrain.x - objPos.x, terrain.y - objPos.y) : -1.0f;
		GameWindow *win = TheWindowManager->getWindowUnderCursor(proj.x, proj.y);
		const Int edgeDist = std::min({proj.x, proj.y, w - 1 - proj.x, h - 1 - proj.y});
		std::fprintf(stderr, "TEST edge-world res=%dx%d obj=%s(%u) spot=%s proj=%d,%d edge=%d win=%s picked=%u selected=%u match=%d terrainDist=%.2f\n",
			w, h, tmpl.c_str(), static_cast<unsigned>(objId), spot.name, proj.x, proj.y, edgeDist,
			windowNameOf(win), static_cast<unsigned>(pickedId), static_cast<unsigned>(selectedId),
			(pickedId == objId) ? 1 : 0, dist);
		std::fflush(stderr);
		++idx;
		phase = 0;
		return idx < spots.size();
	});
}
}

namespace RetailTestCommands
{
void registerRetailSdlMouseTestCommands()
{
	registerAction("sdl-mouse", sdlMouseCommand);
	registerAction("edge-grid", edgeGridCommand);
	registerAction("edge-hud", edgeHudCommand);
	registerAction("edge-radial", edgeRadialCommand);
	registerAction("edge-world", edgeWorldCommand);
	registerAction("edge-solid", edgeSolidCommand);
}
}
