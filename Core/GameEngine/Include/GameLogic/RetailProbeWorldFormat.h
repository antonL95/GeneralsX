#pragma once

#include <cstdio>
#include <string>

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
};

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

	char line[1024];
	const int n = std::snprintf(
		line,
		sizeof(line),
		"%s%u\t%u\t%s\towner=%d\tpos=%.4f,%.4f,%.4f\theading=%.4f\thealth=%.4f\tmaxhealth=%.4f\taistate=%d"
		"\tgoalobj=%u\tloctype=%s\tlocgoal=%s\tmove_speed=%s\tweapon_slot=%s\tweapon=%s\tcontained_by=%s\thorde=%s\n",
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
		hordeBuf);
	if (n <= 0)
		return {};
	const std::size_t len = static_cast<std::size_t>(n) < sizeof(line) ? static_cast<std::size_t>(n) : sizeof(line) - 1;
	return std::string(line, len);
}
}
