#pragma once

#include <optional>

#include <vector>

#include "Common/AsciiString.h"
#include "Common/ModelState.h"
#include "Common/SpecialPowerINI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/RetailTerrainFire.h"
#include "GameLogic/WeaponSetType.h"

class INI;
class FXList;
class Object;
class ObjectCreationList;
class ThingTemplate;
class UpgradeTemplate;
class WeaponTemplate;

enum WeaponNuggetType CPP_11(: Int)
{
	WEAPON_NUGGET_DAMAGE,
	WEAPON_NUGGET_DOT,
	WEAPON_NUGGET_PROJECTILE,
	WEAPON_NUGGET_META_IMPACT,
	WEAPON_NUGGET_OCL,
	WEAPON_NUGGET_ATTRIBUTE_MODIFIER,
	WEAPON_NUGGET_SLAVE_ATTACK,
	WEAPON_NUGGET_HORDE_ATTACK,
	WEAPON_NUGGET_DAMAGE_FIELD,
	WEAPON_NUGGET_GRAB,
	WEAPON_NUGGET_FIRE_LOGIC,
	WEAPON_NUGGET_SPAWN_AND_FADE,
	WEAPON_NUGGET_EMOTION_WEAPON,
	WEAPON_NUGGET_LUA_EVENT,
	WEAPON_NUGGET_OPEN_GATE,
	WEAPON_NUGGET_PARALYZE,
	WEAPON_NUGGET_SPECIAL_MODEL_CONDITION,
	WEAPON_NUGGET_STEAL_MONEY,
	WEAPON_NUGGET_DAMAGE_CONTAINED,
};

struct WeaponNuggetScalar
{
	Real m_scalar = 1.0f;
	SpecialPowerObjectFilter m_filter;
};

struct WeaponNuggetDamage
{
	Real scalar;
	Real amount;
	UnsignedInt sourcePlayerMask;
	Bool forceKill;
	Bool enemiesOnly = FALSE;
};

struct WeaponNugget
{
	explicit WeaponNugget(WeaponNuggetType type = WEAPON_NUGGET_DAMAGE) : m_type(type) {}

	Bool isEnabledFor(const Object* attacker) const;
	Bool affects(const Object* attacker, const Object* victim) const;
	Real scalarFor(const Object* attacker, const Object* victim) const;
	Bool isUtilityNugget() const;
	Bool isImpactNugget() const { return dealsDamage() || isUtilityNugget() || m_type == WEAPON_NUGGET_OCL || m_type == WEAPON_NUGGET_META_IMPACT || m_type == WEAPON_NUGGET_DAMAGE_FIELD || m_type == WEAPON_NUGGET_GRAB || m_type == WEAPON_NUGGET_FIRE_LOGIC || m_type == WEAPON_NUGGET_SPAWN_AND_FADE; }
	Bool dealsDamage() const { return m_type == WEAPON_NUGGET_DAMAGE || m_type == WEAPON_NUGGET_DOT; }
	void postProcessLoad();

	static void parseDamageNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseDamageContainedNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseDOTNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseProjectileNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseMetaImpactNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseWeaponOCLNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseAttributeModifierNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseSlaveAttackNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseHordeAttackNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseDamageFieldNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseGrabNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseFireLogicNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseSpawnAndFadeNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseEmotionWeaponNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseLuaEventNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseOpenGateNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseParalyzeNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseSpecialModelConditionNugget(INI* ini, void* instance, void* store, const void* userData);
	static void parseStealMoneyNugget(INI* ini, void* instance, void* store, const void* userData);

	WeaponNuggetType m_type;
	std::vector<AsciiString> m_requiredUpgradeNames;
	std::vector<AsciiString> m_forbiddenUpgradeNames;
	std::vector<const UpgradeTemplate*> m_requiredUpgrades;
	std::vector<const UpgradeTemplate*> m_forbiddenUpgrades;
	SpecialPowerObjectFilter m_specialObjectFilter;
	Bool m_hasSpecialObjectFilter = FALSE;

	Real m_damage = 0.0f;
	Real m_radius = 0.0f;
	UnsignedInt m_delayFrames = 0;
	Bool m_delayAboveOneMs = FALSE;
	DamageType m_damageType = DAMAGE_EXPLOSION;
	DamageType m_damageFXType = DAMAGE_UNRESISTABLE;
	DeathType m_deathType = DEATH_NORMAL;
	AsciiString m_damageSubType;
	Real m_damageArc = 0.0f;
	Real m_cosHalfDamageArc = -1.0f;
	Bool m_damageArcInverted = FALSE;
	std::vector<WeaponNuggetScalar> m_damageScalars;
	Real m_flankingBonus = 0.0f;
	Bool m_acceptDamageAdd = TRUE;
	Real m_damageSpeed = 0.0f;
	Real m_damageMaxHeight = -1.0f;
	Real m_damageMaxHeightAboveTerrain = -1.0f;
	Real m_damageTaperOff = -1.0f;
	Real m_minRadius = 0.0f;
	Bool m_cylinderAOE = FALSE;
	Bool m_drainLife = FALSE;
	Real m_drainLifeMultiplier = 1.0f;
	SpecialPowerObjectFilter m_forceKillObjectFilter;
	Bool m_hasForceKillObjectFilter = FALSE;
	UnsignedInt m_damageIntervalFrames = 0;
	UnsignedInt m_damageDurationFrames = 0;

	AsciiString m_projectileTemplateName;
	AsciiString m_warheadTemplateName;
	const ThingTemplate* m_projectileTemplate = nullptr;
	const WeaponTemplate* m_warheadTemplate = nullptr;
	AsciiString m_fieldWeaponName;
	const WeaponTemplate* m_fieldWeapon = nullptr;
	UnsignedInt m_fieldDuration = 0;
	Coord3D m_alwaysAttackHereOffset = {0.0f, 0.0f, 0.0f};
	Bool m_useAlwaysAttackOffset = FALSE;
	AsciiString m_launchBoneSlotOverride;

	Real m_shockWaveAmount = 0.0f;
	Real m_shockWaveRadius = 0.0f;
	Real m_shockWaveTaperOff = 0.0f;
	Real m_shockWaveArc = 0.0f;
	Bool m_shockWaveArcInverted = FALSE;
	Real m_shockWaveZMult = 1.0f;
	Real m_shockWaveSpeed = 0.0f;
	Real m_heroResist = 0.0f;
	Bool m_invertShockWave = FALSE;
	Bool m_flipDirection = FALSE;
	Bool m_onlyWhenJustDied = FALSE;
	SpecialPowerObjectFilter m_killObjectFilter;
	std::optional<SpecialPowerObjectFilter> m_containedKillExclusions;
	Int m_containedKillCount = 0;
	Bool m_shockWaveClearRadius = FALSE;
	Real m_shockWaveClearMult = 0.0f;
	Int m_shockWaveClearFlingHeight = 0;
	Real m_cyclonicFactor = 0.0f;
	Bool m_affectHordes = FALSE;
	Bool m_containTargetOnEffect = TRUE;
	Bool m_impactTargetOnEffect = FALSE;
	Bool m_removeTargetFromOtherContain = FALSE;

	AsciiString m_oclName;
	const ObjectCreationList* m_ocl = nullptr;

	AsciiString m_spawnedObjectName;
	const ThingTemplate* m_spawnedObject = nullptr;
	Coord3D m_spawnOffset = {0.0f, 0.0f, 0.0f};

	AsciiString m_attributeModifier;
	std::vector<AsciiString> m_antiCategories;
	Bool m_affectHordeMembers = FALSE;
	WeaponSlotType m_lockWeaponSlot = PRIMARY_WEAPON;
	RetailTerrainFire::Edit m_fireEdit;
	Int m_emotionType = -1;
	UnsignedInt m_effectDuration = 0;
	UnsignedInt m_emotionSeconds = 0;
	AsciiString m_luaEvent;
	Bool m_sendToEnemies = FALSE;
	Bool m_sendToAllies = FALSE;
	Bool m_sendToNeutral = FALSE;
	const FXList* m_paralyzeFX = nullptr;
	Bool m_freezeAnimation = FALSE;
	Real m_paralyzeArc = PI;
	ModelConditionFlags m_effectConditions;
	Real m_amountStolen = 0.0f;
};

Bool objectFilterMatches(const SpecialPowerObjectFilter& filter, const Object* source, const Object* target);
