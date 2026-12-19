#pragma once

#include "Lib/BaseType.h"

class AudioEventRTS;
class Coord3D;
class DamageInfo;
class GameInfo;
class GameWindow;
class Object;
class TerrainLogic;

class RetailTestSwitches
{
public:
	static void setupGame(GameInfo& game);
	static Bool suppressStartObjects();
	static Bool suppressEndGameTimer(UnsignedInt frame);
	static Bool suppressVictory();
	static void linkWaypointPath(TerrainLogic& terrain);
	static void traceUnderAttack(const Object& victim, const DamageInfo& damage);
	static void traceFXObject(const void* list, const Object* primary);
	static void traceFXPosition(const void* list, const Coord3D* primary);
	static void traceAudioEvent(const AudioEventRTS& event);
	static UnsignedByte logicSaveVersion(UnsignedByte version);
	static UnsignedByte gameStateSaveVersion(UnsignedByte version);
	static Int replayLogicRate(Int rate);
	static void loadMapINIParticles();
	static void frameStart(UnsignedInt frame);
	static void exitSkirmish(UnsignedInt frame);
	static void replayCleared(UnsignedInt frame);
	static void returnMenuDrawn(GameWindow* window);
	static void verifyFramePacerDuringShutdown(Bool framePacerAlive);
	static void wallsDeleting();
	static void wallCellsRebuilt();
	static void wallsSampled();
	static void removeSpellBook();
	static UnsignedInt featureMaxBuildFrames();
	static Bool verifyPowerScan();
	static Bool disableAISpecialPowers();
	static void resetForScene(const char* setup, UnsignedInt maxBuildFrames);
	static void restoreSceneBaseGame(GameInfo& game);
};
