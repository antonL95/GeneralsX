#pragma once

#include "Common/AsciiString.h"
#include "Common/GameCommon.h"
#include "Common/GameType.h"
#include "GameClient/Color.h"

#include <deque>
#include <map>
#include <vector>

class Drawable;
class GameMessage;
class Object;
class Player;
class View;
class WorldGroundDecal;

namespace RetailWorldUI
{
extern Bool showAllHealthBars;
void drawUnitStatus(Drawable& drawable);
Real healthBarFraction(const Object& object);
struct ShadedBarColors
{
	UnsignedByte topR;
	UnsignedByte topG;
	UnsignedByte topB;
	UnsignedByte midR;
	UnsignedByte midG;
	UnsignedByte midB;
	UnsignedByte bottomR;
	UnsignedByte bottomG;
	UnsignedByte bottomB;
	Color outline;
	Color background;
};
void drawShadedBar(Int x, Int y, Int width, Int height, Int edge, Int gap, Real fraction, const ShadedBarColors& colors);
Real remainingLifetime(const Object& object);
void showPayout(const Object& source, Int amount, Bool bounty);
void updateSelection(std::map<DrawableID, WorldGroundDecal>& decals);
void drawDragSelection(View& view, IRegion2D region);
struct FormationPreviewStamp
{
	AsciiString texture;
	Coord3D position;
	Real width;
	Real height;
	Real angle;
};
std::vector<FormationPreviewStamp> collectFormationPreviewStamps(const Coord3D& anchor, Real angle,
	Real dragLength, Int templateIndex);
struct FormationRelease
{
	std::vector<FormationPreviewStamp> stamps;
	Color tint = 0xFFFFFFFF;
	UnsignedInt frame = 0;
};
void updateFormationPreview(std::deque<WorldGroundDecal>& decals, FormationRelease& release);
void drawTerrainClaims(View& view, const Player& player, const Object* site = nullptr, Real siteRadius = 0.0f);
void drawOrder(View& view, const Coord3D& position, Real age);
Bool getOrderPosition(const GameMessage& message, Coord3D& position);
}
