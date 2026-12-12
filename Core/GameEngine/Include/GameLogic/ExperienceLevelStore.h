#pragma once

#include <vector>

#include "Common/AsciiString.h"
#include "Common/GameType.h"

class INI;
class Object;
class SpecialPowerTemplate;
class AsciiString;
class Xfer;

namespace RetailRegistryDump
{
class Writer;
}

namespace ExperienceLevelStore
{
struct PendingLevel
{
	ObjectID object;
	Int rank;
	Bool setStartingRank;
};

using PendingLevels = std::vector<PendingLevel>;

struct SelectionDecal
{
	AsciiString texture;
	AsciiString texture2;
	AsciiString style;
	Real opacityMin = 1.0f;
	Real opacityMax = 1.0f;
	Real opacityThrobTime = 1000.0f;
	Real minRadius = 0.0f;
	Real maxRadius = 0.0f;
	Int maxSelectedUnits = 0;
	Int color = 0;
	Real rotationsPerMinute = 0.0f;
	Real spiralAcceleration = 0.0f;
	Bool onlyVisibleToOwningPlayer = TRUE;
};

void load();
void parseDefinition(INI* ini);
void parseScalarTable(INI* ini);
int nextThreshold(const Object* obj, int current, int rankCap = 0);
int rank(const Object* obj, int threshold);
int maximumRank(const Object* obj);
int rankForUpgrade(const Object* obj, const AsciiString& upgrade);
int rankForPower(const Object* obj, const SpecialPowerTemplate* power);
int award(const Object* obj, int threshold);
float playerSkillPointsScalar(int rank);
void applyLevel(Object* obj, int threshold, bool feedback);
Object* recipientFor(Object* obj);
void awardVictoryExperience(Object* obj);
void scoreKill(Object* killer, const Object* victim);
void awardProductionExperience(Object* producer, Int cost);
void onObjectCreated(const Object* obj);
void applyPendingLevels(Object* obj);
void update();
void reset();
void resetMapScalars();
Bool scalarsOverridden();
void xferPendingLevels(Xfer* xfer);
const SelectionDecal* findSelectionDecal(const Object& object);
void dumpRegistry(RetailRegistryDump::Writer& writer);
}
