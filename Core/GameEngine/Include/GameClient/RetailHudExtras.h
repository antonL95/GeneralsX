#pragma once

#include "Common/GameType.h"
#include "Lib/BaseType.h"

class AsciiString;
class GameWindow;
class INI;
class Image;
class Object;
class ThingTemplate;
class UnicodeString;

namespace RetailHeroBar
{
const Image *reviveImage(const ThingTemplate *hero);
void init(GameWindow *master);
void reset();
void update();
Bool executeHotKey(const AsciiString &key);
Bool handleInput(UnsignedInt msg, Int x, Int y);
Bool showTooltip(Int x, Int y);
Bool hasHeroSlot(ObjectID id);
Bool selectHeroSlot(ObjectID id);
Bool selectAllHeroes();
void dump(UnsignedInt frame);
}

namespace RetailWorldHover
{
Bool showHelpBox(const Object &object, const UnicodeString &name, const AsciiString &descriptionLabel);
}

namespace RetailEdges
{
void init(GameWindow *master);
void reset();
void update();
void drawSideColumnVine(GameWindow *sideBar);
void drawPalantirTop(GameWindow *palantir);
void drawPalantirPowerText(GameWindow *palantir, Real opacity = 1.0f);
Bool handleInput(UnsignedInt msg, Int x, Int y);
Bool showTooltip(Int x, Int y);
}

namespace RetailNotification
{
enum class HeroEvent { InitialSpawn, Respawn, Death, EarnedAward };

void load();
void parse(INI *ini);
void init(GameWindow *master);
void reset();
void update();
void showType(const AsciiString &type, const UnicodeString &message, Real seconds = 5.0f, const Image *icon = nullptr);
void showScriptVictory(const UnicodeString &message);
void releaseWindow();
void showHero(HeroEvent event, const ThingTemplate *hero, const UnicodeString *award = nullptr, const Image *awardIcon = nullptr);
Bool handleInput(UnsignedInt msg, Int x, Int y);
}

namespace RetailObjectives
{
void parse(INI *ini);
UnsignedInt count();
void reset();
void show();
void close();
}
