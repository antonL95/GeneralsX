#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

#include <array>
#include <memory>
#include <vector>

class GameInfo;
class GameWindow;
class WindowLayout;

struct RetailSkirmishMap
{
	AsciiString path;
	UnicodeString name;
	Int players;
	Bool official;
};

std::vector<RetailSkirmishMap> collectRetailSkirmishMaps();

class RetailLoadingScreen
{
public:
	explicit RetailLoadingScreen(GameInfo &game);
	~RetailLoadingScreen();
	Bool valid() const;
	void update(Int slot, Int percent);
	void draw() const;

private:
	class Data;
	std::unique_ptr<Data> m_data;
};

struct RetailMatchResults
{
	struct PlayerResult
	{
		UnicodeString name;
		std::array<Int, 8> totals;
		Bool defeated;
	};

	std::vector<PlayerResult> players;
	Bool hasLocalResult = FALSE;
	Bool localVictory = FALSE;
	Bool returnToSkirmishLobby = FALSE;
};

RetailMatchResults collectRetailMatchResults(Bool recordOutcome = TRUE);
Bool showRetailMatchResults(RetailMatchResults results);
void showRetailResultsDestination(Bool skirmishLobby);
Bool showRetailReturnMenuPage(GameWindow *window, const char *page);
Bool createRetailReturnMenu(WindowLayout &layout);
void updateRetailShellLoad();
