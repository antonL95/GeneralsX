#pragma once

#include "Lib/BaseType.h"

class GameWindow;

Bool openRetailOptions(GameWindow *returnWindow, Bool inMatch, Bool advanced = FALSE);
Bool retailOptionsOpen();
void closeRetailOptionsFor(GameWindow *returnWindow);
