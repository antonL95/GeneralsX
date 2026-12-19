#pragma once

#include <functional>
#include <string_view>

#include "Lib/BaseType.h"

class DamageInfo;
class GameInfo;
class Object;
class Player;

namespace RetailTestCommands
{
struct Context
{
	std::string_view action;
	Player* player = nullptr;
	Object* source = nullptr;
	Object* target = nullptr;
	std::string_view playerName;
	const char* targetName = "";
	int ordinal = 0;
	const char* argument = "";
	Coord3D position = {0.0f, 0.0f, 0.0f};
	bool hasPosition = false;
	Real angle = 0.0f;
	UnsignedInt frame = 0;

	Player* findPlayer(std::string_view name = {}) const;
	Object* findObject(bool livingOnly = false) const;
	Object* requireObject(bool livingOnly = false) const;
	Object* findTarget(bool livingOnly = true) const;
	Object* findTarget(std::string_view spec, bool livingOnly = false) const;
	Coord3D groundLocation() const;
	void selectObject(Object* object) const;
};

using Handler = void (*)(const Context&);
using DamageObserver = void (*)(Object* victim, const DamageInfo& damage, Real healthBefore);
inline DamageObserver damageObserver = nullptr;
using ShotObserver = void (*)(const Object* shooter, const Object* victim);
inline ShotObserver shotObserver = nullptr;

void registerAction(std::string_view action, Handler handler);
void registerPrefix(std::string_view prefix, Handler handler);
void registerSceneReset(void (*reset)());
void runSceneResets();
void registerAllCommands();
void keepSelection();
void loadCommandFile(const char* path);
void beginScene(unsigned int frame);
const char* currentSceneId();
bool scenesActive();
bool sceneSwitchPending();
const char* initialSceneSetup();
Int initialSceneSeed();
UnsignedInt initialSceneMaxBuildFrames();
const char* sceneRowsPath();
void runSceneLoad();
void resetFeatureCases();

bool configurePackage18Match(GameInfo& game);
void runFrame(unsigned int frame);
void runSceneEndWatches(unsigned int frame);
void runStallWatch(unsigned int frame);
void runMeasuredTimesWatch(unsigned int frame);
void resetMeasuredTimesWatch();
void runMeasuredDamageWatch(unsigned int frame);
void resetMeasuredDamageWatch();
void resetMeasuredHeroWatch();
void resetMeasuredIncomeWatch();
void runMeasuredMovementWatch(unsigned int frame);
void resetMeasuredMovementWatch();
void runProbeWorldWatch(unsigned int frame);
void deferAfterDrain(std::function<void()> callback);
void runPostDrain();
void clearPostDrain();
void watchClientFrames(std::function<bool()> watcher);
void runClientFrame();
void clearClientFrameWatches();
void saveCheckpoint(unsigned int frame);
bool tracesCombat();
void logHordeDeath(const Object* object, const DamageInfo* damage);
}
