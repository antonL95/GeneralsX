#include "PreRTS.h"
#define DEFINE_GUI_COMMAND_NAMES
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Object.h"
#include "WWLib/utf8.h"

#if !RTS_GENERALS
namespace
{
const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

std::string collapseSpaces(const std::string& text)
{
	std::string out;
	bool pending = false;
	for (char ch : text)
	{
		const bool space = ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\v' || ch == '\f';
		if (space)
		{
			pending = !out.empty();
			continue;
		}
		if (pending)
			out.push_back(' ');
		pending = false;
		out.push_back(ch);
	}
	return out;
}

std::string toUtf8(const UnicodeString& text)
{
	const size_t length = static_cast<size_t>(text.getLength());
	if (!length)
		return std::string();
	const size_t needed = Wide_To_Utf8_Len(text.str(), length);
	if (needed == UTF8_INVALID)
		return std::string();
	std::string out(needed + 1, '\0');
	Wide_To_Utf8(out.data(), out.size(), text.str(), length);
	out.resize(needed);
	return collapseSpaces(out);
}

void writeRow(FILE* out, const std::string& sid, const std::string& key, const char* field, const std::string& value)
{
	std::fprintf(out, "%s\tinterface\t%s\t%s\t%s\n", sid.c_str(), key.c_str(), field, value.c_str());
}

std::string commandTypeName(GUICommandType type)
{
	if (type >= GUI_COMMAND_NONE && type < GUI_COMMAND_SECONDARY_UNIT_BUILD)
		return TheGuiCommandNames[type];
	if (type >= GUI_COMMAND_SECONDARY_UNIT_BUILD && type < GUI_COMMAND_NUM_COMMANDS)
		return CommandButtonRules::rotwkCommandNames()[type - GUI_COMMAND_SECONDARY_UNIT_BUILD];
	return std::string();
}

bool selectedAlone(const Object* obj)
{
	if (!TheInGameUI || TheInGameUI->getSelectCount() != 1)
		return false;
	const Drawable* drawable = TheInGameUI->getFirstSelectedDrawable();
	return drawable && drawable->getObject() == obj;
}

void interfaceReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path)
		return;
	const std::string argument = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : std::string("interface");
	const std::size_t at = argument.rfind('@');
	const std::string sid = at == std::string::npos ? argument : argument.substr(0, at);
	const std::string state = at == std::string::npos ? std::string("base") : argument.substr(at + 1);
	const std::string templateName = ctx.targetName ? std::string(ctx.targetName) : std::string();
	const std::string key = templateName + ":" + state;

	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	Object* obj = ctx.findObject(true);
	if (!obj)
		writeRow(out, sid, key, "error", "not found");
	else if (!TheControlBar || !TheControlBar->isRetailHud())
		writeRow(out, sid, key, "error", "no retail hud");
	else if (!selectedAlone(obj))
		writeRow(out, sid, key, "error", "not selected");
	else
	{
		std::vector<RetailCommandReport> reports;
		TheControlBar->reportRetailCommands(reports);
		std::string slots;
		for (const RetailCommandReport& report : reports)
		{
			if (!slots.empty())
				slots.push_back(',');
			slots += std::to_string(report.entry + 1);
		}
		writeRow(out, sid, key, "slots", slots);
		for (const RetailCommandReport& report : reports)
		{
			const std::string buttonKey = key + ":" + std::to_string(report.entry + 1);
			const GUICommandType type = report.command->getCommandType();
			const bool enabled = report.availability == COMMAND_AVAILABLE || report.availability == COMMAND_ACTIVE;
			writeRow(out, sid, buttonKey, "button", report.command->getName().str());
			writeRow(out, sid, buttonKey, "command", commandTypeName(type));
			writeRow(out, sid, buttonKey, "enabled", enabled ? "enabled" : "disabled");
			if (report.cost >= 0)
				writeRow(out, sid, buttonKey, "cost", std::to_string(report.cost));
			if (report.buildFrames >= 0)
				writeRow(out, sid, buttonKey, "time_frames", std::to_string(report.buildFrames));
			writeRow(out, sid, buttonKey, "tooltip_title", toUtf8(report.title));
			writeRow(out, sid, buttonKey, "tooltip_text", toUtf8(report.body));
			const std::string reason = toUtf8(report.reason);
			if (!reason.empty())
				writeRow(out, sid, buttonKey, "disabled_reason", reason);
		}
	}
	std::fclose(out);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMeasuredInterfaceTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-ui", interfaceReportCommand);
#endif
}
}
