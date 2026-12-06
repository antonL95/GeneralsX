#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include <cstdio>
#include <cstring>

namespace
{
void handleLogicRateNetRefusal(const RetailTestCommands::Context& ctx)
{
	if (TheLAN)
		return;

	class JoinProbe : public LANAPI
	{
	public:
		ReturnType lastReturn = RET_OK;
		UnsignedInt GetLocalIP() override { return 0x7F000001u; }
		void OnGameJoin(ReturnType ret, LANGameInfo*) override { lastReturn = ret; }
	} probe;
	TheLAN = &probe;

	LANGameInfo host5;
	host5.enterGame();
	host5.setMap("maps/test/test.map");
	host5.setMapCRC(1);
	host5.setMapSize(1);
	host5.setSeed(1);
	host5.setLogicFramesPerSecond(LogicRate::RETAIL_FRAMES_PER_SECOND);
	const AsciiString wire5 = GameInfoToAsciiString(&host5, 0, FALSE);

	LANGameInfo parsed5;
	parsed5.enterGame();
	const Bool ok5 = ParseAsciiStringToGameInfo(&parsed5, wire5);

	LANGameInfo host30;
	host30.enterGame();
	host30.setMap("maps/test/test.map");
	host30.setMapCRC(1);
	host30.setMapSize(1);
	host30.setSeed(1);
	host30.setLogicFramesPerSecond(LogicRate::DEFAULT_FRAMES_PER_SECOND);
	const AsciiString wire30 = GameInfoToAsciiString(&host30, 0, FALSE);

	LANGameInfo parsed30;
	parsed30.enterGame();
	const Bool ok30 = ParseAsciiStringToGameInfo(&parsed30, wire30);

	probe.RequestGameJoin(&parsed5);
	const Bool joinRefused = probe.lastReturn == LANAPIInterface::RET_CRC_MISMATCH;
	TheLAN = nullptr;

	std::fprintf(stderr, "TEST logic-rate-net frame=%u ok5=%d rate5=%d hasLR5=%d ok30=%d rate30=%d hasLR30=%d joinRefused=%d\n",
		ctx.frame, ok5 ? 1 : 0, parsed5.getLogicFramesPerSecond(),
		std::strstr(wire5.str(), "LR=5;") != nullptr ? 1 : 0,
		ok30 ? 1 : 0, parsed30.getLogicFramesPerSecond(),
		std::strstr(wire30.str(), "LR=") != nullptr ? 1 : 0,
		joinRefused ? 1 : 0);
	std::fflush(stderr);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailLogicRateTestCommands()
{
#if !RTS_GENERALS
	registerAction("logic-rate-net-refusal", handleLogicRateNetRefusal);
#endif
}
}
