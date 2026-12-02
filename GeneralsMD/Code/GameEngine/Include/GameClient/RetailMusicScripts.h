#pragma once

class AsciiString;
class ScriptAction;
class Xfer;

namespace RetailMusicScripts
{
void reset();
void update();
void xferState(Xfer* xfer);
void enqueue(ScriptAction& action);
void recordSpecialPower(int playerIndex, const AsciiString& power);
bool isEvaluating();
}
