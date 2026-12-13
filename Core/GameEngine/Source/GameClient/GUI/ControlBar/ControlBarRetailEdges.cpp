#include "PreRTS.h"

#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/INI.h"
#include "Lib/RGBColor.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"

#include "GameClient/ControlBar.h"
#include "GameClient/AptScene.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/HotKey.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/RetailHudExtras.h"
#include "GameClient/RetailHudSettings.h"
#include "GameClient/RetailOverlayMotion.h"
#include "GameClient/RetailSpellbookMotion.h"
#include "GameClient/UiClock.h"
#include "GameClient/UiHudRules.h"
#include "GameClient/UiScale.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

namespace
{
constexpr Int SpellSlots = 24;
constexpr Real SpellButtonX = 12.0f;
constexpr Real SpellButtonY = 462.0f;
constexpr Real SpellButtonSize = 42.0f;
constexpr Real SpellSpacing = 46.0f;
constexpr Real SpellCapOffset = 34.0f;

struct VinePiece
{
	const char *image;
	Real y;
	Real width;
	Real height;
};

constexpr VinePiece SpellVine[] = {
	{ "UiRetailSpellVine1", 448.0f, 46.0f, 117.0f },
	{ "UiRetailSpellVine2", 387.0f, 57.0f, 74.0f },
	{ "UiRetailSpellVine3", 350.0f, 29.0f, 62.0f },
	{ "UiRetailSpellVine4", 315.0f, 24.0f, 61.0f },
	{ "UiRetailSpellVine5", 259.0f, 32.0f, 65.0f },
	{ "UiRetailSpellVine2", 203.0f, 57.0f, 74.0f },
	{ "UiRetailSpellVine3", 166.0f, 29.0f, 62.0f },
	{ "UiRetailSpellVine4", 130.0f, 24.0f, 61.0f },
	{ "UiRetailSpellVine5", 80.0f, 32.0f, 65.0f },
	{ "UiRetailSpellVine2", 34.0f, 57.0f, 74.0f },
	{ "UiRetailSpellVineTop", 0.0f, 33.0f, 82.0f },
};
constexpr VinePiece SpellVineCap = { "UiRetailSpellVineTop", 0.0f, 33.0f, 82.0f };

constexpr Real PalantirDesignWidth = 470.0f;
constexpr Real PowerDiscX = 102.9f;
constexpr Real PowerDiscY = 60.0f;
constexpr Real PowerDiscSize = 50.2f;
constexpr Real PowerTextX = 128.5f;
constexpr Real PowerTextY = 85.3f;
constexpr Int PowerTextSize = 26;

constexpr Real ClockCharSpacing = 8.0f;
constexpr Real ClockTextY = 19.0f;

constexpr Real NoteAspect = 4.0f / 3.0f;
constexpr UnsignedInt NoteOpenMs = 200;
constexpr UnsignedInt NoteFadeMs = 500;
constexpr UnsignedInt NoteUntilDismissed = std::numeric_limits<UnsignedInt>::max();

struct SpellEntry
{
	const CommandButton *command = nullptr;
};

struct EdgeState
{
	GameWindow *spellBook = nullptr;
	GameWindow *sideBar = nullptr;
	GameWindow *clock = nullptr;
	std::vector<SpellEntry> spells;
	Int pressed = -1;
	std::array<DisplayString *, 8> clockChars = {};
	std::wstring clockShown;
	DisplayString *powerText = nullptr;
	Int powerShown = -1;
	GameFont *clockFont = nullptr;
	GameFont *powerFont = nullptr;
	Real fontScale = 0.0f;
};

struct NoteType
{
	AsciiString title;
	AsciiString icon;
};

struct NoteSettings
{
	AsciiString font = "Albertus MT";
	Int size = 16;
	Bool bold = FALSE;
	RGBColor color = {1.0f, 0.8f, 0.0f};
	AsciiString audio = "Gui_DaveBox";
	std::map<AsciiString, NoteType> types;
};

NoteSettings &noteSettings()
{
	static NoteSettings settings;
	return settings;
}

struct NoteMessage
{
	UnicodeString title;
	UnicodeString body;
	const Image *portrait;
	UnsignedInt holdMs;
};

struct NoteState
{
	GameWindow *window = nullptr;
	GameWindow *hudParent = nullptr;
	std::unique_ptr<AptScene> scene;
	std::unique_ptr<AptScene> playerScene;
	std::unique_ptr<AptPlayer> player;
	RetailNotificationMotion motion;
	uint64_t lastClockTick = 0;
	UnsignedInt shownMs = 0;
	Real drawOpacity = 1.0f;
	AptScene::Box artBounds;
	AptScene::Box topBounds;
	AptScene::Box bottomBounds;
	AptScene::Box bodyBounds;
	AptScene::Box iconBounds;
	AptScene::Box headingBounds;
	AptScene::Box messageBounds;
	AptScene::Box closeBounds;
	DisplayString *title = nullptr;
	DisplayString *text = nullptr;
	std::deque<NoteMessage> pending;
	const Image *portrait = nullptr;
	UnsignedInt start = 0;
	UnsignedInt holdMs = 0;
	Bool open = FALSE;
	Bool pressed = FALSE;

	Bool playerActive() const
	{
		return playerScene && playerScene->valid() && player != nullptr;
	}
};

struct ClockPlayerHost
{
	std::unique_ptr<AptScene> scene;
	std::unique_ptr<AptPlayer> player;
	RetailClockMotion motion;
	uint64_t lastClockTick = 0;
	Real offsetX = 0.0f;
	Real offsetY = 0.0f;

	Bool active() const
	{
		return scene && scene->valid() && player != nullptr;
	}
};

EdgeState s_edges;
NoteState s_note;
ClockPlayerHost s_clock;

struct SpellbookPlayerHost
{
	std::unique_ptr<AptScene> scene;
	std::unique_ptr<AptPlayer> player;
	RetailSpellbookColumnMotion motion;
	uint64_t lastClockTick = 0;

	Bool active() const
	{
		return scene && scene->valid() && player != nullptr;
	}
};

SpellbookPlayerHost s_spellbook;

Bool isSpellbookPlacement(const AptResolved &placement)
{
	if (placement.instancePath.find("/~Enabled/") != std::string::npos
		|| placement.instancePath.find("/~Disabled/") != std::string::npos
		|| placement.instancePath.find("/Timer/") != std::string::npos)
		return FALSE;
	return TRUE;
}

Real uiScale()
{
	return static_cast<Real>(UiScale::scale(TheDisplay->getWidth(), TheDisplay->getHeight()));
}

const Image *findImage(const char *name)
{
	return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
}

Int roundPixel(Real value)
{
	return static_cast<Int>(std::floor(value + 0.5f));
}

struct Box
{
	Int x0;
	Int y0;
	Int x1;
	Int y1;
	Int width() const { return x1 - x0; }
	Int height() const { return y1 - y0; }
	Bool contains(Int x, Int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};

Box windowBox(const GameWindow *window, Real scale, Real x, Real y, Real width, Real height)
{
	Int left, top;
	const_cast<GameWindow *>(window)->winGetScreenPosition(&left, &top);
	return Box{ left + roundPixel(x * scale), top + roundPixel(y * scale), left + roundPixel((x + width) * scale), top + roundPixel((y + height) * scale) };
}

void drawBox(const Image *image, const Box &box, Color color = 0xFFFFFFFF)
{
	if (TheDisplay->hasImageTexture(image))
		TheDisplay->drawImage(image, box.x0, box.y0, box.x1, box.y1, color);
}

Color alphaColor(Int red, Int green, Int blue, Real alpha)
{
	return GameMakeColor(static_cast<UnsignedByte>(red), static_cast<UnsignedByte>(green), static_cast<UnsignedByte>(blue),
		static_cast<UnsignedByte>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
}

Player *localPlayer()
{
	return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
}

DisplayString *ensureString(DisplayString *&text, GameFont *font)
{
	if (!text && TheDisplayStringManager)
		text = TheDisplayStringManager->newDisplayString();
	if (text && font && text->getFont() != font)
		text->setFont(font);
	return text;
}

void refreshFonts(Real scale)
{
	if (!TheFontLibrary || s_edges.fontScale == scale)
		return;
	s_edges.fontScale = scale;
	s_edges.clockFont = TheFontLibrary->getUiFont(AsciiString("Albertus MT"), 14, FALSE, TheDisplay->getWidth(), TheDisplay->getHeight());
	s_edges.powerFont = TheFontLibrary->getUiFont(AsciiString("Albertus MT"), PowerTextSize, FALSE, TheDisplay->getWidth(), TheDisplay->getHeight());
	s_edges.clockShown.clear();
	s_edges.powerShown = -1;
}

Bool hasSciences(const Player *player, const SpecialPowerTemplate *power)
{
	return player && power->isUnlockedFor(player);
}

void collectSpells()
{
	s_edges.spells.clear();
	const Player *player = localPlayer();
	const Object *book = player ? player->getRetailSpellBook() : nullptr;
	const CommandSet *set = book ? TheControlBar->findCommandSet(book->getCommandSetString()) : nullptr;
	for (Int i = 0; set && i < CommandButtonRules::RETAIL_COMMANDS_PER_SET && static_cast<Int>(s_edges.spells.size()) < SpellSlots; ++i)
	{
		const CommandButton *command = set->getCommandButton(i);
		const SpecialPowerTemplate *power = command ? command->getSpecialPowerTemplate() : nullptr;
		if (power && command->getCommandType() == GUI_COMMAND_SPELL_BOOK &&
			hasSciences(player, power) && TheDisplay->hasImageTexture(command->getButtonImage()))
			s_edges.spells.push_back(SpellEntry{command});
	}
}

Box spellButton(Real scale, Int slot)
{
	const Real spacing = std::min(SpellSpacing, SpellButtonY / std::max(1, static_cast<Int>(s_edges.spells.size()) - 1));
	const Real size = std::min(SpellButtonSize, spacing - 4.0f);
	return windowBox(s_edges.spellBook, scale, SpellButtonX, SpellButtonY - spacing * slot, size, size);
}

Int spellAt(Int x, Int y)
{
	if (!s_edges.spellBook || s_edges.spellBook->winIsHidden())
		return -1;
	const Real scale = uiScale();
	for (Int i = 0; i < static_cast<Int>(s_edges.spells.size()); ++i)
	{
		const Box box = spellButton(scale, i);
		const Real radius = box.width() * 0.5f;
		const Real dx = x - (box.x0 + radius);
		const Real dy = y - (box.y0 + radius);
		if (dx * dx + dy * dy <= radius * radius)
			return i;
	}
	return -1;
}

void drawRoundButton(const Box &box, const Image *image, Bool hovered, Real ready)
{
	const Int rim = std::max(1, box.width() / 21);
	drawBox(findImage("UiRetailSideFrame"), Box{box.x0 - rim, box.y0 - rim, box.x1 + rim, box.y1 + rim});
	const Int radius = box.width() / 2;
	TheDisplay->setCircularClip(box.x0 + radius, box.y0 + radius, radius);
	TheDisplay->drawFillRect(box.x0, box.y0, box.width(), box.height(), GameMakeColor(6, 6, 6, 255));
	if (TheDisplay->hasImageTexture(image))
		TheDisplay->drawImage(image, box.x0, box.y0, box.x1, box.y1, ready >= 1.0f ? 0xFFFFFFFF : 0xFF737E87);
	if (ready < 1.0f)
		TheDisplay->drawRemainingRectClock(box.x0, box.y0, box.width(), box.height(),
			static_cast<Int>(ready * 100.0f), GameMakeColor(19, 48, 73, 175));
	if (hovered && ready >= 1.0f)
		TheDisplay->drawFillRect(box.x0, box.y0, box.width(), box.height(), GameMakeColor(255, 236, 170, 48));
	TheDisplay->setCircularClip(0, 0, 0);
	drawBox(findImage("UiRetailGlass"), box, hovered ? 0xFFFFFFFF : 0xD0FFFFFF);
}

void drawInjectedSpellIcon(Int slot, const AptResolved &placement, Real originX, Real originY, Real scale)
{
	if (slot < 0 || slot >= static_cast<Int>(s_edges.spells.size()))
		return;
	const Real alpha = std::clamp(placement.mul[3], 0.0f, 1.0f);
	if (alpha <= 0.0f)
		return;
	const Real cx = originX + (placement.translate[0] + 50.0f * placement.matrix[0] + 50.0f * placement.matrix[2]) * scale;
	const Real cy = originY + (placement.translate[1] + 50.0f * placement.matrix[1] + 50.0f * placement.matrix[3]) * scale;
	const Real w = 100.0f * std::hypot(placement.matrix[0] * scale, placement.matrix[1] * scale);
	const Real h = 100.0f * std::hypot(placement.matrix[2] * scale, placement.matrix[3] * scale);
	const Int size = MAX(1, roundPixel((w + h) * 0.5f));
	const Box box{ roundPixel(cx - size * 0.5f), roundPixel(cy - size * 0.5f),
		roundPixel(cx - size * 0.5f) + size, roundPixel(cy - size * 0.5f) + size };
	const SpellEntry &entry = s_edges.spells[slot];
	const Player *player = localPlayer();
	const Object *book = player ? player->getRetailSpellBook() : nullptr;
	const auto *power = book ? book->getSpecialPowerModule(entry.command->getSpecialPowerTemplate()) : nullptr;
	const Real ready = power && !power->isReady() ? std::clamp(power->getPercentReady(), 0.0f, 1.0f) : 1.0f;
	const Int radius = size / 2;
	TheDisplay->setCircularClip(box.x0 + radius, box.y0 + radius, radius);
	TheDisplay->drawFillRect(box.x0, box.y0, box.width(), box.height(), alphaColor(6, 6, 6, alpha));
	const Image *image = entry.command->getButtonImage();
	if (TheDisplay->hasImageTexture(image))
	{
		const Color tint = ready >= 1.0f
			? alphaColor(255, 255, 255, alpha)
			: alphaColor(115, 126, 135, alpha);
		TheDisplay->drawImage(image, box.x0, box.y0, box.x1, box.y1, tint);
	}
	TheDisplay->setCircularClip(0, 0, 0);
}

void drawInjectedSpellTimer(Int slot, const AptResolved &placement, Real originX, Real originY, Real scale)
{
	if (slot < 0 || slot >= static_cast<Int>(s_edges.spells.size()))
		return;
	const Real alpha = std::clamp(placement.mul[3], 0.0f, 1.0f);
	if (alpha <= 0.0f)
		return;
	const SpellEntry &entry = s_edges.spells[slot];
	const Player *player = localPlayer();
	const Object *book = player ? player->getRetailSpellBook() : nullptr;
	const auto *power = book ? book->getSpecialPowerModule(entry.command->getSpecialPowerTemplate()) : nullptr;
	const Real ready = power && !power->isReady() ? std::clamp(power->getPercentReady(), 0.0f, 1.0f) : 1.0f;
	if (ready >= 1.0f)
		return;
	const Real cx = originX + placement.translate[0] * scale;
	const Real cy = originY + placement.translate[1] * scale;
	const Real w = 100.0f * std::hypot(placement.matrix[0] * scale, placement.matrix[1] * scale);
	const Real h = 100.0f * std::hypot(placement.matrix[2] * scale, placement.matrix[3] * scale);
	const Int size = MAX(1, roundPixel((w + h) * 0.5f));
	const Int x0 = roundPixel(cx - size * 0.5f);
	const Int y0 = roundPixel(cy - size * 0.5f);
	TheDisplay->setCircularClip(x0 + size / 2, y0 + size / 2, size / 2);
	TheDisplay->drawRemainingRectClock(x0, y0, size, size,
		static_cast<Int>(ready * 100.0f), alphaColor(19, 48, 73, (175.0f / 255.0f) * alpha));
	TheDisplay->setCircularClip(0, 0, 0);
}

void initSpellbookPlayer()
{
	s_spellbook = SpellbookPlayerHost{};
	s_spellbook.scene = std::make_unique<AptScene>("InGameSpellBook", AptScene::PlayerMovie{});
	if (!s_spellbook.scene->valid())
		return;
	s_spellbook.player = s_spellbook.scene->createPlayer();
	if (!s_spellbook.player)
		return;
	s_spellbook.player->placeAtRest("");
	s_spellbook.motion.reset();
	s_spellbook.motion.attach(*s_spellbook.player);
	for (Int slot = 0; slot < RetailSpellbookColumnMotion::Slots; ++slot)
	{
		const std::string base = "Spell" + std::to_string(slot + 1);
		s_spellbook.scene->setContent(base + "/~Enabled",
			[slot](const AptResolved &placement, Real x, Real y, Real scale) {
				drawInjectedSpellIcon(slot, placement, x, y, scale);
			});
		s_spellbook.scene->setContent(base + "/~Disabled",
			[slot](const AptResolved &placement, Real x, Real y, Real scale) {
				drawInjectedSpellIcon(slot, placement, x, y, scale);
			});
		s_spellbook.scene->setContent(base + "/Timer",
			[slot](const AptResolved &placement, Real x, Real y, Real scale) {
				drawInjectedSpellTimer(slot, placement, x, y, scale);
			});
	}
	s_spellbook.lastClockTick = UiClock::instance().tickCount();
	s_spellbook.motion.setVisibleCount(*s_spellbook.player, 0);
	s_spellbook.player->advance(33);
}

void drawSpellBook(GameWindow *window, WinInstanceData *)
{
	const Int count = static_cast<Int>(s_edges.spells.size());
	if (count == 0)
		return;
	const Real scale = uiScale();
	if (s_spellbook.active())
	{
		Int left, top;
		window->winGetScreenPosition(&left, &top);
		s_spellbook.scene->drawPlayer(*s_spellbook.player, static_cast<Real>(left), static_cast<Real>(top),
			scale, scale, 1.0f, isSpellbookPlacement);
		return;
	}
	const Int vineCount = std::min(count, static_cast<Int>(std::size(SpellVine)));
	for (Int i = 0; i < vineCount; ++i)
	{
		const VinePiece &piece = SpellVine[i];
		drawBox(findImage(piece.image), windowBox(window, scale, 0.0f, piece.y, piece.width, piece.height));
	}
	if (vineCount < static_cast<Int>(std::size(SpellVine)))
	{
		const Real capY = SpellVine[count - 1].y - SpellCapOffset;
		drawBox(findImage(SpellVineCap.image), windowBox(window, scale, 0.0f, capY, SpellVineCap.width, SpellVineCap.height));
	}
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const Int hovered = spellAt(mouse.x, mouse.y);
	const Player* player = localPlayer();
	const Object* book = player ? player->getRetailSpellBook() : nullptr;
	for (Int i = 0; i < count; ++i)
	{
		const SpellEntry& entry = s_edges.spells[i];
		const auto* power = book ? book->getSpecialPowerModule(entry.command->getSpecialPowerTemplate()) : nullptr;
		const Real ready = power && !power->isReady() ? std::clamp(power->getPercentReady(), 0.0f, 1.0f) : 1.0f;
		drawRoundButton(spellButton(scale, i), entry.command->getButtonImage(), hovered == i, ready);
	}
}

WindowMsgHandledType spellBookInput(GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData)
{
	return RetailEdges::handleInput(msg, mData1 & 0xFFFF, mData1 >> 16) ? MSG_HANDLED : MSG_IGNORED;
}

void spellBookTooltip(GameWindow *, WinInstanceData *, UnsignedInt mouse)
{
	RetailEdges::showTooltip(mouse & 0xFFFF, mouse >> 16);
}

UnicodeString stripAccelerator(const UnicodeString &label)
{
	UnicodeString text;
	for (const WideChar *ch = label.str(); ch && *ch; ++ch)
	{
		if (*ch == L'&' && ch[1] && ch[1] != L' ')
			++ch;
		text.concat(*ch);
	}
	return text;
}

void drawSideVine(GameWindow *window, WinInstanceData *)
{
	RetailEdges::drawSideColumnVine(window);
}

void drawImageFlipped(const Image *image, const Box &box)
{
	if (!TheDisplay->hasImageTexture(image))
		return;
	Region2D part;
	part.lo.x = 0.0f;
	part.hi.x = 1.0f;
	part.lo.y = 1.0f;
	part.hi.y = 0.0f;
	TheDisplay->drawImagePart(image, box.x0, box.y0, box.x1, box.y1, part);
}

void drawOutlinedText(DisplayString *text, Int centerX, Int centerY, Color color)
{
	if (!text || text->getTextLength() == 0)
		return;
	Int width, height;
	text->getSize(&width, &height);
	const Int x = centerX - width / 2;
	const Int y = centerY - height / 2;
	const Color black = GameMakeColor(0, 0, 0, 255);
	for (Int dy = -1; dy <= 1; ++dy)
		for (Int dx = -1; dx <= 1; ++dx)
			if (dx != 0 || dy != 0)
				text->draw(x + dx, y + dy, black, black, 0, 0);
	text->draw(x, y, color, black, 0, 0);
}

void drawClockGlyph(Int slot, char ch, Real centerX, Real centerY, Real alpha)
{
	if (slot < 0 || slot >= static_cast<Int>(s_edges.clockChars.size()) || ch == '\0')
		return;
	DisplayString *glyph = ensureString(s_edges.clockChars[slot], s_edges.clockFont);
	if (!glyph)
		return;
	const WideChar wc = static_cast<WideChar>(ch);
	if (glyph->getTextLength() != 1 || glyph->getText().getCharAt(0) != wc)
	{
		UnicodeString text;
		text.concat(wc);
		glyph->setText(text);
	}
	Int glyphWidth, glyphHeight;
	glyph->getSize(&glyphWidth, &glyphHeight);
	glyph->draw(roundPixel(centerX) - glyphWidth / 2, roundPixel(centerY) - glyphHeight / 2,
		alphaColor(255, 255, 255, alpha), alphaColor(0, 0, 0, alpha), 1, 1);
}

void initClockPlayer()
{
	s_clock.scene = std::make_unique<AptScene>("acttime", AptScene::PlayerMovie{"tensec"});
	s_clock.player = s_clock.scene->valid() ? s_clock.scene->createPlayer() : nullptr;
	s_clock.motion.reset();
	s_clock.lastClockTick = UiClock::instance().tickCount();
	s_clock.offsetX = 0.0f;
	s_clock.offsetY = 0.0f;
	if (!s_clock.active())
		return;
	if (s_clock.player->frameOf("") < 0)
		s_clock.player->advance(33);
	for (const AptResolved &placement : s_clock.player->displayList())
	{
		if (placement.instancePath == "doubledot")
		{
			s_clock.offsetX = 55.0f - placement.translate[0];
			s_clock.offsetY = 12.0f - placement.translate[1];
			break;
		}
	}
	static constexpr std::array<const char *, 5> ClockSlots = {"time4", "time3", "doubledot", "time2", "time1"};
	for (Int i = 0; i < static_cast<Int>(ClockSlots.size()); ++i)
	{
		const char *name = ClockSlots[static_cast<size_t>(i)];
		s_clock.scene->setContent(name, [i, name](const AptResolved &placement, Real x, Real y, Real scale) {
			const char ch = s_clock.motion.digitFor(name);
			const Real cx = x + (placement.translate[0] + 5.0f) * scale;
			const Real cy = y + (placement.translate[1] + 7.0f) * scale;
			drawClockGlyph(i, ch, cx, cy, placement.mul[3]);
		});
	}
}

void drawClock(GameWindow *window, WinInstanceData *)
{
	if (!TheGameLogic)
		return;
	const Real scale = uiScale();
	refreshFonts(scale);
	Int left, top, width, height;
	window->winGetScreenPosition(&left, &top);
	window->winGetSize(&width, &height);
	const UnsignedInt seconds = TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND;
	if (s_clock.active() && seconds < 6000u)
	{
		s_clock.motion.setElapsedSeconds(seconds);
		s_clock.scene->drawPlayer(*s_clock.player, left + s_clock.offsetX * scale, top + s_clock.offsetY * scale, scale, 1.0f);
		return;
	}
	drawBox(findImage("UiRetailClock"), windowBox(window, scale, 0.0f, 0.0f, 119.0f, 39.0f));
	const std::wstring time = UiHudRules::clockText(seconds);
	const Int count = MIN(static_cast<Int>(time.size()), static_cast<Int>(s_edges.clockChars.size()));
	const Bool changed = time != s_edges.clockShown;
	s_edges.clockShown = time;
	const Real center = left + width * 0.5f;
	for (Int i = 0; i < count; ++i)
	{
		DisplayString *glyph = ensureString(s_edges.clockChars[i], s_edges.clockFont);
		if (!glyph)
			continue;
		if (changed)
		{
			UnicodeString text;
			text.concat(time[i]);
			glyph->setText(text);
		}
		const Real x = center + (i - (count - 1) * 0.5f) * ClockCharSpacing * scale;
		Int glyphWidth, glyphHeight;
		glyph->getSize(&glyphWidth, &glyphHeight);
		glyph->draw(roundPixel(x) - glyphWidth / 2, top + roundPixel(ClockTextY * scale) - glyphHeight / 2,
			GameMakeColor(255, 255, 255, 255), GameMakeColor(0, 0, 0, 255), 1, 1);
	}
}

Box noteBox(Real scale, const AptScene::Box &box)
{
	return windowBox(s_note.window, scale, (box.left - s_note.artBounds.left) * NoteAspect,
		box.top - s_note.artBounds.top, (box.right - box.left) * NoteAspect, box.bottom - box.top);
}

Real noteAlpha(UnsignedInt now)
{
	const UnsignedInt elapsed = now - s_note.start;
	const Real opening = elapsed < NoteOpenMs ? static_cast<Real>(elapsed) / NoteOpenMs : 1.0f;
	return s_note.holdMs == NoteUntilDismissed ? opening :
		opening * static_cast<Real>(UiHudRules::fadeAlpha(elapsed, s_note.holdMs, NoteFadeMs));
}

void drawNoteArt(const AptScene::Visibility &visible, Real scale, Real alpha)
{
	Int left, top;
	s_note.window->winGetScreenPosition(&left, &top);
	s_note.scene->drawAt(visible, left - s_note.artBounds.left * scale * NoteAspect,
		top - s_note.artBounds.top * scale, scale * NoteAspect, scale, alpha);
}

void drawNoteText(DisplayString *text, const Box &area, Color color, Color shadow)
{
	if (!text || text->getTextLength() == 0 || area.width() <= 0 || area.height() <= 0)
		return;
	text->setWordWrap(area.width());
	text->setWordWrapCentered(TRUE);
	Int width, height;
	text->getSize(&width, &height);
	text->draw(area.x0 + (area.width() - width) / 2, area.y0 + (area.height() - height) / 2, color, shadow, 1, 1);
}

void drawNoteFrame(Real scale, Real alpha)
{
	const Color art = alphaColor(255, 255, 255, alpha);
	const Box body = noteBox(scale, s_note.bodyBounds);
	TheDisplay->drawFillRect(body.x0, body.y0, body.width(), body.height(), alphaColor(0, 0, 0, 0.75f * alpha));
	drawBox(findImage("UiRetailHelpTop"), noteBox(scale, s_note.topBounds), art);
	drawBox(findImage("UiRetailHelpBottom"), noteBox(scale, s_note.bottomBounds), art);
	const Image *left = findImage("UiRetailHelpLeft");
	const Image *right = findImage("UiRetailHelpRight");
	const AptScene::Box middle = {s_note.topBounds.left, s_note.topBounds.bottom, s_note.topBounds.right, s_note.bottomBounds.top};
	if (left)
		drawBox(left, noteBox(scale, {middle.left, middle.top, middle.left + left->getImageWidth(), middle.bottom}), art);
	if (right)
		drawBox(right, noteBox(scale, {middle.right - right->getImageWidth(), middle.top, middle.right, middle.bottom}), art);
}

Bool isNoteGlowPlacement(const AptResolved &placement)
{
	return placement.instancePath.find("/glow") != std::string::npos;
}

Bool isNoteBasePlacement(const AptResolved &placement)
{
	if (isNoteGlowPlacement(placement))
		return FALSE;
	if (placement.instancePath.starts_with("box/content/")
		|| placement.instancePath.starts_with("box/IconClip/icon/"))
		return FALSE;
	if (!TheDisplay->hasImageTexture(s_note.portrait)
		&& (placement.instancePath == "box/IconClip" || placement.instancePath.starts_with("box/IconClip/")))
		return FALSE;
	return TRUE;
}

void drawNotification(GameWindow *, WinInstanceData *)
{
	if (!s_note.open)
		return;
	const Real scale = uiScale();
	if (s_note.playerActive())
	{
		const Real alpha = s_note.motion.boxOpacity(*s_note.player);
		if (alpha <= 0.0f)
			return;
		s_note.drawOpacity = alpha;
		Int left, top;
		s_note.window->winGetScreenPosition(&left, &top);
		const Real originX = left - s_note.artBounds.left * scale * NoteAspect;
		const Real originY = top - s_note.artBounds.top * scale;
		s_note.playerScene->drawPlayer(*s_note.player, originX, originY, scale * NoteAspect, scale, alpha, isNoteBasePlacement);
		const Real glow = s_note.motion.glowAlpha(*s_note.player);
		if (glow > 0.0f)
			s_note.playerScene->drawPlayer(*s_note.player, originX, originY, scale * NoteAspect, scale, alpha * glow, isNoteGlowPlacement);
		return;
	}
	const UnsignedInt now = timeGetTime();
	const Real alpha = noteAlpha(now);
	if (alpha <= 0.0f)
		return;
	const Color art = alphaColor(255, 255, 255, alpha);
	drawNoteFrame(scale, alpha);

	if (TheDisplay->hasImageTexture(s_note.portrait))
	{
		const Box portrait = noteBox(scale, s_note.iconBounds);
		const Int radius = MIN(portrait.width(), portrait.height()) / 2;
		TheDisplay->setCircularClip((portrait.x0 + portrait.x1) / 2, (portrait.y0 + portrait.y1) / 2, radius);
		TheDisplay->drawImage(s_note.portrait, portrait.x0, portrait.y0, portrait.x1, portrait.y1, art);
		TheDisplay->setCircularClip(0, 0, 0);
		drawNoteArt([](const std::string &path) { return path.starts_with("_root.box.IconClip.@5."); }, scale, alpha);
	}

	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	const Box pill = noteBox(scale, s_note.closeBounds);
	const char *pillImage = s_note.pressed ? "UiRetailNotifyCloseDown" : pill.contains(mouse.x, mouse.y) ? "UiRetailNotifyCloseOver" : "UiRetailNotifyCloseUp";
	drawBox(findImage(pillImage), pill, art);
	drawNoteArt([](const std::string &path) { return path.starts_with("_root.box.closeButton.@9."); }, scale, alpha);

	const RGBColor &rgb = noteSettings().color;
	const Color color = alphaColor(static_cast<Int>(rgb.red * 255), static_cast<Int>(rgb.green * 255), static_cast<Int>(rgb.blue * 255), alpha);
	const Color shadow = alphaColor(0, 0, 0, alpha);
	AptScene::Box message = s_note.messageBounds;
	if (s_note.title && s_note.title->getTextLength() > 0)
		drawNoteText(s_note.title, noteBox(scale, s_note.headingBounds), color, shadow);
	else
		message.top = s_note.headingBounds.top;
	drawNoteText(s_note.text, noteBox(scale, message), color, shadow);
}

WindowMsgHandledType notificationInput(GameWindow *, UnsignedInt msg, WindowMsgData mData1, WindowMsgData)
{
	return RetailNotification::handleInput(msg, mData1 & 0xFFFF, mData1 >> 16) ? MSG_HANDLED : MSG_IGNORED;
}
}

namespace RetailEdges
{
void init(GameWindow *master)
{
	s_edges.spellBook = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:SpellBook"));
	s_edges.sideBar = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:SideBar"));
	s_edges.clock = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:GameClock"));
	if (s_edges.spellBook)
	{
		s_edges.spellBook->winSetDrawFunc(drawSpellBook);
		s_edges.spellBook->winSetInputFunc(spellBookInput);
		s_edges.spellBook->winSetTooltipFunc(spellBookTooltip);
	}
	initSpellbookPlayer();
	if (s_edges.sideBar)
		s_edges.sideBar->winSetDrawFunc(drawSideVine);
	if (s_edges.clock)
		s_edges.clock->winSetDrawFunc(drawClock);
	initClockPlayer();
}

void reset()
{
	s_edges.spells.clear();
	s_edges.pressed = -1;
	s_edges.clockShown.clear();
	s_edges.powerShown = -1;
	s_edges.fontScale = 0.0f;
	if (s_spellbook.active())
	{
		s_spellbook.motion.reset();
		s_spellbook.motion.setVisibleCount(*s_spellbook.player, 0);
		s_spellbook.lastClockTick = UiClock::instance().tickCount();
	}
	if (s_clock.active())
	{
		s_clock.motion.reset();
		s_clock.lastClockTick = UiClock::instance().tickCount();
	}
	if (s_edges.clock)
		s_edges.clock->winHide(TRUE);
}

void update()
{
	const Player *player = localPlayer();
	collectSpells();
	if (s_spellbook.active())
	{
		const Int count = static_cast<Int>(s_edges.spells.size());
		s_spellbook.motion.setVisibleCount(*s_spellbook.player, count);
		const ICoord2D mouse = TheMouse ? TheMouse->getMouseStatus()->pos : ICoord2D{};
		const Int hovered = spellAt(mouse.x, mouse.y);
		const Object *book = player ? player->getRetailSpellBook() : nullptr;
		for (Int i = 0; i < count; ++i)
		{
			const SpellEntry &entry = s_edges.spells[i];
			const auto *power = book ? book->getSpecialPowerModule(entry.command->getSpecialPowerTemplate()) : nullptr;
			const Bool ready = !power || power->isReady();
			RetailSpellColumnSlotState state = RetailSpellColumnSlotState::Up;
			if (!ready)
				state = RetailSpellColumnSlotState::NotReady;
			else if (s_edges.pressed == i)
				state = RetailSpellColumnSlotState::Down;
			else if (hovered == i)
				state = RetailSpellColumnSlotState::Over;
			s_spellbook.motion.setSpellState(*s_spellbook.player, i, state);
		}
		const uint64_t clockTick = UiClock::instance().tickCount();
		const UnsignedInt elapsed = clockTick != s_spellbook.lastClockTick ? UiClock::instance().elapsedSinceLastTick() : 0;
		s_spellbook.lastClockTick = clockTick;
		if (elapsed > 0)
			s_spellbook.player->advance(elapsed);
		const std::vector<AptAction> events = s_spellbook.player->takeEvents();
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
	const Bool clockVisible = player && TheGameLogic && TheGameLogic->isInGame();
	if (s_edges.clock)
		s_edges.clock->winHide(!clockVisible);
	if (s_clock.active())
	{
		s_clock.motion.setVisible(clockVisible);
		if (clockVisible)
			s_clock.motion.setElapsedSeconds(TheGameLogic->getFrame() / LOGICFRAMES_PER_SECOND);
		const uint64_t clockTick = UiClock::instance().tickCount();
		const UnsignedInt elapsed = clockTick != s_clock.lastClockTick ? UiClock::instance().elapsedSinceLastTick() : 0;
		s_clock.lastClockTick = clockTick;
		s_clock.motion.advance(*s_clock.player, elapsed);
	}
}

void drawSideColumnVine(GameWindow *sideBar)
{
	std::vector<Box> frames;
	for (Int i = 1; i <= 12; ++i)
	{
		AsciiString name;
		name.format("ControlBar.wnd:SideButton%02d", i);
		GameWindow *button = TheWindowManager->winGetWindowFromId(sideBar, TheNameKeyGenerator->nameToKey(name));
		if (!button || button->winIsHidden())
			continue;
		Int x, y, width, height;
		button->winGetScreenPosition(&x, &y);
		button->winGetSize(&width, &height);
		const Int pad = MAX(1, width / 21);
		frames.push_back(Box{ x - pad, y - pad, x + width + pad, y + height + pad });
	}
	if (frames.empty())
		return;
	const Image *link = findImage("UiRetailSideLink");
	const Image *curl = findImage("UiRetailSideTopCurl");
	const Real unit = frames.front().width() / 46.0f;
	for (std::size_t i = 0; i + 1 < frames.size(); ++i)
	{
		const Box &frame = frames[i];
		const Int top = frame.y0 + roundPixel(23.0f * unit);
		drawBox(link, Box{ frame.x0, top, frame.x1, top + frame.height() });
	}
	const Box &first = frames.front();
	drawImageFlipped(curl, Box{ first.x0, first.y0 - roundPixel(40.0f * unit), first.x1, first.y0 + roundPixel(23.0f * unit) });
	const Box &last = frames.back();
	drawBox(curl, Box{ last.x0, last.y0 + roundPixel(22.0f * unit), last.x1, last.y0 + roundPixel(85.0f * unit) });
}

void drawPalantirPowerText(GameWindow *palantir, Real opacity)
{
	const Player *player = localPlayer();
	if (!player || !palantir)
		return;
	Int x, y, width, height;
	palantir->winGetScreenPosition(&x, &y);
	palantir->winGetSize(&width, &height);
	const Real scale = width / PalantirDesignWidth;
	refreshFonts(uiScale());
	DisplayString *text = ensureString(s_edges.powerText, s_edges.powerFont);
	const Int points = player->getSciencePurchasePoints();
	if (text && points != s_edges.powerShown)
	{
		UnicodeString number;
		number.format(L"%d", points);
		text->setText(number);
		s_edges.powerShown = points;
	}
	const UnsignedInt alpha = static_cast<UnsignedInt>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f);
	drawOutlinedText(text, x + roundPixel(PowerTextX * scale), y + roundPixel(PowerTextY * scale), GameMakeColor(255, 255, 255, alpha));
}

void drawPalantirTop(GameWindow *palantir)
{
	const Player *player = localPlayer();
	if (!player || !palantir)
		return;
	Int x, y, width, height;
	palantir->winGetScreenPosition(&x, &y);
	palantir->winGetSize(&width, &height);
	const Real scale = width / PalantirDesignWidth;
	refreshFonts(uiScale());
	const Box disc{ x + roundPixel(PowerDiscX * scale), y + roundPixel(PowerDiscY * scale),
		x + roundPixel((PowerDiscX + PowerDiscSize) * scale), y + roundPixel((PowerDiscY + PowerDiscSize) * scale) };
	TheDisplay->setCircularClip((disc.x0 + disc.x1) / 2, (disc.y0 + disc.y1) / 2, disc.width() / 2);
	drawBox(findImage("UiRetailPowerDisc"), disc);
	drawBox(findImage("UiRetailPowerGlyph"), Box{ x + roundPixel(110.0f * scale), y + roundPixel(66.1f * scale),
		x + roundPixel(147.0f * scale), y + roundPixel(103.1f * scale) });
	TheDisplay->setCircularClip(0, 0, 0);
	drawPalantirPowerText(palantir, 1.0f);
}

Bool handleInput(UnsignedInt msg, Int x, Int y)
{
	const Int spell = spellAt(x, y);
	switch (msg)
	{
		case GWM_LEFT_DOWN:
			s_edges.pressed = spell;
			return spell >= 0;
		case GWM_LEFT_UP:
		{
			const Bool used = spell >= 0 || s_edges.pressed >= 0;
			if (spell >= 0 && spell == s_edges.pressed)
				TheControlBar->clickRetailSpellButton(s_edges.spells[spell].command);
			s_edges.pressed = -1;
			return used;
		}
		case GWM_LEFT_DOUBLE_CLICK:
		case GWM_LEFT_DRAG:
		case GWM_RIGHT_DOWN:
		case GWM_RIGHT_UP:
		case GWM_MOUSE_POS:
			return spell >= 0;
		default:
			return FALSE;
	}
}

Bool showTooltip(Int x, Int y)
{
	const Int spell = spellAt(x, y);
	if (spell < 0)
		return FALSE;
	const CommandButton *command = s_edges.spells[spell].command;
	Mouse::RetailTooltip tooltip;
	tooltip.title = stripAccelerator(TheGameText->fetchOrSubstitute(command->getTextLabel().str(), L""));
	AsciiString key = TheHotKeyManager ? TheHotKeyManager->searchHotKey(command->getTextLabel()) : AsciiString::TheEmptyString;
	key.toUpper();
	tooltip.shortcut.translate(key);
	tooltip.body = TheGameText->fetchOrSubstitute(command->getDescriptionLabel().str(), L"");
	if (tooltip.title.isEmpty())
		return FALSE;
	TheMouse->setRetailTooltip(tooltip);
	return TRUE;
}
}

namespace RetailNotification
{
void load()
{
	INI ini;
	ini.loadFileDirectory("Data\\INI\\InGameNotificationBox", INI_LOAD_OVERWRITE, nullptr, 0);
}

static void parseFont(INI *ini, void *instance, void *, const void *)
{
	auto &settings = *static_cast<NoteSettings *>(instance);
	settings.font = ini->getNextQuotedAsciiString();
	settings.size = INI::scanInt(ini->getNextToken());
	settings.bold = INI::scanBool(ini->getNextToken());
}

static void parseType(INI *ini, void *instance, void *, const void *)
{
	static const FieldParse fields[] = {
		{ "Title", INI::parseAsciiString, nullptr, offsetof(NoteType, title) },
		{ "Icon", INI::parseAsciiString, nullptr, offsetof(NoteType, icon) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	AsciiString name = ini->getNextToken();
	name.toLower();
	NoteType type;
	ini->initFromINI(&type, fields);
	static_cast<NoteSettings *>(instance)->types[name] = type;
}

void parse(INI *ini)
{
	static const FieldParse fields[] = {
		{ "Font", parseFont, nullptr, 0 },
		{ "DefaultMessageFont", parseFont, nullptr, 0 },
		{ "DefaultMessageColor", INI::parseRGBColor, nullptr, offsetof(NoteSettings, color) },
		{ "DefaultOpenAudio", INI::parseAsciiString, nullptr, offsetof(NoteSettings, audio) },
		{ "NotificationType", parseType, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&noteSettings(), fields);
}

void init(GameWindow *master)
{
	s_note.window = TheWindowManager->winGetWindowFromId(master, NAMEKEY("ControlBar.wnd:Notification"));
	if (!s_note.window)
		return;
	s_note.scene = std::make_unique<AptScene>("InGameNotificationBox");
	s_note.artBounds = s_note.scene->bounds("_root.box");
	s_note.topBounds = s_note.scene->bounds("_root.box.top");
	s_note.bottomBounds = s_note.scene->bounds("_root.box.bottom");
	s_note.bodyBounds = s_note.scene->bounds("_root.box.screen");
	s_note.iconBounds = s_note.scene->bounds("_root.box.IconClip.icon");
	s_note.headingBounds = s_note.scene->bounds("_root.box.@26");
	s_note.messageBounds = s_note.scene->bounds("_root.box.content");
	s_note.closeBounds = s_note.scene->bounds("_root.box.closeButton.@7");
	s_note.window->winSetDrawFunc(drawNotification);
	s_note.window->winSetInputFunc(notificationInput);
	s_note.playerScene = std::make_unique<AptScene>("InGameNotificationBox", AptScene::PlayerMovie{});
	s_note.player = s_note.playerScene->valid() ? s_note.playerScene->createPlayer() : nullptr;
	s_note.motion.reset();
	s_note.lastClockTick = UiClock::instance().tickCount();
	if (s_note.playerActive())
	{
		s_note.motion.attach(*s_note.player);
		s_note.playerScene->setContent("box/IconClip/icon", [](const AptResolved &placement, Real, Real, Real scale) {
			if (!TheDisplay->hasImageTexture(s_note.portrait))
				return;
			const Real alpha = s_note.drawOpacity * placement.mul[3];
			const Box portrait = noteBox(scale, s_note.iconBounds);
			const Int radius = MIN(portrait.width(), portrait.height()) / 2;
			TheDisplay->setCircularClip((portrait.x0 + portrait.x1) / 2, (portrait.y0 + portrait.y1) / 2, radius);
			TheDisplay->drawImage(s_note.portrait, portrait.x0, portrait.y0, portrait.x1, portrait.y1, alphaColor(255, 255, 255, alpha));
			TheDisplay->setCircularClip(0, 0, 0);
		});
		s_note.playerScene->setContent("box/content", [](const AptResolved &placement, Real, Real, Real scale) {
			const Real alpha = s_note.drawOpacity * placement.mul[3];
			if (alpha <= 0.0f)
				return;
			const RGBColor &rgb = noteSettings().color;
			const Color color = alphaColor(static_cast<Int>(rgb.red * 255), static_cast<Int>(rgb.green * 255), static_cast<Int>(rgb.blue * 255), alpha);
			const Color shadow = alphaColor(0, 0, 0, alpha);
			AptScene::Box message = s_note.messageBounds;
			if (s_note.title && s_note.title->getTextLength() > 0)
				drawNoteText(s_note.title, noteBox(scale, s_note.headingBounds), color, shadow);
			else
				message.top = s_note.headingBounds.top;
			drawNoteText(s_note.text, noteBox(scale, message), color, shadow);
		});
	}
}

static void dismiss()
{
	s_note.open = FALSE;
	s_note.pressed = FALSE;
	s_note.portrait = nullptr;
	s_note.shownMs = 0;
	if (s_note.playerActive())
		s_note.motion.hideImmediate(*s_note.player);
	if (s_note.window)
		s_note.window->winHide(TRUE);
	if (s_note.hudParent)
	{
		s_note.window->winSetParent(s_note.hudParent);
		s_note.hudParent = nullptr;
	}
}

void reset()
{
	s_note.pending.clear();
	dismiss();
}

void releaseWindow()
{
	reset();
	s_note.window = nullptr;
}

static void openNext()
{
	if (s_note.open || s_note.pending.empty())
		return;
	const NoteMessage note = std::move(s_note.pending.front());
	s_note.pending.pop_front();
	GameFont *font = TheFontLibrary ? TheFontLibrary->getUiFont(noteSettings().font, noteSettings().size, noteSettings().bold, TheDisplay->getWidth(), TheDisplay->getHeight()) : nullptr;
	DisplayString *text = ensureString(s_note.text, font);
	if (!text)
		return;
	text->setText(note.body);
	if (DisplayString *heading = ensureString(s_note.title, font))
		heading->setText(note.title);
	s_note.portrait = note.portrait;
	s_note.start = timeGetTime();
	s_note.shownMs = 0;
	s_note.holdMs = note.holdMs;
	s_note.open = TRUE;
	s_note.pressed = FALSE;
	s_note.lastClockTick = UiClock::instance().tickCount();
	if (s_note.playerActive())
		s_note.motion.open(*s_note.player, true);
	s_note.window->winHide(FALSE);
	if (TheAudio && !noteSettings().audio.isEmpty())
	{
		AudioEventRTS open(noteSettings().audio);
		TheAudio->addAudioEvent(&open);
	}
}

static void enqueue(const AsciiString &type, const UnicodeString &message, Real seconds, const Image *portrait, Bool replace = FALSE)
{
	if (!s_note.window || !s_note.artBounds.valid() || message.isEmpty() || !std::isfinite(seconds) || seconds < 0.0f)
		return;
	AsciiString name = type;
	name.toLower();
	const auto entry = noteSettings().types.find(name);
	UnicodeString title;
	if (entry != noteSettings().types.end())
	{
		const NoteType &style = entry->second;
		if (!style.title.isEmpty() && TheGameText)
			title = TheGameText->fetchOrSubstitute(style.title.str(), L"");
		if ((!replace || !portrait) && !style.icon.isEmpty())
			if (const Image *icon = findImage(style.icon.str()))
				portrait = icon;
	}
	else if (replace && name != "generic")
		return;
	if (replace)
		reset();
	const double millis = std::min(seconds * 1000.0 + 0.5, double(NoteUntilDismissed - NoteFadeMs));
	const UnsignedInt hold = replace && seconds == 0.0f ? NoteUntilDismissed : static_cast<UnsignedInt>(millis);
	s_note.pending.push_back({title, message, portrait, hold});
	openNext();
}

void showType(const AsciiString &type, const UnicodeString &message, Real seconds, const Image *icon)
{
	enqueue(type, message, seconds, icon, TRUE);
}

void showScriptVictory(const UnicodeString &message)
{
	showType("Generic", message, 0.0f);
	if (s_note.window && s_note.open)
	{
		s_note.hudParent = s_note.window->winGetParent();
		if (s_note.hudParent)
			s_note.window->winSetParent(nullptr);
	}
}

void showHero(HeroEvent event, const ThingTemplate *hero, const UnicodeString *award, const Image *awardIcon)
{
	if (!TheRetailHudSettings || !TheGameText || !hero)
		return;
	const RetailHudSettings &settings = *TheRetailHudSettings;
	const RetailHudSettings::Notification *notification = nullptr;
	const char *type = nullptr;
	switch (event)
	{
		case HeroEvent::InitialSpawn: notification = &settings.heroInitialSpawn; type = "HeroInitialSpawn"; break;
		case HeroEvent::Respawn: notification = &settings.heroRespawn; type = "HeroRespawn"; break;
		case HeroEvent::Death: notification = &settings.heroDeath; type = "HeroDeath"; break;
		case HeroEvent::EarnedAward: notification = &settings.heroEarnedAward; type = "HeroEarnedAward"; break;
	}
	if (!notification || notification->message.isEmpty() ||
		(event == HeroEvent::EarnedAward && (!award || award->isEmpty())))
		return;

	const UnicodeString format = TheGameText->fetchOrSubstitute(notification->message.str(), L"");
	const UnicodeString heroName = hero->getDisplayName();
	const UnicodeString *replacement = &heroName;
	UnicodeString message;
	for (const WideChar *ch = format.str(); *ch; ++ch)
	{
		if (replacement && ch[0] == L'%' && (ch[1] == L's' || (ch[1] == L'l' && ch[2] == L's')))
		{
			message.concat(*replacement);
			replacement = replacement == &heroName && event == HeroEvent::EarnedAward ? award : nullptr;
			ch += ch[1] == L'l' ? 2 : 1;
		}
		else
			message.concat(*ch);
	}
	enqueue(type, message, notification->timeout, awardIcon ? awardIcon : hero->getButtonImage());
}

void update()
{
	if (!s_note.window)
		return;
	if (s_note.playerActive())
	{
		const uint64_t clockTick = UiClock::instance().tickCount();
		const UnsignedInt elapsed = clockTick != s_note.lastClockTick ? UiClock::instance().elapsedSinceLastTick() : 0;
		s_note.lastClockTick = clockTick;
		if (s_note.open)
		{
			s_note.shownMs += elapsed;
			if (s_note.holdMs != NoteUntilDismissed && s_note.shownMs >= s_note.holdMs && !s_note.motion.isClosing())
				s_note.motion.close(*s_note.player);
			const ICoord2D mouse = TheMouse ? TheMouse->getMouseStatus()->pos : ICoord2D{};
			const Bool over = noteBox(uiScale(), s_note.closeBounds).contains(mouse.x, mouse.y);
			s_note.motion.setCloseButton(*s_note.player, !s_note.motion.isClosing(), over, s_note.pressed);
			s_note.motion.advance(*s_note.player, elapsed);
			if (!s_note.motion.isVisible())
				dismiss();
		}
		if (!s_note.open && !s_note.pending.empty())
			openNext();
		return;
	}
	if (s_note.open && s_note.holdMs != NoteUntilDismissed && timeGetTime() - s_note.start >= s_note.holdMs + NoteFadeMs)
		dismiss();
	if (!s_note.open && !s_note.pending.empty())
		openNext();
}

Bool handleInput(UnsignedInt msg, Int x, Int y)
{
	if (!s_note.open)
		return FALSE;
	const Bool over = noteBox(uiScale(), s_note.closeBounds).contains(x, y);
	if (msg == GWM_LEFT_DOWN && over)
	{
		s_note.pressed = TRUE;
		return TRUE;
	}
	if (msg == GWM_LEFT_UP)
	{
		const Bool close = s_note.pressed && over;
		const Bool used = s_note.pressed || over;
		s_note.pressed = FALSE;
		if (close)
		{
			if (s_note.playerActive())
				s_note.motion.close(*s_note.player);
			else
				dismiss();
		}
		return used;
	}
	return over && (msg == GWM_MOUSE_POS || msg == GWM_LEFT_DRAG || msg == GWM_LEFT_DOUBLE_CLICK);
}
}
