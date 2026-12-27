#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace RetailProbeWorld
{
struct ObjectRow
{
	const char* prefix = "";
	unsigned int frame = 0;
	unsigned int id = 0;
	const char* templateName = "";
	int owner = -1;
	float posX = 0.0f;
	float posY = 0.0f;
	float posZ = 0.0f;
	float heading = 0.0f;
	float health = 0.0f;
	float maxHealth = 0.0f;
	int aiState = -1;
	unsigned int goalObj = 0;
	bool hasLocType = false;
	int locType = 0;
	bool hasLocGoal = false;
	float locGoalX = 0.0f;
	float locGoalY = 0.0f;
	float locGoalZ = 0.0f;
	bool hasMoveSpeed = false;
	float moveSpeed = 0.0f;
	bool hasWeapon = false;
	int weaponSlot = 0;
	const char* weaponName = nullptr;
	bool hasContainedBy = false;
	unsigned int containedBy = 0;
	bool hasHorde = false;
	unsigned int horde = 0;
	bool hasStealth = false;
	bool stealthed = false;
	bool detected = false;
	bool canStealth = false;
	bool camouflaged = false;
	bool hasMemberState = false;
	int memberAiState = -1;
	const char* memberSubState = nullptr;
	bool hasGoal = false;
	float goalX = 0.0f;
	float goalY = 0.0f;
	float goalZ = 0.0f;
	bool hasRequestedDestination = false;
	float requestedDestinationX = 0.0f;
	float requestedDestinationY = 0.0f;
	float requestedDestinationZ = 0.0f;
	const char* attackStep = nullptr;
	unsigned int orderFrame = 0;
	unsigned int windUpFrame = 0;
	std::vector<const char*> attributeModifiers;
};

inline unsigned int tracedHandOver(unsigned int previous, unsigned int hordeOrder, unsigned int frame)
{
	return hordeOrder != 0 && previous >= hordeOrder ? previous : frame;
}

inline std::string frameText(unsigned int frame)
{
	return frame != 0 ? std::to_string(frame) : "-";
}

inline std::string joinedNames(const std::vector<const char*>& names)
{
	std::string joined;
	for (const char* name : names)
		joined += (joined.empty() ? "" : ";") + std::string(name);
	return joined.empty() ? "-" : joined;
}

inline std::string formatObjectRow(const ObjectRow& row)
{
	char locTypeBuf[32];
	if (row.hasLocType)
		std::snprintf(locTypeBuf, sizeof(locTypeBuf), "%d", row.locType);
	else
		std::snprintf(locTypeBuf, sizeof(locTypeBuf), "-");

	char locGoalBuf[96];
	if (row.hasLocGoal)
		std::snprintf(locGoalBuf, sizeof(locGoalBuf), "%.4f,%.4f,%.4f", row.locGoalX, row.locGoalY, row.locGoalZ);
	else
		std::snprintf(locGoalBuf, sizeof(locGoalBuf), "-");

	char moveSpeedBuf[48];
	if (row.hasMoveSpeed)
		std::snprintf(moveSpeedBuf, sizeof(moveSpeedBuf), "%.4f", row.moveSpeed);
	else
		std::snprintf(moveSpeedBuf, sizeof(moveSpeedBuf), "-");

	char weaponSlotBuf[32];
	const char* weaponText = "-";
	if (row.hasWeapon && row.weaponName && *row.weaponName)
	{
		std::snprintf(weaponSlotBuf, sizeof(weaponSlotBuf), "%d", row.weaponSlot);
		weaponText = row.weaponName;
	}
	else
	{
		std::snprintf(weaponSlotBuf, sizeof(weaponSlotBuf), "-");
	}

	char containedByBuf[32];
	if (row.hasContainedBy)
		std::snprintf(containedByBuf, sizeof(containedByBuf), "%u", row.containedBy);
	else
		std::snprintf(containedByBuf, sizeof(containedByBuf), "-");

	char hordeBuf[32];
	if (row.hasHorde)
		std::snprintf(hordeBuf, sizeof(hordeBuf), "%u", row.horde);
	else
		std::snprintf(hordeBuf, sizeof(hordeBuf), "-");

	char stealthBuf[32];
	if (row.hasStealth)
		std::snprintf(stealthBuf, sizeof(stealthBuf), "%d,%d,%d,%d",
			row.stealthed ? 1 : 0, row.detected ? 1 : 0, row.canStealth ? 1 : 0, row.camouflaged ? 1 : 0);
	else
		std::snprintf(stealthBuf, sizeof(stealthBuf), "-");

	char memberStateBuf[64];
	if (row.hasMemberState)
		std::snprintf(memberStateBuf, sizeof(memberStateBuf), "%d,%s",
			row.memberAiState, (row.memberSubState && *row.memberSubState) ? row.memberSubState : "-");
	else
		std::snprintf(memberStateBuf, sizeof(memberStateBuf), "-");

	char goalBuf[96];
	if (row.hasGoal)
		std::snprintf(goalBuf, sizeof(goalBuf), "%.4f,%.4f,%.4f", row.goalX, row.goalY, row.goalZ);
	else
		std::snprintf(goalBuf, sizeof(goalBuf), "-");

	char requestedDestinationBuf[96];
	if (row.hasRequestedDestination)
		std::snprintf(requestedDestinationBuf, sizeof(requestedDestinationBuf), "%.4f,%.4f,%.4f",
			row.requestedDestinationX, row.requestedDestinationY, row.requestedDestinationZ);
	else
		std::snprintf(requestedDestinationBuf, sizeof(requestedDestinationBuf), "-");

	char line[1408];
	const int n = std::snprintf(
		line,
		sizeof(line),
		"%s%u\t%u\t%s\towner=%d\tpos=%.4f,%.4f,%.4f\theading=%.4f\thealth=%.4f\tmaxhealth=%.4f\taistate=%d"
		"\tgoalobj=%u\tloctype=%s\tlocgoal=%s\tmove_speed=%s\tweapon_slot=%s\tweapon=%s\tcontained_by=%s\thorde=%s"
		"\tstealth=%s\tmember_state=%s\tgoal=%s\treqdest=%s\tattack_step=%s\torder_frame=%s\twindup_frame=%s",
		row.prefix ? row.prefix : "",
		row.frame,
		row.id,
		row.templateName ? row.templateName : "",
		row.owner,
		row.posX,
		row.posY,
		row.posZ,
		row.heading,
		row.health,
		row.maxHealth,
		row.aiState,
		row.goalObj,
		locTypeBuf,
		locGoalBuf,
		moveSpeedBuf,
		weaponSlotBuf,
		weaponText,
		containedByBuf,
		hordeBuf,
		stealthBuf,
		memberStateBuf,
		goalBuf,
		requestedDestinationBuf,
		row.attackStep ? row.attackStep : "-",
		frameText(row.orderFrame).c_str(),
		frameText(row.windUpFrame).c_str());
	if (n <= 0)
		return {};
	const std::size_t len = static_cast<std::size_t>(n) < sizeof(line) ? static_cast<std::size_t>(n) : sizeof(line) - 1;
	return std::string(line, len) + "\tattribute_modifiers=" + joinedNames(row.attributeModifiers) + "\n";
}

inline std::string formatGlobalResourcesRow(const char* prefix, unsigned int frame, int owner, unsigned int resources)
{
	char line[256];
	const int n = std::snprintf(
		line,
		sizeof(line),
		"%s%u\t0\tglobal\towner=%d\tresources=%u\n",
		prefix ? prefix : "",
		frame,
		owner,
		resources);
	if (n <= 0)
		return {};
	const std::size_t len = static_cast<std::size_t>(n) < sizeof(line) ? static_cast<std::size_t>(n) : sizeof(line) - 1;
	return std::string(line, len);
}
}
