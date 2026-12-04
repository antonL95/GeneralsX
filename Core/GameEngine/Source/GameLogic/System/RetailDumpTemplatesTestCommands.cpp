#include "PreRTS.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RetailFileLayers.h"
#include "Common/RotwkDuration.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#if !RTS_GENERALS
namespace
{
bool isWildcard(std::string_view value)
{
	return value.empty() || value == "-" || value == "*";
}

const ActiveBodyModuleData* findActiveBodyData(const ThingTemplate& tmpl)
{
	const ModuleInfo& modules = tmpl.getBehaviorModuleInfo();
	const Int count = modules.getCount();
	for (Int i = 0; i < count; ++i)
	{
		if (const auto* body = dynamic_cast<const ActiveBodyModuleData*>(modules.getNthData(i)))
			return body;
	}
	return nullptr;
}

const AIUpdateModuleData* findAIUpdateData(const ThingTemplate& tmpl)
{
	const ModuleInfo& modules = tmpl.getBehaviorModuleInfo();
	const Int count = modules.getCount();
	for (Int i = 0; i < count; ++i)
	{
		if (const auto* ai = dynamic_cast<const AIUpdateModuleData*>(modules.getNthData(i)))
			return ai;
	}
	return nullptr;
}

std::string baseLocomotorName(const LocomotorTemplate* tmpl)
{
	if (!tmpl)
		return {};
	const LocomotorTemplate* base = tmpl->getRotwkVariantBase() ? tmpl->getRotwkVariantBase() : tmpl;
	return base->getName().str();
}

void writeLocoFloat(FILE* out, const char* name, const char* field, Real value)
{
	const double normalized = value == 0.0f ? 0.0 : static_cast<double>(value);
	std::fprintf(out, "locomotor\t%s\t%s\t%.4f\n", name, field, normalized);
}

void writeLocoInt(FILE* out, const char* name, const char* field, Int value)
{
	std::fprintf(out, "locomotor\t%s\t%s\t%d\n", name, field, value);
}

void writeLocoUInt(FILE* out, const char* name, const char* field, UnsignedInt value)
{
	std::fprintf(out, "locomotor\t%s\t%s\t%u\n", name, field, value);
}

void writeLocoBool(FILE* out, const char* name, const char* field, Bool value)
{
	std::fprintf(out, "locomotor\t%s\t%s\t%d\n", name, field, value ? 1 : 0);
}

std::size_t dumpLocomotorTemplate(FILE* out, const LocomotorTemplate& loco, Bool retail, Int frameScale)
{
	const char* name = loco.getName().str();
	const RotwkLocomotorRules::Authored& rotwk = loco.getRotwkAuthored();
	const Real scale = static_cast<Real>(frameScale);
	const UnsignedInt uScale = static_cast<UnsignedInt>(frameScale);

	const Real speed = loco.getMaxSpeed() * scale;
	const Real speedLimitZ = loco.getSpeedLimitZ() == FAST_AS_POSSIBLE
		? loco.getSpeedLimitZ()
		: loco.getSpeedLimitZ() * scale;
	const Real speedDamaged = retail
		? (rotwk.speedDamagedFraction >= 0.0f ? rotwk.speedDamagedFraction : 1.0f)
		: loco.getMaxSpeedDamaged() * scale;
	const Real minSpeed = retail
		? rotwk.minSpeedFraction
		: loco.getMinSpeed() * scale;
	const Real minTurnSpeed = retail
		? (rotwk.minTurnSpeedFraction >= 0.0f ? rotwk.minTurnSpeedFraction : loco.getMinTurnSpeed())
		: loco.getMinTurnSpeed() * scale;
	const Real lift = retail
		? (rotwk.liftFraction >= 0.0f ? rotwk.liftFraction : loco.getLift())
		: loco.getLift();
	const Real liftDamaged = retail
		? (rotwk.liftDamagedFraction >= 0.0f
			? rotwk.liftDamagedFraction
			: (rotwk.liftFraction >= 0.0f ? rotwk.liftFraction : loco.getLiftDamaged()))
		: loco.getLiftDamaged();
	const UnsignedInt turnTime = rotwk.turnFrames / uScale;
	const UnsignedInt turnTimeDamaged = (rotwk.turnFramesDamaged > 0 ? rotwk.turnFramesDamaged : rotwk.turnFrames) / uScale;
	const UnsignedInt acceleration = rotwk.accelerationFrames / uScale;
	const UnsignedInt braking = rotwk.brakingFrames / uScale;

	writeLocoFloat(out, name, "AccDecTrigger", rotwk.accelDecelTrigger);
	writeLocoUInt(out, name, "Acceleration", acceleration);
	writeLocoFloat(out, name, "AccelerationPitchLimit", loco.getAccelPitchLimit());
	writeLocoFloat(out, name, "AeleronCorrectionDegree", loco.getAeleronCorrectionDegree());
	writeLocoFloat(out, name, "AeleronCorrectionRate", loco.getAeleronCorrectionRate());
	writeLocoInt(out, name, "AirborneTargetingHeight", loco.getAirborneTargetingHeight());
	writeLocoBool(out, name, "AllowAirborneMotiveForce", loco.getAllowMotiveForceWhileAirborne());
	writeLocoInt(out, name, "Appearance", static_cast<Int>(loco.getAppearance()));
	writeLocoBool(out, name, "Apply2DFrictionWhenAirborne", loco.getApply2DFrictionWhenAirborne());
	writeLocoFloat(out, name, "BackingUpAngle", rotwk.backingUpAngle);
	writeLocoFloat(out, name, "BackingUpDistanceMax", rotwk.backingUpDistanceMax);
	writeLocoFloat(out, name, "BackingUpDistanceMin", rotwk.backingUpDistanceMin);
	writeLocoFloat(out, name, "BackingUpSpeed", rotwk.backingUpSpeedFraction);
	writeLocoBool(out, name, "BackingUpStopWhenTurning", rotwk.backingUpStopWhenTurning);
	writeLocoFloat(out, name, "BounceAmount", loco.getBounceKick() * scale);
	writeLocoUInt(out, name, "Braking", braking);
	writeLocoBool(out, name, "BurningDeathIsCavalry", rotwk.burningDeathIsCavalry);
	writeLocoFloat(out, name, "BurningDeathRadius", rotwk.burningDeathRadius);
	writeLocoInt(out, name, "CanMoveBackwards", loco.getCanMoveBackward());
	writeLocoBool(out, name, "ChargeAvailable", rotwk.chargeAvailable);
	writeLocoBool(out, name, "ChargeIgnoresCondition", rotwk.chargeIgnoresCondition);
	writeLocoFloat(out, name, "ChargeSpeed", rotwk.chargeSpeedFraction);
	writeLocoFloat(out, name, "CirclingRadius", loco.getCirclingRadius());
	writeLocoFloat(out, name, "CloseEnoughDist", loco.getCloseEnoughDist());
	writeLocoBool(out, name, "CloseEnoughDist3D", loco.isCloseEnoughDist3D());
	writeLocoBool(out, name, "CrewPowered", rotwk.crewPowered);
	writeLocoBool(out, name, "DownhillOnly", loco.getDownhillOnly());
	writeLocoFloat(out, name, "ElevatorCorrectionDegree", loco.getElevatorCorrectionDegree());
	writeLocoFloat(out, name, "ElevatorCorrectionRate", loco.getElevatorCorrectionRate());
	writeLocoBool(out, name, "EnableHighSpeedTurnModelconditions", rotwk.enableHighSpeedTurnModelConditions);
	writeLocoFloat(out, name, "FastTurnRadius", loco.getFastTurnRadius());
	writeLocoInt(out, name, "FormationPriority", rotwk.formationPriority);
	writeLocoFloat(out, name, "ForwardAccelerationPitchFactor", loco.getForwardAccelCoef());
	writeLocoFloat(out, name, "ForwardVelocityPitchFactor", loco.getForwardVelCoef());
	writeLocoFloat(out, name, "FrontWheelTurnAngle", loco.getWheelTurnAngle());
	writeLocoBool(out, name, "HasSuspension", loco.hasSuspension());
	writeLocoFloat(out, name, "LateralAccelerationRollFactor", loco.getLateralAccelCoef());
	writeLocoFloat(out, name, "LateralVelocityRollFactor", loco.getLateralVelCoef());
	writeLocoFloat(out, name, "Lift", lift);
	writeLocoFloat(out, name, "LiftDamaged", liftDamaged);
	writeLocoBool(out, name, "LocomotorWorksWhenDead", loco.getLocomotorWorksWhenDead());
	writeLocoFloat(out, name, "LookAheadMult", loco.getLookAheadMult());
	writeLocoFloat(out, name, "MaxOverlappedHeight", rotwk.maxOverlappedHeight);
	writeLocoFloat(out, name, "MaxThrustAngle", loco.getMaxThrustAngle());
	writeLocoFloat(out, name, "MaxTurnWithoutReform", loco.getMaxTurnWithoutReform());
	writeLocoFloat(out, name, "MaximumWheelCompression", loco.getMaximumWheelCompression());
	writeLocoFloat(out, name, "MaximumWheelExtension", loco.getMaximumWheelExtension());
	writeLocoFloat(out, name, "MinSpeed", minSpeed);
	writeLocoFloat(out, name, "MinTurnSpeed", minTurnSpeed);
	writeLocoBool(out, name, "NonDirtyTransform", loco.getNonDirtyTransform());
	writeLocoFloat(out, name, "PitchDamping", loco.getPitchDamping());
	writeLocoFloat(out, name, "PitchInDirectionOfZVelFactor", loco.getPitchByZVelCoef());
	writeLocoFloat(out, name, "PitchStiffness", loco.getPitchStiffness());
	writeLocoFloat(out, name, "PreferredAttackHeight", loco.getPreferredAttackHeight());
	writeLocoFloat(out, name, "PreferredHeight", loco.getPreferredHeight());
	writeLocoFloat(out, name, "PreferredHeightDamping", loco.getPreferredHeightDamping());
	writeLocoFloat(out, name, "RiverModifier", rotwk.riverModifier);
	writeLocoFloat(out, name, "RollDamping", loco.getRollDamping());
	writeLocoFloat(out, name, "RollStiffness", loco.getRollStiffness());
	writeLocoFloat(out, name, "RudderCorrectionDegree", loco.getRudderCorrectionDegree());
	writeLocoFloat(out, name, "RudderCorrectionRate", loco.getRudderCorrectionRate());
	writeLocoBool(out, name, "ScalesWalls", rotwk.scalesWalls);
	writeLocoFloat(out, name, "SlideIntoPlaceTime", loco.getSlideIntoPlaceTime() / scale);
	writeLocoFloat(out, name, "SlowTurnRadius", loco.getSlowTurnRadius());
	writeLocoFloat(out, name, "Speed", speed);
	writeLocoFloat(out, name, "SpeedDamaged", speedDamaged);
	writeLocoFloat(out, name, "SpeedLimitZ", speedLimitZ);
	writeLocoBool(out, name, "StickToGround", loco.getStickToGround());
	writeLocoInt(out, name, "Surfaces", static_cast<Int>(loco.getSurfaces()));
	writeLocoFloat(out, name, "SwoopAccelerationRate", loco.getSwoopAccelerationRate());
	writeLocoFloat(out, name, "SwoopStandoffHeight", loco.getSwoopStandoffHeight());
	writeLocoFloat(out, name, "SwoopStandoffRadius", loco.getSwoopStandoffRadius());
	writeLocoFloat(out, name, "SwoopTerminalVelocity", loco.getSwoopTerminalVelocity());
	writeLocoFloat(out, name, "TurnPivotOffset", loco.getTurnPivotOffset());
	writeLocoFloat(out, name, "TurnThreshold", rotwk.turnThreshold);
	writeLocoFloat(out, name, "TurnThresholdHS", rotwk.turnThresholdHighSpeed);
	writeLocoUInt(out, name, "TurnTime", turnTime);
	writeLocoUInt(out, name, "TurnTimeDamaged", turnTimeDamaged);
	writeLocoBool(out, name, "TurnWhileMoving", loco.getTurnWhileMoving());
	writeLocoFloat(out, name, "UniformAxialDamping", loco.getUniformAxialDamping());
	writeLocoBool(out, name, "UseTerrainSmoothing", rotwk.useTerrainSmoothing);
	writeLocoBool(out, name, "WaitForFormation", loco.getWaitForFormation());
	writeLocoFloat(out, name, "WalkDistance", rotwk.walkDistance);
	writeLocoFloat(out, name, "WanderAboutPointRadius", loco.getWanderAboutPointRadius());
	writeLocoFloat(out, name, "WanderLengthFactor", loco.getWanderLengthFactor());
	writeLocoFloat(out, name, "WanderWidthFactor", loco.getWanderWidthFactor());
	writeLocoInt(out, name, "ZAxisBehavior", static_cast<Int>(loco.getBehaviorZ()));

	return 87;
}

void dumpTemplates(const RetailTestCommands::Context& ctx)
{
	const char* path = ctx.argument;
	if (!path || !*path || std::string_view(path) == "-")
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates missing path\n", ctx.frame);
		std::fflush(stderr);
		return;
	}
	if (!TheThingFactory || !TheWeaponStore || !TheArmorStore || !TheLocomotorStore || !TheNameKeyGenerator)
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates stores unavailable\n", ctx.frame);
		std::fflush(stderr);
		return;
	}

	std::string sideFilter;
	if (!isWildcard(ctx.playerName))
		sideFilter = std::string(ctx.playerName);
	else if (ctx.targetName && !isWildcard(ctx.targetName))
		sideFilter = ctx.targetName;

	FILE* out = std::fopen(path, "w");
	if (!out)
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates cannot open %s\n", ctx.frame, path);
		std::fflush(stderr);
		return;
	}

	std::map<const ArmorTemplate*, std::string> armorNames;
	std::map<std::string, const ArmorTemplate*> allArmorsByName;
	for (const auto& entry : TheArmorStore->getArmorTemplates())
	{
		const AsciiString name = TheNameKeyGenerator->keyToName(entry.first);
		if (name.isEmpty())
			continue;
		const std::string nameStr(name.str());
		armorNames[&entry.second] = nameStr;
		allArmorsByName[nameStr] = &entry.second;
	}

	std::vector<const ThingTemplate*> templates;
	for (const ThingTemplate* base = TheThingFactory->firstTemplate(); base; base = base->friend_getNextTemplate())
	{
		const auto* tmpl = static_cast<const ThingTemplate*>(base->getFinalOverride());
		if (!tmpl || tmpl->getName().isEmpty())
			continue;
		if (!sideFilter.empty() && std::string_view(tmpl->getDefaultOwningSide().str()) != sideFilter)
			continue;
		templates.push_back(tmpl);
	}
	std::sort(templates.begin(), templates.end(), [](const ThingTemplate* a, const ThingTemplate* b)
	{
		return std::strcmp(a->getName().str(), b->getName().str()) < 0;
	});

	std::fprintf(out, "kind\tkey\tfield\tvalue\n");

	std::map<std::string, const WeaponTemplate*> usedWeapons;
	std::map<std::string, const ArmorTemplate*> usedArmors;
	std::size_t objectRows = 0;
	std::size_t armorSetRows = 0;
	std::size_t weaponSetRows = 0;
	std::size_t locoSetRows = 0;

	for (const ThingTemplate* tmpl : templates)
	{
		const char* name = tmpl->getName().str();
		std::fprintf(out, "object\t%s\tcost\t%d\n", name, tmpl->friend_getBuildCost());
		std::fprintf(out, "object\t%s\tbuild_time\t%g\n", name, static_cast<double>(tmpl->friend_getBuildTime()));
		std::fprintf(out, "object\t%s\tvision\t%g\n", name, static_cast<double>(tmpl->friend_calcVisionRange()));
		std::fprintf(out, "object\t%s\tshroud\t%g\n", name, static_cast<double>(tmpl->friend_calcShroudClearingRange()));
		std::fprintf(out, "object\t%s\tcommand_set\t%s\n", name, tmpl->friend_getCommandSetString().str());
		std::fprintf(out, "object\t%s\tcommand_points\t%d\n", name, tmpl->getRotWKObjectData().commandPoints);
		std::fprintf(out, "object\t%s\tbounty\t%d\n", name, tmpl->getRotWKObjectData().bountyValue);
		std::fprintf(out, "object\t%s\tbuildable\t%d\n", name, static_cast<Int>(tmpl->getBuildable()));
		objectRows += 8;

		if (const ActiveBodyModuleData* body = findActiveBodyData(*tmpl))
		{
			std::fprintf(out, "object\t%s\tmax_health\t%g\n", name, static_cast<double>(body->m_maxHealth));
			++objectRows;
		}

		const ArmorTemplateSetVector& armorSets = tmpl->getArmorTemplateSets();
		for (std::size_t k = 0; k < armorSets.size(); ++k)
		{
			const ArmorTemplate* armor = armorSets[k].getArmorTemplate();
			if (!armor)
				continue;
			const auto it = armorNames.find(armor);
			if (it == armorNames.end())
				continue;
			std::fprintf(out, "armorset\t%s\tset%zu\t%s\n", name, k, it->second.c_str());
			++armorSetRows;
			usedArmors[it->second] = armor;
		}

		const WeaponTemplateSetVector& weaponSets = tmpl->getWeaponTemplateSets();
		for (std::size_t k = 0; k < weaponSets.size(); ++k)
		{
			for (Int j = PRIMARY_WEAPON; j <= TERTIARY_WEAPON; ++j)
			{
				const WeaponTemplate* weapon = weaponSets[k].getNth(static_cast<WeaponSlotType>(j));
				if (!weapon || weapon->getName().isEmpty())
					continue;
				const char* weaponName = weapon->getName().str();
				std::fprintf(out, "weaponset\t%s\tset%zu.slot%d\t%s\n", name, k, j, weaponName);
				++weaponSetRows;
				usedWeapons[weaponName] = weapon;
			}
		}

		std::map<Int, std::pair<std::string, Real>> locoSets;
		if (const AIUpdateModuleData* aiData = findAIUpdateData(*tmpl))
		{
			for (const auto& entry : aiData->m_locomotorTemplates)
			{
				const LocomotorTemplate* first = nullptr;
				for (const LocomotorTemplate* candidate : entry.second)
				{
					if (candidate)
					{
						first = candidate;
						break;
					}
				}
				if (first)
					locoSets[static_cast<Int>(entry.first)] = { baseLocomotorName(first), 0.0f };
			}
		}
		for (const ThingTemplate::RotWKLocomotorSet& entry : tmpl->getRotWKObjectData().locomotorSets)
		{
			if (entry.setType < 0)
				continue;
			locoSets[entry.setType] = { baseLocomotorName(entry.resolved), entry.speed };
		}
		for (const auto& entry : locoSets)
		{
			std::fprintf(out, "locoset\t%s\tset%d.locomotor\t%s\n", name, entry.first, entry.second.first.c_str());
			const double speedVal = entry.second.second == 0.0f ? 0.0 : static_cast<double>(entry.second.second);
			std::fprintf(out, "locoset\t%s\tset%d.speed\t%.4f\n", name, entry.first, speedVal);
			locoSetRows += 2;
		}
	}

	std::map<std::string, const WeaponTemplate*> allWeaponsByName;
	if (sideFilter.empty())
	{
		for (const WeaponTemplate* weapon : TheWeaponStore->getWeaponTemplates())
		{
			if (weapon && !weapon->getName().isEmpty())
				allWeaponsByName[weapon->getName().str()] = weapon;
		}
	}
	const auto& weaponsToDump = sideFilter.empty() ? allWeaponsByName : usedWeapons;
	const Int frameScale = RetailFileLayers::enabled()
		? static_cast<Int>(LOGICFRAMES_PER_SECOND / RotwkDuration::FRAMES_PER_SECOND)
		: 1;

	std::size_t weaponRows = 0;
	for (const auto& entry : weaponsToDump)
	{
		const char* wname = entry.first.c_str();
		const WeaponTemplate* weapon = entry.second;
		std::fprintf(out, "weapon\t%s\trange\t%g\n", wname, static_cast<double>(weapon->getUnmodifiedAttackRange()));
		std::fprintf(out, "weapon\t%s\tmin_range\t%g\n", wname, static_cast<double>(weapon->getUnmodifiedMinimumAttackRange()));
		std::fprintf(out, "weapon\t%s\tclip\t%g\n", wname, static_cast<double>(weapon->getClipSize()));
		std::fprintf(out, "weapon\t%s\treload_min_frames\t%d\n", wname, weapon->getMinDelayBetweenShots());
		std::fprintf(out, "weapon\t%s\treload_max_frames\t%d\n", wname, weapon->getMaxDelayBetweenShots());
		std::fprintf(out, "weapon\t%s\tpreattack_frames\t%d\n", wname, weapon->getRawPreAttackDelay() / frameScale);
		std::fprintf(out, "weapon\t%s\tfiring_duration_frames\t%u\n", wname,
			weapon->getFiringDuration() / static_cast<UnsignedInt>(frameScale));
		weaponRows += 7;

		std::size_t damageIndex = 0;
		for (const WeaponNugget& nugget : weapon->getNuggets())
		{
			if (nugget.m_type != WEAPON_NUGGET_DAMAGE)
				continue;
			std::fprintf(out, "weapon\t%s\tdamage%zu\t%g\n", wname, damageIndex, static_cast<double>(nugget.m_damage));
			std::fprintf(out, "weapon\t%s\tradius%zu\t%g\n", wname, damageIndex, static_cast<double>(nugget.m_radius));
			weaponRows += 2;
			++damageIndex;
		}
		std::fprintf(out, "weapon\t%s\tdamage_nuggets\t%zu\n", wname, damageIndex);
		++weaponRows;
	}

	static const DamageType kSurveyDamageTypes[] = {
		DAMAGE_FORCE,
		DAMAGE_CRUSH,
		DAMAGE_SLASH,
		DAMAGE_PIERCE,
		DAMAGE_SIEGE,
		DAMAGE_STRUCTURAL,
		DAMAGE_FLAME,
		DAMAGE_HEALING,
		DAMAGE_UNRESISTABLE,
		DAMAGE_WATER,
		DAMAGE_PENALTY,
		DAMAGE_FALLING,
		DAMAGE_TOPPLING,
		DAMAGE_REFLECTED,
		DAMAGE_PASSENGER,
		DAMAGE_MAGIC,
		DAMAGE_CHOP,
		DAMAGE_HERO,
		DAMAGE_SPECIALIST,
		DAMAGE_URUK,
		DAMAGE_HERO_RANGED,
		DAMAGE_FLY_INTO,
		DAMAGE_LOGICAL_FIRE,
		DAMAGE_CAVALRY,
		DAMAGE_CAVALRY_RANGED,
		DAMAGE_POISON,
		DAMAGE_FROST,
	};

	const auto& armorsToDump = sideFilter.empty() ? allArmorsByName : usedArmors;
	std::size_t armorRows = 0;
	for (const auto& entry : armorsToDump)
	{
		const char* aname = entry.first.c_str();
		const ArmorTemplate* armor = entry.second;
		for (DamageType dt : kSurveyDamageTypes)
		{
			const char* dname = DamageTypeFlags::getNameFromSingleBit(dt);
			std::fprintf(out, "armor\t%s\t%s\t%g\n", aname, dname, static_cast<double>(armor->getDamageCoefficient(dt)));
			++armorRows;
		}
	}

	std::vector<const LocomotorTemplate*> locomotors;
	for (const auto& entry : TheLocomotorStore->getLocomotorTemplates())
	{
		const LocomotorTemplate* base = entry.second;
		if (!base || base->getRotwkVariantBase() != nullptr)
			continue;
		const auto* loco = static_cast<const LocomotorTemplate*>(base->getFinalOverride());
		if (!loco || loco->getName().isEmpty())
			continue;
		locomotors.push_back(loco);
	}
	std::sort(locomotors.begin(), locomotors.end(), [](const LocomotorTemplate* a, const LocomotorTemplate* b)
	{
		return std::strcmp(a->getName().str(), b->getName().str()) < 0;
	});

	const Bool retail = RetailFileLayers::enabled();
	std::size_t locomotorRows = 0;
	for (const LocomotorTemplate* loco : locomotors)
		locomotorRows += dumpLocomotorTemplate(out, *loco, retail, frameScale);

	std::fclose(out);
	std::fprintf(stderr,
		"TEST frame %u: dump-templates path=%s side=%s object=%zu armorset=%zu weaponset=%zu locoset=%zu weapon=%zu armor=%zu locomotor=%zu\n",
		ctx.frame, path, sideFilter.empty() ? "*" : sideFilter.c_str(),
		objectRows, armorSetRows, weaponSetRows, locoSetRows, weaponRows, armorRows, locomotorRows);
	std::fflush(stderr);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailDumpTemplatesTestCommands()
{
#if !RTS_GENERALS
	registerAction("dump-templates", dumpTemplates);
#endif
}
}
