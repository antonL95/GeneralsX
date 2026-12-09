/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: GameLogic.h //////////////////////////////////////////////////////////////////////////////
// GameLogic singleton class - defines interface to GameLogic methods and objects
// Author: Michael S. Booth, October 2000
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "WWLib/rtaccessrecorder.h"
#include "Common/GameCommon.h"	// ensure we get DUMP_PERF_STATS, or not
#include "Common/GameType.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/Snapshot.h"
#include "Common/STLTypedefs.h"
#include "Common/ObjectStatusTypes.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameMode.h"
#include "GameLogic/Module/UpdateModule.h"	// needed for DIRECT_UPDATEMODULE_ACCESS

#include <memory>
#include <optional>
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/LogicSnapshot.h"
#include "GameLogic/SleepyUpdateHeap.h"

/*
	At one time, we distinguished between sleepy and nonsleepy
	update modules, and kept a separate list for each. however,
	now that the bulk of update modules are sleepy, profiling shows
	that there is no real advantage to having the separate list,
	so to simplify the world, I am removing it. If ALLOW_NONSLEEPY_UPDATES
	is still undefined when we ship, please just nuke all the undefed
	code. (srj)
*/
#define NO_ALLOW_NONSLEEPY_UPDATES

struct SleepyUpdateHooks
{
	static void setIndex(UpdateModulePtr u, Int i);
	static void moved();
};

// forward declarations
class AudioEventRTS;
class Object;
class Drawable;
class Player;
class ThingTemplate;
class Team;
class CommandList;
class GameMessage;
class LoadScreen;
enum BodyDamageType CPP_11(: Int);
enum CellShroudStatus CPP_11(: Int);
enum EvaMessage CPP_11(: Int);
enum RadarEventType CPP_11(: Int);
enum StealthLookType CPP_11(: Int);
enum TerrainDecalType CPP_11(: Int);
enum TintStatus CPP_11(: Int);
class LogicEventBuffer;
struct RetailEvaEvent;
struct StealthDetectionFeedback;
struct ScriptCameraCommand;
struct ScriptUiCommand;
struct ShroudDeltaBatch;
struct DrawableModelConditions;
struct TerrainVisualCommand;
struct DisplayCommand;
struct GameClientCommand;
struct InGameUIFeedback;
struct ControlBarCommand;
struct SharedSoundPlay;
struct GameWindowCommand;
struct RadarCommand;
class DynamicAudioEventInfo;
struct AudioScriptMusic;
enum AudioAffect CPP_11(: Int);
struct DrawablePassengerRelease;
struct DrawableAmbientSound;
enum RetailDamageFXTrigger : Int;
struct RGBColor;
class FXList;
struct ParticleSpawn;
class AudioEventRTS;
class WindowLayout;
class TerrainLogic;
class GhostObjectManager;
class CommandButton;
class SpecialPowerModuleData;
class RetailVictorySystem;
class ToggleMountedSpecialAbilityUpdateModuleData;
enum BuildableStatus CPP_11(: Int);


typedef const CommandButton* ConstCommandButtonPtr;

enum
{
	CRC_CACHED,
	CRC_RECALC
};


/// Function pointers for use by GameLogic callback functions.
typedef void (*GameLogicFuncPtr)( Object *obj, void *userData );
typedef std::hash_map<ObjectID, Object *, rts::hash<ObjectID>, rts::equal_to<ObjectID>/**/> ObjectPtrHash;
typedef ObjectPtrHash::const_iterator ObjectPtrIter;

typedef std::vector<Object*> ObjectPtrVector;

// ------------------------------------------------------------------------------------------------
/**
 * The implementation of GameLogic
 */
class GameLogic : public SubsystemInterface, public Snapshot
{

public:

	GameLogic();
	virtual ~GameLogic() override;

	// subsystem methods
	virtual void init() override;															///< Initialize or re-initialize the instance
	virtual void reset() override;															///< Reset the logic system
	virtual void update() override;														///< update the world

	void preUpdate();

	void playSound(const AudioEventRTS& sound);
	void playFXObj(const FXList* fx, const Object* primary, const Object* secondary = nullptr);
	void playFXPos(const FXList* fx, const Coord3D* primary, const Matrix3D* primaryMtx = nullptr, Real primarySpeed = 0.0f,
		const Coord3D* secondary = nullptr, Real overrideRadius = 0.0f, const Object* source = nullptr, const Object* target = nullptr);
	void playParticles(const ParticleSpawn& spawn);
	ParticleSystemID startParticles(ParticleSpawn spawn);
	void stopParticles(ParticleSystemID id);
	void destroyAttachedParticles(ObjectID id);
	void setEvaShouldPlay(EvaMessage message);
	void setEvaEnabled(Bool enabled);
	void playRetailEva(const RetailEvaEvent& event);
	void setDrawableTintStatus(ObjectID id, TintStatus statusBits);
	void clearDrawableTintStatus(ObjectID id, TintStatus statusBits);
	void fadeDrawableIn(ObjectID id, UnsignedInt frames);
	void fadeDrawableOut(ObjectID id, UnsignedInt frames);
	void setDrawableTerrainDecal(ObjectID id, TerrainDecalType type);
	void setDrawableTerrainDecalSize(ObjectID id, Real x, Real y);
	void setDrawableTerrainDecalFadeTarget(ObjectID id, Real target, Real rate = 0.1f);
	void flashDrawableAsSelected(ObjectID id, const RGBColor* color = nullptr);
	void setDrawableOpacity(ObjectID id, Real opacity);
	void setDrawableHidden(ObjectID id, Bool hidden);
	void hideDrawableIfHidden(ObjectID id, ObjectID sourceID);
	void showDrawableSubObject(ObjectID id, const AsciiString& name, Bool show, Real fadeFrames = 0.0f, Real waitFrames = 0.0f);
	void showDrawableSubObjectForCurrentModel(ObjectID id, const AsciiString& name, Bool show);
	void updateDrawableSubObjects(ObjectID id);
	void setDrawableInstanceTranslation(ObjectID id, const Coord3D& translation);
	void setDrawableInstanceYawPitch(ObjectID id, Real yaw, Real pitch);
	void setDrawableShadowsEnabled(ObjectID id, Bool enable);
	void setDrawableIndicatorColor(ObjectID id, Int color);
	void reactDrawableToBodyDamageStateChange(ObjectID id, BodyDamageType newState);
	void reactDrawableToGeometryChange(ObjectID id);
	void setDrawableAnimationLoopDuration(ObjectID id, UnsignedInt numFrames);
	void setDrawableAnimationCompletionTime(ObjectID id, UnsignedInt numFrames);
	void setDrawableAnimationFrame(ObjectID id, Int frame);
	void addFloatingText(const UnicodeString& text, const Coord3D& position, Int color);
	void enableDrawableAmbientSoundFromScript(ObjectID id, Bool enable);
	void pauseAmbientAudio(Bool pausing);
	void stopAudioHandle(UnsignedInt handle);
	UnsignedInt startSound(const AudioEventRTS& sound);
	UnsignedInt playLoopingSound(const AudioEventRTS& sound);
	void stopLoopingSound(UnsignedInt token);
	void stopAudioNamed(const AsciiString& eventName);
	void setAudioVolumeOverride(const AsciiString& eventName, Real volume);
	void markControlBarDirty();
	void markControlBarDirtyIfSelected(ObjectID id);
	void postUIMessage(const UnicodeString& text);
	void postUIMessageLabel(const AsciiString& label);
	void createRadarEvent(const Coord3D& position, RadarEventType type);
	void tryRadarEvent(RadarEventType type, const Coord3D& position);
	void postScriptUiCommand(const ScriptUiCommand& command);
	void postScriptCameraCommand(const ScriptCameraCommand& command);
	void postStealthDetectionFeedback(const StealthDetectionFeedback& feedback);
	void tryRadarUnderAttackEvent(ObjectID id);
	void tryRadarInfiltrationEvent(ObjectID id);
	void addRadarObject(ObjectID id);
	void removeRadarObject(ObjectID id);
	void refreshRadarObject(ObjectID id);
	void notifyUIObjectChangedTeam(ObjectID id, Int oldPlayerIndex, Int newPlayerIndex);
	void recordShroudDelta(Int cellX, Int cellY, Int playerIndex, CellShroudStatus level);
	void postShroudDeltaBatch(const ShroudDeltaBatch& batch);
	void notifyBridgeChanged();
	void notifyCameraAreaConstraintRecalc();
	void setDrawableStealthLook(ObjectID id, StealthLookType look);
	void setDrawableStealthLook(ObjectID id, StealthLookType look, Real waveMinimum, Real waveMaximum, UnsignedInt waveFrames);
	void setDrawableEffectiveOpacity(ObjectID id, Real pulseFactor, Real explicitOpacity = -1.0f);
	void setDrawableSecondMaterialPassOpacity(ObjectID id, Real opacity);
	void deselectObjectUI(ObjectID id);
	void transferFirstSelection(ObjectID fromID, ObjectID toID);
	void transferSelectionToContainer(ObjectID riderID, ObjectID containerID);
	void transferSelectionFromContainer(ObjectID containerID, ObjectID riderID);
	void syncGroupSelection(ObjectID ownerID, const std::vector<ObjectID>& memberIDs);
	void shakeCamera(UnsignedInt intensity);
	void copyDrawableShroudStatus(DrawableID targetDrawableID, ObjectID sourceObjectID);
	void setDrawableModelConditions(const DrawableModelConditions& change);
	void applyDrawablePendingModelConditions(ObjectID id);
	void setDrawableWeaponTiming(ObjectID id, UnsignedInt frames);
	void setDrawableSupplyStatus(ObjectID id, Int maxSupply, Int currentSupply);
	void setDrawableSelectable(ObjectID id, Bool selectable);
	void setDrawableInstanceScale(ObjectID id, Real scale);
	void notifyDrawableChangedTeam(ObjectID id);
	void setDrawableEmoticon(ObjectID id, const AsciiString& name, Int frames);
	void flashDrawable(ObjectID id, Color color, Int count);
	void startDrawableOclFade(ObjectID id, UnsignedInt frames, Bool fadeIn, Bool fadeOut, Bool horde);
	void inheritDrawableOclFadeIn(ObjectID id, ObjectID parentID);
	void setDrawableImpactFXTrigger(ObjectID id, RetailDamageFXTrigger trigger);
	void controlDrawableAmbientSound(const DrawableAmbientSound& sound);
	void setDrawableCaption(DrawableID id, const UnicodeString& text);
	void releaseDrawablePassenger(const DrawablePassengerRelease& release);
	void interpolateDrawablePosition(ObjectID id, const Coord3D& previous, const Coord3D& destination, UnsignedInt duration);
	void setAudioVolume(Real volume, AudioAffect affect);
	void setAudioEventEnabled(const AsciiString& name, Bool enable);
	void removeDisabledAudioEvents();
	void pauseAudio(AudioAffect affect, Bool pause);
	void controlScriptAudio(const AudioScriptMusic& command);
	void updateAudio();
	void addAudioEventInfo(DynamicAudioEventInfo* info);
	void postRadarCommand(const RadarCommand& command);
	void postGameWindowCommand(const GameWindowCommand& command);
	void destroyLoadBackground();

	class ImmediateClientEvents
	{
	public:
		ImmediateClientEvents();
		~ImmediateClientEvents();
		ImmediateClientEvents(const ImmediateClientEvents&) = delete;
		ImmediateClientEvents& operator=(const ImmediateClientEvents&) = delete;
	private:
		Bool m_previous;
	};
	void playSharedSound(const AudioEventRTS& shared);
	void postControlBarCommand(const ControlBarCommand& command);
	void postInGameUIFeedback(const InGameUIFeedback& feedback);
	void postGameClientCommand(const GameClientCommand& command);
	void postDisplayCommand(const DisplayCommand& command);
	void postTerrainVisualCommand(const TerrainVisualCommand& command);
	void drainClientEvents();
	Bool hasPendingClientEvents() const;
	Bool drainSelectionEventsIfBuffered();
	Bool buffersClientEvents() const;

#if defined(RTS_DEBUG)
	Int getNumberSleepyUpdates() const {return m_sleepyUpdates.size();} //For profiling, so not in Release.
#endif
	void discardSleepyUpdates();
	void processCommandList( CommandList *list );		///< process the command list

	void prepareNewGame( GameMode gameMode, GameDifficulty diff, Int rankPoints );						///< prepare for new game

	void logicMessageDispatcher( GameMessage *msg,
																			 void *userData );	///< Logic command list processing

	void registerObject( Object *obj );							///< Given an object, register it with the GameLogic and give it a unique ID

	void addObjectToLookupTable( Object *obj );			///< add object ID to hash lookup table
	void removeObjectFromLookupTable( Object *obj );///< remove object ID from hash lookup table

	/// @todo Change this to refer to a Region3D as an extent of the world
	void setWidth( Real width );										///< Sets the width of the world
	Real getWidth();													///< Returns the width of the world
	void setHeight( Real height );									///< Sets the height of the world
	Real getHeight();													///< Returns the height of the world

	Bool isInGameLogicUpdate() const { return m_isInUpdate; }
	Bool hasUpdated() const { return m_hasUpdated; } ///< Returns true if the logic frame has advanced in the current client/render update
	UnsignedInt getFrame();										///< Returns the current simulation frame number
	const LogicSnapshot& getLogicSnapshot() const { return m_logicSnapshot; }
	enum RetailWeather { WEATHER_NONE, WEATHER_CLOUDY, WEATHER_RAINY, WEATHER_CLOUDYRAINY, WEATHER_SUNNY };
	void changeRetailWeather(Int weather, UnsignedInt duration);
	Int getRetailWeather() const;
	UnsignedInt getRetailWeatherEndFrame() const;
	void setRetailWeatherModifier(const Object& source, const SpecialPowerModuleData& power);
	void applyRetailWeatherModifier(Object& target);
	RetailVictorySystem& getRetailVictorySystem() { return *m_retailVictorySystem; }
	void setObjectivesEnabled(Bool enabled);
	Bool getObjectivesEnabled() const;
	void setObjectiveVisible(Int objective, Bool visible);
	Bool isObjectiveVisible(Int objective) const;
	void setObjectiveCompleted(Int objective, Bool completed);
	Bool isObjectiveCompleted(Int objective) const;
	UnsignedInt getCRC( Int mode = CRC_CACHED, AsciiString deepCRCFileName = AsciiString::TheEmptyString );		///< Returns the CRC

	void setObjectIDCounter( ObjectID nextObjID ) { m_nextObjID = nextObjID; }
	ObjectID getObjectIDCounter() { return m_nextObjID; }

	//-----------------------------------------------------------------------------------------------
	void setBuildableStatusOverride(const ThingTemplate* tt, BuildableStatus bs);
	Bool findBuildableStatusOverride(const ThingTemplate* tt, BuildableStatus& bs) const;

	void setControlBarOverride(const AsciiString& commandSetName, Int slot, ConstCommandButtonPtr commandButton);
	Bool findControlBarOverride(const AsciiString& commandSetName, Int slot, ConstCommandButtonPtr& commandButton) const;

	//-----------------------------------------------------------------------------------------------
	/// create an object given the thing template. (Only for use by ThingFactory.)
	Object *friend_createObject( const ThingTemplate *thing, const ObjectStatusMaskType &objectStatusMask, Team *team, ObjectID id = INVALID_ID );
	void queueMountedTemplateSwap(ObjectID id, const ToggleMountedSpecialAbilityUpdateModuleData* data,
		std::optional<Coord3D> landingPosition);
	void destroyObject( Object *obj );							///< Mark object as destroyed for later deletion
	ExperienceLevelStore::PendingLevels& pendingExperienceLevels() { return m_pendingExperienceLevels; }
	Object *findObjectByID( ObjectID id );								///< Given an ObjectID, return a pointer to the object.
 	Object *getFirstObject();									///< Returns the "first" object in the world. When used with the object method "getNextObject()", all objects in the world can be iterated.
	ObjectID allocateObjectID();							///< Returns a new unique object id

	// super hack
	void startNewGame( Bool loadSaveGame );
	void loadMapINI( AsciiString mapName );

	void updateLoadProgress( Int progress );
	void deleteLoadScreen();

	//Kris: Cut setGameLoading() and replaced with setLoadingMap() and setLoadingSave() -- reason: nomenclature
	//void setGameLoading( Bool loading ) { m_loadingScene = loading; }
	void setLoadingMap( Bool loading )
	{
		m_loadingMap = loading;
		if (!m_loadingMap && !m_loadingSave)
			drainClientEvents();
	}
	void setLoadingSave( Bool loading )
	{
		m_loadingSave = loading;
		if (!m_loadingMap && !m_loadingSave)
			drainClientEvents();
	}
	void setClearingGameData( Bool clearing ) { m_clearingGameData = clearing; }

	void setGameMode( GameMode mode );
	GameMode getGameMode();

	Bool isInGame() const; // Includes Shell Game
	Bool isInLanGame() const;
	Bool isInSinglePlayerGame() const;
	Bool isInSkirmishGame() const;
	GameMode getSimulationGameMode() const;
	Bool isSimulatingSkirmishGame() const;
	Bool isInReplayGame() const;
	Bool isInInternetGame() const;
	Bool isInShellGame() const;
	Bool isInMultiplayerGame() const;
	Bool isInInteractiveGame() const;

	//Kris: Cut isLoadingGame() and replaced with isLoadingMap() and isLoadingSave() -- reason: nomenclature
	//Bool isLoadingGame() const { return m_loadingScene; }		// This is the old function that isn't very clear on it's definition.
	Bool isLoadingMap() const { return m_loadingMap; }			// Whenever a map is in the process of loading.
	Bool isLoadingSave() const { return m_loadingSave; }		// Whenever a saved game is in the process of loading.
	Bool isClearingGameData() const { return m_clearingGameData; }

	void enableScoring(Bool score) { m_isScoringEnabled = score; }
	Bool isScoringEnabled() const { return m_isScoringEnabled; }

	void setShowBehindBuildingMarkers(Bool b) { m_showBehindBuildingMarkers = b; }
	Bool getShowBehindBuildingMarkers() const { return m_showBehindBuildingMarkers; }

	void setDrawIconUI(Bool b) { m_drawIconUI = b; }
	Bool getDrawIconUI() const { return m_drawIconUI; }

	void setShowDynamicLOD(Bool b) { m_showDynamicLOD = b; }
	Bool getShowDynamicLOD() const { return m_showDynamicLOD; }

	void setHulkMaxLifetimeOverride(Int b) { m_scriptHulkMaxLifetimeOverride = b; }
	Int getHulkMaxLifetimeOverride() const { return m_scriptHulkMaxLifetimeOverride; }

	Bool isIntroMoviePlaying();

	void updateObjectsChangedTriggerAreas() {m_frameObjectsChangedTriggerAreas = m_frame;}
	UnsignedInt getFrameObjectsChangedTriggerAreas() {return m_frameObjectsChangedTriggerAreas;}

	void exitGame();
	void quit(Bool toDesktop);
	void clearGameData(Bool showScoreScreen = TRUE);														///< Clear the game data
	void closeWindows();

	void sendObjectCreated( Object *obj );
	void sendObjectDestroyed( Object *obj );

	void bindObjectAndDrawable(Object* obj, Drawable* draw);

	void setGamePausedInFrame( UnsignedInt frame, Bool disableLogicTimeScale );
	UnsignedInt getGamePauseFrame() const { return m_pauseFrame; }
	void setGamePaused( Bool paused, Bool pauseMusic = TRUE, Bool pauseInput = TRUE );
	Bool isGamePaused();
	Bool getInputEnabledMemory() const { return m_inputEnabledMemory; }

	void processProgress(Int playerId, Int percentage);
	void processProgressComplete(Int playerId);
	Bool isProgressComplete();
	void timeOutGameStart();
	void initTimeOutValues();
	UnsignedInt getObjectCount();

	Int getRankLevelLimit() const { return m_rankLevelLimit; }
	void setRankLevelLimit(Int limit)
	{
		if (limit < 1) limit = 1;
		m_rankLevelLimit = limit;
	}

	// We need to allow access to this, because on a restartGame, we need to restart with the settings we started with
	Int getRankPointsToAddAtGameStart() const { return m_rankPointsToAddAtGameStart; }

  UnsignedShort getSuperweaponRestriction() const; ///< Get any optional limits on superweapons
  void setSuperweaponRestriction();

#ifdef DUMP_PERF_STATS
	void getAIMetricsStatistics( UnsignedInt *numAI, UnsignedInt *numMoving, UnsignedInt *numAttacking, UnsignedInt *numWaitingForPath, UnsignedInt *overallFailedPathfinds );
	void resetOverallFailedPathfinds() { m_overallFailedPathfinds = 0; }
	void incrementOverallFailedPathfinds() { m_overallFailedPathfinds++; }
	UnsignedInt getOverallFailedPathfinds() const { return m_overallFailedPathfinds; }
#endif

	// NOTE: selectObject and deselectObject should be called *only* by logical things, NEVER by the
	// client. These will cause the client to select or deselect the object, if affectClient is true.
	// If createToSelection is TRUE, this object causes a new group to be selected.
	void selectObject(Object *obj, Bool createNewSelection, PlayerMaskType playerMask, Bool affectClient = FALSE);
	void deselectObject(Object *obj, PlayerMaskType playerMask, Bool affectClient = FALSE);

	// this should be called only by UpdateModule, thanks.
	void friend_awakenUpdateModule(Object* obj, UpdateModulePtr update, UnsignedInt whenToWakeUp);

	Bool isQuitToDesktopRequested() const { return m_quitToDesktopAfterMatch; }

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

private:

	void tryStartNewGame( Bool loadSaveGame );

	void updateDisplayBusyState();

	void pauseGameLogic(Bool paused);
	void pauseGameSound(Bool paused);
	void pauseGameMusic(Bool paused);
	void pauseGameInput(Bool paused);

	void pushSleepyUpdate(UpdateModulePtr u);
	UpdateModulePtr peekSleepyUpdate() const;
	void popSleepyUpdate();
	void eraseSleepyUpdate(Int i);
	void rebalanceSleepyUpdate(Int i);
	void remakeSleepyUpdate();
	void validateSleepyUpdate() const;
	void verifySleepyUpdates(const char* phase) const;
public:
	void friend_sleepyPriorityChanged(UpdateModulePtr u);
private:

	bool onNewGame(GameMessage *msg);
	bool onClearGameData(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onBeginPathBuild(GameMessage *msg);
	bool onEndPathBuild(GameMessage *msg);
	bool onSetRallyPoint(GameMessage *msg);
	bool onDoWeapon(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onCombatdropAtObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onCombatdropAtLocation(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoWeaponAtObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoSwitchWeapons(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onSetMineClearingDetail(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onEnableRetaliationMode(GameMessage *msg);
	bool onDoWeaponAtLocation(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoSpecialPower(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoSpecialPowerAtLocation(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoSpecialPowerAtObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoAttackmoveto(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoForcemoveto(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoMoveto(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onAddWaypoint(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoGuardPosition(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoGuardObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoStop(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoScatter(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onCreateFormation(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onClearIngamePopupMessage(GameMessage *msg);
	bool onDoCheer(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
#if defined(RTS_DEBUG) || defined (_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	bool onDebugKillSelection(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDebugHurtObject(GameMessage *msg);
	bool onDebugKillObject(GameMessage *msg);
#endif
	bool onEnter(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onExit(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onEvacuate(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onExecuteRailedTransport(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onInternetHack(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onGetRepaired(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDock(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onGetHealed(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoRepair(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onResumeConstruction(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoSpecialPowerOverrideDestination(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoAttackObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoForceAttackObject(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDoForceAttackGround(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onQueueUpgrade(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onCancelUpgrade(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onQueueUnitCreate(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onCancelUnitCreate(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDozerConstruct(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onFoundationConstruct(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onDozerCancelConstruct(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onSell(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onToggleOvercharge(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
#ifdef ALLOW_SURRENDER
	bool onDoSurrender(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onPickUpPrisoner(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onReturnToPrison(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
#endif
	bool onCreateSelectedGroup(GameMessage *msg);
	bool onRemoveFromSelectedGroup(GameMessage *msg);
	bool onDestroySelectedGroup(GameMessage *msg);
	bool onPlaceBeacon(GameMessage *msg);
	bool onRemoveBeacon(GameMessage *msg);
	bool onSetBeaconText(GameMessage *msg, AIGroupPtr &currentlySelectedGroup);
	bool onSelfDestruct(GameMessage *msg);
	bool onSetReplayCamera(GameMessage *msg);
	bool onCreateTeam(GameMessage *msg);
	bool onSelectTeam(GameMessage *msg);
	bool onAddTeam(GameMessage *msg);
	bool onLogicCrc(GameMessage *msg);
	bool onPurchaseScience(GameMessage *msg);

	static void createOptimizedTree(const ThingTemplate *thingTemplate, Coord3D *pos, Real angle);
	void captureLogicSnapshot();
	void captureLogicSnapshot(UnsignedInt frame);
	void rebuildLogicSnapshot();

private:

	/**
		overrides to thing template buildable status. doesn't really belong here,
		but has to go somewhere. (srj)
	*/
	typedef std::hash_map< AsciiString, BuildableStatus, rts::hash<AsciiString>, rts::equal_to<AsciiString>/**/> BuildableMap;
	BuildableMap m_thingTemplateBuildableOverrides;

	/**
		overrides to control bars. doesn't really belong here, but has to go somewhere. (srj)
	*/
	typedef std::hash_map< AsciiString, ConstCommandButtonPtr, rts::hash<AsciiString>, rts::equal_to<AsciiString>/**/> ControlBarOverrideMap;
	ControlBarOverrideMap m_controlBarOverrides;

	Real m_width, m_height;																	///< Dimensions of the world
	UnsignedInt m_frame;																		///< Simulation frame number
	Int m_retailWeather = WEATHER_NONE;
	UnsignedInt m_retailWeatherEndFrame = 0;

	std::unique_ptr<LogicEventBuffer> m_clientEvents;
	LogicSnapshot m_logicSnapshot;
	UnsignedInt m_eventBufferFrame = 0;
	Bool m_hasEventBufferFrame = FALSE;
	UnsignedInt m_nextLoopingSoundToken = AHSV_FirstHandle;
	UnsignedInt m_lastParticleHandle = 0;
	UnsignedInt m_lastAudioHandle = 0;
	std::unique_ptr<RetailVictorySystem> m_retailVictorySystem;
	struct WeatherModifier
	{
		ObjectID source = INVALID_ID;
		Int player = -1;
		AsciiString objectTemplate;
		AsciiString moduleTag;
		UnsignedInt endFrame = 0;
	};
	WeatherModifier m_weatherModifier;
	const SpecialPowerModuleData* getRetailWeatherModifierData() const;
	void applyRetailWeatherModifier(Object& target, const SpecialPowerModuleData& power);
	void clearRetailWeatherModifier();
	Bool m_objectivesEnabled = TRUE;
	std::vector<UnsignedByte> m_objectiveVisible;
	std::vector<UnsignedByte> m_objectiveCompleted;
	void xferRetailBlocks(Xfer* xfer, Bool present);

	// CRC cache system -----------------------------------------------------------------------------
	UnsignedInt	m_CRC;																			///< Cache of previous CRC value
	typedef std::map<Int, UnsignedInt> CachedCRCMap;
	CachedCRCMap m_cachedCRCs;															///< CRCs we've seen this frame
	Int m_shouldValidateCRCs;															///< Should we validate CRCs this frame?
#if DEEP_CRC_TO_MEMORY
	std::vector<UnsignedByte> m_crcWriteBuffer;
	std::vector<UnsignedByte> m_crcBuffers[64];
	size_t m_crcBufferIndex;
public:
	std::vector<UnsignedByte>& getCRCBuffer();
	void storeCRCBuffer(size_t size);
	void writeCRCBuffersToDisk(UnsignedInt frame) const;
#endif
	//-----------------------------------------------------------------------------------------------
	//Bool m_loadingScene;
	Bool m_loadingMap;
	Bool m_loadingSave;
	Bool m_clearingGameData;
	Bool m_quitToDesktopAfterMatch;

	Bool m_isInUpdate;
	Bool m_clientEventsImmediate = FALSE;
	Bool m_hasUpdated;

	Int m_rankPointsToAddAtGameStart;

	Bool m_isScoringEnabled;
	Bool m_showBehindBuildingMarkers;	//used by designers to override the user setting for cinematics
	Bool m_drawIconUI;
	Bool m_showDynamicLOD;	//used by designers to override the user setting for cinematics
	Int m_scriptHulkMaxLifetimeOverride;	///< Scripts can change the lifetime of a hulk -- defaults to off (-1) in frames.

	/// @todo remove this hack
	Bool m_startNewGame;

	Object* m_objList;																			///< All of the objects in the world.
	ExperienceLevelStore::PendingLevels m_pendingExperienceLevels;
	ObjectPtrHash m_objHash;																///< Used for ObjectID lookups

	SleepyUpdateHeap<UpdateModulePtr, SleepyUpdateHooks> m_sleepyUpdates;

#ifdef ALLOW_NONSLEEPY_UPDATES
	// this is a plain old list, not a pq.
	std::list<UpdateModulePtr> m_normalUpdates;
#endif

	UpdateModulePtr					 m_curUpdateModule;

	ObjectPointerList m_objectsToDestroy;										///< List of things that need to be destroyed at end of frame
	struct MountedTemplateSwap
	{
		ObjectID id;
		const ToggleMountedSpecialAbilityUpdateModuleData* data;
		std::optional<Coord3D> landingPosition;
	};
	std::vector<MountedTemplateSwap> m_mountedTemplateSwaps;
	void processMountedTemplateSwaps();

	ObjectID m_nextObjID;																		///< For allocating object id's

	void processDestroyList();												///< Destroy all pending objects on the destroy list

	void destroyAllObjectsImmediate();											///< destroy, and process destroy list immediately

	/// factory for TheTerrainLogic, called from init()
	virtual TerrainLogic *createTerrainLogic();
	virtual GhostObjectManager *createGhostObjectManager(bool dummy = false);

	GameMode m_gameMode;
	Int m_rankLevelLimit;
  UnsignedShort m_superweaponRestriction;

	LoadScreen *getLoadScreen( Bool loadSaveGame );
	LoadScreen *m_loadScreen;

	UnsignedInt m_pauseFrame;
	Bool m_gamePaused;
	Bool m_pauseSound;
	Bool m_pauseMusic;
	Bool m_pauseInput;
	Bool m_inputEnabledMemory;// Latches used to remember what to restore to after we unpause
	Bool m_mouseVisibleMemory;
	Bool m_logicTimeScaleEnabledMemory;

	Bool m_progressComplete[MAX_SLOTS];
	enum { PROGRESS_COMPLETE_TIMEOUT = 60000 };							///< Timeout we wait for when we've completed our Load
	Int m_progressCompleteTimeout[MAX_SLOTS];
	void testTimeOut();
	void lastHeardFrom( Int playerId );
	Bool m_forceGameStartByTimeOut;													///< If we timeout someone we're waiting to load, set this flag to start the game

#ifdef DUMP_PERF_STATS
	UnsignedInt m_overallFailedPathfinds;
#endif

	UnsignedInt m_frameObjectsChangedTriggerAreas;					///< Last frame objects moved into/outof trigger areas, or were created/destroyed. jba.

	// ----------------------------------------------------------------------------------------------
	struct ObjectTOCEntry
	{
		AsciiString name;
		UnsignedShort id;
	};
	typedef std::list< ObjectTOCEntry > ObjectTOCList;
	typedef ObjectTOCList::iterator ObjectTOCListIterator;
	ObjectTOCList m_objectTOC;															///< the object TOC
	void addTOCEntry( AsciiString name, UnsignedShort id ); ///< add a new name/id TOC pair
	ObjectTOCEntry *findTOCEntryByName( AsciiString name );	///< find ObjectTOC by name
	ObjectTOCEntry *findTOCEntryById( UnsignedShort id );		///< find ObjectTOC by id
	void xferObjectTOC( Xfer *xfer );												///< save/load object TOC for current state of map
	void prepareLogicForObjectLoad();									///< prepare engine for object data from game file

#if RTS_GENERALS && defined(_MSC_VER) && _MSC_VER < 1300
public:
	Bool m_onUnitProducedZeroInit;
#endif

};

// INLINE /////////////////////////////////////////////////////////////////////////////////////////
inline void GameLogic::setWidth( Real width ) { m_width = width; }
inline Real GameLogic::getWidth() { return m_width; }
inline void GameLogic::setHeight( Real height ) { m_height = height; }
inline Real GameLogic::getHeight() { return m_height; }
inline UnsignedInt GameLogic::getFrame() { return m_frame; }

inline GameMode GameLogic::getGameMode() { return m_gameMode; }
inline Bool GameLogic::isInGame() const { return rts::isGame(m_gameMode); }
inline Bool GameLogic::isInLanGame() const { return rts::isLanGame(m_gameMode); }
inline Bool GameLogic::isInSkirmishGame() const { return rts::isSkirmishGame(m_gameMode); }
inline Bool GameLogic::isSimulatingSkirmishGame() const { return rts::isSkirmishGame(getSimulationGameMode()); }
inline Bool GameLogic::isInReplayGame() const { return rts::isReplayGame(m_gameMode); }
inline Bool GameLogic::isInInternetGame() const { return rts::isInternetGame(m_gameMode); }
inline Bool GameLogic::isInShellGame() const { return rts::isShellGame(m_gameMode); }
inline Bool GameLogic::isInMultiplayerGame() const { return rts::isMultiplayerGame(m_gameMode); }
inline Bool GameLogic::isInInteractiveGame() const { return rts::isInteractiveGame(m_gameMode); }
inline UnsignedShort GameLogic::getSuperweaponRestriction() const { return m_superweaponRestriction; }

inline Object* GameLogic::findObjectByID( ObjectID id )
{
	RT_ACCESS_READ("GameLogic.objectList");
	if( id == INVALID_ID )
		return nullptr;

	ObjectPtrHash::iterator it = m_objHash.find(id);
	if (it == m_objHash.end())
		return nullptr;

	return (*it).second;
}



// the singleton
extern GameLogic *TheGameLogic;
