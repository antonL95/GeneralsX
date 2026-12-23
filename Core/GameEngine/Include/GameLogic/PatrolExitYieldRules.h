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
	bool selfIsHordeOrMember,
	bool requesterIsHordeOrMember)
{
	return onExitProductionPath &&
		selfProducerId != 0u &&
		selfProducerId == requesterProducerId &&
		producerIsSpawner &&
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
}
