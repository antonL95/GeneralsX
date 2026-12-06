#pragma once

#include "Lib/BaseType.h"

enum BodyDamageType CPP_11(: Int);

class AsciiString;
class DamageInfo;
class INI;
class Object;
class Player;
class SpecialPowerTemplate;
class Xfer;
struct Coord3D;
struct RetailEvaEvent;

namespace RetailEva
{
enum class Ping
{
	None,
	Attack,
	Generic,
	JumpOnly,
	Upgrade,
	OneRing
};

void load();
void unload();
void reset();
void update();
void parseEvent(INI *ini);
void parseSettings(INI *ini);
void parseScoredKillAnnouncer(INI *ini);
void scoredKill(const Object& killer, const Object& victim);
void xfer(Xfer* xfer, Bool present);
void queue(const Player *recipient, const AsciiString &name, const Coord3D *position = nullptr,
	Ping ping = Ping::None, const Coord3D *radarPosition = nullptr);
void playRecorded(const RetailEvaEvent& record);
void markFirstSighted(const Object& object);
#if !RTS_GENERALS
void underAttack(Object &object, const DamageInfo &damage);
#endif
void destroyed(const Object &object);
void damaged(const Object& object, const DamageInfo& damage);
void bodyDamageStateChanged(const Object& object, BodyDamageType state);
void castleUnpacked(const Object& castle);
void castleDestroyed(const Object &castle, const Object *keep);
void watchRecharge(const Object &object, const SpecialPowerTemplate &power);
Bool getLastPlayed(const AsciiString &name, UnsignedInt &frame, Coord3D *position = nullptr);
}
