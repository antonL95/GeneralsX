#include "PreRTS.h"

#include "GameClient/UiTest.h"
#include "GameClient/RetailMatchScreens.h"

#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/AptMovies.h"
#include "GameClient/AptPlayer.h"
#include "GameClient/AptScene.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/RetailShellFrame.h"
#include "GameClient/Shell.h"
#include "GameClient/UiFrame.h"
#include "GameClient/UiLayoutDump.h"
#include "GameClient/UiResolution.h"
#include "GameClient/UiScale.h"
#include "GameClient/WindowLayout.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace
{
	enum class Stage
	{
		WaitingForShell,
		Created,
		Resized,
		Done
	};

	constexpr Int CaptureFramesAfterCreation = 1;
	constexpr Int MaxResizeWaitFrames = 120;

	struct FrameSpecimen
	{
		const UiFrame* frame;
		UiScale::PixelRect rect;
	};

	struct State
	{
		Bool active = FALSE;
		std::string layout;
		std::string motion;
		Bool motionDone = FALSE;
		Stage stage = Stage::WaitingForShell;
		Int framesSinceCreation = 0;
		Bool captured = FALSE;
		Bool layoutLoaded = FALSE;
		UiScale::PixelRect frameCanvas = { 0, 0, 0, 0 };
		std::vector<FrameSpecimen> frames;
		std::vector<GameWindow*> tabOrder;
		Int resizeWidth = 0;
		Int resizeHeight = 0;
		Bool resizeViaWindow = FALSE;
		Int resizeWaitFrames = 0;
	};

	State& state()
	{
		static State instance;
		return instance;
	}

	const char* environment(const char* name)
	{
		const char* value = std::getenv(name);
		return value && *value ? value : nullptr;
	}

	const char* windowType(UnsignedInt style)
	{
		static const struct { UnsignedInt bit; const char* name; } kTypes[] = {
			{ GWS_PUSH_BUTTON, "PUSHBUTTON" },
			{ GWS_RADIO_BUTTON, "RADIOBUTTON" },
			{ GWS_CHECK_BOX, "CHECKBOX" },
			{ GWS_VERT_SLIDER, "VERTSLIDER" },
			{ GWS_HORZ_SLIDER, "HORZSLIDER" },
			{ GWS_SCROLL_LISTBOX, "SCROLLLISTBOX" },
			{ GWS_ENTRY_FIELD, "ENTRYFIELD" },
			{ GWS_STATIC_TEXT, "STATICTEXT" },
			{ GWS_PROGRESS_BAR, "PROGRESSBAR" },
			{ GWS_COMBO_BOX, "COMBOBOX" },
			{ GWS_TAB_CONTROL, "TABCONTROL" },
			{ GWS_TAB_PANE, "TABPANE" },
			{ GWS_USER_WINDOW, "USER" },
		};
		for (const auto& type : kTypes)
		{
			if (BitIsSet(style, type.bit))
				return type.name;
		}
		return "UNKNOWN";
	}

	std::string windowLabel(GameWindow* window)
	{
		const WinInstanceData* data = window->winGetInstanceData();
		if (data && data->m_decoratedNameString.isNotEmpty())
			return data->m_decoratedNameString.str();
		return std::string("#") + windowType(window->winGetStyle());
	}

	std::string layoutFileOf(GameWindow* window)
	{
		while (window->winGetParent())
			window = window->winGetParent();
		WindowLayout* layout = window->winGetLayout();
		return layout ? std::string(layout->getFilename().str()) : std::string();
	}

	void collect(GameWindow* window, const std::string& parentPath, Bool parentVisible, const std::vector<GameWindow*>& tabOrder,
		std::vector<UiWindowRecord>& out)
	{
		for (; window; window = window->winGetNext())
		{
			UiWindowRecord record;
			record.name = windowLabel(window);
			record.type = windowType(window->winGetStyle());
			record.parentPath = parentPath;
			record.layoutFile = layoutFileOf(window);
			window->winGetScreenPosition(&record.screen[0], &record.screen[1]);
			window->winGetSize(&record.screen[2], &record.screen[3]);

			IRegion2D region;
			ICoord2D resolution;
			record.hasLayoutRect = window->winGetLayoutRegion(&region, &resolution);
			if (record.hasLayoutRect)
			{
				record.layoutRect[0] = region.lo.x;
				record.layoutRect[1] = region.lo.y;
				record.layoutRect[2] = region.hi.x;
				record.layoutRect[3] = region.hi.y;
				record.layoutResolution[0] = resolution.x;
				record.layoutResolution[1] = resolution.y;
			}

			record.hidden = window->winIsHidden() ? true : false;
			record.visible = parentVisible && !record.hidden;

			if (GameFont* font = window->winGetFont())
			{
				record.hasFont = true;
				record.fontName = font->nameString.str();
				record.fontPixels = font->pixelSize > 0;
				record.fontSize = record.fontPixels ? font->pixelSize : font->pointSize;
				record.fontBold = font->bold ? true : false;
				record.fontHeight = font->height;
			}

			const auto tab = std::find(tabOrder.begin(), tabOrder.end(), window);
			if (tab != tabOrder.end())
				record.tabOrder = static_cast<int>(tab - tabOrder.begin());

			const std::string path = parentPath.empty() ? record.name : parentPath + "/" + record.name;
			const Bool visible = record.visible ? TRUE : FALSE;
			out.push_back(std::move(record));
			collect(window->winGetChild(), path, visible, tabOrder, out);
		}
	}

	void createSpecimen(const char* spec)
	{
		const std::vector<UiSpecimenLine> lines = parseUiSpecimen(spec);
		if (lines.empty())
			return;

		const Int width = TheDisplay->getWidth();
		const Int height = TheDisplay->getHeight();
		const UiScale::PixelRect canvas = UiScale::canvasToScreen(0, 0, UiScale::DesignWidth, UiScale::DesignHeight, width, height);

		WinInstanceData rootData;
		rootData.m_style = GWS_USER_WINDOW;
		rootData.m_decoratedNameString = "UiTest:Specimen";
		GameWindow* root = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED,
			canvas.x0, canvas.y0, canvas.x1 - canvas.x0, canvas.y1 - canvas.y0, nullptr, &rootData);
		if (root == nullptr)
			return;
		IRegion2D rootRegion = { { 0, 0 }, { UiScale::DesignWidth, UiScale::DesignHeight } };
		ICoord2D design = { UiScale::DesignWidth, UiScale::DesignHeight };
		root->winSetLayoutRegion(rootRegion, design);

		Int top = 48;
		Int index = 0;
		for (const UiSpecimenLine& line : lines)
		{
			const Int bottom = top + line.designSize * 2;
			const UiScale::PixelRect rect = UiScale::canvasToScreen(32, top, 992, bottom, width, height);

			WinInstanceData textData;
			textData.m_style = GWS_STATIC_TEXT;
			textData.m_decoratedNameString.format("UiTest:Specimen%d", index);
			TextData text = {};
			text.centeredVertically = TRUE;

			GameFont* font = TheFontLibrary->getUiFont(line.font.c_str(), line.designSize, FALSE, width, height);
			GameWindow* window = TheWindowManager->gogoGadgetStaticText(root, WIN_STATUS_ENABLED,
				rect.x0 - canvas.x0, rect.y0 - canvas.y0, rect.x1 - rect.x0, rect.y1 - rect.y0,
				&textData, &text, font, TRUE);
			if (window)
			{
				if (font)
					GadgetStaticTextSetFont(window, font);
				window->winSetEnabledTextColors(GameMakeColor(232, 222, 196, 255), GameMakeColor(0, 0, 0, 255));
				GadgetStaticTextSetEnabledColor(window, WIN_COLOR_UNDEFINED);
				GadgetStaticTextSetEnabledBorderColor(window, WIN_COLOR_UNDEFINED);
				UnicodeString value;
				value.translate(line.text.c_str());
				GadgetStaticTextSetText(window, value);
				IRegion2D region = { { 32, top }, { 992, bottom } };
				window->winSetLayoutRegion(region, design);
			}
			std::fprintf(stderr, "UI test: specimen %d '%s' %d units -> %s %d%s\n", index, line.font.c_str(), line.designSize,
				font ? font->nameString.str() : "(none)", font ? font->pixelSize : 0, font ? "px" : "");
			top = bottom + 8;
			++index;
		}
	}

	void drawNothing(GameWindow*, WinInstanceData*)
	{
	}

	void drawFrameSpecimen(GameWindow*, WinInstanceData*)
	{
		const State& current = state();
		const UiScale::PixelRect& canvas = current.frameCanvas;
		TheDisplay->drawFillRect(canvas.x0, canvas.y0, canvas.x1 - canvas.x0, canvas.y1 - canvas.y0, GameMakeColor(38, 42, 48, 255));
		for (const FrameSpecimen& specimen : current.frames)
		{
			if (specimen.frame)
				specimen.frame->draw(specimen.rect.x0, specimen.rect.y0, specimen.rect.x1, specimen.rect.y1);
		}
	}

	void createFrameSpecimen(const char* spec)
	{
		const std::vector<UiFrameSpecimen> entries = parseUiFrameSpecimen(spec);
		if (entries.empty())
			return;

		State& current = state();
		const Int width = TheDisplay->getWidth();
		const Int height = TheDisplay->getHeight();
		const UiScale::PixelRect canvas = UiScale::canvasToScreen(0, 0, UiScale::DesignWidth, UiScale::DesignHeight, width, height);
		current.frameCanvas = canvas;

		WinInstanceData rootData;
		rootData.m_style = GWS_USER_WINDOW;
		rootData.m_decoratedNameString = "UiTest:Frames";
		GameWindow* root = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED,
			canvas.x0, canvas.y0, canvas.x1 - canvas.x0, canvas.y1 - canvas.y0, nullptr, &rootData);
		if (root == nullptr)
			return;
		root->winSetDrawFunc(drawFrameSpecimen);
		const ICoord2D design = { UiScale::DesignWidth, UiScale::DesignHeight };
		const IRegion2D rootRegion = { { 0, 0 }, { UiScale::DesignWidth, UiScale::DesignHeight } };
		root->winSetLayoutRegion(rootRegion, design);

		Int index = 0;
		for (const UiFrameSpecimen& entry : entries)
		{
			const UiFrame* frame = TheUiFrameCollection ? TheUiFrameCollection->find(entry.frame.c_str()) : nullptr;
			const UiScale::PixelRect rect = UiScale::canvasToScreen(entry.x, entry.y, entry.x + entry.width, entry.y + entry.height, width, height);
			current.frames.push_back({ frame, rect });

			WinInstanceData data;
			data.m_style = GWS_USER_WINDOW;
			data.m_decoratedNameString.format("UiTest:Frame%d:%s", index, entry.frame.c_str());
			GameWindow* window = TheWindowManager->winCreate(root, WIN_STATUS_ENABLED,
				rect.x0 - canvas.x0, rect.y0 - canvas.y0, rect.x1 - rect.x0, rect.y1 - rect.y0, nullptr, &data);
			if (window)
			{
				window->winSetDrawFunc(drawNothing);
				const IRegion2D region = { { entry.x, entry.y }, { entry.x + entry.width, entry.y + entry.height } };
				window->winSetLayoutRegion(region, design);
			}

			const Image* image = frame ? frame->getImage() : nullptr;
			std::fprintf(stderr, "UI test: frame %d '%s' %s image %s, pixels %d,%d to %d,%d\n", index, entry.frame.c_str(),
				frame ? "found" : "missing", image ? image->getFilename().str() : "(none)", rect.x0, rect.y0, rect.x1, rect.y1);
			++index;
		}
	}

	void drawWindowFrame(GameWindow* window, WinInstanceData*)
	{
		Int x = 0;
		Int y = 0;
		Int width = 0;
		Int height = 0;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&width, &height);
		const Color fill = window->winGetEnabledColor(0);
		if (fill != WIN_COLOR_UNDEFINED)
			TheDisplay->drawFillRect(x, y, width, height, fill);
		if (const UiFrame* frame = static_cast<const UiFrame*>(window->winGetUserData()))
			frame->draw(x, y, x + width, y + height);
	}

	void attachWindowFrames(const char* spec)
	{
		for (const auto& entry : parseUiWindowAssignments(spec))
		{
			GameWindow* window = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(entry.first.c_str()));
			const UiFrame* frame = TheUiFrameCollection ? TheUiFrameCollection->find(entry.second.c_str()) : nullptr;
			const Bool user = window && BitIsSet(window->winGetStyle(), GWS_USER_WINDOW);
			if (user && frame)
			{
				window->winSetUserData(const_cast<UiFrame*>(frame));
				window->winSetDrawFunc(drawWindowFrame);
			}
			std::fprintf(stderr, "UI test: window frame '%s' on '%s': %s\n", entry.second.c_str(), entry.first.c_str(),
				!window ? "window missing" : !user ? "not a user window" : !frame ? "frame missing" : "attached");
		}
	}

	void assignWindowTexts(const char* spec)
	{
		for (const auto& entry : parseUiWindowAssignments(spec))
		{
			GameWindow* window = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(entry.first.c_str()));
			if (window == nullptr)
			{
				std::fprintf(stderr, "UI test: window text on '%s': window missing\n", entry.first.c_str());
				continue;
			}
			UnicodeString text;
			text.translate(entry.second.c_str());
			const UnsignedInt style = window->winGetStyle();
			if (BitIsSet(style, GWS_PUSH_BUTTON))
				GadgetButtonSetText(window, text);
			else if (BitIsSet(style, GWS_STATIC_TEXT))
				GadgetStaticTextSetText(window, text);
			else
				window->winSetText(text);
		}
	}

	void destroyNamedWindows(const char* spec, WindowLayout* layout)
	{
		const std::string names(spec);
		std::size_t start = 0;
		while (start < names.size())
		{
			const std::size_t end = std::min(names.find('|', start), names.size());
			const std::string name = names.substr(start, end - start);
			start = end + 1;
			if (name.empty())
				continue;
			GameWindow* window = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name.c_str()));
			if (window)
				TheWindowManager->winDestroy(window);
			std::fprintf(stderr, "UI test: destroy '%s': %s\n", name.c_str(), window ? "destroyed" : "window missing");
		}
		if (layout)
			state().tabOrder.assign(layout->getTabList().begin(), layout->getTabList().end());
		std::fprintf(stderr, "UI test: tab lists after destroy: layout %d, manager %d\n",
			layout ? static_cast<Int>(layout->getTabList().size()) : 0, static_cast<Int>(TheWindowManager->getTabList().size()));
	}

	struct PlayerScene
	{
		std::unique_ptr<AptScene> scene;
		std::unique_ptr<AptPlayer> player;
		Real x = 0;
		Real y = 0;
	};

	PlayerScene& playerScene()
	{
		static PlayerScene instance;
		return instance;
	}

	void drawPlayerScene(GameWindow*, WinInstanceData*)
	{
		PlayerScene& current = playerScene();
		if (current.scene && current.player)
			current.scene->drawPlayer(*current.player, current.x * UiScale::scale(TheDisplay->getWidth(), TheDisplay->getHeight()), current.y * UiScale::scale(TheDisplay->getWidth(), TheDisplay->getHeight()), UiScale::scale(TheDisplay->getWidth(), TheDisplay->getHeight()), 1.0f);
	}

	void createPlayerScene(const char* spec)
	{
		const std::string text(spec);
		std::vector<std::string> parts;
		size_t start = 0;
		while (parts.size() < 6)
		{
			const size_t end = text.find(':', start);
			parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
			if (end == std::string::npos)
				break;
			start = end + 1;
		}
		if (parts.size() != 6)
		{
			std::fprintf(stderr, "UI test: player needs <movie>:<path>:<label>:<frames>:<x>:<y>\n");
			return;
		}
		PlayerScene& current = playerScene();
		current.scene = std::make_unique<AptScene>(parts[0].c_str(), AptScene::PlayerMovie{});
		if (!current.scene->valid())
		{
			std::fprintf(stderr, "UI test: player movie '%s' did not load\n", parts[0].c_str());
			current.scene.reset();
			return;
		}
		current.player = current.scene->createPlayer();
		const std::string path = parts[1] == "." ? std::string() : parts[1];
		current.player->placeAtRest(path);
		current.player->play(path, parts[2]);
		current.player->advance(static_cast<UnsignedInt>(std::strtoul(parts[3].c_str(), nullptr, 10)) * 33);
		current.x = static_cast<Real>(std::atof(parts[4].c_str()));
		current.y = static_cast<Real>(std::atof(parts[5].c_str()));
		const Int width = TheDisplay->getWidth();
		const Int height = TheDisplay->getHeight();
		WinInstanceData data;
		data.m_style = GWS_USER_WINDOW;
		data.m_decoratedNameString = "UiTest:Player";
		GameWindow* root = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, width, height, nullptr, &data);
		if (root)
		{
			root->winSetDrawFunc(drawPlayerScene);
			root->winSetStatus(WIN_STATUS_ABOVE);
		}
		std::fprintf(stderr, "UI test: player '%s' %s at frame %s, display list %d\n", parts[0].c_str(), parts[2].c_str(), parts[3].c_str(),
			static_cast<int>(current.player->displayList(path).size()));
	}

	struct ShellFrameSpecimen
	{
		RetailShellFrame frame;
		Bool active = FALSE;
	};

	ShellFrameSpecimen& shellFrameSpecimen()
	{
		static ShellFrameSpecimen instance;
		return instance;
	}

	void drawShellFrameSpecimen(GameWindow*, WinInstanceData*)
	{
		ShellFrameSpecimen& current = shellFrameSpecimen();
		if (!current.active)
			return;
		const Int width = TheDisplay->getWidth();
		const Int height = TheDisplay->getHeight();
		TheDisplay->drawFillRect(0, 0, width, height, GameMakeColor(19, 29, 30, 255));
		current.frame.draw(width, height);
	}

	void createShellFrameSpecimen(const char* spec)
	{
		const std::string text(spec);
		const size_t colon = text.find(':');
		const std::string screenText = colon == std::string::npos ? text : text.substr(0, colon);
		const UnsignedInt frames = colon == std::string::npos ? 20u :
			static_cast<UnsignedInt>(std::strtoul(text.substr(colon + 1).c_str(), nullptr, 10));
		RetailShellScreen screen = RetailShellScreen::MainMenu;
		const char* titleKey = "APT:MainMenu";
		const char* titleFallback = "Main Menu";
		if (screenText == "skirmish")
		{
			screen = RetailShellScreen::Skirmish;
			titleKey = "APT:Skirmish";
			titleFallback = "Skirmish";
		}
		else if (screenText == "options")
		{
			screen = RetailShellScreen::Options;
			titleKey = "APT:Options";
			titleFallback = "Options";
		}
		else if (screenText == "saveload")
		{
			screen = RetailShellScreen::SaveLoad;
			titleKey = "APT:LoadSavedGame";
			titleFallback = "Load Saved Game";
		}
		else if (screenText == "loadscreen")
		{
			screen = RetailShellScreen::LoadScreen;
			titleKey = "APT:Loading";
			titleFallback = "Loading";
		}
		else if (screenText == "campaignmenu")
		{
			screen = RetailShellScreen::CampaignMenu;
			titleKey = "APT:Campaign";
			titleFallback = "Campaign";
		}
		ShellFrameSpecimen& current = shellFrameSpecimen();
		Bool exists = FALSE;
		UnicodeString title = TheGameText ? TheGameText->fetch(titleKey, &exists) : UnicodeString();
		if (!exists)
			title.translate(titleFallback);
		current.frame.show(screen, title);
		current.frame.advance(frames * 33u);
		current.active = TRUE;
		const Int width = TheDisplay->getWidth();
		const Int height = TheDisplay->getHeight();
		WinInstanceData data;
		data.m_style = GWS_USER_WINDOW;
		data.m_decoratedNameString = "UiTest:ShellFrame";
		GameWindow* root = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, width, height, nullptr, &data);
		if (root)
		{
			root->winSetDrawFunc(drawShellFrameSpecimen);
			root->winSetStatus(WIN_STATUS_ABOVE);
		}
		std::fprintf(stderr, "UI test: shell '%s' at frame %u, valid=%d\n", screenText.c_str(), frames, current.frame.valid() ? 1 : 0);
	}

	void createWindows()
	{
		TheWritableGlobalData->m_breakTheMovie = FALSE;
		State& current = state();
		WindowLayout* layout = nullptr;
		if (!current.layout.empty())
		{
			layout = TheWindowManager->winCreateLayout(current.layout.c_str());
			current.layoutLoaded = layout != nullptr;
			if (layout)
			{
				layout->hide(FALSE);
				layout->bringForward();
				current.tabOrder.assign(layout->getTabList().begin(), layout->getTabList().end());
			}
			std::fprintf(stderr, "UI test: layout '%s' %s\n", current.layout.c_str(), layout ? "created" : "could not be loaded");
		}
		if (const char* page = environment("GENERALSX_UITEST_SHELL_PAGE"))
		{
			if (WindowLayout* shell = TheShell ? TheShell->top() : nullptr)
				showRetailReturnMenuPage(shell->getFirstWindow(), page);
		}
		if (const char* spec = environment("GENERALSX_UITEST_SPECIMEN"))
			createSpecimen(spec);
		if (const char* spec = environment("GENERALSX_UITEST_FRAMES"))
			createFrameSpecimen(spec);
		if (const char* spec = environment("GENERALSX_UITEST_PLAYER"))
			createPlayerScene(spec);
		if (const char* spec = environment("GENERALSX_UITEST_SHELL"))
			createShellFrameSpecimen(spec);
		if (const char* spec = environment("GENERALSX_UITEST_WINDOW_FRAMES"))
			attachWindowFrames(spec);
		if (const char* spec = environment("GENERALSX_UITEST_WINDOW_TEXT"))
			assignWindowTexts(spec);
		if (const char* spec = environment("GENERALSX_UITEST_DESTROY"))
			destroyNamedWindows(spec, layout);
		std::fflush(stderr);
	}

	void writeDump(const char* variable)
	{
		const char* path = environment(variable);
		if (!path)
			return;

		std::vector<UiWindowRecord> windows;
		collect(TheWindowManager->winGetWindowList(), std::string(), TRUE, state().tabOrder, windows);

		UiLayoutSummary summary;
		summary.width = TheDisplay->getWidth();
		summary.height = TheDisplay->getHeight();
		summary.scale = UiScale::scale(summary.width, summary.height);
		summary.layout = state().layout;
		const std::string json = formatUiLayoutJson(summary, std::move(windows));

		FILE* file = std::fopen(path, "wb");
		if (!file)
		{
			std::fprintf(stderr, "UI test: cannot write '%s'\n", path);
			return;
		}
		std::fwrite(json.data(), 1, json.size(), file);
		std::fclose(file);
		std::fprintf(stderr, "UI test: wrote %s\n", path);
	}

	void runMotion()
	{
		State& current = state();
		current.motionDone = TRUE;
		current.stage = Stage::Done;
		std::vector<std::string> parts;
		size_t start = 0;
		for (Int field = 0; field < 4; ++field)
		{
			const size_t end = field == 3 ? std::string::npos : current.motion.find(':', start);
			if (field < 3 && end == std::string::npos)
				break;
			parts.push_back(current.motion.substr(start, end == std::string::npos ? std::string::npos : end - start));
			start = end == std::string::npos ? current.motion.size() : end + 1;
		}
		const char* output = environment("GENERALSX_UIMOTION_OUT");
		if (parts.size() != 4 || !output)
		{
			std::fprintf(stderr, "UI test: motion needs <movie>:<sprite_path>:<label>:<frames> and GENERALSX_UIMOTION_OUT\n");
			TheGameEngine->setQuitting(TRUE);
			return;
		}
		const std::string path = parts[1] == "." ? std::string() : parts[1];
		const size_t count = static_cast<size_t>(std::strtoul(parts[3].c_str(), nullptr, 10));
		AptMovies movies;
		const AptTimeline* root = movies.timeline(parts[0]);
		if (!root)
		{
			std::fprintf(stderr, "UI test: motion movie '%s' did not load\n", parts[0].c_str());
			TheGameEngine->setQuitting(TRUE);
			return;
		}
		AptPlayer player(*root, movies.resolver(parts[0]));
		const auto frames = player.playSegment(path, parts[2], count);
		FILE* file = std::fopen(output, "wb");
		if (!file)
		{
			std::fprintf(stderr, "UI test: cannot write '%s'\n", output);
			TheGameEngine->setQuitting(TRUE);
			return;
		}
		std::fprintf(file, "frame\tdepth_path\tcharacter\tinstance\ta\tb\tc\td\ttx\tty\tmr\tmg\tmb\tma\tar\tag\tab\taa\n");
		for (size_t frame = 0; frame < frames.size(); ++frame)
		{
			for (const AptResolved& item : frames[frame])
			{
				std::fprintf(file, "%zu\t%s\t%d\t%s", frame, item.depthPath.c_str(), static_cast<int>(item.character), item.instance.c_str());
				for (Int i = 0; i < 4; ++i)
					std::fprintf(file, "\t%.4f", static_cast<double>(item.matrix[i]));
				std::fprintf(file, "\t%.4f\t%.4f", static_cast<double>(item.translate[0]), static_cast<double>(item.translate[1]));
				for (Int i = 0; i < 4; ++i)
					std::fprintf(file, "\t%.4f", static_cast<double>(item.mul[i]));
				for (Int i = 0; i < 4; ++i)
					std::fprintf(file, "\t%.4f", static_cast<double>(item.add[i]));
				std::fprintf(file, "\n");
			}
		}
		std::fclose(file);
		std::fprintf(stderr, "UI test: motion wrote %zu frames to %s\n", frames.size(), output);
		std::fflush(stderr);
		TheGameEngine->setQuitting(TRUE);
	}

	Bool atResizeTarget()
	{
		const State& current = state();
		return static_cast<Int>(TheDisplay->getWidth()) == current.resizeWidth &&
			static_cast<Int>(TheDisplay->getHeight()) == current.resizeHeight;
	}

	void reportCapture(const char* variable)
	{
		const State& current = state();
		if (environment(variable) && !TheGlobalData->m_headless && !current.captured)
			std::fprintf(stderr, "UI test: no frame was captured\n");
	}

	void finish(const char* jsonVariable, const char* pngVariable)
	{
		State& current = state();
		writeDump(jsonVariable);
		reportCapture(pngVariable);
		if (!current.layout.empty() && !current.layoutLoaded)
			std::fprintf(stderr, "UI test: requested layout was not loaded\n");
		std::fflush(stderr);
		current.stage = Stage::Done;
		TheGameEngine->setQuitting(TRUE);
	}

	void startResize()
	{
		State& current = state();
		current.stage = Stage::Resized;
		current.captured = FALSE;
		current.framesSinceCreation = 0;
		current.resizeWaitFrames = 0;
		const Bool requested = current.resizeViaWindow
			? TheDisplay->resizeWindow(current.resizeWidth, current.resizeHeight)
			: UiResolution::changeDisplayMode(current.resizeWidth, current.resizeHeight);
		std::fprintf(stderr, "UI test: resize to %d x %d through the %s path %s\n", current.resizeWidth, current.resizeHeight,
			current.resizeViaWindow ? "window" : "display mode", requested ? "requested" : "failed");
		std::fflush(stderr);
	}
}

void UiTest::enable(const char* layout)
{
	state().active = TRUE;
	state().layout = layout ? layout : "";
	if (const char* resize = environment("GENERALSX_UITEST_RESIZE"))
	{
		Int width = 0;
		Int height = 0;
		if (std::sscanf(resize, "%dx%d", &width, &height) == 2 && width > 0 && height > 0)
		{
			state().resizeWidth = width;
			state().resizeHeight = height;
		}
	}
	if (const char* via = environment("GENERALSX_UITEST_RESIZE_VIA"))
		state().resizeViaWindow = std::strcmp(via, "window") == 0 ? TRUE : FALSE;
}

void UiTest::enableMotion(const char* spec)
{
	state().active = TRUE;
	state().motion = spec ? spec : "";
}

Bool UiTest::isActive()
{
	return state().active;
}

void UiTest::update()
{
	State& current = state();
	if (!current.active)
		return;

	if (!current.motion.empty())
	{
		if (!current.motionDone)
			runMotion();
		return;
	}

	if (current.stage == Stage::WaitingForShell)
	{
		createWindows();
		current.stage = Stage::Created;
		current.framesSinceCreation = 0;
		return;
	}
	if (current.stage == Stage::Created)
		++current.framesSinceCreation;
	if (current.stage == Stage::Resized)
	{
		if (atResizeTarget())
			++current.framesSinceCreation;
		else
			++current.resizeWaitFrames;
	}
}

const char* UiTest::capturePath(UnsignedInt drawnFrame)
{
	(void)drawnFrame;
	const State& current = state();
	if (!current.active || current.captured || current.framesSinceCreation < CaptureFramesAfterCreation ||
		TheGlobalData->m_headless)
		return nullptr;
	if (current.stage == Stage::Created)
		return environment("GENERALSX_UITEST_PNG");
	if (current.stage == Stage::Resized && atResizeTarget())
		return environment("GENERALSX_UITEST_RESIZE_PNG");
	return nullptr;
}

void UiTest::markCaptured(UnsignedInt drawnFrame)
{
	State& current = state();
	if (!current.active)
		return;
	current.captured = TRUE;
	std::fprintf(stderr, "UI test: captured frame=%u %s\n", drawnFrame,
		environment(current.stage == Stage::Resized ? "GENERALSX_UITEST_RESIZE_PNG" : "GENERALSX_UITEST_PNG"));
}

void UiTest::finishFrame()
{
	State& current = state();
	if (!current.active)
		return;

	if (current.stage == Stage::Resized && !atResizeTarget())
	{
		if (current.resizeWaitFrames < MaxResizeWaitFrames)
			return;
		TheDisplay->waitForDraw();
		std::fprintf(stderr, "UI test: display stayed at %u x %u instead of %d x %d\n", TheDisplay->getWidth(),
			TheDisplay->getHeight(), current.resizeWidth, current.resizeHeight);
		finish("GENERALSX_UITEST_RESIZE_JSON", "GENERALSX_UITEST_RESIZE_PNG");
		return;
	}

	if ((current.stage != Stage::Created && current.stage != Stage::Resized) ||
		current.framesSinceCreation < CaptureFramesAfterCreation)
		return;

	TheDisplay->waitForDraw();
	if (current.stage == Stage::Created && current.resizeWidth > 0)
	{
		writeDump("GENERALSX_UITEST_JSON");
		reportCapture("GENERALSX_UITEST_PNG");
		startResize();
		return;
	}

	if (current.stage == Stage::Created)
		finish("GENERALSX_UITEST_JSON", "GENERALSX_UITEST_PNG");
	else
		finish("GENERALSX_UITEST_RESIZE_JSON", "GENERALSX_UITEST_RESIZE_PNG");
}
