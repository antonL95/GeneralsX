#pragma once

namespace PatrolExitYieldRules
{
enum class YieldCompletion
{
	ResumePrimary,
	ResumeMoveTo,
	DropExitToIdle,
};

inline bool shouldDropProductionExitOnYield(
	bool onExitProductionPath,
	unsigned int selfProducerId,
	unsigned int requesterProducerId,
	bool producerIsSpawner,
	bool producerIsStructure,
	bool selfIsHordeOrMember,
	bool requesterIsHordeOrMember)
{
	return onExitProductionPath &&
		selfProducerId != 0u &&
		selfProducerId == requesterProducerId &&
		producerIsSpawner &&
		producerIsStructure &&
		!selfIsHordeOrMember &&
		!requesterIsHordeOrMember;
}

inline YieldCompletion afterYieldCompletion(
	bool finishedMoveOutOfWay,
	bool dropExitAfterYield,
	bool primaryIsExitProduction,
	bool primaryIsMoveTo)
{
	if (finishedMoveOutOfWay && dropExitAfterYield && primaryIsExitProduction)
		return YieldCompletion::DropExitToIdle;
	if (finishedMoveOutOfWay && primaryIsMoveTo)
		return YieldCompletion::ResumeMoveTo;
	return YieldCompletion::ResumePrimary;
}

inline bool isSiblingBlockingExitLine(
	float fromX,
	float fromY,
	float toX,
	float toY,
	float sibX,
	float sibY,
	float clearance)
{
	const float dx = toX - fromX;
	const float dy = toY - fromY;
	const float px = sibX - fromX;
	const float py = sibY - fromY;
	const float lenSq = dx * dx + dy * dy;
	float cx = fromX;
	float cy = fromY;
	if (lenSq > 0.0f)
	{
		float t = (px * dx + py * dy) / lenSq;
		if (t < 0.0f)
			t = 0.0f;
		else if (t > 1.0f)
			t = 1.0f;
		cx = fromX + t * dx;
		cy = fromY + t * dy;
	}
	const float ex = sibX - cx;
	const float ey = sibY - cy;
	return ex * ex + ey * ey <= clearance * clearance;
}

inline bool shouldAskPreviousSpawnSibling(
	bool producerIsStructure,
	bool reclaimedOrphan,
	bool exitByBudding,
	bool containedInBuilding,
	bool newSpawnHasExitPath,
	bool newSpawnIsHordeOrMember,
	bool prevAlive,
	bool prevMobile,
	bool prevAllowedToYield,
	bool prevUsingAbilityOrBusy,
	bool prevIsHordeOrMember,
	bool prevOnExitPath,
	bool prevAlreadyMovingAway,
	bool prevBlockingExitLine)
{
	return producerIsStructure &&
		!reclaimedOrphan &&
		!exitByBudding &&
		!containedInBuilding &&
		newSpawnHasExitPath &&
		!newSpawnIsHordeOrMember &&
		prevAlive &&
		prevMobile &&
		prevAllowedToYield &&
		!prevUsingAbilityOrBusy &&
		!prevIsHordeOrMember &&
		prevOnExitPath &&
		!prevAlreadyMovingAway &&
		prevBlockingExitLine;
}
}
