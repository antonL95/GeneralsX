#include "PreRTS.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/INIException.h"
#include "Common/BuildAssistant.h"
#include "Common/MessageStream.h"
#include "Common/SpecialPower.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Money.h"
#include "Common/Science.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"

#include "GameClient/AptScene.h"
#include "GameClient/ControlBar.h"
#include "GameClient/RetailCommandRingMotion.h"
#include "GameClient/RetailPalantirMotion.h"
#include "GameClient/RetailSpellbookMotion.h"
#include "GameClient/UiClock.h"
#include "GameClient/UiMotionHandlers.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/HotKey.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RetailWorldUI.h"
#include "GameClient/HotKey.h"
#include "GameClient/Mouse.h"
#include "GameClient/RetailHudExtras.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/CreateAHeroSystem.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/HeroRoster.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/CastleBehavior.h"
#include "GameLogic/Module/CostModifierUpgrade.h"
#include "GameLogic/Module/TerrainResourceBehavior.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/Module/WallHubBehavior.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "Common/AttributeModifierRules.h"
#include "GameLogic/Module/AutoPickUpUpdate.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/Module/RotwkModifierModules.h"
#include "GameLogic/Module/RetailDetectionModules.h"

#include "GameLogic/Module/StealthUpdate.h"

namespace
{
constexpr Int RetailRingSlots = CommandButtonRules::RETAIL_PALANTIR_SLOTS;
constexpr Real RetailCommandNameSize = 12.0f;
constexpr Int RetailTraySlots = 3;
constexpr Int RetailTrayAnchors = 4;
constexpr Real PalantirDesignWidth = 470.0f;
constexpr Real PalantirStageOffsetY = 468.0f;
constexpr Real SideBarDesignWidth = 53.0f;
constexpr Real SideBarStageOffsetX = 971.0f;
constexpr Real SideBarStageOffsetY = 101.0f;
constexpr Real RingButtonDesignDiameter = 36.0f;
constexpr UnsignedInt CounterInterval = 15;

struct DesignRect
{
	Real x;
	Real y;
	Real width;
	Real height;
};

constexpr DesignRect GlobeArt = { 16.35f, 62.5f, 219.0f, 219.0f };
constexpr DesignRect CommandDisc = { 202.2f, 107.9f, 167.0f, 167.0f };
constexpr DesignRect RingSockets = { 253.55f, 91.55f, 128.0f, 198.0f };
constexpr DesignRect Frame = { 0.0f, 44.0f, 384.0f, 256.0f };
constexpr Coord2D FrameExportOrigin = { 192.0f, 172.0f };
constexpr DesignRect TopPlate = { 51.0f, 60.0f, 155.0f, 64.0f };
constexpr DesignRect OptionsKey = { 70.0f, 76.0f, 31.0f, 31.0f };
constexpr DesignRect Objectives = { 156.0f, 76.0f, 31.0f, 31.0f };
constexpr DesignRect PlaqueArea = { 20.0f, 240.0f, 210.0f, 50.0f };
constexpr DesignRect RankLabel = { 206.53f, 220.95f, 148.03f, 15.98f };
constexpr DesignRect RankBar = { 256.80f, 236.58f, 51.20f, 4.48f };
constexpr Real MultiSelectProgressEpsilon = 0.1f;

enum class RetailRankMode
{
	None,
	Ranked,
	Timed,
};

struct RetailRankInfo
{
	RetailRankMode mode = RetailRankMode::None;
	Int rank = 0;
	Int maximumRank = 0;
	Real progress = 0.0f;
};

RetailRankInfo rankInfoForObject(const Object *object)
{
	RetailRankInfo info;
	if (!object)
		return info;
	const Real remaining = object->isLocallyControlled() ? RetailWorldUI::remainingLifetime(*object) : 0.0f;
	if (remaining > 0.0f)
	{
		info.mode = RetailRankMode::Timed;
		info.rank = -1;
		info.progress = remaining;
		return info;
	}
	const Int maximumRank = ExperienceLevelStore::maximumRank(object);
	const Bool hero = object->isKindOf(KINDOF_HERO);
	if (hero ? maximumRank > 0 : maximumRank > 1)
	{
		if (const auto *tracker = object->getExperienceTracker())
		{
			info.mode = RetailRankMode::Ranked;
			info.rank = tracker->getRank();
			info.maximumRank = maximumRank;
			info.progress = info.rank < maximumRank ? tracker->getLevelProgress() : 1.0f;
		}
	}
	return info;
}

RetailRankInfo resolveRetailRankInfo(const Object *portraitObject, ControlBarContext context, const Drawable *currentSelected)
{
	if (context != CB_CONTEXT_MULTI_SELECT || currentSelected)
		return rankInfoForObject(portraitObject);
	if (!TheInGameUI)
		return RetailRankInfo{};
	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	if (!selected || selected->empty())
		return RetailRankInfo{};
	Bool haveFirst = FALSE;
	RetailRankInfo first;
	for (const Drawable *drawable : *selected)
	{
		const Object *object = drawable ? drawable->getObject() : nullptr;
		if (!object || object->isEffectivelyDead() || object->isKindOf(KINDOF_IGNORED_IN_GUI) ||
			object->testStatus(OBJECT_STATUS_SOLD))
			continue;
		const RetailRankInfo candidate = rankInfoForObject(object);
		if (!haveFirst)
		{
			first = candidate;
			haveFirst = TRUE;
			if (first.mode == RetailRankMode::None)
				return RetailRankInfo{};
		}
		else if (candidate.mode != first.mode || candidate.rank != first.rank ||
			std::fabs(candidate.progress - first.progress) >= MultiSelectProgressEpsilon)
		{
			return RetailRankInfo{};
		}
	}
	return haveFirst ? first : RetailRankInfo{};
}

enum { RimNone = -1, RimOptions = 0, RimObjectives = 1 };
Int s_rimButton = RimNone;

struct PalantirPlayerHost
{
	std::unique_ptr<AptScene> scene;
	std::unique_ptr<AptPlayer> player;
	RetailPalantirMotion motion;
	RetailCommandRingMotion ringMotion;
	Real aspectX = 4.0f / 3.0f;
	GameWindow *window = nullptr;
	Bool wasAtCap = FALSE;
	Int lastPowerPoints = -1;
	uint64_t lastClockTick = 0;

	Bool active() const
	{
		return scene && scene->valid() && player != nullptr;
	}
};

PalantirPlayerHost s_palantir;

struct SideColumnPlayerHost
{
	std::unique_ptr<AptScene> scene;
	std::unique_ptr<AptPlayer> player;
	RetailSideColumnMotion motion;
	GameWindow *window = nullptr;
	uint64_t lastClockTick = 0;

	Bool active() const
	{
		return scene && scene->valid() && player != nullptr;
	}
};

SideColumnPlayerHost s_sideColumn;

Bool isSideColumnPlacement(const AptResolved &placement)
{
	return placement.instancePath.find("/placeholder") == std::string::npos;
}

Bool pathIsOrUnder(const std::string &path, std::string_view prefix)
{
	if (path == prefix)
		return TRUE;
	return path.size() > prefix.size() && path.compare(0, prefix.size(), prefix) == 0 && path[prefix.size()] == '/';
}

Bool isPalantirBackPlacement(const AptResolved &placement)
{
	return pathIsOrUnder(placement.instancePath, "PalantirBack")
		|| pathIsOrUnder(placement.instancePath, "CommandBackground")
		|| pathIsOrUnder(placement.instancePath, "RadarBackground")
		|| pathIsOrUnder(placement.instancePath, "EmptyGlobe");
}

Bool isPalantirFramePlacement(const AptResolved &placement)
{
	return pathIsOrUnder(placement.instancePath, "PalantirFrame");
}

Bool isCommandRingPlacement(const AptResolved &placement)
{
	if (placement.instancePath.find("/placeholder") != std::string::npos)
		return FALSE;
	return pathIsOrUnder(placement.instancePath, "CommandButtons")
		|| pathIsOrUnder(placement.instancePath, "AutoAbilityOverlays");
}

Bool isPalantirOverlayPlacement(const AptResolved &placement)
{
	if (pathIsOrUnder(placement.instancePath, "PalantirButtons/Buttons/PlayerMagic/rankText")
		&& placement.instancePath != "PalantirButtons/Buttons/PlayerMagic/rankText")
		return FALSE;
	if (pathIsOrUnder(placement.instancePath, "ResourceBar/Resources")
		&& placement.instancePath != "ResourceBar/Resources")
		return FALSE;
	if (pathIsOrUnder(placement.instancePath, "ResourceBar/CommandPoints")
		&& placement.instancePath != "ResourceBar/CommandPoints")
		return FALSE;
	if (pathIsOrUnder(placement.instancePath, "ResourceBar/ResourceIcon/~Enabled")
		&& placement.instancePath != "ResourceBar/ResourceIcon/~Enabled")
		return FALSE;
	if (pathIsOrUnder(placement.instancePath, "ResourceBar/PlayerFactionIcon/FactionIcon")
		&& placement.instancePath != "ResourceBar/PlayerFactionIcon/FactionIcon")
		return FALSE;
	if (pathIsOrUnder(placement.instancePath, "ResourceBar/ResourceMultiplier"))
		return FALSE;
	return pathIsOrUnder(placement.instancePath, "PalantirSpectralHighlight")
		|| pathIsOrUnder(placement.instancePath, "PalantirButtons")
		|| pathIsOrUnder(placement.instancePath, "ResourceBar")
		|| pathIsOrUnder(placement.instancePath, "CommandPointsFlash")
		|| pathIsOrUnder(placement.instancePath, "messengerButton");
}

constexpr Coord2D RetailTrayPair[RetailTrayAnchors][2] = {
	{ {263.2f, 54.2f}, {320.9f, 57.3f} },
	{ {350.0f, 68.0f}, {394.8f, 104.4f} },
	{ {407.8f, 126.6f}, {423.6f, 182.0f} },
	{ {421.6f, 211.4f}, {403.2f, 266.0f} },
};
constexpr Coord2D RetailTrayTriple[RetailTrayAnchors][RetailTraySlots] = {
	{ {246.5f, 67.4f}, {293.6f, 47.8f}, {337.7f, 74.8f} },
	{ {328.9f, 68.8f}, {378.4f, 80.7f}, {398.1f, 128.3f} },
	{ {390.0f, 115.2f}, {423.7f, 153.2f}, {412.6f, 203.5f} },
	{ {413.5f, 191.9f}, {419.6f, 242.3f}, {382.0f, 277.4f} },
};

const Image *findImage(const char *name)
{
	return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
}

Bool usesToggleTray(const CommandButton* command)
{
	switch (command->getCommandType())
	{
		case GUI_COMMAND_TOGGLE_WEAPONSET:
			return command->getToggleButtonImage() != nullptr;
		case GUI_COMMAND_TOGGLE_STANCE:
			return TRUE;
		default:
			return FALSE;
	}
}

Bool playerIsEvil(const Player *player)
{
	const PlayerTemplate *faction = player ? player->getPlayerTemplate() : nullptr;
	return faction && faction->isEvil();
}

void drawDesignImage(const char *name, const DesignRect &rect, Int originX, Int originY, Real scale,
	Color color = 0xFFFFFFFF, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA)
{
	const Image *image = findImage(name);
	if (!TheDisplay->hasImageTexture(image))
		return;
	const Int x0 = originX + static_cast<Int>(std::floor(rect.x * scale + 0.5f));
	const Int y0 = originY + static_cast<Int>(std::floor(rect.y * scale + 0.5f));
	const Int x1 = originX + static_cast<Int>(std::floor((rect.x + rect.width) * scale + 0.5f));
	const Int y1 = originY + static_cast<Int>(std::floor((rect.y + rect.height) * scale + 0.5f));
	TheDisplay->drawImage(image, x0, y0, x1, y1, color, mode);
}

void drawFilledCircle(Int x, Int y, Int width, Int height, Color color)
{
	const Int radius = MIN(width, height) / 2;
	if (radius <= 0)
		return;
	TheDisplay->setCircularClip(x + width / 2, y + height / 2, radius);
	TheDisplay->drawFillRect(x, y, width, height, color);
	TheDisplay->setCircularClip(0, 0, 0);
}

void drawAutoAbilitySparkles(Int x, Int y, Int width, Int height)
{
	static AptScene sparkles("Palantir", AptScene::AnimatedPath{{"AutoAbilityOverlays", "0"}, "_loop"});
	const Int frames = sparkles.frameCount();
	if (frames <= 0)
		return;
	const auto frameTime = sparkles.frameTimeMs();
	const auto elapsedMs = TheControlBar->getRetailAutoAbilityElapsedMs();
	const Int phase = frameTime ? static_cast<Int>(std::fmod(elapsedMs / frameTime, frames)) : 0;
	const Real scale = width / RingButtonDesignDiameter;
	sparkles.drawFrameAt(phase, x + width * 0.5f, y + height * 0.5f, scale, scale);
}

void windowRect(const GameWindow *window, Int &x, Int &y, Int &width, Int &height)
{
	const_cast<GameWindow *>(window)->winGetScreenPosition(&x, &y);
	const_cast<GameWindow *>(window)->winGetSize(&width, &height);
}

void drawRetailPalantirBack(GameWindow *window, WinInstanceData *)
{
	Int x, y, width, height;
	windowRect(window, x, y, width, height);
	const Real scale = width / PalantirDesignWidth;
	if (s_palantir.active())
		s_palantir.scene->drawPlayer(*s_palantir.player, static_cast<Real>(x),
			static_cast<Real>(y) - PalantirStageOffsetY * scale, scale * s_palantir.aspectX, scale, 1.0f,
			isPalantirBackPlacement);
	const Int discX = x + static_cast<Int>(std::floor(CommandDisc.x * scale + 0.5f));
	const Int discY = y + static_cast<Int>(std::floor(CommandDisc.y * scale + 0.5f));
	const Int discSize = static_cast<Int>(std::floor(CommandDisc.width * scale + 0.5f));
	drawFilledCircle(discX, discY, discSize, discSize, GameMakeColor(10, 9, 8, 255));
}

void drawRetailRadarBack(GameWindow *window, WinInstanceData *)
{
	Int x, y, width, height;
	windowRect(window->winGetParent(), x, y, width, height);
	const Real scale = width / PalantirDesignWidth;
	const Int left = x + static_cast<Int>(std::floor(GlobeArt.x * scale + 0.5f));
	const Int top = y + static_cast<Int>(std::floor(GlobeArt.y * scale + 0.5f));
	const Int size = static_cast<Int>(std::floor(GlobeArt.width * scale + 0.5f));
	drawFilledCircle(left, top, size, size, GameMakeColor(0, 0, 0, 255));
	drawDesignImage("UiRetailGlobe", GlobeArt, x, y, scale);
}

const AptScene *findFactionFrame(const Player *player)
{
	if (!player)
		return nullptr;
	AsciiString side = player->getSide();
	if (side == "Men")
		side = "Gondor";
	else if (side == "Elves")
		side = "Lothlorien";
	const std::string name = std::string("PalantirFrame_") + side.str();
	static std::map<std::string, AptScene> frames;
	const auto entry = frames.try_emplace(name, "PalantirExport", AptScene::AnimatedExport{name.c_str()}).first;
	return entry->second.valid() ? &entry->second : nullptr;
}

void drawRetailPalantirFrame(GameWindow *window, WinInstanceData *)
{
	Int x, y, width, height;
	window->winGetParent()->winGetScreenPosition(&x, &y);
	window->winGetParent()->winGetSize(&width, &height);
	const Real scale = width / PalantirDesignWidth;
	if (s_palantir.active())
	{
		const Real originX = static_cast<Real>(x);
		const Real originY = static_cast<Real>(y) - PalantirStageOffsetY * scale;
		const Real sx = scale * s_palantir.aspectX;
		s_palantir.scene->drawPlayer(*s_palantir.player, originX, originY, sx, scale, 1.0f, isPalantirFramePlacement);
		s_palantir.scene->drawPlayer(*s_palantir.player, originX, originY, sx, scale, 1.0f, isCommandRingPlacement);
		s_palantir.scene->drawPlayer(*s_palantir.player, originX, originY, sx, scale, 1.0f, isPalantirOverlayPlacement);
		TheControlBar->drawRetailRankText();
		return;
	}
	const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (const AptScene *frame = findFactionFrame(player))
		frame->drawFrameAt(0, x + FrameExportOrigin.x * scale, y + FrameExportOrigin.y * scale, scale, scale);
	else
		drawDesignImage(playerIsEvil(player) ? "UiRetailFrameEvil" : "UiRetailFrameGood", Frame, x, y, scale);
	TheControlBar->drawRetailSocketFills();
	drawDesignImage("UiRetailRingSockets", RingSockets, x, y, scale);
	drawDesignImage("UiRetailTopPlate", TopPlate, x, y, scale);
	drawDesignImage("UiRetailOptionsKey", OptionsKey, x, y, scale);
	drawDesignImage("UiRetailObjectives", Objectives, x, y, scale);
	RetailEdges::drawPalantirTop(window->winGetParent());
	TheControlBar->drawRetailTexts();
}

void drawRetailPortrait(GameWindow *window, WinInstanceData *)
{
	Int x, y, width, height;
	windowRect(window, x, y, width, height);
	const Image *image = window->winGetEnabledImage(0);
	if (!TheDisplay->hasImageTexture(image))
		return;
	TheDisplay->setCircularClip(x + width / 2, y + height / 2, MIN(width, height) / 2);
	TheDisplay->drawImage(image, x, y, x + width, y + height);
	TheDisplay->setCircularClip(0, 0, 0);
}

void drawShadowedText(DisplayString *text, Int x, Int y, Int width, Int height, Int align, Color color)
{
	if (!text || text->getTextLength() == 0)
		return;
	Int textWidth, textHeight;
	text->getSize(&textWidth, &textHeight);
	Int left = x;
	if (align == 1)
		left = x + width - textWidth;
	else if (align == 2)
		left = x + (width - textWidth) / 2;
	text->draw(left, y + (height - textHeight) / 2, color, GameMakeColor(0, 0, 0, 255), 1, 1);
}

void drawTextWindow(GameWindow *window, Int align, Color color)
{
	Int x, y, width, height;
	windowRect(window, x, y, width, height);
	const TextData *data = static_cast<const TextData *>(window->winGetUserData());
	if (data)
		drawShadowedText(data->text, x, y, width, height, align, color);
}

Bool insideCircle(Int px, Int py, Int originX, Int originY, Real scale, Real cx, Real cy, Real radius)
{
	const Real dx = (px - originX) / scale - cx;
	const Real dy = (py - originY) / scale - cy;
	return dx * dx + dy * dy <= radius * radius;
}

Bool insideRect(Int px, Int py, Int originX, Int originY, Real scale, const DesignRect &rect)
{
	const Real x = (px - originX) / scale;
	const Real y = (py - originY) / scale;
	return x >= rect.x && x <= rect.x + rect.width && y >= rect.y && y <= rect.y + rect.height;
}

Bool isOverPalantirBody(GameWindow *palantir, Int px, Int py)
{
	Int x, y, width, height;
	windowRect(palantir, x, y, width, height);
	const Real scale = width / PalantirDesignWidth;
	return insideCircle(px, py, x, y, scale, 125.85f, 172.0f, 118.0f)
		|| insideCircle(px, py, x, y, scale, 285.7f, 191.4f, 92.0f)
		|| insideRect(px, py, x, y, scale, PlaqueArea) || insideRect(px, py, x, y, scale, TopPlate);
}

Bool isMouseMessage(UnsignedInt msg)
{
	return msg == GWM_LEFT_DOWN || msg == GWM_LEFT_UP || msg == GWM_LEFT_DRAG || msg == GWM_LEFT_DOUBLE_CLICK
		|| msg == GWM_RIGHT_DOWN || msg == GWM_RIGHT_UP || msg == GWM_RIGHT_DRAG || msg == GWM_RIGHT_DOUBLE_CLICK
		|| msg == GWM_MIDDLE_DOWN || msg == GWM_MIDDLE_UP || msg == GWM_MOUSE_POS;
}

Bool handleRimInput(GameWindow *palantir, UnsignedInt msg, Int px, Int py)
{
	if (msg == GWM_MOUSE_LEAVING)
	{
		s_rimButton = RimNone;
		if (s_palantir.active())
		{
			s_palantir.motion.setRimHovered(*s_palantir.player, RetailPalantirRim::Objectives, false);
			s_palantir.motion.setRimPressed(*s_palantir.player, RetailPalantirRim::Objectives, false);
		}
		return FALSE;
	}
	if (msg == GWM_LEFT_DRAG)
		return s_rimButton != RimNone;
	if (msg != GWM_LEFT_DOWN && msg != GWM_LEFT_UP && msg != GWM_MOUSE_POS)
		return FALSE;
	Int x, y, width, height;
	windowRect(palantir, x, y, width, height);
	const Real scale = width / PalantirDesignWidth;
	const Bool overOptions = insideRect(px, py, x, y, scale, OptionsKey);
	const Bool overObjectives = insideRect(px, py, x, y, scale, Objectives);
	if (s_palantir.active())
		s_palantir.motion.setRimHovered(*s_palantir.player, RetailPalantirRim::Objectives, overObjectives != FALSE);
	if (msg == GWM_MOUSE_POS)
		return FALSE;
	if (msg == GWM_LEFT_DOWN)
	{
		s_rimButton = overOptions ? RimOptions : overObjectives ? RimObjectives : RimNone;
		if (s_palantir.active())
			s_palantir.motion.setRimPressed(*s_palantir.player, RetailPalantirRim::Objectives, s_rimButton == RimObjectives);
		return s_rimButton != RimNone;
	}
	const Int pressed = s_rimButton;
	s_rimButton = RimNone;
	if (s_palantir.active())
		s_palantir.motion.setRimPressed(*s_palantir.player, RetailPalantirRim::Objectives, false);
	if (pressed == RimOptions && overOptions)
		ToggleQuitMenu();
	else if (pressed == RimObjectives && overObjectives)
		RetailObjectives::show();
	return pressed != RimNone || overOptions || overObjectives;
}

WindowMsgHandledType retailRadarInput(GameWindow *window, UnsignedInt msg, WindowMsgData point, WindowMsgData state)
{
	if (handleRimInput(window->winGetParent(), msg, point & 0xFFFF, point >> 16))
		return MSG_HANDLED;
	return LeftHUDInput(window, msg, point, state);
}

WindowMsgHandledType retailPalantirInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData buttonEvent)
{
	const Int px = mData1 & 0xFFFF;
	const Int py = mData1 >> 16;
	if (handleRimInput(window, msg, px, py))
		return MSG_HANDLED;
	if (!isMouseMessage(msg))
		return MSG_IGNORED;
	if (isOverPalantirBody(window, px, py) || TheControlBar->isOverRetailSocket(px, py))
		return MSG_HANDLED;
	const UnsignedInt heroMsg = buttonEvent == GWM_LEFT_DOUBLE_CLICK ? GWM_LEFT_DOUBLE_CLICK : msg;
	return RetailHeroBar::handleInput(heroMsg, px, py) || RetailEdges::handleInput(msg, px, py) ? MSG_HANDLED : MSG_IGNORED;
}

WindowMsgHandledType retailPortraitInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	return retailPalantirInput(window->winGetParent(), msg, mData1, mData2);
}

WindowMsgHandledType retailMenuButtonInput(GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData)
{
	if (msg == GWM_LEFT_UP && TheWindowManager->winGetGrabWindow() == window)
		TheMessageStream->appendMessage(GameMessage::MSG_META_OPTIONS);
	return isMouseMessage(msg) ? MSG_HANDLED : MSG_IGNORED;
}

void retailMenuButtonTooltip(GameWindow *, WinInstanceData *, UnsignedInt)
{
	Mouse::RetailTooltip tooltip;
	tooltip.title = TheGameText->fetchOrSubstitute("GUI:MatchMenu", L"Match Menu");
	TheMouse->setRetailTooltip(tooltip);
}

WindowMsgHandledType retailSideBarInput(GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData)
{
	if (!isMouseMessage(msg))
		return MSG_IGNORED;
	return TheControlBar->isOverRetailSocket(mData1 & 0xFFFF, mData1 >> 16) ? MSG_HANDLED : MSG_IGNORED;
}

void retailCommandTooltip(GameWindow *window, WinInstanceData *, UnsignedInt)
{
	TheControlBar->showRetailCommandTooltip(window);
}

void retailLevelTooltip(GameWindow *, WinInstanceData *, UnsignedInt)
{
	TheControlBar->showRetailLevelTooltip();
}

void retailPalantirTooltip(GameWindow *, WinInstanceData *, UnsignedInt mouse)
{
	const Int x = mouse & 0xFFFF;
	const Int y = mouse >> 16;
	const GameWindow *counter = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY("ControlBar.wnd:CommandPoints"));
	const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (counter && player)
	{
		Int left, top, width, height;
		windowRect(counter, left, top, width, height);
		if (x >= left && x < left + width && y >= top && y < top + height)
		{
			Int cap;
			player->getCommandPointsTotal(&cap);
			if (cap > 0)
			{
				Mouse::RetailTooltip tooltip;
				tooltip.title = TheGameText->fetchOrSubstitute("APT:CommandPointLimit", L"Command Point Limit");
				tooltip.body.format(L"%d", cap);
				TheMouse->setRetailTooltip(tooltip);
				return;
			}
		}
	}
	if (!RetailHeroBar::showTooltip(x, y))
		RetailEdges::showTooltip(x, y);
}

Color scaleColorAlpha(Color color, Real opacity)
{
	const Real clamped = std::clamp(opacity, 0.0f, 1.0f);
	const UnsignedInt alpha = static_cast<UnsignedInt>(((color >> 24) & 255u) * clamped + 0.5f);
	return (color & 0x00FFFFFFu) | (alpha << 24);
}

void drawRetailCommandGlass(CommandAvailability availability, Bool highlighted, const DesignRect &rect, Int x, Int y, Real opacity = 1.0f)
{
	if (availability == COMMAND_PASSIVE)
		drawDesignImage("UiRetailPassiveGlass", rect, x, y, 1.0f, scaleColorAlpha(0xFFFFFFFF, opacity));
	else
		drawDesignImage("UiRetailGlass", rect, x, y, 1.0f, scaleColorAlpha(highlighted ? 0xFFFFFFFF : 0xD0FFFFFF, opacity));
}

void setRetailRightClick(GameWindow *window, Bool enabled)
{
	if (enabled)
	{
		window->winSetStatus(WIN_STATUS_RIGHT_CLICK);
		BitSet(window->winGetInstanceData()->m_status, WIN_STATUS_RIGHT_CLICK);
	}
	else
	{
		window->winClearStatus(WIN_STATUS_RIGHT_CLICK);
		BitClear(window->winGetInstanceData()->m_status, WIN_STATUS_RIGHT_CLICK);
	}
}

Bool isRetailPurchase(GUICommandType type)
{
	switch (type)
	{
		case GUI_COMMAND_DOZER_CONSTRUCT:
		case GUI_COMMAND_FOUNDATION_CONSTRUCT:
		case GUI_COMMAND_UNIT_BUILD:
		case GUI_COMMAND_SECONDARY_UNIT_BUILD:
		case GUI_COMMAND_PLAYER_UPGRADE:
		case GUI_COMMAND_OBJECT_UPGRADE:
		case GUI_COMMAND_CASTLE_UPGRADE:
		case GUI_COMMAND_REVIVE:
			return TRUE;
		default:
			return FALSE;
	}
}

void drawRetailCommandName(const AsciiString &name, Int x, Int y, Int width, Int height, Color color)
{
	static DisplayString *text = nullptr;
	static Int size = 0;
	const Int wanted = MAX(8, static_cast<Int>(TheDisplay->getHeight() * RetailCommandNameSize / 768.0f + 0.5f));
	GameFont *font = TheFontLibrary->getFontPixels("Times New Roman", wanted, FALSE);
	if (!font)
		return;
	if (!text)
		text = TheDisplayStringManager->newDisplayString();
	if (size != wanted)
	{
		text->setFont(font);
		size = wanted;
	}
	UnicodeString label;
	label.translate(name);
	text->setText(label);
	Int textWidth, textHeight;
	text->getSize(&textWidth, &textHeight);
	text->draw(x + (width - textWidth) / 2, y + (height - textHeight) / 2, color, GameMakeColor(0, 0, 0, 255), 1, 1);
}

void drawRetailButtonContent(GameWindow *window, WinInstanceData *instance, Int x, Int y, Int width, Int height,
	Real opacity, Bool radial, Bool side, Bool drawGlass, Bool drawSparkles)
{
	const Real clampedOpacity = std::clamp(opacity, 0.0f, 1.0f);
	if (clampedOpacity <= 0.0f)
		return;
	const CommandAvailability availability = TheControlBar->getRetailButtonAvailability(window);
	const Bool enabled = availability == COMMAND_AVAILABLE || availability == COMMAND_ACTIVE;
	const Bool highlight = enabled && BitIsSet(instance->getState(), WIN_STATE_HILITED);
	const Bool pressed = enabled && BitIsSet(instance->getState(), WIN_STATE_SELECTED);
	Int count = 0;
	Real progress = 0.0f;
	TheControlBar->getRetailProduction(window, count, progress);
	const auto *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
	const Bool queued = count > 0 && command && command->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT_CANCEL;
	const Bool colored = enabled || availability == COMMAND_PASSIVE || count > 0;

	if (side)
	{
		const Int pad = MAX(1, width / 21);
		const Image *frame = findImage("UiRetailSideFrame");
		if (TheDisplay->hasImageTexture(frame))
			TheDisplay->drawImage(frame, x - pad, y - pad, x + width + pad, y + height + pad, scaleColorAlpha(0xFFFFFFFF, clampedOpacity));
	}

	const Int cx = x + width / 2;
	const Int cy = y + height / 2;
	const Int border = radial ? MAX(1, width * 3 / 54) : 0;
	const Int radius = MIN(width, height) / 2 - border;
	const Int inset = border + (pressed ? MAX(1, width / 18) : 0);
	const Image *image = TheControlBar->getRetailButtonImage(window);
	const CommandButtonRules::RetailIconArt art = CommandButtonRules::retailIconArt(image != nullptr, radial,
		BitIsSet(instance->getState(), WIN_STATE_HILITED));
	if (art.disc)
		drawFilledCircle(x + border, y + border, width - 2 * border, height - 2 * border,
			scaleColorAlpha(GameMakeColor(6, 6, 6, 255), clampedOpacity));

	TheDisplay->setCircularClip(cx, cy, radius);
	if (TheDisplay->hasImageTexture(image))
	{
		Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA;
		if (!colored)
			mode = Display::DRAW_IMAGE_GRAYSCALE;
		TheDisplay->drawImage(image, x + inset, y + inset, x + width - inset, y + height - inset,
			scaleColorAlpha(0xFFFFFFFF, clampedOpacity), mode);
		if (!colored)
			TheDisplay->drawFillRect(x + inset, y + inset, width - 2 * inset, height - 2 * inset,
				scaleColorAlpha(GameMakeColor(0, 0, 0, 130), clampedOpacity));
	}
	if (count > 0)
	{
		const Int percent = static_cast<Int>(progress * 100.0f + 0.5f);
		const Color shade = scaleColorAlpha(queued ? GameMakeColor(0, 0, 0, 160) : GameMakeColor(235, 235, 235, 170), clampedOpacity);
		TheDisplay->drawRemainingRectClock(x, y, width, height, percent, shade);
		if (queued)
			drawDesignImage("UiRetailProductionRing", {static_cast<Real>(border), static_cast<Real>(border),
				static_cast<Real>(width - 2 * border), static_cast<Real>(height - 2 * border)}, x, y, 1.0f,
				scaleColorAlpha(0xFFFFFFFF, clampedOpacity));
	}
	else
	{
		const Real ready = TheControlBar->getRetailRecharge(window);
		if (ready >= 0.0f && ready < 1.0f)
		{
			const Int percent = static_cast<Int>(ready * 100.0f + 0.5f);
			TheDisplay->drawRemainingRectClock(x, y, width, height, percent,
				scaleColorAlpha(GameMakeColor(0, 0, 0, 133), clampedOpacity), findImage("RadialClockOverlay1"));
			TheDisplay->drawRemainingRectClock(x, y, width, height, percent,
				scaleColorAlpha(GameMakeColor(65, 96, 177, 255), clampedOpacity), findImage("RadialClockOverlay2"));
		}
	}
	TheDisplay->setCircularClip(0, 0, 0);
	if (highlight)
		drawFilledCircle(x + border, y + border, width - 2 * border, height - 2 * border,
			scaleColorAlpha(GameMakeColor(255, 236, 170, 48), clampedOpacity));

	const DesignRect whole{ 0.0f, 0.0f, static_cast<Real>(width), static_cast<Real>(height) };
	if (radial)
	{
		const char *ring = pressed && enabled ? "RadialPush" : highlight ? "RadialOver" : "RadialBorder";
		drawDesignImage(ring, whole, x, y, 1.0f, scaleColorAlpha(colored ? 0xFFFFFFFF : GameMakeColor(147, 142, 142, 255), clampedOpacity));
	}
	else if (drawGlass)
	{
		drawRetailCommandGlass(availability, highlight, whole, x, y, clampedOpacity);
	}
	if (art.commandName && command)
		drawRetailCommandName(command->getName(), x, y, width, height, scaleColorAlpha(GameMakeColor(255, 255, 255, 255), clampedOpacity));
	if (drawSparkles && !queued && TheControlBar->isRetailAutoAbilityOn(window))
		drawAutoAbilitySparkles(x, y, width, height);

	if (availability == COMMAND_RESTRICTED && command && !isRetailPurchase(command->getCommandType()))
	{
		const Int size = MAX(3, width / 4);
		const Int left = cx - size / 2;
		const Int top = cy - size / 2;
		const Color metal = scaleColorAlpha(GameMakeColor(211, 194, 153, 255), clampedOpacity);
		TheDisplay->drawOpenRect(left + size / 4, top, size / 2, size / 2, 1.0f, metal);
		TheDisplay->drawFillRect(left, top + size / 2, size, size / 2, metal);
	}

	DisplayString *countText = instance->getTextDisplayString();
	if (count > 0)
		drawShadowedText(countText, x, y + height * 5 / 18, width, height, 2,
			scaleColorAlpha(GameMakeColor(255, 255, 255, 255), clampedOpacity));
	if (availability == COMMAND_CANT_AFFORD)
	{
		const Int offset = countText && countText->getTextLength() > 0 ? -height / 4 : height * 5 / 18;
		drawShadowedText(instance->getTooltipDisplayString(), x, y + offset, width, height, 2,
			scaleColorAlpha(GameMakeColor(255, 89, 72, 255), clampedOpacity));
	}
}

void drawInjectedPalantirIcon(const Image *image, const AptResolved &placement, Real originX, Real originY, Real scale, Bool centered)
{
	if (!TheDisplay || !TheDisplay->hasImageTexture(image))
		return;
	const Real alpha = std::clamp(placement.mul[3], 0.0f, 1.0f);
	if (alpha <= 0.0f)
		return;
	const Real sx = scale * s_palantir.aspectX;
	const Real w = 100.0f * std::hypot(placement.matrix[0] * sx, placement.matrix[1] * scale);
	const Real h = 100.0f * std::hypot(placement.matrix[2] * sx, placement.matrix[3] * scale);
	const Real cx = centered
		? originX + placement.translate[0] * sx
		: originX + (placement.translate[0] + 50.0f * placement.matrix[0] + 50.0f * placement.matrix[2]) * sx;
	const Real cy = centered
		? originY + placement.translate[1] * scale
		: originY + (placement.translate[1] + 50.0f * placement.matrix[1] + 50.0f * placement.matrix[3]) * scale;
	const Int x0 = static_cast<Int>(std::round(cx - w * 0.5f));
	const Int y0 = static_cast<Int>(std::round(cy - h * 0.5f));
	const Int x1 = x0 + MAX(1, static_cast<Int>(std::round(w)));
	const Int y1 = y0 + MAX(1, static_cast<Int>(std::round(h)));
	TheDisplay->drawImage(image, x0, y0, x1, y1, scaleColorAlpha(0xFFFFFFFF, alpha));
}

void drawInjectedButton(GameWindow *window, const AptResolved &placement, Real originX, Real originY, Real scale, Bool drawGlass)
{
	if (!window || window->winIsHidden())
		return;
	const Real sx = scale * s_palantir.aspectX;
	const Real cx = originX + (placement.translate[0] + 50.0f * placement.matrix[0] + 50.0f * placement.matrix[2]) * sx;
	const Real cy = originY + (placement.translate[1] + 50.0f * placement.matrix[1] + 50.0f * placement.matrix[3]) * scale;
	const Real w = 100.0f * std::hypot(placement.matrix[0] * sx, placement.matrix[1] * scale);
	const Real h = 100.0f * std::hypot(placement.matrix[2] * sx, placement.matrix[3] * scale);
	const Int size = MAX(1, static_cast<Int>(std::round((w + h) * 0.5f)));
	const Int bx = static_cast<Int>(std::round(cx - size * 0.5f));
	const Int by = static_cast<Int>(std::round(cy - size * 0.5f));
	drawRetailButtonContent(window, window->winGetInstanceData(), bx, by, size, size, placement.mul[3], FALSE, FALSE, drawGlass, FALSE);
}

void drawInjectedSideButton(GameWindow *window, const AptResolved &placement, Real originX, Real originY, Real scale)
{
	if (!window || window->winIsHidden())
		return;
	const Real cx = originX + (placement.translate[0] + 50.0f * placement.matrix[0] + 50.0f * placement.matrix[2]) * scale;
	const Real cy = originY + (placement.translate[1] + 50.0f * placement.matrix[1] + 50.0f * placement.matrix[3]) * scale;
	const Real w = 100.0f * std::hypot(placement.matrix[0] * scale, placement.matrix[1] * scale);
	const Real h = 100.0f * std::hypot(placement.matrix[2] * scale, placement.matrix[3] * scale);
	const Int size = MAX(1, static_cast<Int>(std::round((w + h) * 0.5f)));
	const Int bx = static_cast<Int>(std::round(cx - size * 0.5f));
	const Int by = static_cast<Int>(std::round(cy - size * 0.5f));
	drawRetailButtonContent(window, window->winGetInstanceData(), bx, by, size, size, placement.mul[3], FALSE, FALSE, FALSE, FALSE);
}

void drawRetailSideColumn(GameWindow *window, WinInstanceData *)
{
	if (!s_sideColumn.active())
	{
		RetailEdges::drawSideColumnVine(window);
		return;
	}
	Int x, y, width, height;
	windowRect(window, x, y, width, height);
	const Real scale = width / SideBarDesignWidth;
	s_sideColumn.scene->drawPlayer(*s_sideColumn.player,
		static_cast<Real>(x) - SideBarStageOffsetX * scale,
		static_cast<Real>(y) - SideBarStageOffsetY * scale,
		scale, scale, 1.0f, isSideColumnPlacement);
}

void drawRetailCommand(GameWindow *window, WinInstanceData *instance)
{
	const Int slot = TheControlBar->getRetailSlot(window);
	const Bool radial = TheControlBar->isRetailRadialButton(window);
	if (s_palantir.active() && !radial && ((slot >= 0 && slot < RetailRingSlots) || slot >= MAX_COMMANDS_PER_SET))
		return;
	const Bool side = !radial && slot >= RetailRingSlots && slot < MAX_COMMANDS_PER_SET;
	if (s_sideColumn.active() && side)
		return;
	Int x, y, width, height;
	windowRect(window, x, y, width, height);
	drawRetailButtonContent(window, instance, x, y, width, height, 1.0f, radial, side, TRUE, TRUE);
}
}

Bool ControlBar::isOverRetailSocket(Int px, Int py) const
{
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const GameWindow *window = m_retailVisible[i];
		if (!window || (i >= RetailRingSlots && const_cast<GameWindow *>(window)->winIsHidden()))
			continue;
		Int x, y, width, height;
		windowRect(window, x, y, width, height);
		const Int pad = MAX(1, width / 12);
		if (px >= x - pad && px <= x + width + pad && py >= y - pad && py <= y + height + pad)
			return TRUE;
	}
	return FALSE;
}

Bool ControlBar::isOverRetailHud(Int px, Int py) const
{
	GameWindow *palantir = m_retailPortrait ? m_retailPortrait->winGetParent() : nullptr;
	return (palantir && isOverPalantirBody(palantir, px, py)) || isOverRetailSocket(px, py)
		|| RetailHeroBar::handleInput(GWM_MOUSE_POS, px, py) || RetailEdges::handleInput(GWM_MOUSE_POS, px, py);
}

GameWindow *ControlBar::getRetailRingWindow(Int slot) const
{
	return slot >= 0 && slot < RetailRingSlots ? m_retailVisible[slot] : nullptr;
}

GameWindow *ControlBar::getRetailSideWindow(Int slot) const
{
	const Int index = RetailRingSlots + slot;
	return !m_retailRadialMode && slot >= 0 && index < MAX_COMMANDS_PER_SET ? m_retailVisible[index] : nullptr;
}

GameWindow *ControlBar::getRetailTrayWindow(Int choice) const
{
	return choice >= 0 && choice < RetailTraySlots ? m_retailTrayButtons[choice] : nullptr;
}

void ControlBar::drawRetailSocketFills() const
{
	const Image *link = m_retailTrayAnchor ? findImage("UiRetailTrayLink") : nullptr;
	if (link && TheDisplay->hasImageTexture(link))
	{
		Int anchorX, anchorY, anchorWidth, anchorHeight;
		windowRect(m_retailTrayAnchor, anchorX, anchorY, anchorWidth, anchorHeight);
		for (Int i = 0; i < m_retailTrayCount; ++i)
		{
			Int x, y, width, height;
			windowRect(m_retailTrayButtons[i], x, y, width, height);
			const Real centerX = x + width * 0.5f;
			const Real centerY = y + height * 0.5f;
			const Real xToAnchor = anchorX + anchorWidth * 0.5f - centerX;
			const Real yToAnchor = anchorY + anchorHeight * 0.5f - centerY;
			const Real distance = std::hypot(xToAnchor, yToAnchor);
			if (distance <= 0.0f)
				continue;
			const Real downX = xToAnchor / distance;
			const Real downY = yToAnchor / distance;
			const Real scale = width / 36.0f;
			const Real midX = centerX + downX * 10.5f * scale;
			const Real midY = centerY + downY * 10.5f * scale;
			const Real halfWidth = 27.0f * scale;
			const ICoord2D left{ static_cast<Int>(std::round(midX - downY * halfWidth)),
				static_cast<Int>(std::round(midY + downX * halfWidth)) };
			const ICoord2D right{ static_cast<Int>(std::round(midX + downY * halfWidth)),
				static_cast<Int>(std::round(midY - downX * halfWidth)) };
			TheDisplay->drawTexturedLine(link, left, right, 69.0f * scale);
		}
	}

	for (Int i = 0; i < RetailRingSlots; ++i)
	{
		Int x, y, width, height;
		windowRect(m_retailVisible[i], x, y, width, height);
		const Int pad = MAX(1, width / 12);
		drawFilledCircle(x - pad, y - pad, width + 2 * pad, height + 2 * pad, GameMakeColor(4, 4, 4, 255));
	}
}

void ControlBar::drawRetailResourceText(Real opacity) const
{
	const UnsignedInt alpha = static_cast<UnsignedInt>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
	drawTextWindow(m_retailResources, 0, GameMakeColor(226, 181, 0, alpha));
}

void ControlBar::drawRetailCommandPointsText(Real opacity) const
{
	const UnsignedInt alpha = static_cast<UnsignedInt>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
	drawTextWindow(m_retailCommandPoints, 1, GameMakeColor(226, 181, 0, alpha));
}

void ControlBar::setRetailPowerButtonInput(Bool hovered, Bool pressed)
{
	if (!s_palantir.active())
		return;
	s_palantir.motion.setRimHovered(*s_palantir.player, RetailPalantirRim::PlayerMagic, hovered != FALSE);
	s_palantir.motion.setRimPressed(*s_palantir.player, RetailPalantirRim::PlayerMagic, pressed != FALSE);
}

void ControlBar::drawRetailTexts() const
{
	drawRetailResourceText(1.0f);
	drawRetailCommandPointsText(1.0f);
	drawRetailRankText();
}

void ControlBar::drawRetailRankText() const
{
	const Color text = GameMakeColor(236, 228, 206, 255);
	if (!m_retailPortrait->winIsHidden())
	{
		const Object* object = getRetailPortraitObject();
		const RetailRankInfo rankInfo = resolveRetailRankInfo(object, m_currContext, m_currentSelectedDrawable);
		const Bool timed = rankInfo.mode == RetailRankMode::Timed;
		const Bool ranked = rankInfo.mode == RetailRankMode::Ranked;
		if (timed || ranked)
		{
			const Int rank = rankInfo.rank;
			Int x, y, width, height;
			windowRect(m_retailPortrait, x, y, width, height);
			Int px, py, pwidth, pheight;
			windowRect(m_retailPortrait->winGetParent(), px, py, pwidth, pheight);
			const Real scale = pwidth / PalantirDesignWidth;
			const Int left = px + static_cast<Int>(std::floor(RankBar.x * scale + 0.5f));
			const Int top = py + static_cast<Int>(std::floor(RankBar.y * scale + 0.5f));
			const Int right = px + static_cast<Int>(std::floor((RankBar.x + RankBar.width) * scale + 0.5f));
			const Int bottom = py + static_cast<Int>(std::floor((RankBar.y + RankBar.height) * scale + 0.5f));
			const Int barWidth = std::max(8, right - left);
			const Int barHeight = std::max(4, bottom - top);
			if (timed || rank < rankInfo.maximumRank)
			{
				const RetailWorldUI::ShadedBarColors barColors{
					93, 73, 20, 232, 183, 51, 93, 73, 20,
					GameMakeColor(145, 150, 125, 255),
					GameMakeColor(29, 21, 10, 240)
				};
				TheDisplay->setCircularClip(x + width / 2, y + height / 2, MIN(width, height) / 2);
				RetailWorldUI::drawShadedBar(left, top, barWidth, barHeight, 1, 0, rankInfo.progress, barColors);
				TheDisplay->setCircularClip(0, 0, 0);
			}
			if (!m_retailLevelLabel)
				m_retailLevelLabel = TheDisplayStringManager->newDisplayString();
			GameFont* font = m_retailSelectionName->winGetFont();
			if (m_retailLevelLabel->getFont() != font)
				m_retailLevelLabel->setFont(font);
			if (m_retailLabelRank != rank)
			{
				UnicodeString level;
				if (timed)
					level = TheGameText->fetchOrSubstitute("APT:PalantirTimeRemaining", L"Time Remaining");
				else
					level.format(TheGameText->fetchOrSubstitute("APT:RankLabel", L"Level: %d"), rank);
				m_retailLevelLabel->setText(level);
				m_retailLabelRank = rank;
			}
			const Int labelX = px + static_cast<Int>(std::floor(RankLabel.x * scale + 0.5f));
			const Int labelY = py + static_cast<Int>(std::floor(RankLabel.y * scale + 0.5f));
			const Int labelW = std::max(1, px + static_cast<Int>(std::floor((RankLabel.x + RankLabel.width) * scale + 0.5f)) - labelX);
			const Int labelH = std::max(1, py + static_cast<Int>(std::floor((RankLabel.y + RankLabel.height) * scale + 0.5f)) - labelY);
			drawShadowedText(m_retailLevelLabel, labelX, labelY, labelW, labelH, 2, text);
		}
		else
			drawTextWindow(m_retailSelectionName, 2, GameMakeColor(255, 255, 255, 255));

		if (object && object->isKindOf(KINDOF_STRUCTURE) && object->isLocallyControlled() &&
			!object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			UnicodeString details;
			AsciiString label;
			Real discount;
			if (CostModifierUpgrade::retailLabel(*object, label, discount))
				details.format(TheGameText->fetchOrSubstitute(label.str(), L"Discount %d%%"), REAL_TO_INT_FLOOR(discount * 100.0f + 0.5f));

			Real radius, efficiency;
			if (TerrainResourceBehavior::getDisplayInfo(*object->getTemplate(), *object->getPosition(),
				*object->getControllingPlayer(), object, radius, efficiency))
			{
				UnicodeString percentage;
				percentage.format(TheGameText->fetchOrSubstitute("GUI:TerrainResourcePercentageClaimable", L"%d%%"),
					REAL_TO_INT_FLOOR(efficiency * 100.0f + 0.5f));
				if (!details.isEmpty())
					details.concat(L'\n');
				details.concat(percentage);
			}

			if (!details.isEmpty())
			{
				if (!m_retailBuildingDetails)
					m_retailBuildingDetails = TheDisplayStringManager->newDisplayString();
				m_retailBuildingDetails->setFont(m_retailSelectionName->winGetFont());
				if (m_retailBuildingDetails->getText().compare(details) != 0)
					m_retailBuildingDetails->setText(details);
				Int x, y, width, height;
				windowRect(m_retailPortrait, x, y, width, height);
				drawShadowedText(m_retailBuildingDetails, x, y + height / 3, width, height / 5, 2, text);
			}
		}
	}
}

Int ControlBar::getRetailSlot(const GameWindow *window) const
{
	window = retailRadialSource(window);
	const Int choice = getRetailTrayChoice(window);
	if (choice >= 0)
		return MAX_COMMANDS_PER_SET + choice;
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		if (m_commandWindows[i] == window)
			return m_retailSlotOf[i];
	return -1;
}

void ControlBar::getRetailProduction(const GameWindow *window, Int &count, Real &progress) const
{
	getRetailProductionEntries(window, count, progress);
}

const ProductionEntry *ControlBar::getRetailProductionEntries(const GameWindow *window, Int &count, Real &progress) const
{
	count = 0;
	progress = 0.0f;
	const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(const_cast<GameWindow *>(window)));
	if (command && m_currentSelectedDrawable && m_currContext == CB_CONTEXT_UNDER_CONSTRUCTION
		&& command->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT_CANCEL)
	{
		const Object *structure = m_currentSelectedDrawable->getObject();
		if (structure)
		{
			count = 1;
			progress = std::clamp(structure->getConstructionPercent() / 100.0f, 0.0f, 1.0f);
		}
		return nullptr;
	}
	if (!command || !m_currentSelectedDrawable || m_currContext != CB_CONTEXT_COMMAND)
		return nullptr;
	Object *factory = m_currentSelectedDrawable->getObject();
	ProductionUpdateInterface *production = factory ? factory->getProductionUpdateInterface() : nullptr;
	if (!production)
		return nullptr;

	const ProductionEntry *lastMatch = nullptr;
	const ThingTemplate *unit = command->getThingTemplate();
	if (command->getCommandType() == GUI_COMMAND_REVIVE)
		unit = getRetailHero(window);
	for (const ProductionEntry *entry = production->firstProduction(); entry; entry = production->nextProduction(entry))
	{
		Bool matches = FALSE;
		if (unit && (command->getCommandType() == GUI_COMMAND_UNIT_BUILD || command->getCommandType() == GUI_COMMAND_REVIVE))
			matches = entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject()->isEquivalentTo(unit);
		else if (command->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE || command->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE)
			matches = entry->getProductionType() == PRODUCTION_UPGRADE && entry->getProductionUpgrade() == command->getUpgradeTemplate();
		if (matches)
		{
			if (count == 0)
				progress = std::clamp(entry->getPercentComplete() / 100.0f, 0.0f, 1.0f);
			++count;
			lastMatch = entry;
		}
	}
	return lastMatch;
}

CBCommandStatus ControlBar::cancelRetailProduction(GameWindow *window) const
{
	if (!m_currentSelectedDrawable || !m_currentSelectedDrawable->isSelected()
		|| !m_currentSelectedDrawable->getObject() || !m_currentSelectedDrawable->getObject()->isLocallyControlled()
		|| !BitIsSet(window->winGetStatus(), WIN_STATUS_RIGHT_CLICK))
		return CBC_COMMAND_NOT_USED;
	const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
	if (command && m_currContext == CB_CONTEXT_UNDER_CONSTRUCTION
		&& command->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT_CANCEL)
	{
		TheMessageStream->appendMessage(GameMessage::MSG_DOZER_CANCEL_CONSTRUCT);
		return CBC_COMMAND_USED;
	}
	Int count;
	Real progress;
	const ProductionEntry *entry = getRetailProductionEntries(window, count, progress);
	if (entry && entry->getProductionType() == PRODUCTION_UNIT)
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CANCEL_UNIT_CREATE);
		msg->appendIntegerArgument(entry->getProductionID());
	}
	else if (entry && entry->getProductionType() == PRODUCTION_UPGRADE)
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CANCEL_UPGRADE);
		msg->appendIntegerArgument(entry->getProductionUpgrade()->getUpgradeNameKey());
	}
	return CBC_COMMAND_USED;
}

CommandAvailability ControlBar::getRetailButtonAvailability(GameWindow *window) const
{
	const Int slot = getRetailSlot(window);
	if (slot < 0 || slot >= MAX_COMMANDS_PER_SET || (m_currContext == CB_CONTEXT_MULTI_SELECT && !m_currentSelectedDrawable))
		return BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
	return m_retailAvailability[slot];
}

namespace
{
AutoAbilityBehavior* retailAutoAbility(const GameWindow* window, Drawable* selected)
{
	Object* object = selected ? selected->getObject() : nullptr;
	const CommandButton* button = static_cast<const CommandButton*>(GadgetButtonGetData(const_cast<GameWindow*>(window)));
	if (!object || !object->isLocallyControlled() || !button || button->isRetailPassive() ||
		!button->isAutoAbility() || !button->getSpecialPowerTemplate())
		return nullptr;
	return AutoAbilityBehavior::find(object, button->getSpecialPowerTemplate());
}
}

Bool ControlBar::hasRetailAutoAbility(const GameWindow* window) const
{
	return retailAutoAbility(window, m_currentSelectedDrawable) != nullptr;
}

Bool ControlBar::isRetailAutoAbilityOn(const GameWindow* window) const
{
	if (const AutoAbilityBehavior* behavior = retailAutoAbility(window, m_currentSelectedDrawable))
		return behavior->isAutoActive();
	return FALSE;
}

Bool ControlBar::toggleRetailAutoAbility(const GameWindow* window)
{
	if (!retailAutoAbility(window, m_currentSelectedDrawable))
		return FALSE;
	const Object* source = m_currentSelectedDrawable->getObject();
	const CommandSet* set = findCommandSet(source->getCommandSetString());
	const CommandButton* command = static_cast<const CommandButton*>(GadgetButtonGetData(const_cast<GameWindow*>(window)));
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		if (set->getCommandButton(slot) != command)
			continue;
		GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_AUTO_ABILITY);
		msg->appendObjectIDArgument(source->getID());
		msg->appendIntegerArgument(slot);
		return TRUE;
	}
	return FALSE;
}

void ControlBar::showRetailLevelTooltip() const
{
	const Object* object = getRetailPortraitObject();
	const RetailRankInfo rankInfo = resolveRetailRankInfo(object, m_currContext, m_currentSelectedDrawable);
	if (!TheMouse || !object || rankInfo.mode != RetailRankMode::Ranked)
		return;
	Mouse::RetailTooltip tooltip;
	tooltip.title = object->getDisplayName();
	tooltip.body.format(TheGameText->fetchOrSubstitute("TOOLTIP:Rank", L"Level: %d / Maximum Level: %d"),
		rankInfo.rank, rankInfo.maximumRank);
	TheMouse->setRetailTooltip(tooltip);
}

Int ControlBar::getRetailCommandCost(const CommandButton *command, const GameWindow *window) const
{
	Object *obj = m_currentSelectedDrawable ? m_currentSelectedDrawable->getObject() : nullptr;
	Player *player = obj ? obj->getControllingPlayer() : nullptr;
	if (!command || !player)
		return -1;
	switch (command->getCommandType())
	{
		case GUI_COMMAND_UNIT_BUILD:
			if (const ThingTemplate* unit = command->getThingTemplate())
			{
				const auto* production = obj->getProductionUpdateInterface();
				HeroRules::Price price;
				if (production && production->getUnitPriceOverride(unit, price))
					return price.cost;
			}
			[[fallthrough]];
		case GUI_COMMAND_DOZER_CONSTRUCT:
			return command->getThingTemplate() ? command->getThingTemplate()->calcCostToBuild(player) : -1;
		case GUI_COMMAND_PLAYER_UPGRADE:
		case GUI_COMMAND_OBJECT_UPGRADE:
			return command->getUpgradeTemplate() ? command->getUpgradeTemplate()->calcCostToBuild(player) : -1;
		case GUI_COMMAND_REVIVE:
		{
			const ThingTemplate *hero = getRetailHero(window);
			const auto* production = obj->getProductionUpdateInterface();
			HeroRules::Price price;
			if (hero && production && production->getUnitPriceOverride(hero, price))
				return price.cost;
			return hero ? HeroRoster::price(player, hero).cost : -1;
		}
		default:
			return -1;
	}
}

namespace
{
void applyRetailHeroTooltip(Mouse::RetailTooltip &tooltip, const Player &player, const ThingTemplate &hero, Int index)
{
	const Bool revive = HeroRoster::stateAt(&player, index) == HeroRules::State::Revivable;
	const auto &data = hero.getRotWKObjectData();
	const AsciiString &authored = revive ? data.reviveText : data.recruitText;
	UnicodeString title;
	title.format(TheGameText->fetchOrSubstitute(revive ? "CONTROLBAR:GenericReviveHero" : "CONTROLBAR:GenericRecruitHero", L"%s"),
		tooltip.title.str());
	tooltip.title = title;
	tooltip.body = TheGameText->fetchOrSubstitute(revive ? "CONTROLBAR:ToolTipGenericReviveHero" : "CONTROLBAR:ToolTipGenericRecruitHero", L"");
	if (!authored.isEmpty())
		tooltip.body = TheGameText->fetchOrSubstitute(authored.str(), tooltip.body.str());
	UnicodeString level;
	level.format(TheGameText->fetchOrSubstitute("APT:RankLabel", L"Level: %d"), HeroRoster::savedLevelAt(&player, index));
	tooltip.body.concat(L"\n");
	tooltip.body.concat(level);
}
}

void ControlBar::showRetailCommandTooltip(GameWindow *window) const
{
	const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
	if (!command || window->winIsHidden())
		return;
	RetailCommandReport report;
	if (!describeRetailCommand(window, report))
		return;
	Mouse::RetailTooltip tooltip;
	tooltip.title = report.title;
	tooltip.shortcut = report.shortcut;
	tooltip.body = report.body;
	tooltip.cost = report.cost;
	if (!report.reason.isEmpty())
	{
		tooltip.body.concat(L"\n");
		tooltip.body.concat(report.reason);
	}
	TheMouse->setRetailTooltip(tooltip);
}

Bool ControlBar::describeRetailCommand(GameWindow *window, RetailCommandReport &out) const
{
	const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
	if (!command)
		return FALSE;

	UnicodeString text;
	const ThingTemplate *hero = getRetailHero(window);
	const ThingTemplate *unit = command->getThingTemplate();
	const Bool formation = command->getCommandType() == GUI_COMMAND_HORDE_TOGGLE_FORMATION;
	const Int choice = formation ? getRetailFormationChoice(command) : getRetailTrayChoice(window);
	if (hero)
		unit = hero;
	const Object* selected = m_currentSelectedDrawable ? m_currentSelectedDrawable->getObject() : nullptr;
	if (hero)
	{
		const auto *profile = CreateAHeroSystem::getTemplateSelection(selected ? selected->getControllingPlayer() : nullptr, hero);
		if (profile)
			text.translate(profile->heroName.c_str());
		else
			text = hero->getDisplayName();
	}
	else
		text = TheGameText->fetchOrSubstitute(command->getRetailChoiceLabel(choice).str(), L"");
	if (text.isEmpty() && unit)
		text = unit->getDisplayName();
	if (text.isEmpty())
		return FALSE;

	if (!hero && text.find(L'&'))
	{
		UnicodeString label;
		for (const WideChar *ch = text.str(); *ch; ++ch)
		{
			if (*ch == L'&' && ch[1] && ch[1] != L' ')
				++ch;
			label.concat(*ch);
		}
		text = label;
	}

	const AsciiString& keyLabel = formation ? command->getRetailChoiceLabel(choice) : command->getTextLabel();
	AsciiString hotKey = TheHotKeyManager ? TheHotKeyManager->searchHotKey(keyLabel) : AsciiString::TheEmptyString;
	if (formation && hotKey.isEmpty() && TheHotKeyManager)
		hotKey = TheHotKeyManager->searchHotKey(command->getTextLabel());
	hotKey.toUpper();
	Mouse::RetailTooltip tooltip;
	tooltip.title = text;
	if (!hero && !command->isRetailPassive())
		tooltip.shortcut.translate(hotKey);
	tooltip.body = TheGameText->fetchOrSubstitute(command->getRetailChoiceDescription(choice).str(), L"");
	const Bool heroSlot = hero && command->getCommandType() == GUI_COMMAND_REVIVE;
	if (heroSlot && selected)
		applyRetailHeroTooltip(tooltip, *selected->getControllingPlayer(), *hero, getRetailHeroIndex(window));
	tooltip.cost = getRetailCommandCost(command, window);
	const CommandAvailability availability = getRetailButtonAvailability(window);
	out.command = command;
	out.availability = availability;
	UnicodeString reason;
	Int requiredRank = std::max(command->getRequiredRank(), CreateAHeroSystem::selectedPowerRank(selected, command));
	if (selected && (availability == COMMAND_RESTRICTED || availability == COMMAND_NOT_READY))
	{
		requiredRank = std::max(requiredRank, ExperienceLevelStore::rankForPower(selected, command->getSpecialPowerTemplate()));
		if (!HeroRoster::buttonUpgradesMet(command, selected->getControllingPlayer(), selected))
		{
			Int upgradeRank = 0;
			for (const UpgradeTemplate* upgrade : command->getNeededUpgrades())
			{
				const Int rank = ExperienceLevelStore::rankForUpgrade(selected, upgrade->getUpgradeName());
				if (command->isNeededUpgradeAny() && !rank)
				{
					upgradeRank = 0;
					break;
				}
				if (command->isNeededUpgradeAny())
					upgradeRank = rank && upgradeRank ? std::min(rank, upgradeRank) : rank;
				else
					upgradeRank = std::max(rank, upgradeRank);
			}
			requiredRank = std::max(requiredRank, upgradeRank);
		}
	}
	if (selected && requiredRank > selected->getExperienceTracker()->getRank())
		reason.format(L"Requires Level %d", requiredRank);
	else if (availability == COMMAND_CANT_AFFORD)
		reason = TheGameText->fetchOrSubstitute("TOOLTIP:TooltipNotEnoughMoneyToBuild", L"Not enough resources");
	else if (availability == COMMAND_RESTRICTED)
	{
		Object *obj = m_currentSelectedDrawable ? m_currentSelectedDrawable->getObject() : nullptr;
		CanMakeType makeType = CANMAKE_OK;
		if (obj && unit && (command->getCommandType() == GUI_COMMAND_UNIT_BUILD || command->getCommandType() == GUI_COMMAND_REVIVE))
			makeType = TheBuildAssistant->canMakeUnit(obj, unit);
		if (makeType == CANMAKE_QUEUE_FULL)
			reason = TheGameText->fetchOrSubstitute("TOOLTIP:TooltipCannotPurchaseBecauseQueueFull", L"Production queue is full");
		else if (makeType == CANMAKE_NO_COMMAND_POINTS)
			reason = TheGameText->fetchOrSubstitute("TOOLTIP:TooltipNoMoreCommandPoints", L"Not enough command points");
		else if (makeType == CANMAKE_MAXED_OUT_FOR_PLAYER || makeType == CANMAKE_PARKING_PLACES_FULL)
			reason.set(L"Unit limit reached");
		else
		{
			reason = TheGameText->fetchOrSubstitute(command->getLacksPrerequisiteLabel().str(), L"");
			if (reason.isEmpty() && !heroSlot)
			{
				if (makeType == CANMAKE_NO_PREREQ || !command->getNeededUpgrades().empty() || (obj && unit && !obj->getControllingPlayer()->canBuild(unit)))
					reason.set(L"Prerequisite missing");
				else
					reason.set(L"Unavailable");
			}
		}
	}
	out.title = tooltip.title;
	out.shortcut = tooltip.shortcut;
	out.body = tooltip.body;
	out.cost = tooltip.cost;
	out.reason = reason;
	return TRUE;
}

void ControlBar::reportRetailCommands(std::vector<RetailCommandReport> &out)
{
	out.clear();
	const Object *obj = isRetailHud() ? getRetailSelection() : nullptr;
	if (!obj)
		return;
	const CommandSet *set = findCommandSet(obj->getCommandSetString());
	Player *player = obj->getControllingPlayer();
	if (!set)
		return;
	for (Int index = 0; index < MAX_COMMANDS_PER_SET; ++index)
	{
		if (m_retailSlotOf[index] < 0)
			continue;
		GameWindow *window = m_commandWindows[index];
		const CommandButton *command = window ? static_cast<const CommandButton *>(GadgetButtonGetData(window)) : nullptr;
		if (!command)
			continue;
		Int entry = set->getCommandButton(index) == command ? index : -1;
		for (Int slot = MAX_COMMANDS_PER_SET; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET && entry < 0; ++slot)
			if (set->getCommandButton(slot) == command)
				entry = slot;
		if (entry < 0)
			continue;
		RetailCommandReport report;
		if (!describeRetailCommand(window, report))
		{
			report.command = command;
			report.availability = getRetailButtonAvailability(window);
			report.cost = getRetailCommandCost(command, window);
		}
		report.entry = entry;
		switch (command->getCommandType())
		{
			case GUI_COMMAND_UNIT_BUILD:
			case GUI_COMMAND_DOZER_CONSTRUCT:
				if (command->getThingTemplate() && player)
					report.buildFrames = command->getThingTemplate()->calcTimeToBuild(player);
				break;
			case GUI_COMMAND_PLAYER_UPGRADE:
			case GUI_COMMAND_OBJECT_UPGRADE:
				if (command->getUpgradeTemplate() && player)
					report.buildFrames = command->getUpgradeTemplate()->calcTimeToBuild(player);
				break;
			default:
				break;
		}
		out.push_back(report);
	}
	std::sort(out.begin(), out.end(), [](const RetailCommandReport &a, const RetailCommandReport &b) { return a.entry < b.entry; });
}

void initPalantirPlayer(GameWindow *palantir)
{
	s_palantir = PalantirPlayerHost{};
	s_palantir.window = palantir;
	s_palantir.scene = std::make_unique<AptScene>("Palantir", AptScene::PlayerMovie{});
	if (!s_palantir.scene->valid())
		return;
	s_palantir.player = s_palantir.scene->createPlayer();
	if (!s_palantir.player)
		return;
	s_palantir.player->placeAtRest("");
	s_palantir.aspectX = 1.0f;
	for (const AptResolved &placement : s_palantir.player->displayList())
	{
		if ((placement.instancePath == "PalantirFrame" || placement.instancePath == "PalantirButtons")
			&& std::fabs(placement.matrix[0] - 0.75f) < 0.05f)
		{
			s_palantir.aspectX = 4.0f / 3.0f;
			break;
		}
	}
	s_palantir.motion.reset();
	s_palantir.ringMotion.reset();
	s_palantir.player->setScriptedHook(UiMotionHandlers::hookFor([] {
		UiMotionState state;
		state.hovered = s_palantir.motion.rimHovered(RetailPalantirRim::PlayerMagic);
		state.pressed = s_palantir.motion.rimPressed(RetailPalantirRim::PlayerMagic);
		state.enabled = s_palantir.motion.rimEnabled(RetailPalantirRim::PlayerMagic);
		const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		const bool hasSpellStore = player && player->getRetailSpellStore() != nullptr;
		state.selected = hasSpellStore && player->getSciencePurchasePoints() > 0;
		state.count = s_palantir.ringMotion.openTrayCount();
		return state;
	}));
	for (Int slot = 0; slot < RetailRingSlots; ++slot)
	{
		s_palantir.scene->setContent("CommandButtons/" + std::to_string(slot),
			[slot](const AptResolved &placement, Real x, Real y, Real scale) {
				if (TheControlBar)
					drawInjectedButton(TheControlBar->getRetailRingWindow(slot), placement, x, y, scale, FALSE);
			});
	}
	for (Int anchor = 0; anchor < RetailTrayAnchors; ++anchor)
	{
		for (Int choice = 0; choice < RetailTraySlots; ++choice)
		{
			const std::string path = "CommandButtons/subMenu" + std::to_string(anchor)
				+ "/trays/" + std::to_string(choice) + "/rot/bttnFrame";
			s_palantir.scene->setContent(path,
				[anchor, choice](const AptResolved &placement, Real x, Real y, Real scale) {
					if (TheControlBar && s_palantir.ringMotion.openTrayAnchor() == anchor)
						drawInjectedButton(TheControlBar->getRetailTrayWindow(choice), placement, x, y, scale, TRUE);
				});
		}
	}
	s_palantir.scene->setContent("PalantirFrame", [](const AptResolved &placement, Real x, Real y, Real scale) {
		const Real palantirY = y + PalantirStageOffsetY * scale;
		const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (const AptScene *frame = findFactionFrame(player))
			frame->drawFrameAt(0, x + FrameExportOrigin.x * scale, palantirY + FrameExportOrigin.y * scale, scale, scale);
		else
		{
			const UnsignedInt alpha = static_cast<UnsignedInt>(std::clamp(placement.mul[3], 0.0f, 1.0f) * 255.0f);
			drawDesignImage(playerIsEvil(player) ? "UiRetailFrameEvil" : "UiRetailFrameGood", Frame,
				static_cast<Int>(std::round(x)), static_cast<Int>(std::round(palantirY)), scale,
				GameMakeColor(255, 255, 255, alpha));
		}
	});
	s_palantir.scene->setContent("PalantirButtons/Buttons/PlayerMagic/rankText", [](const AptResolved &placement, Real, Real, Real) {
		if (s_palantir.window)
			RetailEdges::drawPalantirPowerText(s_palantir.window, placement.mul[3]);
	});
	s_palantir.scene->setContent("ResourceBar/Resources", [](const AptResolved &placement, Real, Real, Real) {
		if (TheControlBar)
			TheControlBar->drawRetailResourceText(placement.mul[3]);
	});
	s_palantir.scene->setContent("ResourceBar/CommandPoints", [](const AptResolved &placement, Real, Real, Real) {
		if (TheControlBar)
			TheControlBar->drawRetailCommandPointsText(placement.mul[3]);
	});
	s_palantir.scene->setContent("ResourceBar/ResourceIcon/~Enabled", [](const AptResolved &placement, Real x, Real y, Real scale) {
		drawInjectedPalantirIcon(findImage("Resource_Icon"), placement, x, y, scale, FALSE);
	});
	s_palantir.scene->setContent("ResourceBar/PlayerFactionIcon/FactionIcon", [](const AptResolved &placement, Real x, Real y, Real scale) {
		const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (!player)
			return;
		AsciiString name;
		name.format("ResourceBar_%s", player->getSide().str());
		drawInjectedPalantirIcon(findImage(name.str()), placement, x, y, scale, TRUE);
	});
	const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const bool hasSpellStore = player && player->getRetailSpellStore() != nullptr;
	s_palantir.motion.setTheme(*s_palantir.player, playerIsEvil(player) != FALSE, true, hasSpellStore);
	s_palantir.motion.setCountersVisible(*s_palantir.player, true, true);
	const Int initDown = player ? player->getSkillPointsLevelDown() : 0;
	const Int initUp = player ? player->getSkillPointsLevelUp() : 0;
	const Real initProgress = initUp > initDown
		? std::clamp(Real(player->getSkillPoints() - initDown) / Real(initUp - initDown), 0.0f, 1.0f)
		: 0.0f;
	s_palantir.motion.setPowerProgress(*s_palantir.player, initProgress);
	s_palantir.motion.setPowerPointsFlash(*s_palantir.player, false);
	s_palantir.lastPowerPoints = player ? player->getSciencePurchasePoints() : 0;
	s_palantir.lastClockTick = UiClock::instance().tickCount();
	s_palantir.ringMotion.setOpen(*s_palantir.player, false);
	s_palantir.motion.advance(*s_palantir.player, 33);
}

void initSideColumnPlayer(GameWindow *sideBar)
{
	s_sideColumn = SideColumnPlayerHost{};
	s_sideColumn.window = sideBar;
	s_sideColumn.scene = std::make_unique<AptScene>("InGameSideCommandBar", AptScene::PlayerMovie{});
	if (!s_sideColumn.scene->valid())
		return;
	s_sideColumn.player = s_sideColumn.scene->createPlayer();
	if (!s_sideColumn.player)
		return;
	s_sideColumn.player->placeAtRest("");
	s_sideColumn.motion.reset();
	for (Int slot = 0; slot < RetailSideColumnMotion::Slots; ++slot)
	{
		s_sideColumn.scene->setContent("ButtonSet/Button" + std::to_string(slot) + "/Button",
			[slot](const AptResolved &placement, Real x, Real y, Real scale) {
				if (TheControlBar)
					drawInjectedSideButton(TheControlBar->getRetailSideWindow(slot), placement, x, y, scale);
			});
	}
	s_sideColumn.lastClockTick = UiClock::instance().tickCount();
	s_sideColumn.motion.setOpen(*s_sideColumn.player, false);
	s_sideColumn.player->advance(33);
}

void ControlBar::initRetailHud()
{
	s_rimButton = RimNone;
	GameWindow *master = m_contextParent[CP_MASTER];
	m_contextParent[CP_COMMAND] = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:CommandWindow"));
	m_retailPortrait = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:CameoWindow"));
	m_retailSelectionName = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:SelectionName"));
	m_retailResources = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:Resources"));
	m_retailCommandPoints = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:CommandPoints"));
	GameWindow *palantir = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:Palantir"));
	GameWindow *radarBack = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:RadarBackground"));
	GameWindow *frame = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:PalantirFrame"));
	GameWindow *menuButton = TheWindowManager->winGetWindowFromId(palantir, NAMEKEY("ControlBar.wnd:RetailMenuButton"));
	if (!m_contextParent[CP_COMMAND] || !m_retailPortrait || !m_retailSelectionName || !m_retailResources
		|| !m_retailCommandPoints || !palantir || !radarBack || !frame || !menuButton)
		throw INIException("RetailHud.wnd is missing a required window");

	palantir->winSetDrawFunc(drawRetailPalantirBack);
	radarBack->winSetDrawFunc(drawRetailRadarBack);
	palantir->winSetInputFunc(retailPalantirInput);
	GameWindow *radar = TheWindowManager->winGetWindowFromId(palantir, NAMEKEY("ControlBar.wnd:LeftHUD"));
	if (radar)
		radar->winSetInputFunc(retailRadarInput);
	menuButton->winSetInputFunc(retailMenuButtonInput);
	menuButton->winSetTooltipFunc(retailMenuButtonTooltip);
	GameWindow *sideBar = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:SideBar"));
	if (!sideBar)
		throw INIException("RetailHud.wnd is missing the side bar");
	sideBar->winSetInputFunc(retailSideBarInput);
	frame->winSetDrawFunc(drawRetailPalantirFrame);
	m_retailPortrait->winSetDrawFunc(drawRetailPortrait);
	m_retailPortrait->winSetInputFunc(retailPortraitInput);
	m_retailPortrait->winSetTooltipFunc(retailLevelTooltip);
	initRetailPowers(palantir);
	initPalantirPlayer(palantir);

	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		AsciiString name;
		if (i < RetailRingSlots)
			name.format("ControlBar.wnd:RingButton%d", i + 1);
		else
			name.format("ControlBar.wnd:SideButton%02d", i - RetailRingSlots + 1);
		m_retailVisible[i] = TheWindowManager->winGetWindowFromId(master, TheNameKeyGenerator->nameToKey(name));
		name.format("ControlBar.wnd:ButtonCommand%02d", i + 1);
		m_retailHolders[i] = TheWindowManager->winGetWindowFromId(m_contextParent[CP_COMMAND], TheNameKeyGenerator->nameToKey(name));
		if (!m_retailVisible[i] || !m_retailHolders[i])
			throw INIException("RetailHud.wnd is missing a command button");
		m_retailVisible[i]->winSetOwner(master);
		m_retailVisible[i]->winSetDrawFunc(drawRetailCommand);
		m_retailVisible[i]->winSetTooltipFunc(retailCommandTooltip);
		m_retailHolders[i]->winSetOwner(master);
		m_commandWindows[i] = m_retailHolders[i];
		m_retailSlotOf[i] = -1;
	}
	for (Int i = 0; i < RetailTraySlots; ++i)
	{
		AsciiString name;
		name.format("ControlBar.wnd:TrayButton%d", i + 1);
		GameWindow *button = TheWindowManager->winGetWindowFromId(master, TheNameKeyGenerator->nameToKey(name));
		if (!button)
			throw INIException("RetailHud.wnd is missing a tray button");
		button->winSetOwner(master);
		button->winSetDrawFunc(drawRetailCommand);
		button->winSetTooltipFunc(retailCommandTooltip);
		m_retailTrayButtons[i] = button;
	}
	initRetailRadial(master);
	for (Int i = 0; i < RETAIL_RADIAL_BUTTONS; ++i)
	{
		m_retailRadial[i]->winSetDrawFunc(drawRetailCommand);
		m_retailRadial[i]->winSetTooltipFunc(retailCommandTooltip);
	}
	palantir->winSetTooltipFunc(retailPalantirTooltip);
	for (GameWindow *child = palantir->winGetChild(); child; child = child->winGetNext())
		if (!child->winGetTooltipFunc())
			child->winSetTooltipFunc(retailPalantirTooltip);
	RetailHeroBar::init(master);
	RetailEdges::init(master);
	initSideColumnPlayer(sideBar);
	sideBar->winSetDrawFunc(drawRetailSideColumn);
	RetailNotification::init(master);
	m_contextParent[CP_COMMAND]->winHide(TRUE);
	switchToContext(CB_CONTEXT_NONE, nullptr);
}

void ControlBar::resetRetailCommandWindows()
{
	closeRetailTray();
	resetRetailRadial();
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		m_retailVisible[i]->winHide(TRUE);
		BitClear(m_retailVisible[i]->winGetInstanceData()->m_state, WIN_STATE_SELECTED | WIN_STATE_HILITED);
		m_retailHolders[i]->winHide(TRUE);
		GadgetButtonSetData(m_retailHolders[i], nullptr);
		m_commandWindows[i] = m_retailHolders[i];
		m_retailSlotOf[i] = -1;
		m_retailHeroOf[i] = -1;
		m_retailAvailability[i] = COMMAND_AVAILABLE;
	}
	m_retailShownMask = 0;
}

const Object* ControlBar::getRetailSelection() const
{
	const Drawable* draw = m_currentSelectedDrawable;
	if (!draw && m_currContext == CB_CONTEXT_MULTI_SELECT)
		draw = TheInGameUI->getFirstSelectedDrawable();
	return draw ? draw->getObject() : nullptr;
}

const Object* ControlBar::getRetailPortraitObject() const
{
	return TheGameLogic ? TheGameLogic->findObjectByID(m_retailPortraitObject) : nullptr;
}

const Object* ControlBar::getRetailFormationSource(const CommandButton* command) const
{
	if (m_currContext != CB_CONTEXT_MULTI_SELECT)
		return getRetailSelection();
	for (const Drawable* drawable : *TheInGameUI->getAllSelectedDrawables())
	{
		const Object* object = drawable->getObject();
		if (!object || !object->isLocallyControlled() || object->isKindOf(KINDOF_IGNORED_IN_GUI))
			continue;
		const CommandSet* set = TheRetailCommandCatalog->findCommandSet(object->getCommandSetString());
		const Int slot = set ? set->findRetailMultiSelectFormationSlot() : -1;
		if (slot >= 0 && set->getCommandButton(slot) == command)
			return object;
	}
	return nullptr;
}

Int ControlBar::getRetailFormationChoice(const CommandButton* command) const
{
	const HordeContain* horde = HordeContain::get(getRetailFormationSource(command));
	return horde && horde->isAlternateFormation() ? 1 : 0;
}

Int ControlBar::getRetailTrayChoice(const GameWindow *control) const
{
	if (control)
		for (Int i = 0; i < RetailTraySlots; ++i)
			if (m_retailTrayButtons[i] == control)
				return i;
	return -1;
}

Bool ControlBar::closeRetailTray()
{
	if (!m_retailTrayAnchor)
		return FALSE;
	m_retailTrayAnchor = nullptr;
	m_retailTrayCount = 0;
	if (s_palantir.active())
		s_palantir.ringMotion.closeTray(*s_palantir.player, false);
	for (GameWindow *button : m_retailTrayButtons)
	{
		button->winHide(TRUE);
		BitClear(button->winGetInstanceData()->m_state, WIN_STATE_SELECTED | WIN_STATE_HILITED);
		GadgetButtonSetData(button, nullptr);
	}
	return TRUE;
}

Bool ControlBar::isOverRetailTray(Int px, Int py) const
{
	if (!m_retailTrayAnchor)
		return FALSE;
	for (Int i = -1; i < m_retailTrayCount; ++i)
	{
		Int x, y, width, height;
		windowRect(i < 0 ? m_retailTrayAnchor : m_retailTrayButtons[i], x, y, width, height);
		if (px >= x && px < x + width && py >= y && py < y + height)
			return TRUE;
	}
	return FALSE;
}

Bool ControlBar::toggleRetailTray(GameWindow *control, const CommandButton *command)
{
	const Int slot = getRetailSlot(control);
	if (slot < 0 || slot >= RetailTrayAnchors || !usesToggleTray(command))
		return FALSE;
	if (control == m_retailTrayAnchor)
		return closeRetailTray();

	closeRetailTray();
	if (command->getCommandType() == GUI_COMMAND_TOGGLE_STANCE)
	{
		const Object* obj = getRetailSelection();
		const CommandSet* set = obj ? findCommandSet(obj->getCommandSetString()) : nullptr;
		for (Int i = 0; set && i < CommandButtonRules::RETAIL_COMMANDS_PER_SET && m_retailTrayCount < RetailTraySlots; ++i)
		{
			const CommandButton* choice = set->getCommandButton(i);
			if (choice && choice->getCommandType() == GUI_COMMAND_SET_STANCE)
				setControlCommand(m_retailTrayButtons[m_retailTrayCount++], choice, FALSE);
		}
	}
	else
	{
		m_retailTrayCount = 2;
		for (Int i = 0; i < m_retailTrayCount; ++i)
			setControlCommand(m_retailTrayButtons[i], command, FALSE);
	}

	if (m_retailTrayCount == 0)
		return FALSE;
	m_retailTrayAnchor = control;
	if (s_palantir.active())
	{
		s_palantir.ringMotion.openTray(*s_palantir.player, slot, m_retailTrayCount);
		s_palantir.ringMotion.triggerToggleFlash(*s_palantir.player, slot);
	}
	updateRetailTray();
	return TRUE;
}

void ControlBar::updateRetailTray()
{
	if (!m_retailTrayAnchor)
		return;
	if (m_retailTrayAnchor->winIsHidden() || getRetailButtonAvailability(m_retailTrayAnchor) == COMMAND_RESTRICTED)
	{
		closeRetailTray();
		return;
	}

	GameWindow *palantir = m_retailTrayAnchor->winGetParent();
	Int x, y, width, height;
	windowRect(palantir, x, y, width, height);
	const Real scale = width / PalantirDesignWidth;
	const Int slot = getRetailSlot(m_retailTrayAnchor);
	const Object* obj = getRetailSelection();
	for (Int i = 0; i < m_retailTrayCount; ++i)
	{
		GameWindow *window = m_retailTrayButtons[i];
		const CommandButton* command = static_cast<const CommandButton*>(GadgetButtonGetData(window));
		const Coord2D center = m_retailTrayCount == 3 ? RetailTrayTriple[slot][i] : RetailTrayPair[slot][i];
		const Int size = MAX(1, static_cast<Int>(std::round(36.0f * scale)));
		Int currentWidth, currentHeight;
		window->winGetSize(&currentWidth, &currentHeight);
		if (currentWidth != size || currentHeight != size)
			window->winSetSize(size, size);
		window->winSetPosition(x + static_cast<Int>(std::round(center.x * scale)) - size / 2,
			y + static_cast<Int>(std::round(center.y * scale)) - size / 2);
		if (command->getCommandType() == GUI_COMMAND_SET_STANCE)
		{
			const CommandAvailability availability = getCommandAvailability(command, const_cast<Object*>(obj), window);
			window->winEnable(availability == COMMAND_AVAILABLE || availability == COMMAND_ACTIVE);
		}
		else
			window->winEnable(command->canUseRetailToggle(obj, 1 - i));
		window->winHide(FALSE);
	}
}

Bool ControlBar::executeRetailTrayHotKey(const AsciiString& key, GameWindow *mappedControl)
{
	if (mappedControl)
	{
		const Int slot = getRetailSlot(mappedControl);
		if (slot < 0 || slot >= MAX_COMMANDS_PER_SET)
			return FALSE;
		const CommandButton* command = static_cast<const CommandButton*>(GadgetButtonGetData(mappedControl));
		if (!command || !command->isRetailButtonUsable())
			return FALSE;
		if (command->getCommandType() == GUI_COMMAND_HORDE_TOGGLE_FORMATION)
		{
			const AsciiString actionKey = TheHotKeyManager->searchHotKey(command->getRetailChoiceLabel(getRetailFormationChoice(command)));
			if (actionKey.isNotEmpty() && actionKey.compareNoCase(key) != 0)
				return TRUE;
		}
		else if (!command->canUseRetailToggle(getRetailSelection(), -1))
			return FALSE;
		if (command->isDoubleClick() && !checkRetailDoubleClick(command))
			return TRUE;
		if (processRetailCommand(command, mappedControl, nullptr) != CBC_COMMAND_USED)
			return FALSE;
		closeRetailTray();
		return TRUE;
	}

	for (Int i = 0; i < m_retailTrayCount; ++i)
	{
		GameWindow *window = m_retailTrayButtons[i];
		if (window->winIsHidden() || !BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED))
			continue;
		const CommandButton* command = static_cast<const CommandButton*>(GadgetButtonGetData(window));
		const AsciiString hotkey = TheHotKeyManager->searchHotKey(command->getRetailChoiceLabel(i));
		const AsciiString toggleKey = command->getCommandType() == GUI_COMMAND_SET_STANCE
			? AsciiString::TheEmptyString : TheHotKeyManager->searchHotKey(command->getTextLabel());
		if (hotkey.isNotEmpty() && hotkey.compareNoCase(key) == 0 && hotkey.compareNoCase(toggleKey) != 0)
		{
			TheWindowManager->winSendSystemMsg(window->winGetOwner(), GBM_SELECTED, (WindowMsgData)window, window->winGetWindowId());
			return TRUE;
		}
	}
	return FALSE;
}

Bool ControlBar::retailExtraEntryUsable(const CommandButton *command, const Object *obj) const
{
	if (!command || !obj || BitIsSet(command->getOptions(), SCRIPT_ONLY) || command->getCommandType() == GUI_COMMAND_EXIT_CONTAINER)
		return FALSE;
	const Player *player = obj->getControllingPlayer();
	const SpecialPowerTemplate *power = command->getSpecialPowerTemplate();
	if (BitIsSet(command->getOptions(), NEED_SPECIAL_POWER_SCIENCE) && power && player
		&& power->getRequiredScience() != SCIENCE_INVALID && !player->hasScience(power->getRequiredScience()))
		return FALSE;
	return TRUE;
}

Bool ControlBar::retailEntryShown(const CommandSet *commandSet, Int entry, const CommandButton *command, Object *obj, Int &hero) const
{
	hero = -1;
	if (!command || !command->isShowButton())
		return FALSE;
	if (!obj)
		return TRUE;
	if (!command->isValidContainerForCommand(obj))
		return FALSE;
	if (command->getCommandType() == GUI_COMMAND_REVIVE)
	{
		hero = HeroRoster::reviveSlotForEntry(commandSet, entry);
		const HeroRules::Slot slot = HeroRoster::slotFor(obj->getControllingPlayer(), obj, command, hero);
		if (slot == HeroRules::Slot::Hidden)
			return FALSE;
		return slot != HeroRules::Slot::Disabled || !command->hasRotwkOption(CommandButtonRules::ROTWK_HIDE_WHILE_DISABLED);
	}
	if (!command->hasRotwkOption(CommandButtonRules::ROTWK_HIDE_WHILE_DISABLED))
		return TRUE;
	GameWindow *probe = m_retailHolders[MIN(entry, MAX_COMMANDS_PER_SET - 1)];
	const CommandAvailability availability = getCommandAvailability(command, obj, probe);
	return availability != COMMAND_HIDDEN && availability != COMMAND_RESTRICTED && availability != COMMAND_CANT_AFFORD;
}

void ControlBar::collectRetailPlacements(const CommandSet *commandSet, Object *obj, Int initialVisible,
	std::vector<RetailPlacement> &placements) const
{
	placements.clear();
	Int side = RetailRingSlots;
	const Int entries = commandSet ? static_cast<Int>(CommandButtonRules::RETAIL_COMMANDS_PER_SET) : static_cast<Int>(MAX_COMMANDS_PER_SET);
	for (Int i = 0; i < entries; ++i)
	{
		const CommandButton *command = nullptr;
		if (i < MAX_COMMANDS_PER_SET)
		{
			GameWindow *holder = m_retailHolders[i];
			if (holder->winIsHidden())
				continue;
			command = static_cast<const CommandButton *>(GadgetButtonGetData(holder));
		}
		else
		{
			command = commandSet->getCommandButton(i);
			if (!retailExtraEntryUsable(command, obj))
				continue;
		}
		if (!command || !command->isShowButton() || command->getCommandType() == GUI_COMMAND_SET_STANCE ||
			(command->getCommandType() == GUI_COMMAND_CANCEL_NEIGHBORHOOD && !WallHubBehavior::canCancelSpan(obj)) ||
			(m_retailRadialMode && !command->isRadial() && !command->isInPalantir()))
			continue;
		Int slot = -1;
		Int hero = -1;
		if (i < RetailRingSlots && command->isInPalantir() && !m_retailRange.active())
			slot = i;
		else if (command->getCommandType() != GUI_COMMAND_NONE
			&& command->isRetailSideColumnEligible()
			&& CommandButtonRules::inSideColumn(i, commandSet ? m_retailRange : CommandButtonRules::VisibleRange(), initialVisible) && side < MAX_COMMANDS_PER_SET
			&& retailEntryShown(commandSet, i, command, obj, hero))
			slot = side++;
		if (slot >= 0)
			placements.push_back(RetailPlacement{ i, command, slot, hero });
	}
}

void ControlBar::assignRetailSlots(const CommandSet *commandSet, Object *obj, Int initialVisible)
{
	const UnsignedInt objectID = obj ? static_cast<UnsignedInt>(obj->getID()) : 0;
	if (commandSet && objectID != m_retailRangeObject)
	{
		m_retailRange = CommandButtonRules::VisibleRange();
		m_retailRangeObject = objectID;
	}
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		m_retailHeroOf[i] = -1;

	if (commandSet)
		beginRetailRadial(obj);
	std::vector<RetailPlacement> placements;
	collectRetailPlacements(commandSet, obj, initialVisible, placements);

	Bool used[MAX_COMMANDS_PER_SET] = {};
	for (const RetailPlacement &placement : placements)
		if (placement.entry < MAX_COMMANDS_PER_SET)
			used[placement.entry] = TRUE;

	m_retailShownMask = 0;
	for (const RetailPlacement &placement : placements)
	{
		Int index = placement.entry;
		if (index >= MAX_COMMANDS_PER_SET)
		{
			index = 0;
			while (index < MAX_COMMANDS_PER_SET && used[index])
				++index;
			if (index >= MAX_COMMANDS_PER_SET)
				break;
			used[index] = TRUE;
		}
		GameWindow *target = m_retailVisible[placement.slot];
		setControlCommand(target, placement.command);
		const GUICommandType type = placement.command->getCommandType();
		const Bool cancelableProduction = placement.command->hasRotwkOption(CommandButtonRules::ROTWK_CANCELABLE)
			&& (type == GUI_COMMAND_UNIT_BUILD || type == GUI_COMMAND_REVIVE
				|| type == GUI_COMMAND_PLAYER_UPGRADE || type == GUI_COMMAND_OBJECT_UPGRADE);
		setRetailRightClick(target, cancelableProduction || hasRetailAutoAbility(target));
		const Bool passive = placement.command->isRetailPassive();
		const Bool enabled = !passive && (placement.entry >= MAX_COMMANDS_PER_SET
			|| BitIsSet(m_retailHolders[placement.entry]->winGetStatus(), WIN_STATUS_ENABLED));
		target->winEnable(enabled);
		m_retailAvailability[placement.slot] = enabled ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		target->winHide(FALSE);
		GadgetButtonSetText(target, UnicodeString::TheEmptyString);
		m_commandWindows[index] = target;
		m_retailSlotOf[index] = placement.slot;
		m_retailHeroOf[placement.slot] = placement.hero;
		if (placement.hero >= 0)
			applyRetailHeroImage(target, placement.hero);
		m_retailShownMask |= 1ull << placement.entry;
	}
	finishRetailRadial(placements);
	if (obj)
		updateContextCommand();
	updateRetailHud();
}

void ControlBar::checkRetailPlacements()
{
	if ((m_currContext != CB_CONTEXT_COMMAND && m_currContext != CB_CONTEXT_MULTI_SELECT) || !m_currentSelectedDrawable)
		return;
	Object *obj = m_currentSelectedDrawable->getObject();
	if (!obj)
		return;
	const CommandSet *commandSet = findCommandSet(obj->getCommandSetString());
	if (!commandSet)
		return;
	std::vector<RetailPlacement> placements;
	collectRetailPlacements(commandSet, obj, commandSet->getInitialVisible(), placements);
	unsigned long long mask = 0;
	for (const RetailPlacement &placement : placements)
		mask |= 1ull << placement.entry;
	if (mask != m_retailShownMask)
		markUIDirty();
}

Int ControlBar::getRetailHeroIndex(const GameWindow *window) const
{
	const Int slot = getRetailSlot(window);
	return slot >= 0 && slot < MAX_COMMANDS_PER_SET ? m_retailHeroOf[slot] : -1;
}

const ThingTemplate *ControlBar::getRetailHero(const GameWindow *window) const
{
	const Int hero = getRetailHeroIndex(window);
	if (hero < 0 || !m_currentSelectedDrawable || !m_currentSelectedDrawable->getObject())
		return nullptr;
	return HeroRoster::heroAt(m_currentSelectedDrawable->getObject()->getControllingPlayer(), hero);
}

void ControlBar::applyRetailHeroImage(GameWindow *window, Int hero) const
{
	const Object *obj = m_currentSelectedDrawable ? m_currentSelectedDrawable->getObject() : nullptr;
	const Player *player = obj ? obj->getControllingPlayer() : nullptr;
	const ThingTemplate *heroTemplate = HeroRoster::heroAt(player, hero);
	if (!heroTemplate)
		return;
	const Image *image = heroTemplate->getButtonImage();
	const auto *profile = CreateAHeroSystem::getTemplateSelection(player, heroTemplate);
	if (profile)
	{
		const auto *heroClass = CreateAHeroSystem::findClassByUpgrade(profile->classUpgrade.c_str());
		const auto *type = CreateAHeroSystem::findSubClassByUpgrade(heroClass, profile->subClassUpgrade.c_str());
		if (type)
			if (const auto *portrait = TheMappedImageCollection->findImageByName(type->buttonImage))
				image = portrait;
	}
	else if (HeroRoster::stateAt(player, hero) == HeroRules::State::Revivable)
	{
		if (const Image *revive = RetailHeroBar::reviveImage(heroTemplate))
			image = revive;
	}
	if (image)
		window->winSetEnabledImage(0, image);
}

CommandAvailability ControlBar::getRetailCommandAvailability(const CommandButton *command, Object *obj, GameWindow *win) const
{
	switch (command->getCommandType())
	{
		case GUI_COMMAND_CANCEL_NEIGHBORHOOD:
			return WallHubBehavior::canCancelSpan(obj) ? COMMAND_AVAILABLE : COMMAND_HIDDEN;
		case GUI_COMMAND_START_SELF_REPAIR:
			return GettingBuiltBehavior::canOrderRebuild(obj, ThePlayerList->getLocalPlayer())
				? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_CLOSE_GATE:
		case GUI_COMMAND_OPEN_GATE:
		case GUI_COMMAND_TOGGLE_GATE:
			return GateOpenAndCloseBehavior::resolveForControl(obj) && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)
				? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_CASTLE_UNPACK:
			return CastleBehavior::find(obj) && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION)
				? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_PUSH_VISIBLE_COMMAND_RANGE:
		case GUI_COMMAND_POP_VISIBLE_COMMAND_RANGE:
			return COMMAND_AVAILABLE;
		case GUI_COMMAND_WAKE_AUTO_PICKUP:
			return AutoPickUpUpdate::canUseButton(obj, command) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_BLOODTHIRSTY:
			return BloodthirstyUpdate::find(obj) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_ONE_RING:
			return obj && obj->getStealth() && obj->getStealth()->canToggleRing() ?
				COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_SPECIAL_POWER_TOGGLE:
		{
			const CommandButton* effective = command->resolveRetailToggleButton(obj);
			if (!effective || !effective->isRetailButtonUsable() || !effective->isModelConditionAllowed(obj) ||
				!effective->isValidContainerForCommand(obj))
				return COMMAND_RESTRICTED;
			const SpecialPowerTemplate* power = effective->getSpecialPowerTemplate();
			const SpecialPowerModuleInterface* mod = (obj && power) ? obj->getSpecialPowerModule(power) : nullptr;
			return mod && mod->isReady() ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		}
		case GUI_COMMAND_TOGGLE_WEAPON:
		case GUI_COMMAND_HORDE_TOGGLE_FORMATION:
			return command->canUseRetailToggle(obj, -1) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_TOGGLE_WEAPONSET:
			return (usesToggleTray(command)
				? command->canUseRetailToggle(obj, 0) || command->canUseRetailToggle(obj, 1)
				: command->canUseRetailToggle(obj, -1)) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_TOGGLE_STANCE:
		case GUI_COMMAND_SET_STANCE:
			return StancesBehavior::find(obj) ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_TOGGLE_NO_AUTO_ACQUIRE:
			return obj && obj->getAI() ? COMMAND_AVAILABLE : COMMAND_RESTRICTED;
		case GUI_COMMAND_REVIVE:
		{
			if (getRetailSlot(win) < 0)
				return COMMAND_AVAILABLE;
			const Int hero = getRetailHeroIndex(win);
			const Player *player = obj->getControllingPlayer();
			switch (HeroRoster::slotFor(player, obj, command, hero))
			{
				case HeroRules::Slot::Hidden:
					return COMMAND_HIDDEN;
				case HeroRules::Slot::Disabled:
					return COMMAND_RESTRICTED;
				case HeroRules::Slot::Busy:
					return COMMAND_AVAILABLE;
				default:
					break;
			}
			const CanMakeType makeType = TheBuildAssistant->canMakeUnit(obj, HeroRoster::heroAt(player, hero));
			return makeType == CANMAKE_OK ? COMMAND_AVAILABLE
				: makeType == CANMAKE_NO_MONEY ? COMMAND_CANT_AFFORD : COMMAND_RESTRICTED;
		}
		default:
			return COMMAND_RESTRICTED;
	}
}

CBCommandStatus ControlBar::processRetailCommand(const CommandButton *command, GameWindow *control, Object *obj)
{
	switch (command->getCommandType())
	{
		case GUI_COMMAND_WAKE_AUTO_PICKUP:
		{
			const Object* source = obj ? obj : getRetailSelection();
			const Int slot = getRetailSlot(control);
			if (slot < 0 || !AutoPickUpUpdate::canUseButton(source, command))
				return CBC_COMMAND_NOT_USED;
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_HORDE_COMMAND);
			msg->appendObjectIDArgument(source->getID());
			msg->appendIntegerArgument(slot);
			msg->appendIntegerArgument(-1);
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_ONE_RING:
		{
			const Int slot = getRetailSlot(control);
			if (slot < 0 || !obj || !obj->getStealth() || !obj->getStealth()->canToggleRing())
				return CBC_COMMAND_NOT_USED;
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_HORDE_COMMAND);
			msg->appendObjectIDArgument(obj->getID());
			msg->appendIntegerArgument(slot);
			msg->appendIntegerArgument(-1);
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_SPECIAL_POWER_TOGGLE:
		{
			const Object* source = obj ? obj : getRetailSelection();
			const CommandButton* effective = command->resolveRetailToggleButton(source);
			const SpecialPowerTemplate* power = effective ? effective->getSpecialPowerTemplate() : nullptr;
			if (!source || !effective || !effective->isRetailButtonUsable() || !effective->isModelConditionAllowed(source) ||
				!effective->isValidContainerForCommand(source) || !power)
				return CBC_COMMAND_NOT_USED;
			if (BitIsSet(effective->getOptions(), COMMAND_OPTION_NEED_TARGET))
			{
				if (TheInGameUI)
					TheInGameUI->setGUICommand(effective);
				return CBC_COMMAND_USED;
			}
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER);
			msg->appendIntegerArgument(power->getID());
			msg->appendIntegerArgument(effective->getOptions());
			msg->appendObjectIDArgument(source->getID());
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_BLOODTHIRSTY:
			if (!BloodthirstyUpdate::find(obj) || !TheInGameUI)
				return CBC_COMMAND_NOT_USED;
			TheInGameUI->setGUICommand(command);
			return CBC_COMMAND_USED;
		case GUI_COMMAND_CANCEL_NEIGHBORHOOD:
			if (!WallHubBehavior::canCancelSpan(obj))
				return CBC_COMMAND_NOT_USED;
			TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_CANCEL_WALL_SPAN)->appendObjectIDArgument(obj->getID());
			return CBC_COMMAND_USED;
		case GUI_COMMAND_START_SELF_REPAIR:
		{
			if (!GettingBuiltBehavior::canOrderRebuild(obj, ThePlayerList->getLocalPlayer()))
				return CBC_COMMAND_NOT_USED;
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_REPAIR);
			msg->appendObjectIDArgument(obj->getID());
			msg->appendIntegerArgument(command->getCommandType());
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_CASTLE_UNPACK:
			if (!CastleBehavior::find(obj))
				return CBC_COMMAND_NOT_USED;
			TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_CASTLE_UNPACK)->appendObjectIDArgument(obj->getID());
			return CBC_COMMAND_USED;
		case GUI_COMMAND_CLOSE_GATE:
		case GUI_COMMAND_OPEN_GATE:
		case GUI_COMMAND_TOGGLE_GATE:
		{
			if (!GateOpenAndCloseBehavior::resolveForControl(obj))
				return CBC_COMMAND_NOT_USED;
			GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_GATE);
			msg->appendObjectIDArgument(obj->getID());
			msg->appendIntegerArgument(command->getCommandType());
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_HORDE_TOGGLE_FORMATION:
		case GUI_COMMAND_TOGGLE_WEAPON:
		case GUI_COMMAND_TOGGLE_WEAPONSET:
		{
			const Bool formation = command->getCommandType() == GUI_COMMAND_HORDE_TOGGLE_FORMATION;
			const Object* source = formation ? getRetailFormationSource(command) : getRetailSelection();
			const CommandSet* set = source ? findCommandSet(source->getCommandSetString()) : nullptr;
			const Int choice = getRetailTrayChoice(control);
			for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
			{
				if (set->getCommandButton(slot) != command)
					continue;
				GameMessage* msg = TheMessageStream->appendMessage(GameMessage::MSG_RETAIL_HORDE_COMMAND);
				msg->appendObjectIDArgument(source->getID());
				msg->appendIntegerArgument(slot);
				msg->appendIntegerArgument(choice < 0 ? -1 : 1 - choice);
				if (formation)
					closeRetailTray();
				return CBC_COMMAND_USED;
			}
			return CBC_COMMAND_NOT_USED;
		}
		case GUI_COMMAND_PUSH_VISIBLE_COMMAND_RANGE:
			m_retailRange = CommandButtonRules::pushRange(command->getCommandRangeStart(), command->getCommandRangeCount());
			markUIDirty();
			return CBC_COMMAND_USED;
		case GUI_COMMAND_POP_VISIBLE_COMMAND_RANGE:
			m_retailRange = CommandButtonRules::VisibleRange();
			markUIDirty();
			return CBC_COMMAND_USED;
		case GUI_COMMAND_TOGGLE_STANCE:
		case GUI_COMMAND_SET_STANCE:
		{
			const StancesBehavior *stances = StancesBehavior::find(obj ? obj : getRetailSelection());
			const std::vector<Int> &cycle = command->getStances();
			if (!stances || cycle.empty())
				return CBC_COMMAND_NOT_USED;
			const Int stance = command->getCommandType() == GUI_COMMAND_SET_STANCE ? cycle.front()
				: AttributeModifierRules::nextStance(cycle, stances->getStance());
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SET_STANCE);
			msg->appendIntegerArgument(stance);
			markUIDirty();
			return CBC_COMMAND_USED;
		}
		case GUI_COMMAND_REVIVE:
		{
			const ThingTemplate *hero = getRetailHero(control);
			applyRetailHeroImage(control, getRetailHeroIndex(control));
			ProductionUpdateInterface *production = obj ? obj->getProductionUpdateInterface() : nullptr;
			if (!hero || !production)
				return CBC_COMMAND_NOT_USED;
			for (const ProductionEntry *entry = production->firstProduction(); entry; entry = production->nextProduction(entry))
			{
				if (entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject()->isEquivalentTo(hero))
				{
					if (command->hasRotwkOption(CommandButtonRules::ROTWK_CANCELABLE))
					{
						GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CANCEL_UNIT_CREATE);
						msg->appendIntegerArgument(entry->getProductionID());
					}
					return CBC_COMMAND_USED;
				}
			}
			const CanMakeType makeType = TheBuildAssistant->canMakeUnit(obj, hero);
			if (makeType == CANMAKE_NO_MONEY)
			{
				TheInGameUI->message("GUI:NotEnoughMoneyToBuild");
				return CBC_COMMAND_USED;
			}
			if (makeType == CANMAKE_NO_COMMAND_POINTS)
			{
				TheInGameUI->message("GUI:ErrorNoMoreCommandPoints");
				return CBC_COMMAND_USED;
			}
			if (makeType != CANMAKE_OK)
				return CBC_COMMAND_USED;
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
			msg->appendIntegerArgument(hero->getTemplateID());
			msg->appendIntegerArgument(production->requestUniqueUnitID());
			return CBC_COMMAND_USED;
		}
		default:
			return CBC_COMMAND_NOT_USED;
	}
}

Bool CommandButton::canUseRetailToggle(const Object* object, Int state) const
{
	if (getCommandType() != GUI_COMMAND_HORDE_TOGGLE_FORMATION && getCommandType() != GUI_COMMAND_TOGGLE_WEAPONSET &&
		getCommandType() != GUI_COMMAND_TOGGLE_WEAPON)
		return FALSE;
	if (!object || object->isEffectivelyDead() || object->isDisabled() ||
		object->testScriptStatusBit(OBJECT_STATUS_SCRIPT_DISABLED) ||
		object->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED) ||
		BitIsSet(getOptions(), SCRIPT_ONLY) ||
		!m_showButton ||
		!m_isClickable ||
		hasRotwkOption(CommandButtonRules::ROTWK_NONPRESSABLE) ||
		!HeroRoster::buttonUpgradesMet(this, object->getControllingPlayer(), object))
		return FALSE;
	if (std::max(getRequiredRank(), CreateAHeroSystem::selectedPowerRank(object, this)) > object->getExperienceTracker()->getRank())
		return FALSE;
	if (!isModelConditionAllowed(object) || !isValidContainerForCommand(object))
		return FALSE;
	const Bool mounted = object->testWeaponSetFlag(WEAPONSET_MOUNTED);
	if ((mounted && hasRotwkOption(CommandButtonRules::ROTWK_UNMOUNTED_ONLY)) ||
		(!mounted && hasRotwkOption(CommandButtonRules::ROTWK_MOUNTED_ONLY)) ||
		(object->isAirborneTarget() && hasRotwkOption(CommandButtonRules::ROTWK_ON_GROUND_ONLY)))
		return FALSE;
	if (BitIsSet(getOptions(), MUST_BE_STOPPED) && object->getAI() && object->getAI()->isMoving())
		return FALSE;
	if (getCommandType() == GUI_COMMAND_TOGGLE_WEAPON)
		return getNextWeaponToggleSlot(object) != WEAPONSLOT_COUNT;
	if (getCommandType() == GUI_COMMAND_TOGGLE_WEAPONSET)
		return getFlagsUsedForToggle().any();
	const HordeContain* horde = HordeContain::get(object);
	return horde && horde->canSetAlternateFormation(state < 0 ? !horde->isAlternateFormation() : state != 0);
}

const CommandButton* CommandButton::resolveRetailToggleButton(const Object* obj) const
{
	if (m_command != GUI_COMMAND_SPECIAL_POWER_TOGGLE ||
		m_toggleButtonName.isEmpty() || !obj)
		return this;
	const CommandButton* toggleBtn = TheRetailCommandCatalog
		? TheRetailCommandCatalog->findCommandButton(m_toggleButtonName)
		: (TheControlBar ? TheControlBar->findCommandButton(m_toggleButtonName) : nullptr);
	if (!toggleBtn || toggleBtn == this)
		return this;
	if (m_specialPower)
	{
		for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
		{
			const SpecialPowerUpdateInterface* update = (*module)->getSpecialPowerUpdateInterface();
			if (update && update->isPowerCurrentlyInUse(this))
				return toggleBtn;
		}
		if (ToggleHiddenSpecialAbilityUpdate::timerProgress(obj, m_specialPower) >= 0.0f)
			return toggleBtn;
		const SpecialPowerModuleInterface* primaryMod = obj->getSpecialPowerModule(m_specialPower);
		const SpecialPowerTemplate* togglePower = toggleBtn->getSpecialPowerTemplate();
		const SpecialPowerModuleInterface* toggleMod = togglePower ? obj->getSpecialPowerModule(togglePower) : nullptr;
		if (primaryMod && !primaryMod->isReady() && toggleMod && toggleMod->isReady())
			return toggleBtn;
	}
	return this;
}

void ControlBar::populateRetailUnderConstruction(Object *obj)
{
	const CommandButton *cancel = findCommandButton("Command_CancelConstruction");
	GameWindow *target = m_retailVisible[0];
	if (obj && cancel && obj->isLocallyControlled())
	{
		setControlCommand(target, cancel);
		setRetailRightClick(target, TRUE);
		target->winEnable(TRUE);
		target->winHide(FALSE);
		m_commandWindows[0] = target;
		m_retailSlotOf[0] = 0;
		beginRetailRadial(obj);
		addRetailRadialMirror(target, cancel, 0);
	}
	setPortraitByObject(obj);
	updateRetailHud();
}

void ControlBar::updateRetailCounters()
{
	const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!player)
		return;
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const Int money = static_cast<Int>(player->getMoney()->countMoney());
	UnicodeString text;
	if (money != m_retailMoney)
	{
		m_retailMoney = money;
		text.format(L"%d", money);
		GadgetStaticTextSetText(m_retailResources, text);
	}
	if (m_retailUsedPoints >= 0 && now >= m_retailCounterFrame && now - m_retailCounterFrame < CounterInterval)
		return;
	m_retailCounterFrame = now;

	const Int used = player->getCommandPointsUsed();
	const Int maximum = player->getCommandPointsTotal();

	if (used != m_retailUsedPoints || maximum != m_retailMaxPoints)
	{
		m_retailUsedPoints = used;
		m_retailMaxPoints = maximum;
		text.format(L"%d/%d", used, maximum);
		GadgetStaticTextSetText(m_retailCommandPoints, text);
	}
}

void ControlBar::updateRetailHud()
{
	updateRetailPowers();
	checkRetailPlacements();
	updateRetailTray();
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		if (m_retailSlotOf[i] < 0)
			continue;
		GameWindow *window = m_commandWindows[i];
		Int count = 0;
		Real progress = 0.0f;
		getRetailProduction(window, count, progress);
		const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(window));
		UnicodeString text;
		if (count > 0 && m_currContext != CB_CONTEXT_UNDER_CONSTRUCTION && command && command->showsProductionCount())
			text.format(L"%d", count);
		WinInstanceData *instance = window->winGetInstanceData();
		if (instance->getText().compare(text) != 0)
			GadgetButtonSetText(window, text);

		if (getRetailButtonAvailability(window) == COMMAND_CANT_AFFORD)
		{
			const Int cost = getRetailCommandCost(command, window);
			if (cost >= 0)
			{
				UnicodeString costText;
				costText.format(L"%d", cost);
				if (instance->getTooltipText().compare(costText) != 0)
					instance->setTooltipText(costText);
				instance->getTooltipDisplayString()->setFont(instance->getFont());
			}
		}
	}
	updateRetailCounters();
	if (s_palantir.active())
	{
		const Player *player = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		const bool hasSpellStore = player && !m_isObserverCommandBar && player->getRetailSpellStore() != nullptr;
		const Int powerPoints = player ? player->getSciencePurchasePoints() : 0;
		const bool hasSelection = m_retailPortrait && !m_retailPortrait->winIsHidden();
		s_palantir.ringMotion.setOpen(*s_palantir.player, true);
		for (Int slot = 0; slot < RetailRingSlots; ++slot)
		{
			GameWindow *w = m_retailVisible[slot];
			const bool visible = w && !w->winIsHidden();
			const CommandAvailability avail = visible ? getRetailButtonAvailability(w) : COMMAND_HIDDEN;
			const bool enabled = visible && (avail == COMMAND_AVAILABLE || avail == COMMAND_ACTIVE);
			WinInstanceData *inst = w ? w->winGetInstanceData() : nullptr;
			const bool hovered = enabled && inst && BitIsSet(inst->getState(), WIN_STATE_HILITED);
			const bool pressed = enabled && inst && BitIsSet(inst->getState(), WIN_STATE_SELECTED);
			const bool passive = visible && avail == COMMAND_PASSIVE;
			Int prodCount = 0;
			Real prodProgress = 0.0f;
			if (visible)
				getRetailProduction(w, prodCount, prodProgress);
			const auto *cmd = visible ? static_cast<const CommandButton *>(GadgetButtonGetData(w)) : nullptr;
			const bool queued = prodCount > 0 && cmd && cmd->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT_CANCEL;
			const bool autoOn = visible && !queued && isRetailAutoAbilityOn(w);
			s_palantir.ringMotion.setButtonVisible(*s_palantir.player, slot, visible);
			s_palantir.ringMotion.setButtonEnabled(*s_palantir.player, slot, enabled);
			s_palantir.ringMotion.setButtonHovered(*s_palantir.player, slot, hovered);
			s_palantir.ringMotion.setButtonPressed(*s_palantir.player, slot, pressed);
			s_palantir.ringMotion.setButtonPassive(*s_palantir.player, slot, passive);
			s_palantir.ringMotion.setAutoAbility(*s_palantir.player, slot, autoOn);
		}
		s_palantir.motion.setTheme(*s_palantir.player, playerIsEvil(player) != FALSE, hasSelection || true, hasSpellStore);
		s_palantir.motion.setRimEnabled(*s_palantir.player, RetailPalantirRim::PlayerMagic, hasSpellStore);
		s_palantir.motion.setRimHighlighted(*s_palantir.player, RetailPalantirRim::PlayerMagic, hasSpellStore && powerPoints > 0);
		s_palantir.motion.setPowerPointsFlash(*s_palantir.player, false);
		if (hasSpellStore && s_palantir.lastPowerPoints >= 0 && powerPoints > s_palantir.lastPowerPoints)
			s_palantir.motion.triggerPowerLevelUp(*s_palantir.player);
		s_palantir.lastPowerPoints = powerPoints;
		const Int down = player ? player->getSkillPointsLevelDown() : 0;
		const Int up = player ? player->getSkillPointsLevelUp() : 0;
		const Real progress = up > down
			? std::clamp(Real(player->getSkillPoints() - down) / Real(up - down), 0.0f, 1.0f)
			: 0.0f;
		s_palantir.motion.setPowerProgress(*s_palantir.player, progress);
		s_palantir.motion.setCountersVisible(*s_palantir.player, true, true);
		const Bool atCap = m_retailMaxPoints > 0 && m_retailUsedPoints >= m_retailMaxPoints;
		if (atCap && !s_palantir.wasAtCap)
			s_palantir.motion.triggerCommandPointsFlash(*s_palantir.player);
		s_palantir.wasAtCap = atCap;
		const uint64_t clockTick = UiClock::instance().tickCount();
		const UnsignedInt elapsed = clockTick != s_palantir.lastClockTick ? UiClock::instance().elapsedSinceLastTick() : 0;
		s_palantir.lastClockTick = clockTick;
		const std::vector<AptAction> events = s_palantir.motion.advance(*s_palantir.player, elapsed);
		if (TheAudio)
		{
			for (const AptAction &action : events)
			{
				if (action.kind == AptAction::Kind::Sound && !action.name.empty())
				{
					AudioEventRTS sound(action.name.c_str());
					TheAudio->addAudioEvent(&sound);
				}
			}
		}
	}
	if (s_sideColumn.active())
	{
		bool anySideVisible = false;
		for (Int slot = 0; slot < RetailSideColumnMotion::Slots; ++slot)
		{
			GameWindow *w = getRetailSideWindow(slot);
			const bool visible = w && !w->winIsHidden();
			if (visible)
				anySideVisible = true;
			const CommandAvailability avail = visible ? getRetailButtonAvailability(w) : COMMAND_HIDDEN;
			s_sideColumn.motion.setButtonState(*s_sideColumn.player, slot, visible, avail == COMMAND_PASSIVE);
		}
		s_sideColumn.motion.setOpen(*s_sideColumn.player, anySideVisible);
		s_sideColumn.motion.syncFrames(*s_sideColumn.player);
		const uint64_t clockTick = UiClock::instance().tickCount();
		const UnsignedInt elapsed = clockTick != s_sideColumn.lastClockTick ? UiClock::instance().elapsedSinceLastTick() : 0;
		s_sideColumn.lastClockTick = clockTick;
		if (elapsed > 0)
			s_sideColumn.player->advance(elapsed);
		const std::vector<AptAction> events = s_sideColumn.player->takeEvents();
		if (TheAudio)
		{
			for (const AptAction &action : events)
			{
				if (action.kind == AptAction::Kind::Sound && !action.name.empty())
				{
					AudioEventRTS sound(action.name.c_str());
					TheAudio->addAudioEvent(&sound);
				}
			}
		}
	}
	updateRetailRadial();
	RetailHeroBar::update();
	RetailEdges::update();
	RetailNotification::update();
}

const Image* ControlBar::getRetailButtonImage(GameWindow *window) const
{
	const Image *image = window->winGetEnabledImage(0);
	const CommandButton *command = static_cast<const CommandButton*>(GadgetButtonGetData(window));
	const Object *obj = getRetailSelection();
	if (command && command->getCommandType() == GUI_COMMAND_HORDE_TOGGLE_FORMATION)
		obj = getRetailFormationSource(command);
	const Int choice = getRetailTrayChoice(window);
	if (choice >= 0 && command && command->getCommandType() != GUI_COMMAND_SET_STANCE)
		return choice == 1 && command->getToggleButtonImage() ? command->getToggleButtonImage() : command->getButtonImage();
	if (command && command->hasRotwkOption(CommandButtonRules::ROTWK_TOGGLE_IMAGE_ON_FORMATION))
		if (const HordeContain* horde = HordeContain::get(obj))
			if (horde->isAlternateFormation() && command->getToggleButtonImage())
				return command->getToggleButtonImage();
	if (command && obj && command->getCommandType() == GUI_COMMAND_TOGGLE_STANCE)
	{
		const StancesBehavior *stances = StancesBehavior::find(obj);
		const Int index = stances ? AttributeModifierRules::stanceImageIndex(command->getStances(), stances->getStance()) : -1;
		const std::vector<AsciiString> &names = command->getStateImageNames();
		if (index >= 0 && index < static_cast<Int>(names.size()))
		{
			if (const Image *stanceImage = TheMappedImageCollection->findImageByName(names[index]))
				return stanceImage;
		}
		return image;
	}
	if (command && obj && command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_TOGGLE)
	{
		const CommandButton* effective = command->resolveRetailToggleButton(obj);
		if (effective && effective != command && effective->getButtonImage())
			return effective->getButtonImage();
		return image;
	}
	if (command && obj && command->getCommandType() == GUI_COMMAND_TOGGLE_WEAPON &&
		command->hasRotwkOption(CommandButtonRules::ROTWK_TOGGLE_IMAGE_ON_WEAPON))
	{
		const Int index = command->getWeaponToggleIndex(obj);
		if (index == 1 && command->getToggleButtonImage())
			return command->getToggleButtonImage();
		const auto& names = command->getStateImageNames();
		if (index == 2 && index < static_cast<Int>(names.size()))
			if (const Image* alternate = findImage(names[index].str()))
				return alternate;
		return image;
	}
	if (!command || !obj || !command->getToggleButtonImage() ||
		!command->hasRotwkOption(CommandButtonRules::ROTWK_TOGGLE_IMAGE_ON_WEAPONSET) || !command->getFlagsUsedForToggle().any())
		return image;
	return obj->getWeaponSetFlags().testForAll(command->getFlagsUsedForToggle()) ? command->getToggleButtonImage() : image;
}

Real ControlBar::getRetailRecharge(const GameWindow *window) const
{
	const CommandButton *command = static_cast<const CommandButton *>(GadgetButtonGetData(const_cast<GameWindow *>(window)));
	if (!command || command->isRetailPassive() || !m_currentSelectedDrawable)
		return -1.0f;
	Object *obj = m_currentSelectedDrawable->getObject();
	const CommandButton *effective = command->getCommandType() == GUI_COMMAND_SPECIAL_POWER_TOGGLE
		? command->resolveRetailToggleButton(obj)
		: command;
	if (!effective || !effective->getSpecialPowerTemplate() ||
		(effective->getCommandType() != GUI_COMMAND_SPECIAL_POWER &&
		 effective->getCommandType() != GUI_COMMAND_SPECIAL_POWER_TOGGLE))
		return -1.0f;
	if (obj)
	{
		const Real effect = ToggleHiddenSpecialAbilityUpdate::timerProgress(obj, effective->getSpecialPowerTemplate());
		if (effect >= 0.0f)
			return effect;
	}
	SpecialPowerModuleInterface *power = obj ? obj->getSpecialPowerModule(effective->getSpecialPowerTemplate()) : nullptr;
	if (!power || power->isReady())
		return -1.0f;
	return std::clamp(power->getPercentReady(), 0.0f, 1.0f);
}
