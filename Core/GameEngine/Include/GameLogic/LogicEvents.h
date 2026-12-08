#pragma once

#include <optional>
#include <variant>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/ModelState.h"
#include "Common/UnicodeString.h"
#include "GameLogic/Damage.h"
#include "WWMath/matrix3d.h"
#include "GameClient/FXPlayback.h"
#include "GameClient/RetailEva.h"

enum CellShroudStatus CPP_11(: Int);
enum EvaMessage CPP_11(: Int);
enum RadarEventType CPP_11(: Int);
enum StealthLookType CPP_11(: Int);
enum TerrainDecalType CPP_11(: Int);
enum TintStatus CPP_11(: Int);

class Drawable;
class ThingTemplate;
class Dict;
class SpecialPowerTemplate;
class Anim2DTemplate;
enum AudioAffect CPP_11(: Int);
class DynamicAudioEventInfo;
class ParticleSystemTemplate;

struct ParticleSpawn
{
	explicit ParticleSpawn(const ParticleSystemTemplate* system) : particleTemplate(system) {}

	ParticleSpawn& at(const Coord3D& where);
	ParticleSpawn& attachTo(const Object& object);
	ParticleSpawn& attachTo(const Drawable& drawable);
	ParticleSpawn& withLifetime(Real low, Real high);
	ParticleSpawn& withSystemLifetime(UnsignedInt frames);
	ParticleSpawn& stoppedIfHidden();

	const ParticleSystemTemplate* particleTemplate;
	std::optional<Coord3D> position;
	std::optional<RealRange> lifetime;
	std::optional<UnsignedInt> systemLifetime;
	ObjectID objectID = INVALID_ID;
	DrawableID drawableID = INVALID_DRAWABLE_ID;
	ParticleSystemID handle{};
	Bool stopIfHidden = FALSE;
};

struct ParticleStop
{
	ParticleSystemID id{};
};

struct ParticleDestroyAttached
{
	ObjectID objectID = INVALID_ID;
};

struct EvaSetShouldPlay
{
	EvaMessage message;
};

struct EvaSetEnabled
{
	Bool enabled = TRUE;
};

struct RetailEvaEvent
{
	Int recipientPlayerIndex = -1;
	AsciiString name;
	AsciiString secondDamageFallback;
	std::optional<Coord3D> position;
	RetailEva::Ping ping = RetailEva::Ping::None;
	std::optional<Coord3D> radarPosition;
};

struct DrawableTintChange
{
	ObjectID objectID = INVALID_ID;
	TintStatus statusBits;
	Bool set = TRUE;
};

struct DrawableFade
{
	ObjectID objectID = INVALID_ID;
	UnsignedInt frames = 0;
	Bool fadeOut = FALSE;
};

struct DrawableTerrainDecal
{
	ObjectID objectID = INVALID_ID;
	TerrainDecalType type;
};

struct DrawableTerrainDecalSize
{
	ObjectID objectID = INVALID_ID;
	Real x = 0.0f;
	Real y = 0.0f;
};

struct DrawableTerrainDecalFade
{
	ObjectID objectID = INVALID_ID;
	Real target = 0.0f;
	Real rate = 0.1f;
};

struct DrawableFlashAsSelected
{
	ObjectID objectID = INVALID_ID;
	std::optional<RGBColor> color;
};

struct DrawableOpacity
{
	ObjectID objectID = INVALID_ID;
	Real opacity = 1.0f;
};

struct DrawableHidden
{
	ObjectID objectID = INVALID_ID;
	Bool hidden = FALSE;
};

struct DrawableHideIfHidden
{
	ObjectID objectID = INVALID_ID;
	ObjectID sourceID = INVALID_ID;
};

struct DrawableShowSubObject
{
	ObjectID objectID = INVALID_ID;
	AsciiString name;
	Bool show = FALSE;
	Real fadeFrames = 0.0f;
	Real waitFrames = 0.0f;
	Bool currentModelOnly = FALSE;
};

struct DrawableUpdateSubObjects
{
	ObjectID objectID = INVALID_ID;
};

struct DrawableInstanceTranslation
{
	ObjectID objectID = INVALID_ID;
	Coord3D translation{};
};

struct DrawableInstanceYawPitch
{
	ObjectID objectID = INVALID_ID;
	Real yaw = 0.0f;
	Real pitch = 0.0f;
};

struct DrawableShadowsEnabled
{
	ObjectID objectID = INVALID_ID;
	Bool enable = TRUE;
};

struct DrawableIndicatorColor
{
	ObjectID objectID = INVALID_ID;
	Int color = 0;
};

struct DrawableBodyDamageStateChange
{
	ObjectID objectID = INVALID_ID;
	BodyDamageType newState;
};

struct DrawableGeometryChange
{
	ObjectID objectID = INVALID_ID;
};

struct DrawableAnimationLoopDuration
{
	ObjectID objectID = INVALID_ID;
	UnsignedInt numFrames = 0;
};

struct DrawableAnimationCompletionTime
{
	ObjectID objectID = INVALID_ID;
	UnsignedInt numFrames = 0;
};

struct DrawableAnimationFrame
{
	ObjectID objectID = INVALID_ID;
	Int frame = 0;
};

struct FloatingTextEvent
{
	UnicodeString text;
	Coord3D position{};
	Int color = 0;
};

struct DrawableAmbientSoundEnabled
{
	ObjectID objectID = INVALID_ID;
	Bool enable = TRUE;
};

struct AudioPauseAmbient
{
	Bool pausing = FALSE;
};

struct AudioStopHandle
{
	UnsignedInt handle = 0;
};

struct AudioLoopStart
{
	AudioHandle token = 0;
	AudioEventRTS sound;
};

struct AudioLoopStop
{
	AudioHandle token = 0;
};

struct AudioStopNamed
{
	AsciiString eventName;
};

struct AudioVolumeOverride
{
	AsciiString eventName;
	Real volume = 1.0f;
};

struct ControlBarMarkUIDirty
{
	ObjectID onlyIfSelected = INVALID_ID;
};

struct InGameUIMessage
{
	UnicodeString text;
	AsciiString label;
};

struct RadarCreateEvent
{
	Coord3D position{};
	RadarEventType type;
	Bool tryOnly = FALSE;
};

struct RadarObjectEvent
{
	ObjectID objectID = INVALID_ID;
	Bool infiltration = FALSE;
};

struct RadarObjectLifecycle
{
	enum class Kind
	{
		Add,
		Remove,
		Refresh,
	};

	Kind kind = Kind::Add;
	ObjectID objectID = INVALID_ID;
};

struct UIObjectChangedTeam
{
	ObjectID objectID = INVALID_ID;
	Int oldPlayerIndex = -1;
	Int newPlayerIndex = -1;
};

struct ShroudCellDelta
{
	Int cellX = 0;
	Int cellY = 0;
	Int playerIndex = -1;
	CellShroudStatus level;
};

struct ShroudDeltaBatch
{
	Bool clearFirst = FALSE;
	std::vector<ShroudCellDelta> deltas;
};

struct BridgeChangedEvent
{
};

struct CameraAreaConstraintRecalcEvent
{
};

struct StealthDetectionFeedback
{
	Int observingPlayerIndex = -1;
	Coord3D position{};
	RadarEventType radarType;
	Bool throttleRadar = FALSE;
	AudioEventRTS sound;
	UnicodeString text;
	Bool hasEva = FALSE;
	EvaMessage eva;
};

struct ScriptCameraCommand
{
	enum class Kind
	{
		Follow,
		Unfollow,
		MoveTo,
		Zoom,
		Pitch,
		LookToward,
		FinalLookToward,
		MoveToSelection,
		Reset,
		Rotate,
		RotateTowardObject,
		RotateTowardPosition,
		MoveAlongWaypointPath,
		FreezeTime,
		FreezeAngle,
		FinalZoom,
		FinalPitch,
		FinalTimeMultiplier,
		RollingAverage,
		TimeMultiplier,
		Tether,
		SetDefaultView,
		EnableSlaveMode,
		DisableSlaveMode,
		Shake,
		GuardBandBias,
		ClipDepthMultiplier,
		RestrictToArea,
		ForceRedraw,
		MotionBlurJump,
		MotionBlur,
		MotionBlurFollow,
		MotionBlurEndFollow,
		BlackWhiteMode,
		UserSetPosition,
		UserSetAngle,
		UserSetPitch,
		UserSetZoom,
		UserStopScroll,
		SetUserControlled,
		Set3DCameraLookAt,
		LockUserControlUntilFrame,
		HeightLimitsToDefault,
		AngleToDefault,
		PitchToDefault,
		ZoomToDefault,
		ZoomToMax,
		LookAt,
		InitHeightForMap,
		SetOkToAdjustHeight,
	};

	Kind kind = Kind::Follow;
	ObjectID objectID = INVALID_ID;
	Coord3D position{};
	AsciiString waypointName;
	AsciiString secondName;
	Real amount = 0.0f;
	Real duration = 0.0f;
	Real hold = 0.0f;
	Real stutter = 0.0f;
	Real easeIn = 0.0f;
	Real easeOut = 0.0f;
	Int count = 0;
	Bool flag = FALSE;
	std::vector<ICoord3D> areaPoints;
	Coord3D direction{};
};

struct ScriptUiCommand
{
	enum class Kind
	{
		PopupMessage,
		PlayMovieFullScreen,
		PlayMovieFullScreenCancelable,
		PlayMovieRadar,
		MilitarySubtitle,
		SetScriptUiHidden,
		DeselectAll,
		SetBorderShroud,
		SetSuperweaponDisplayEnabled,
		HideObjectSuperweaponDisplay,
		ShowObjectSuperweaponDisplay,
		AddNamedTimer,
		RemoveNamedTimer,
		ShowNamedTimerDisplay,
		DisableInput,
		EnableInput,
		SetCinematicText,
		SetCinematicFont,
		SetCinematicFrames,
		SelectOnly,
		SetWorldLight,
		RestoreWorldLight,
		CameoFlash,
	};

	Kind kind = Kind::DeselectAll;
	AsciiString name;
	UnicodeString label;
	ObjectID objectID = INVALID_ID;
	Int x = 0;
	Int y = 0;
	Int width = 0;
	Bool flag = FALSE;
	RGBColor color{};
	Real amount = 0.0f;
};

struct DrawableStealthLook
{
	ObjectID objectID = INVALID_ID;
	StealthLookType look;
	Bool hasWave = FALSE;
	Real waveMinimum = 0.0f;
	Real waveMaximum = 0.0f;
	UnsignedInt waveFrames = 0;
};

struct DrawableEffectiveOpacity
{
	ObjectID objectID = INVALID_ID;
	Real pulseFactor = 1.0f;
	Real explicitOpacity = -1.0f;
};

struct DrawableSecondMaterialPassOpacity
{
	ObjectID objectID = INVALID_ID;
	Real opacity = 0.0f;
};

struct UIDeselectObject
{
	ObjectID objectID = INVALID_ID;
};

enum class UISelectionTransferKind
{
	First,
	ToContainer,
	FromContainer
};

struct UITransferSelection
{
	ObjectID fromID = INVALID_ID;
	ObjectID toID = INVALID_ID;
	UISelectionTransferKind kind = UISelectionTransferKind::First;
};

struct UISyncGroupSelection
{
	ObjectID ownerID = INVALID_ID;
	std::vector<ObjectID> memberIDs;
};

struct CameraShakeEvent
{
	UnsignedInt intensity = 0;
};

struct DrawableCopyShroudStatus
{
	DrawableID targetDrawableID = INVALID_DRAWABLE_ID;
	ObjectID sourceObjectID = INVALID_ID;
};

struct DrawableModelConditions
{
	enum class Kind { SetState, ClearState, ClearAndSetState, SetFlags, ClearFlags, ClearAndSetFlags };
	Kind kind = Kind::SetFlags;
	ObjectID objectID = INVALID_ID;
	ModelConditionFlagType clearState = MODELCONDITION_INVALID;
	ModelConditionFlagType setState = MODELCONDITION_INVALID;
	ModelConditionFlags clear;
	ModelConditionFlags set;
};

struct DrawableApplyPendingModelConditions
{
	ObjectID objectID = INVALID_ID;
};

struct DrawableWeaponTiming
{
	ObjectID objectID = INVALID_ID;
	UnsignedInt frames = 0;
};

struct DrawableSupplyStatus
{
	ObjectID objectID = INVALID_ID;
	Int maxSupply = 0;
	Int currentSupply = 0;
};

struct DrawableSelectable
{
	ObjectID objectID = INVALID_ID;
	Bool selectable = TRUE;
};

struct DrawableInstanceScale
{
	ObjectID objectID = INVALID_ID;
	Real scale = 1.0f;
};

struct DrawableChangedTeam
{
	ObjectID objectID = INVALID_ID;
};

struct DrawableEmoticon
{
	ObjectID objectID = INVALID_ID;
	AsciiString name;
	Int frames = 0;
};

struct DrawableFlash
{
	ObjectID objectID = INVALID_ID;
	Color color = 0;
	Int count = 0;
};

struct DrawableOclFade
{
	ObjectID objectID = INVALID_ID;
	UnsignedInt frames = 0;
	Bool fadeIn = FALSE;
	Bool fadeOut = FALSE;
	Bool horde = FALSE;
};

struct DrawableOclFadeInherit
{
	ObjectID objectID = INVALID_ID;
	ObjectID parentID = INVALID_ID;
};

struct DrawableImpactFXTrigger
{
	ObjectID objectID = INVALID_ID;
	RetailDamageFXTrigger trigger = RETAIL_DAMAGE_FX_NONE;
};

struct DrawableAmbientSound
{
	enum class Kind { CustomOff, EnableFromScriptIfDisabled, DisableFromScript, CustomInfo };
	ObjectID objectID = INVALID_ID;
	Kind kind = Kind::CustomOff;
	DynamicAudioEventInfo* custom = nullptr;
};

struct DrawableCaption
{
	DrawableID drawableID = INVALID_DRAWABLE_ID;
	UnicodeString text;
};

struct DrawablePassengerRelease
{
	ObjectID passenger = INVALID_ID;
	ObjectID carrier = INVALID_ID;
	Matrix3D start{true};
	AsciiString bone;
	Bool forceOrientation = FALSE;
	Real snappyness = 0.0f;
};

struct DrawablePositionSpan
{
	ObjectID objectID = INVALID_ID;
	Coord3D previous{};
	Coord3D destination{};
	UnsignedInt duration = 0;
};

struct AudioStart
{
	AudioHandle handle = 0;
	AudioEventRTS sound;
};

struct AudioSetVolume
{
	Real volume = 0.0f;
	AudioAffect affect = static_cast<AudioAffect>(0);
};

struct AudioEventEnabled
{
	AsciiString name;
	Bool enable = TRUE;
};

struct AudioRemoveDisabled
{
};

struct AudioPause
{
	AudioAffect affect = static_cast<AudioAffect>(0);
	Bool pause = TRUE;
};

struct AudioScriptMusic
{
	enum class Kind { SetRoom, SetSuppression, MakeFadeImmune, MakeFadeSubject, ClearFadeImmunity, Fade };
	Kind kind = Kind::SetRoom;
	AsciiString name;
	Real value = 0.0f;
	Real start = 0.0f;
	Real target = 0.0f;
	Real attack = 0.0f;
	Real hold = 0.0f;
	Real release = 0.0f;
	UnsignedInt frame = 0;
};

struct AudioUpdate
{
};

struct AudioEventInfoAdd
{
	DynamicAudioEventInfo* info = nullptr;
};

struct RadarCommand
{
	enum class Kind { NewMap, RefreshTerrain, QueueTerrainRefresh, ForceOn, Hide, ScriptEvent, PlayerEvent };
	Kind kind = Kind::RefreshTerrain;
	Int playerIndex = 0;
	Bool flag = FALSE;
	Coord3D position{};
	Int type = 0;
};

struct GameWindowCommand
{
	enum class Kind { CloseGameWindows, ShowScriptMessage, CloseScriptMessage, ShowLoadBackground, DestroyLoadBackground, UpdateWindows };
	Kind kind = Kind::UpdateWindows;
	AsciiString name;
};

struct SharedSoundPlay
{
	AudioEventRTS sound;
	const AudioEventRTS* shared = nullptr;
};

struct ControlBarCommand
{
	enum class Kind { SchemeByPlayer, SchemeByPlayerTemplate, SciencePurchasePointsChanged, RankChanged, HideCommunicator, InitSpecialPowerShortcutBar };
	Kind kind = Kind::SchemeByPlayer;
	Int playerIndex = 0;
	AsciiString name;
	Bool flag = FALSE;
};

struct InGameUIFeedback
{
	enum class Kind { DeselectAll, SelectObject, ClearPopupMessage, AddIdleWorker, RemoveIdleWorker, AddSuperweapon, RemoveSuperweapon, AddWorldAnimation, PreserveSelection, RestoreSelection, SetClientQuiet, SetInputEnabled };
	Kind kind = Kind::DeselectAll;
	ObjectID objectID = INVALID_ID;
	Int value = 0;
	DrawableID drawableID = INVALID_DRAWABLE_ID;
	AsciiString name;
	const SpecialPowerTemplate* power = nullptr;
	Coord3D position{};
	Anim2DTemplate* animation = nullptr;
	Real duration = 0.0f;
	Real rise = 0.0f;
};

struct GameClientCommand
{
	enum class Kind { PreloadAssets, PreloadFactionAssets, SetTeamColor, TerrainObjectMoved, UpdateFakeDrawables };
	Kind kind = Kind::PreloadFactionAssets;
	Int value = 0;
	ObjectID objectID = INVALID_ID;
	Int red = 0;
	Int green = 0;
	Int blue = 0;
};

struct DisplayCommand
{
	enum class Kind { DrawNow, SmartAssetPurgeAndPreload, DumpAssetUsage };
	Kind kind = Kind::DrawNow;
	AsciiString name;
};

struct TerrainVisualCommand
{
	enum class Kind { SetRawMapHeight, RemoveAllBibs, RemoveMapTree, FellMapTree, SinkMapTree, EnableWaterGrid, SetWaterGridHeightClamps, SetWaterAttenuationFactors, SetWaterTransformAngle, SetWaterTransformMatrix, SetWaterGridResolution, PlaceMapVegetation, AddProp, Load };

	static TerrainVisualCommand make(Kind kind) { TerrainVisualCommand command; command.kind = kind; return command; }
	static TerrainVisualCommand at(Kind kind, const Coord3D& position) { TerrainVisualCommand command = make(kind); command.position = position; return command; }
	static TerrainVisualCommand reals(Kind kind, Real a, Real b, Real c = 0.0f, Real d = 0.0f) { TerrainVisualCommand command = make(kind); command.a = a; command.b = b; command.c = c; command.d = d; return command; }

	Kind kind = Kind::RemoveAllBibs;
	Coord3D position{};
	Coord3D target{};
	ICoord2D gridPos{};
	Int value = 0;
	Bool flag = FALSE;
	Real a = 0.0f;
	Real b = 0.0f;
	Real c = 0.0f;
	Real d = 0.0f;
	Matrix3D transform{true};
	const ThingTemplate* thing = nullptr;
	const Dict* properties = nullptr;
	AsciiString name;
};

using LogicEvent = std::variant<
	AudioEventRTS,
	FXPlayback,
	ParticleSpawn,
	ParticleStop,
	ParticleDestroyAttached,
	EvaSetShouldPlay,
	EvaSetEnabled,
	RetailEvaEvent,
	DrawableTintChange,
	DrawableFade,
	DrawableTerrainDecal,
	DrawableTerrainDecalSize,
	DrawableTerrainDecalFade,
	DrawableFlashAsSelected,
	DrawableOpacity,
	DrawableHidden,
	DrawableHideIfHidden,
	DrawableShowSubObject,
	DrawableUpdateSubObjects,
	DrawableInstanceTranslation,
	DrawableInstanceYawPitch,
	DrawableShadowsEnabled,
	DrawableIndicatorColor,
	DrawableBodyDamageStateChange,
	DrawableGeometryChange,
	DrawableAnimationLoopDuration,
	DrawableAnimationCompletionTime,
	DrawableAnimationFrame,
	FloatingTextEvent,
	DrawableAmbientSoundEnabled,
	AudioPauseAmbient,
	AudioStopHandle,
	AudioLoopStart,
	AudioLoopStop,
	AudioStopNamed,
	AudioVolumeOverride,
	ControlBarMarkUIDirty,
	InGameUIMessage,
	RadarCreateEvent,
	RadarObjectEvent,
	RadarObjectLifecycle,
	UIObjectChangedTeam,
	StealthDetectionFeedback,
	ScriptCameraCommand,
	ScriptUiCommand,
	DrawableStealthLook,
	DrawableEffectiveOpacity,
	DrawableSecondMaterialPassOpacity,
	UIDeselectObject,
	UITransferSelection,
	UISyncGroupSelection,
	CameraShakeEvent,
	DrawableCopyShroudStatus,
	ShroudDeltaBatch,
	BridgeChangedEvent,
	CameraAreaConstraintRecalcEvent,
	DrawableModelConditions,
	DrawableApplyPendingModelConditions,
	DrawableWeaponTiming,
	DrawableSupplyStatus,
	DrawableSelectable,
	DrawableInstanceScale,
	DrawableChangedTeam,
	DrawableEmoticon,
	DrawableFlash,
	DrawableOclFade,
	DrawableOclFadeInherit,
	DrawableImpactFXTrigger,
	DrawableAmbientSound,
	DrawableCaption,
	DrawablePassengerRelease,
	DrawablePositionSpan,
	AudioStart,
	AudioSetVolume,
	AudioEventEnabled,
	AudioRemoveDisabled,
	AudioPause,
	AudioScriptMusic,
	AudioUpdate,
	AudioEventInfoAdd,
	RadarCommand,
	GameWindowCommand,
	SharedSoundPlay,
	ControlBarCommand,
	InGameUIFeedback,
	GameClientCommand,
	DisplayCommand,
	TerrainVisualCommand>;

class LogicEventBuffer
{
public:
	void append(const LogicEvent& event) { m_events.push_back(event); }
	void appendShroudDelta(const ShroudCellDelta& delta) { m_shroudDeltas.push_back(delta); }
	void clear()
	{
		m_events.clear();
		m_shroudDeltas.clear();
	}
	Bool empty() const { return m_events.empty() && m_shroudDeltas.empty(); }
	Bool isDraining() const { return m_draining; }
	Bool drainSelectionEvents();
	void drain();

private:
	std::vector<LogicEvent> m_events;
	std::vector<LogicEvent> m_drained;
	std::vector<ShroudCellDelta> m_shroudDeltas;
	std::vector<ShroudCellDelta> m_drainedShroudDeltas;
	Bool m_draining = FALSE;
};

namespace LogicEventPlayer
{
void play(const AudioEventRTS& sound);
void play(const FXPlayback& fx);
void play(const ParticleSpawn& spawn);
void play(const ParticleStop& stop);
void play(const ParticleDestroyAttached& destroy);
void play(const EvaSetShouldPlay& eva);
void play(const EvaSetEnabled& eva);
void play(const RetailEvaEvent& eva);
void play(const DrawableTintChange& tint);
void play(const DrawableFade& fade);
void play(const DrawableTerrainDecal& decal);
void play(const DrawableTerrainDecalSize& size);
void play(const DrawableTerrainDecalFade& fade);
void play(const DrawableFlashAsSelected& flash);
void play(const DrawableOpacity& opacity);
void play(const DrawableHidden& hidden);
void play(const DrawableHideIfHidden& hide);
void play(const DrawableShowSubObject& subObject);
void play(const DrawableUpdateSubObjects& update);
void play(const DrawableInstanceTranslation& translation);
void play(const DrawableInstanceYawPitch& yawPitch);
void play(const DrawableShadowsEnabled& shadows);
void play(const DrawableIndicatorColor& indicator);
void play(const DrawableBodyDamageStateChange& damageState);
void play(const DrawableGeometryChange& geometry);
void play(const DrawableAnimationLoopDuration& anim);
void play(const DrawableAnimationCompletionTime& anim);
void play(const DrawableAnimationFrame& anim);
void play(const FloatingTextEvent& text);
void play(const DrawableAmbientSoundEnabled& ambient);
void play(const AudioPauseAmbient& pause);
void play(const AudioStopHandle& stop);
void play(const AudioLoopStart& loop);
void play(const AudioLoopStop& loop);
void play(const AudioStopNamed& stop);
void play(const AudioVolumeOverride& volume);
void play(const ControlBarMarkUIDirty& dirty);
void play(const InGameUIMessage& message);
void play(const RadarCreateEvent& radar);
void play(const RadarObjectEvent& radar);
void play(const RadarObjectLifecycle& radar);
void play(const UIObjectChangedTeam& teamChange);
void play(const ShroudDeltaBatch& batch);
void play(const BridgeChangedEvent& event);
void play(const CameraAreaConstraintRecalcEvent& event);
void play(const StealthDetectionFeedback& feedback);
void play(const ScriptCameraCommand& camera);
void play(const ScriptUiCommand& command);
void play(const DrawableStealthLook& stealth);
void play(const DrawableEffectiveOpacity& opacity);
void play(const DrawableSecondMaterialPassOpacity& opacity);
void play(const UIDeselectObject& deselect);
void play(const UITransferSelection& transfer);
void play(const UISyncGroupSelection& sync);
void play(const CameraShakeEvent& shake);
void play(const DrawableCopyShroudStatus& shroud);
void play(const DrawableModelConditions& change);
void play(const DrawableApplyPendingModelConditions& apply);
void play(const DrawableWeaponTiming& timing);
void play(const DrawableSupplyStatus& supply);
void play(const DrawableSelectable& selectable);
void play(const DrawableInstanceScale& scale);
void play(const DrawableChangedTeam& team);
void play(const DrawableEmoticon& emoticon);
void play(const DrawableFlash& flash);
void play(const DrawableOclFade& fade);
void play(const DrawableOclFadeInherit& inherit);
void play(const DrawableImpactFXTrigger& impact);
void play(const DrawableAmbientSound& sound);
void play(const DrawableCaption& caption);
void play(const DrawablePassengerRelease& release);
void play(const DrawablePositionSpan& span);
void play(const AudioStart& start);
void play(const AudioSetVolume& change);
void play(const AudioEventEnabled& enabled);
void play(const AudioRemoveDisabled& removal);
void play(const AudioPause& change);
void play(const AudioScriptMusic& command);
void play(const AudioUpdate& update);
void play(const AudioEventInfoAdd& add);
void play(const RadarCommand& command);
void play(const GameWindowCommand& command);
void play(const SharedSoundPlay& play);
void play(const ControlBarCommand& command);
void play(const InGameUIFeedback& feedback);
void play(const GameClientCommand& command);
void play(const DisplayCommand& command);
void play(const TerrainVisualCommand& command);
void play(const LogicEvent& event);
}
