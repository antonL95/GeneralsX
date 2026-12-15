#include "PreRTS.h"

#include "GameClient/RetailOptions.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/RetailGraphicsOptions.h"
#include "GameClient/AptScene.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/RetailButtonSet.h"
#include "GameClient/RetailMenuPainter.h"
#include "GameClient/RetailShellFrame.h"
#include "GameClient/RetailWorldUI.h"
#include "GameClient/UiClock.h"
#include "GameClient/UiMotionHandlers.h"
#include "GameClient/UiResolution.h"

#include <algorithm>
#include <array>
#include <optional>
#include <tuple>
#include <vector>

namespace
{
struct Layout
{
	const Real scale = std::min(TheDisplay->getWidth() / 1024.0f, TheDisplay->getHeight() / 768.0f);
	const Real x = (TheDisplay->getWidth() - 1024 * scale) / 2.0f;
	const Real y = (TheDisplay->getHeight() - 768 * scale) / 2.0f;
};

struct Label
{
	const char *key;
	const char *fallback;

	UnicodeString text() const { return RetailMenuPainter::localize(key, fallback); }
};

enum Setting { Brightness, Resolution, Quality, Music, Sound, Voice, Ambient, Movie, HealthBars, Scroll, SettingCount };
enum Widget { Slider, Toggle, Stepper };

struct Gadget
{
	Setting setting;
	Widget widget;
	const char *instance;
};

constexpr Label qualityLabels[] = {
	{"APT:VeryLow", "Very Low"}, {"APT:Low", "Low"}, {"APT:Medium", "Medium"},
	{"APT:High", "High"}, {"APT:UltraHigh", "Ultra High"}, {"APT:Custom", "Custom"}
};
static_assert(std::size(qualityLabels) == STATIC_GAME_LOD_COUNT);

constexpr Label detailLabels[] = {
	{"APT:ModelDetail", "Model detail"}, {"APT:AnimationDetail", "Animation detail"},
	{"APT:VFXDetail", "VFX detail"}, {"APT:Shadows", "Shadows"},
	{"APT:TerrainDetail", "Terrain detail"}, {"APT:WaterDetail", "Water detail"},
	{"APT:TextureQuality", "Texture quality"}, {"APT:ShaderDetail", "Shader detail"},
	{"APT:DecalDetail", "Decal detail"}
};
static_assert(std::size(detailLabels) == RetailGraphicsOptions::Count);

constexpr const char *detailSlots[] = {
	"@8", "@10", "@12", "ShadowSlider", "TerrainSlider", "@18", "@20", "ShaderSlider", "@24"
};
static_assert(std::size(detailSlots) == RetailGraphicsOptions::Count);
constexpr const char *presetSlot = "ParentSlider1";

constexpr Gadget gadgets[] = {
	{Resolution, Stepper, "Options::Resolution"}, {Quality, Stepper, "Options::Detail"},
	{Brightness, Slider, "Options::Brightness"}, {HealthBars, Toggle, "Options::HealthBars"},
	{Scroll, Slider, "Options::ScrollSpeed"}, {Music, Slider, "Options::MusicVolume"},
	{Sound, Slider, "Options::SoundFxVolume"}, {Voice, Slider, "Options::VoiceVolume"},
	{Ambient, Slider, "Options::AmbientVolume"}, {Movie, Slider, "Options::MovieVolume"}
};

enum ButtonId { Cancel, Default, Accept, CancelAdvanced, DefaultAdvanced, Done, Advanced, RefreshNat, ButtonCount };

struct ButtonInfo
{
	const char *path;
	Label caption;
};

constexpr ButtonInfo buttonInfos[ButtonCount] = {
	{"Buttons/Cancel", {"APT:Cancel", "Cancel"}},
	{"Buttons/Default", {"APT:ResetToDefaults", "Reset to defaults"}},
	{"Buttons/Accept", {"APT:Accept", "Accept"}},
	{"Buttons/CancelAdvanced", {"APT:Cancel", "Cancel"}},
	{"Buttons/DefaultAdvanced", {"APT:ResetToDefaults", "Reset to defaults"}},
	{"Buttons/Done", {"APT:Done", "Done"}},
	{"Main/FrameLeft/Advanced", {"APT:CustomSettings", "Custom settings"}},
	{"Main/FrameRight/RefreshNAT", {"APT:RefreshNAT", "Refresh NAT"}}
};

std::vector<RetailButton> optionButtons()
{
	std::vector<RetailButton> buttons;
	for (Int i = 0; i < ButtonCount; ++i)
		buttons.push_back({buttonInfos[i].path, i != RefreshNat, true, false});
	return buttons;
}

constexpr Color gold = 0xFFC8AE77;
constexpr Color textColor = 0xFFF1EDE3;
constexpr Color muted = 0xFF9EADB1;
constexpr Color trackColor = 0xFF10191F;

struct Control
{
	std::string name;
	RetailButtonBox box;
};

using Values = std::array<Int, SettingCount>;
using Mode = std::tuple<Int, Int, Int>;

Mode currentMode()
{
	return {TheDisplay->getWidth(), TheDisplay->getHeight(), TheDisplay->getBitDepth()};
}

Int percent(Real value) { return value >= 0.0f ? Int(std::min(value, 100.0f) + 0.5f) : 0; }

void setBrightness(Real gamma)
{
	TheWritableGlobalData->m_displayGamma = gamma;
	TheDisplay->setGamma(gamma, 0.0f, 1.0f, FALSE);
}

AudioAffect systemSetting(AudioAffect channel)
{
	return static_cast<AudioAffect>(channel | AudioAffect_SystemSetting);
}

struct Options
{
	GameWindow *returnWindow;
	Bool inMatch;
	Setting dragging = SettingCount;
	Setting openDropdown = SettingCount;
	Int focus = 0;
	Int pressedX = -1;
	Int pressedY = -1;
	Real mouseX = -1.0f;
	Real mouseY = -1.0f;
	Bool keyboard = FALSE;
	Bool previewing = FALSE;
	Bool saveFailed = FALSE;
	Bool closing = FALSE;
	Bool resized = FALSE;
	Values values{};
	Values original{};
	std::vector<Mode> modes;
	std::optional<RetailGraphicsOptions::Draft> custom;
	std::optional<RetailGraphicsOptions::Draft> originalCustom;
	std::optional<RetailGraphicsOptions::Draft> advanced;
	std::array<Real, 4> originalVolumes{};
	const Real originalAmbient = TheAudio->getAmbientVolume();
	const Real originalMovie = TheAudio->getMovieVolume();
	const Real originalGamma = TheGlobalData->m_displayGamma;
	std::shared_ptr<RetailShellFrame> shellFrame;
	AptScene scene{"Options", AptScene::PlayerMovie{}};
	std::unique_ptr<AptPlayer> player;
	RetailButtonSet buttons{"options", optionButtons()};
	uint64_t clockTick = 0;

	Options(GameWindow *parent, Bool match) : returnWindow(parent), inMatch(match)
	{
		if (!inMatch)
			shellFrame = RetailShellFrame::shared();
		if (scene.valid())
			player = scene.createPlayer();
		if (player)
		{
			buttons.attach(player.get());
			player->setScriptedHook(UiMotionHandlers::hookFor([this](std::string_view path) {
				UiMotionState state;
				state.selected = !path.empty();
				state.hovered = !buttons.hovered().empty() && path == buttons.hovered();
				return state;
			}));
			player->play("", "_open");
			player->step();
		}
		const Mode current = currentMode();
		modes.push_back(current);
		if (!inMatch)
		{
			for (Int i = 0; i < TheDisplay->getDisplayModeCount(); ++i)
			{
				Int width, height, depth;
				TheDisplay->getDisplayModeDescription(i, &width, &height, &depth);
				if (depth == std::get<2>(current) && std::ranges::find(modes, Mode{width, height, depth}) == modes.end())
					modes.emplace_back(width, height, depth);
			}
			std::sort(modes.begin(), modes.end());
		}
		OptionPreferences prefs;
		values[Brightness] = percent(prefs.getGammaValue());
		values[Resolution] = Int(std::ranges::find(modes, current) - modes.begin());
		values[Quality] = std::clamp(Int(TheGameLODManager->getStaticLODLevel()), 0, Int(STATIC_GAME_LOD_CUSTOM));
		values[Music] = percent(prefs.getMusicVolume());
		values[Sound] = percent(std::max(prefs.getSoundVolume(), prefs.get3DSoundVolume()));
		values[Voice] = percent(prefs.getSpeechVolume());
		values[Ambient] = originalAmbient < 0.0f ? values[Sound] : percent(originalAmbient * 100.0f);
		values[Movie] = percent(originalMovie * 100.0f);
		values[HealthBars] = RetailWorldUI::showAllHealthBars;
		values[Scroll] = percent(TheGlobalData->m_retailScrollFactor * 50.0f);
		original = values;
		RetailGraphicsOptions::Draft draft;
		if (RetailGraphicsOptions::load(prefs, draft))
			originalCustom = custom = draft;
		originalVolumes = {TheAudio->getVolume(systemSetting(AudioAffect_Music)),
			TheAudio->getVolume(systemSetting(AudioAffect_Sound)), TheAudio->getVolume(systemSetting(AudioAffect_Sound3D)),
			TheAudio->getVolume(systemSetting(AudioAffect_Speech))};
		showPage();
	}

	Bool enabled(Setting setting) const
	{
#ifndef SAGE_USE_MINIAUDIO
		if (setting == Ambient || setting == Movie)
			return FALSE;
#endif
		return (!inMatch || (setting != Resolution && setting != Quality)) &&
			(setting != Resolution || modes.size() > 1) &&
			(setting != Quality || TheGlobalData->m_enableStaticLOD);
	}

	void syncResolution()
	{
		const Mode current = currentMode();
		if (current == modes[original[Resolution]])
			return;
		const Bool edited = values[Resolution] != original[Resolution];
		const auto found = std::ranges::find(modes, current);
		original[Resolution] = Int(found - modes.begin());
		if (found == modes.end())
			modes.push_back(current);
		if (!edited)
			values[Resolution] = original[Resolution];
	}

	Real effectsVolume(AudioAffect channel) const
	{
		const Real relative = std::clamp(TheAudio->getAudioSettings()->m_relative2DVolume, -1.0f, 1.0f);
		const Real attenuation = channel == AudioAffect_Sound ? std::min(relative, 0.0f) : -std::max(relative, 0.0f);
		return values[Sound] * 0.01f * (1.0f + attenuation);
	}

	void preview(Setting setting)
	{
		const Bool edited = values[setting] != original[setting];
		switch (setting)
		{
			case Brightness:
			{
				const Int value = values[Brightness];
				setBrightness(edited ? 1.0f + (value - 50) * (value < 50 ? 0.008f : 0.02f) : originalGamma);
				break;
			}
			case Music:
				TheAudio->setVolume(edited ? values[Music] * 0.01f : originalVolumes[0], systemSetting(AudioAffect_Music));
				break;
			case Sound:
				TheAudio->setVolume(edited ? effectsVolume(AudioAffect_Sound) : originalVolumes[1], systemSetting(AudioAffect_Sound));
				TheAudio->setVolume(edited ? effectsVolume(AudioAffect_Sound3D) : originalVolumes[2], systemSetting(AudioAffect_Sound3D));
				break;
			case Voice:
				TheAudio->setVolume(edited ? values[Voice] * 0.01f : originalVolumes[3], systemSetting(AudioAffect_Speech));
				break;
			case Ambient: TheAudio->setAmbientVolume(edited ? values[Ambient] * 0.01f : originalAmbient); break;
			case Movie: TheAudio->setMovieVolume(edited ? values[Movie] * 0.01f : originalMovie); break;
			default: return;
		}
		previewing = TRUE;
	}

	void undoPreview()
	{
		if (!previewing)
			return;
		if (TheWritableGlobalData && TheDisplay)
			setBrightness(originalGamma);
		if (TheAudio)
		{
			TheAudio->setVolume(originalVolumes[0], systemSetting(AudioAffect_Music));
			TheAudio->setVolume(originalVolumes[1], systemSetting(AudioAffect_Sound));
			TheAudio->setVolume(originalVolumes[2], systemSetting(AudioAffect_Sound3D));
			TheAudio->setVolume(originalVolumes[3], systemSetting(AudioAffect_Speech));
			TheAudio->setAmbientVolume(originalAmbient);
			TheAudio->setMovieVolume(originalMovie);
		}
		previewing = FALSE;
	}

	void reset()
	{
		const AudioSettings *audio = TheAudio->getAudioSettings();
		values[Brightness] = 50;
		values[Music] = percent(audio->m_defaultMusicVolume * 100.0f);
		values[Sound] = percent(std::max(audio->m_defaultSoundVolume, audio->m_default3DSoundVolume) * 100.0f);
		values[Voice] = percent(audio->m_defaultSpeechVolume * 100.0f);
		if (enabled(Ambient))
			values[Ambient] = audio->m_defaultAmbientVolume < 0.0f ? values[Sound] : percent(audio->m_defaultAmbientVolume * 100.0f);
		if (enabled(Movie))
			values[Movie] = percent(audio->m_defaultMovieVolume * 100.0f);
		values[HealthBars] = FALSE;
		values[Scroll] = percent(TheGlobalData->m_retailDefaultScrollFactor * 50.0f);
		if (enabled(Resolution))
		{
			values[Resolution] = original[Resolution];
			for (Int i = 0; i < Int(modes.size()); ++i)
				if (std::get<0>(modes[i]) == DEFAULT_DISPLAY_WIDTH && std::get<1>(modes[i]) == DEFAULT_DISPLAY_HEIGHT)
					values[Resolution] = i;
		}
		if (enabled(Quality))
		{
			const Int suggestedQuality = TheGameLODManager->getIdealStaticLODLevel();
			values[Quality] = suggestedQuality >= 0 && suggestedQuality < STATIC_GAME_LOD_CUSTOM
				? suggestedQuality : STATIC_GAME_LOD_LOW;
		}
		for (Setting setting : {Brightness, Music, Sound, Voice, Ambient, Movie})
			if (enabled(setting))
				preview(setting);
	}

	void showPage()
	{
		if (!player)
			return;
		player->play("Main", advanced ? "_advanced" : "_basic");
		player->gotoAndStop("Buttons", advanced ? "_advanced" : "_basic");
		player->step();
		if (!advanced)
			for (const char *row : {"Main/FrameLeft/@48", "Main/FrameLeft/@52"})
				player->gotoFrameAndStop(row, inMatch ? 1 : 0);
		player->step();
		focus = 0;
	}

	void openCustom()
	{
		if (!enabled(Quality))
			return;
		openDropdown = SettingCount;
		const auto selected = StaticGameLODLevel(values[Quality]);
		if (selected == STATIC_GAME_LOD_CUSTOM && custom)
			advanced = custom;
		else
			advanced = RetailGraphicsOptions::fromPreset(selected == STATIC_GAME_LOD_CUSTOM ? STATIC_GAME_LOD_LOW : selected);
		showPage();
	}

	void closeCustom(Bool done)
	{
		if (done)
		{
			if (*advanced == RetailGraphicsOptions::fromPreset(advanced->preset))
				values[Quality] = advanced->preset;
			else
			{
				custom = advanced;
				values[Quality] = STATIC_GAME_LOD_CUSTOM;
			}
		}
		advanced.reset();
		showPage();
	}

	Bool accept()
	{
		syncResolution();
		OptionPreferences prefs;
		const auto changed = [&](Setting setting) { return values[setting] != original[setting]; };
		if (changed(Brightness)) prefs.setInt("Gamma", values[Brightness]);
		if (changed(Music)) prefs.setInt("MusicVolume", values[Music]);
		if (changed(Sound))
		{
			prefs.setInt("SFXVolume", percent(effectsVolume(AudioAffect_Sound) * 100.0f));
			prefs.setInt("SFX3DVolume", percent(effectsVolume(AudioAffect_Sound3D) * 100.0f));
		}
		if (changed(Voice)) prefs.setInt("VoiceVolume", values[Voice]);
		if (changed(Ambient)) prefs.setInt("AmbientVolume", values[Ambient]);
		if (changed(Movie)) prefs.setInt("MovieVolume", values[Movie]);
		if (changed(HealthBars)) prefs.setBool("ShowAllHealthBars", values[HealthBars]);
		if (changed(Scroll)) prefs.setInt("ScrollFactor", values[Scroll]);
		const Bool writeCustom = values[Quality] == STATIC_GAME_LOD_CUSTOM && custom && custom != originalCustom;
		if (changed(Quality))
			prefs.setAsciiString("RetailStaticGameLOD",
				TheGameLODManager->getStaticGameLODLevelName(StaticGameLODLevel(values[Quality])));
		if (writeCustom)
			RetailGraphicsOptions::save(prefs, *custom);

		const Bool resize = changed(Resolution);
		const Bool wasWindowed = TheDisplay->getWindowed();
		const Mode previousMode = currentMode();
		if (resize)
		{
			const auto [width, height, depth] = modes[values[Resolution]];
			if (!TheDisplay->setDisplayMode(width, height, depth, wasWindowed))
				return FALSE;
			AsciiString resolution;
			resolution.format("%d %d", width, height);
			prefs.setAsciiString("Resolution", resolution);
		}
		if ((values != original || writeCustom) && !prefs.write())
		{
			if (resize)
			{
				const auto [width, height, depth] = previousMode;
				TheDisplay->setDisplayMode(width, height, depth, wasWindowed);
			}
			return FALSE;
		}
		if (changed(Scroll)) prefs.applyScrollFactor();
		if (changed(HealthBars)) RetailWorldUI::showAllHealthBars = values[HealthBars];
		if (values[Quality] == STATIC_GAME_LOD_CUSTOM && custom && (writeCustom || changed(Quality)))
		{
			const auto settings = RetailGraphicsOptions::apply(*custom);
			TheGameLODManager->setStaticLODLevel(STATIC_GAME_LOD_CUSTOM, &settings);
		}
		else if (changed(Quality))
			TheGameLODManager->setStaticLODLevel(StaticGameLODLevel(values[Quality]));
		previewing = FALSE;
		return TRUE;
	}
};

GameWindow *activeOptions = nullptr;

RetailButtonBox toButtonBox(const AptScene::Box &box)
{
	return {box.left, box.top, box.right, box.bottom};
}

RetailButtonBox buttonHit(const Options &options, std::string_view path)
{
	return toButtonBox(options.scene.hitArea(*options.player, path));
}

RetailButtonBox buttonBounds(const Options &options, std::string_view path)
{
	const RetailButtonBox area = buttonHit(options, path);
	if (area.valid())
		return area;
	const std::string base(path);
	const AptScene::Box hit = options.scene.playerBounds(*options.player, base + "/@1");
	return toButtonBox(hit.valid() ? hit : options.scene.playerBounds(*options.player, base));
}

RetailButtonBox instanceBounds(const Options &options, std::string_view instance)
{
	for (const AptResolved &placement : options.player->displayList())
	{
		const std::string &path = placement.instancePath;
		const size_t slash = path.rfind('/');
		const std::string_view name = std::string_view(path).substr(slash == std::string::npos ? 0 : slash + 1);
		if (name == instance)
			return toButtonBox(options.scene.playerBounds(*options.player, path));
	}
	return {};
}

RetailButtonBox slotBounds(const Options &options, const char *slot)
{
	return toButtonBox(options.scene.playerBounds(*options.player, std::string("Main/") + slot));
}

UnicodeString rowValue(const Options &options, Setting setting)
{
	UnicodeString value;
	if (setting == Resolution)
	{
		const auto [width, height, depth] = options.modes[options.values[Resolution]];
		value.format(L"%d × %d", width, height);
	}
	else if (setting == Quality)
		value = qualityLabels[options.values[Quality]].text();
	else
		value.format(L"%d%%", options.values[setting]);
	return value;
}

UnicodeString detailValue(RetailGraphicsOptions::Control control, Int value)
{
	using namespace RetailGraphicsOptions;
	switch (control)
	{
		case Texture:
		case Terrain: return qualityLabels[value + 1].text();
		case Decals:
			if (value != 0)
				return qualityLabels[value == 2 ? 3 : 1].text();
			[[fallthrough]];
		case Shadows:
			if (value == 0)
				return Label{"GUI:Off", "Off"}.text();
			[[fallthrough]];
		default: return qualityLabels[value].text();
	}
}

struct Canvas
{
	const Layout &layout;
	const RetailMenuPainter::Painter &painter;

	AptScene::Box stage(const RetailButtonBox &box) const
	{
		return {box.left + layout.x / layout.scale, box.top + layout.y / layout.scale,
			box.right + layout.x / layout.scale, box.bottom + layout.y / layout.scale};
	}

	const Image *aptImage(const char *name) const
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
	}

	void picture(const char *name, const RetailButtonBox &box) const
	{
		painter.picture(aptImage(name), stage(box));
	}

	void fill(const RetailButtonBox &box, Color color) const
	{
		RetailMenuPainter::fill(painter, stage(box), color);
	}

	void text(const UnicodeString &value, const RetailButtonBox &box, Real size, Color color, Bool centered = TRUE,
		const char *font = "Albertus MT", Bool wrap = FALSE) const
	{
		painter.text(value, stage(box), size, color, font, centered, wrap);
	}

	void outline(const RetailButtonBox &box, Color color = gold) const
	{
		fill({box.left, box.top, box.right, box.top + 2}, color);
		fill({box.left, box.bottom - 2, box.right, box.bottom}, color);
		fill({box.left, box.top, box.left + 2, box.bottom}, color);
		fill({box.right - 2, box.top, box.right, box.bottom}, color);
	}

	void stepper(const RetailButtonBox &box, const UnicodeString &value, Bool down, Bool up, Color color,
		Real mouseX = -1.0f, Real mouseY = -1.0f) const
	{
		const Real btn = std::min(box.bottom - box.top, 24.0f);
		const RetailButtonBox leftBtn{box.left, box.top, box.left + btn, box.bottom};
		const RetailButtonBox rightBtn{box.right - btn, box.top, box.right, box.bottom};
		picture(down ? (leftBtn.contains(mouseX, mouseY) ? "AptHSliderLeftButtonHilite" : "AptHSliderLeftButtonEnabled") :
			"AptHSliderLeftButtonDisabled", leftBtn);
		picture(up ? (rightBtn.contains(mouseX, mouseY) ? "AptHSliderRightButtonHilite" : "AptHSliderRightButtonEnabled") :
			"AptHSliderRightButtonDisabled", rightBtn);
		text(value, {leftBtn.right + 2, box.top, rightBtn.left - 2, box.bottom}, 14, color);
	}
};

std::vector<Control> focusOrder(const Options &options)
{
	std::vector<Control> order;
	const auto button = [&](ButtonId id) { order.push_back({buttonInfos[id].path, buttonBounds(options, buttonInfos[id].path)}); };
	if (options.advanced)
	{
		order.push_back({presetSlot, slotBounds(options, presetSlot)});
		for (const char *slot : detailSlots)
			order.push_back({slot, slotBounds(options, slot)});
		button(CancelAdvanced);
		button(DefaultAdvanced);
		button(Done);
		return order;
	}
	for (const Gadget &gadget : gadgets)
	{
		if (gadget.setting == Brightness && options.enabled(Quality))
			button(Advanced);
		if (options.enabled(gadget.setting))
			order.push_back({gadget.instance, instanceBounds(options, gadget.instance)});
	}
	button(Cancel);
	button(Default);
	button(Accept);
	return order;
}

const Gadget *gadgetNamed(std::string_view name)
{
	for (const Gadget &gadget : gadgets)
		if (name == gadget.instance)
			return &gadget;
	return nullptr;
}

Int buttonNamed(std::string_view name)
{
	for (Int i = 0; i < ButtonCount; ++i)
		if (name == buttonInfos[i].path)
			return i;
	return ButtonCount;
}

Bool isGadgetPlacement(const std::string &path)
{
	return path.find("Options::") != std::string::npos;
}

Bool buttonInMode(const Options &options, Int id)
{
	const Bool advancedButton = id == CancelAdvanced || id == DefaultAdvanced || id == Done;
	const Bool basicButton = id == Cancel || id == Default || id == Accept || id == Advanced || id == RefreshNat;
	return options.advanced ? advancedButton : basicButton;
}

Bool underPath(std::string_view path, std::string_view prefix)
{
	return path.starts_with(prefix) && (path.size() == prefix.size() || path[prefix.size()] == '/');
}

Bool isScreenPlacement(const Options &options, const std::string &path)
{
	for (Int i = 0; i < ButtonCount; ++i)
		if (!buttonInMode(options, i) && underPath(path, buttonInfos[i].path))
			return FALSE;
	if (path.starts_with("Main") || path.starts_with("Buttons"))
		return TRUE;
	return options.inMatch && (path.starts_with("Title") || path.starts_with("Pattern_Shell"));
}

UnicodeString captionFor(const std::string &value)
{
	const std::string name = value.substr(1);
	const std::string key = name.find(':') == std::string::npos ? "APT:" + name : name;
	return RetailMenuPainter::localize(key.c_str(), name.c_str());
}

void drawLabels(const Options &options, const Canvas &canvas)
{
	for (const AptResolved &placement : options.player->displayList())
	{
		const std::string &path = placement.instancePath;
		if (placement.hidden || !isScreenPlacement(options, path) || isGadgetPlacement(path))
			continue;
		AptScene::Text field{};
		if (!options.scene.textOf(placement, field) || field.value.size() < 2 || field.value[0] != '$' ||
			field.value == "$VersionNum" || field.value == "$PAGETITLE")
			continue;
		const std::string value = underPath(path, "Main/SubTitle") && options.advanced ? "$AdvancedSettings" : field.value;
		const Bool unavailable = underPath(path, "Main/FrameRight") || field.value == "$EAX3" ||
			field.value == "$HighAudioQuality";
		canvas.text(captionFor(value), toButtonBox(field.box), field.size, unavailable ? muted : textColor,
			field.alignment == 2, field.font.c_str(), field.box.bottom - field.box.top > field.size * 1.5f);
	}
}

void drawButtonCaptions(const Options &options, const Canvas &canvas)
{
	const auto color = [&](Int id, Int alpha) {
		return options.buttons.stateOf(buttonInfos[id].path) != RetailButtonState::Disabled ?
			GameMakeColor(179, 203, 213, alpha) : GameMakeColor(110, 122, 130, alpha);
	};
	for (const AptResolved &placement : options.player->displayList())
	{
		AptScene::Text field{};
		const Int alpha = Int(std::clamp(placement.mul[3], 0.0f, 1.0f) * 255.0f + 0.5f);
		if (placement.instance != "Text" || placement.hidden || alpha <= 0 || !options.scene.textOf(placement, field))
			continue;
		for (Int id : {Int(Cancel), Int(Default), Int(Accept), Int(CancelAdvanced), Int(DefaultAdvanced), Int(Done)})
			if (buttonInMode(options, id) && underPath(placement.instancePath, buttonInfos[id].path))
				canvas.text(buttonInfos[id].caption.text(), toButtonBox(field.box), field.size, color(id, alpha),
					field.alignment == 2, field.font.c_str());
	}
	for (Int id : {Int(Advanced), Int(RefreshNat)})
		if (buttonInMode(options, id))
		{
			const RetailButtonBox box = buttonBounds(options, buttonInfos[id].path);
			if (box.valid())
				canvas.text(buttonInfos[id].caption.text(), box, 14, color(id, 255));
		}
}

Int dropdownCount(const Options &options, Setting setting)
{
	return setting == Resolution ? Int(options.modes.size()) : Int(STATIC_GAME_LOD_CUSTOM);
}

UnicodeString dropdownLabel(const Options &options, Setting setting, Int index)
{
	if (setting == Resolution)
	{
		const auto [width, height, depth] = options.modes[index];
		UnicodeString value;
		value.format(L"%d × %d", width, height);
		return value;
	}
	return qualityLabels[index].text();
}

const Gadget *gadgetForSetting(Setting setting)
{
	for (const Gadget &gadget : gadgets)
		if (gadget.setting == setting)
			return &gadget;
	return nullptr;
}

RetailButtonBox dropdownListBox(const Options &options, Setting setting)
{
	const Gadget *gadget = gadgetForSetting(setting);
	if (!gadget)
		return {};
	const RetailButtonBox box = instanceBounds(options, gadget->instance);
	if (!box.valid())
		return {};
	const Int count = std::min(dropdownCount(options, setting), 10);
	const Real rowH = 24.0f;
	return {box.left, box.bottom + 1.0f, box.right, box.bottom + 1.0f + rowH * count};
}

void drawCheckbox(const Canvas &canvas, const RetailButtonBox &box, Bool checked, Bool enabled, Bool hovered)
{
	const Real size = box.bottom - box.top;
	const RetailButtonBox square{box.left, box.top, box.left + size, box.bottom};
	const char *art = !enabled ? (checked ? "AptCheckboxCheckedDisabled" : "AptCheckboxUncheckedDisabled") :
		checked ? (hovered ? "AptCheckboxCheckedHighlight" : "AptCheckboxCheckedEnabled") :
		(hovered ? "AptCheckboxUncheckedHighlight" : "AptCheckboxUncheckedEnabled");
	canvas.picture(art, square);
}

void drawComboBox(const Canvas &canvas, const RetailButtonBox &box, const UnicodeString &value,
	Bool enabled, Bool hovered, Bool open)
{
	const Real btn = box.bottom - box.top;
	const RetailButtonBox arrow{box.right - btn, box.top, box.right, box.bottom};
	const char *art = !enabled ? "AptComboBoxButtonDisabled" :
		open ? "AptComboBoxButtonHighlightSelected" :
		hovered ? "AptComboBoxButtonHighlight" : "AptComboBoxButtonEnabled";
	canvas.picture(art, arrow);
	if (!value.isEmpty())
		canvas.text(value, {box.left + 6.0f, box.top, arrow.left - 4.0f, box.bottom}, 14, enabled ? textColor : muted);
}

void drawGadget(const Options &options, const Canvas &canvas, const Gadget &gadget)
{
	const RetailButtonBox box = instanceBounds(options, gadget.instance);
	if (!box.valid())
		return;
	const Bool enabled = options.enabled(gadget.setting);
	const Bool hovered = box.contains(options.mouseX, options.mouseY);
	if (gadget.widget == Slider)
	{
		const Real btn = box.bottom - box.top;
		const RetailButtonBox leftBtn{box.left, box.top, box.left + btn, box.bottom};
		const RetailButtonBox rightBtn{box.right - btn, box.top, box.right, box.bottom};
		const RetailButtonBox track{leftBtn.right, box.top, rightBtn.left, box.bottom};
		canvas.picture(!enabled ? "AptHSliderLeftButtonDisabled" :
			leftBtn.contains(options.mouseX, options.mouseY) ? "AptHSliderLeftButtonHilite" : "AptHSliderLeftButtonEnabled", leftBtn);
		canvas.picture(!enabled ? "AptHSliderRightButtonDisabled" :
			rightBtn.contains(options.mouseX, options.mouseY) ? "AptHSliderRightButtonHilite" : "AptHSliderRightButtonEnabled", rightBtn);
		canvas.fill(track, trackColor);
		const Real fillW = (track.right - track.left) * options.values[gadget.setting] / 100.0f;
		if (fillW > 0.0f)
		{
			const Real capW = std::min(fillW, 6.0f);
			if (fillW > capW)
				canvas.picture("AptHSliderOnBar", {track.left, track.top, track.left + fillW - capW, track.bottom});
			canvas.picture("AptHSliderOnBarEnd", {track.left + fillW - capW, track.top, track.left + fillW, track.bottom});
		}
	}
	else if (gadget.widget == Toggle)
		drawCheckbox(canvas, box, options.values[gadget.setting] != 0, enabled, hovered);
	else
		drawComboBox(canvas, box, rowValue(options, gadget.setting), enabled, hovered, options.openDropdown == gadget.setting);
}

void drawDropdown(const Options &options, const Canvas &canvas)
{
	if (options.openDropdown == SettingCount)
		return;
	const RetailButtonBox list = dropdownListBox(options, options.openDropdown);
	if (!list.valid())
		return;
	const Int count = std::min(dropdownCount(options, options.openDropdown), 10);
	const Real rowH = (list.bottom - list.top) / count;
	canvas.fill(list, 0xF00B151D);
	canvas.outline(list, 0xFF74808E);
	for (Int i = 0; i < count; ++i)
	{
		const RetailButtonBox row{list.left + 2.0f, list.top + rowH * i, list.right - 2.0f, list.top + rowH * (i + 1)};
		const Bool selected = options.values[options.openDropdown] == i;
		const Bool hovered = row.contains(options.mouseX, options.mouseY);
		if (selected)
			canvas.picture("AptListBoxHiliteSelectedItem", row);
		else if (hovered)
			canvas.picture("AptListBoxHiliteItem", row);
		canvas.text(dropdownLabel(options, options.openDropdown, i), row, 14, textColor);
	}
}

void drawDetail(const Options &options, const Canvas &canvas, const char *slot, const Label &label,
	const UnicodeString &value, Bool down, Bool up)
{
	const RetailButtonBox box = slotBounds(options, slot);
	if (!box.valid())
		return;
	const Real middle = (box.top + box.bottom) / 2;
	canvas.text(label.text(), {box.left, box.top, box.right, middle}, 15, textColor);
	canvas.stepper({box.left, middle, box.right, box.bottom}, value, down, up, textColor, options.mouseX, options.mouseY);
}

void drawAdvanced(const Options &options, const Canvas &canvas)
{
	using namespace RetailGraphicsOptions;
	const Int preset = options.advanced->preset;
	drawDetail(options, canvas, presetSlot, {"GUI:GraphicsPreset", "Preset"}, qualityLabels[preset].text(),
		preset > STATIC_GAME_LOD_VERY_LOW, preset < STATIC_GAME_LOD_LAST);
	for (Int i = 0; i < Count; ++i)
	{
		const auto control = RetailGraphicsOptions::Control(i);
		const Int value = options.advanced->values[i];
		const Range bounds = range(control);
		drawDetail(options, canvas, detailSlots[i], detailLabels[i], detailValue(control, value),
			value > bounds.minimum, value < bounds.maximum);
	}
}

void updateOptions(Options &options)
{
	const uint64_t tick = UiClock::instance().tickCount();
	if (tick == options.clockTick)
		return;
	options.clockTick = tick;
	options.player->advance(UiClock::instance().elapsedSinceLastTick());
	for (const AptAction &event : options.player->takeEvents())
		if (event.kind == AptAction::Kind::Sound && !event.name.empty() && TheAudio)
		{
			AudioEventRTS sound(event.name.c_str());
			TheAudio->addAudioEvent(&sound);
		}
}

void updateButtons(Options &options, const Layout &layout)
{
	options.buttons.setAvailable(buttonInfos[Advanced].path, options.enabled(Quality));
	for (Int i = 0; i < ButtonCount; ++i)
		options.buttons.setShown(buttonInfos[i].path, buttonInMode(options, i));
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	if (!options.keyboard)
		options.buttons.setPointer((mouse.x - layout.x) / layout.scale, (mouse.y - layout.y) / layout.scale);
	options.buttons.update([&options](std::string_view path) { return buttonHit(options, path); }, options.closing);
}

void destroyOptions(GameWindow *window, Bool restoreFocus);

void drawOptions(GameWindow *window, WinInstanceData *)
{
	auto &options = *static_cast<Options *>(window->winGetUserData());
	const Int width = TheDisplay->getWidth();
	const Int height = TheDisplay->getHeight();
	Int previousWidth, previousHeight;
	window->winGetSize(&previousWidth, &previousHeight);
	if (previousWidth != width || previousHeight != height)
	{
		window->winSetSize(width, height);
		options.syncResolution();
	}
	TheDisplay->drawFillRect(0, 0, width, height, 0xAE060C10);
	if (options.shellFrame)
	{
		options.shellFrame->show(RetailShellScreen::Options, Label{"APT:Options", "Options"}.text());
		options.shellFrame->update();
		if (options.shellFrame->valid())
			options.shellFrame->draw(width, height);
	}
	if (!options.player)
		return;
	updateOptions(options);
	if (options.closing && !options.player->isPlaying(""))
	{
		destroyOptions(window, TRUE);
		return;
	}
	const Layout layout;
	updateButtons(options, layout);
	options.scene.drawPlayer(*options.player, layout.x, layout.y, layout.scale, layout.scale, 1.0f,
		[&options](const AptResolved &placement) {
			return isScreenPlacement(options, placement.instancePath) && !isGadgetPlacement(placement.instancePath);
		});
	const RetailMenuPainter::Painter painter(layout.scale, layout.scale);
	const Canvas canvas{layout, painter};
	drawLabels(options, canvas);
	drawButtonCaptions(options, canvas);
	if (options.advanced)
		drawAdvanced(options, canvas);
	else
	{
		for (const Gadget &gadget : gadgets)
			drawGadget(options, canvas, gadget);
		for (const char *unavailable : {"Options::EAX3", "Options::HighAudioQuality", "Options::SendDelay"})
		{
			const RetailButtonBox box = instanceBounds(options, unavailable);
			if (box.valid())
				drawCheckbox(canvas, box, FALSE, FALSE, FALSE);
		}
		if (const RetailButtonBox ipBox = instanceBounds(options, "Options::OnlineIp"); ipBox.valid())
			drawComboBox(canvas, ipBox, UnicodeString{}, FALSE, FALSE, FALSE);
		drawDropdown(options, canvas);
	}
	if (options.keyboard)
	{
		const std::vector<Control> order = focusOrder(options);
		if (options.focus < Int(order.size()) && buttonNamed(order[options.focus].name) == ButtonCount)
			canvas.outline(order[options.focus].box);
	}
	if (options.saveFailed)
		canvas.text(Label{"GUI:SettingsApplyFailed", "Could not apply settings."}.text(), {112, 672, 912, 700}, 16, gold);
}

void destroyOptions(GameWindow *window, Bool restoreFocus)
{
	auto &options = *static_cast<Options *>(window->winGetUserData());
	GameWindow *parent = options.returnWindow;
	const Bool inMatch = options.inMatch;
	const Bool resized = options.resized;
	activeOptions = nullptr;
	TheWindowManager->winDestroy(window);
	if (restoreFocus && parent && !(parent->winGetStatus() & WIN_STATUS_DESTROYED))
	{
		if (inMatch)
		{
			parent->winHide(FALSE);
			TheWindowManager->winSetModal(parent);
		}
		TheWindowManager->winSetFocus(parent);
	}
	if (resized)
		UiResolution::displayModeChanged(TheDisplay->getWidth(), TheDisplay->getHeight());
}

void closeOptions(GameWindow *window, Bool accepted)
{
	auto &options = *static_cast<Options *>(window->winGetUserData());
	if (!accepted)
		options.undoPreview();
	if (!options.player)
	{
		destroyOptions(window, TRUE);
		return;
	}
	options.openDropdown = SettingCount;
	options.closing = TRUE;
	options.keyboard = FALSE;
	options.player->play("", "_close");
}

void acceptOptions(GameWindow *window, Options &options)
{
	if (!options.accept())
	{
		options.saveFailed = TRUE;
		return;
	}
	options.resized = options.values[Resolution] != options.original[Resolution];
	closeOptions(window, TRUE);
}

void adjust(Options &options, const Gadget &gadget, Int step)
{
	if (!options.enabled(gadget.setting))
		return;
	Int &value = options.values[gadget.setting];
	if (gadget.widget == Toggle)
		value = !value;
	else if (gadget.widget == Slider)
		value = std::clamp(value + step, 0, 100);
	else
	{
		const Int count = gadget.setting == Resolution ? Int(options.modes.size()) : Int(STATIC_GAME_LOD_CUSTOM);
		if (gadget.setting == Quality && value == STATIC_GAME_LOD_CUSTOM)
			value = step < 0 ? STATIC_GAME_LOD_LAST : STATIC_GAME_LOD_VERY_LOW;
		else
			value = (value + step + count) % count;
	}
	options.preview(gadget.setting);
}

void dragSlider(Options &options, const Gadget &gadget, Real x)
{
	const RetailButtonBox box = instanceBounds(options, gadget.instance);
	if (!box.valid())
		return;
	const Real btn = box.bottom - box.top;
	const Real left = box.left + btn;
	const Real width = box.right - btn - left;
	if (width <= 0.0f)
		return;
	const Int value = percent((x - left) * 100.0f / width);
	if (value != options.values[gadget.setting])
	{
		options.values[gadget.setting] = value;
		options.preview(gadget.setting);
	}
}

void adjustDetail(Options &options, std::string_view slot, Int step)
{
	using namespace RetailGraphicsOptions;
	if (slot == presetSlot)
	{
		const Int preset = std::clamp(Int(options.advanced->preset) + step, 0, Int(STATIC_GAME_LOD_LAST));
		if (preset != options.advanced->preset)
			options.advanced = fromPreset(StaticGameLODLevel(preset));
		return;
	}
	for (Int i = 0; i < Count; ++i)
		if (slot == detailSlots[i])
		{
			const auto control = RetailGraphicsOptions::Control(i);
			const Range bounds = range(control);
			Int &value = options.advanced->values[control];
			value = std::clamp(value + step, bounds.minimum, bounds.maximum);
		}
}

void buttonAction(GameWindow *window, Options &options, Int id)
{
	switch (id)
	{
		case Cancel: closeOptions(window, FALSE); break;
		case Default: options.reset(); break;
		case Accept: acceptOptions(window, options); break;
		case CancelAdvanced: options.closeCustom(FALSE); break;
		case DefaultAdvanced: options.advanced = RetailGraphicsOptions::fromPreset(options.advanced->preset); break;
		case Done: options.closeCustom(TRUE); break;
		case Advanced: options.openCustom(); break;
	}
}

void optionsKey(GameWindow *window, Options &options, WindowMsgData key)
{
	options.keyboard = TRUE;
	options.buttons.clearPointer();
	if (key == KEY_ESC)
	{
		buttonAction(window, options, options.advanced ? CancelAdvanced : Cancel);
		return;
	}
	const std::vector<Control> order = focusOrder(options);
	const Int count = Int(order.size());
	options.focus = std::clamp(options.focus, 0, count - 1);
	const Bool activate = key == KEY_ENTER || key == KEY_SPACE;
	const Int step = key == KEY_LEFT ? -1 : key == KEY_RIGHT ? 1 : 0;
	const std::string &name = order[options.focus].name;
	const Int button = buttonNamed(name);
	if (key == KEY_DOWN || key == KEY_UP || key == KEY_TAB)
		options.focus = (options.focus + (key == KEY_UP ? -1 : 1) + count) % count;
	else if (activate && button != ButtonCount)
		buttonAction(window, options, button);
	else if (const Gadget *gadget = gadgetNamed(name))
	{
		if (step || (activate && gadget->widget == Toggle))
			adjust(options, *gadget, step ? step : 1);
	}
	else if (options.advanced && step)
		adjustDetail(options, name, step);
	if (!options.closing)
	{
		const std::vector<Control> after = focusOrder(options);
		const Int focus = std::clamp(options.focus, 0, Int(after.size()) - 1);
		options.buttons.setFocus(buttonNamed(after[focus].name) == ButtonCount ? std::string_view{} :
			std::string_view(buttonInfos[buttonNamed(after[focus].name)].path));
	}
}

Int clickedButton(const Options &options, Real x, Real y)
{
	const std::string_view path = options.buttons.buttonAt(x, y,
		[&options](std::string_view p) { return buttonHit(options, p); });
	const Int id = buttonNamed(path);
	if (id == ButtonCount || options.buttons.stateOf(path) == RetailButtonState::Disabled)
		return ButtonCount;
	return id;
}

Int stepAt(const RetailButtonBox &box, Real x, Real y)
{
	if (!box.contains(x, y))
		return 0;
	return x < box.left + 20 ? -1 : x >= box.right - 20 ? 1 : 0;
}

WindowMsgHandledType optionsInput(GameWindow *window, UnsignedInt message, WindowMsgData point, WindowMsgData state)
{
	auto &options = *static_cast<Options *>(window->winGetUserData());
	if (!options.player || options.closing)
		return MSG_HANDLED;
	if (message == GWM_CHAR && (state & KEY_STATE_UP))
	{
		optionsKey(window, options, point);
		return MSG_HANDLED;
	}

	const Layout layout;
	const Real x = (Short(point & 0xFFFF) - layout.x) / layout.scale;
	const Real y = (Short(point >> 16) - layout.y) / layout.scale;
	if (message == GWM_MOUSE_POS || message == GWM_LEFT_DOWN || message == GWM_LEFT_DRAG || message == GWM_LEFT_UP)
	{
		options.mouseX = x;
		options.mouseY = y;
	}
	if (options.dragging != SettingCount && (message == GWM_MOUSE_POS || message == GWM_LEFT_DRAG || message == GWM_LEFT_UP))
	{
		for (const Gadget &gadget : gadgets)
			if (gadget.setting == options.dragging)
				dragSlider(options, gadget, x);
		if (message == GWM_LEFT_UP)
		{
			options.dragging = SettingCount;
			options.pressedX = options.pressedY = -1;
			TheWindowManager->winRelease(window);
		}
		return MSG_HANDLED;
	}
	if (message == GWM_LEFT_DOWN)
	{
		options.keyboard = FALSE;
		options.buttons.setFocus({});
		options.buttons.setPointer(x, y);
		options.buttons.setPressed(true);
		options.pressedX = Int(x);
		options.pressedY = Int(y);
		if (options.advanced || options.openDropdown != SettingCount)
			return MSG_HANDLED;
		for (const Gadget &gadget : gadgets)
		{
			if (gadget.widget != Slider || !options.enabled(gadget.setting))
				continue;
			const RetailButtonBox box = instanceBounds(options, gadget.instance);
			if (!box.contains(x, y))
				continue;
			const Real btn = box.bottom - box.top;
			if (x < box.left + btn)
				adjust(options, gadget, -5);
			else if (x >= box.right - btn)
				adjust(options, gadget, 5);
			else
			{
				options.dragging = gadget.setting;
				TheWindowManager->winCapture(window);
				dragSlider(options, gadget, x);
			}
			break;
		}
	}
	else if (message == GWM_LEFT_UP)
	{
		options.buttons.setPressed(false);
		const Int pressX = options.pressedX;
		const Int pressY = options.pressedY;
		options.pressedX = options.pressedY = -1;
		if (options.openDropdown != SettingCount)
		{
			const Setting open = options.openDropdown;
			const RetailButtonBox list = dropdownListBox(options, open);
			options.openDropdown = SettingCount;
			if (list.valid() && list.contains(x, y))
			{
				const Int count = std::min(dropdownCount(options, open), 10);
				const Real rowH = (list.bottom - list.top) / count;
				const Int picked = std::clamp(Int((y - list.top) / rowH), 0, count - 1);
				options.values[open] = picked;
				options.preview(open);
			}
			return MSG_HANDLED;
		}
		const Int button = clickedButton(options, x, y);
		if (button != ButtonCount && buttonHit(options, buttonInfos[button].path).contains(pressX, pressY))
		{
			if (Mouse::isTestTraceEnabled())
			{
				fprintf(stderr, "TEST sdl-mouse options-click path=%s\n", std::string(buttonInfos[button].path).c_str());
				fflush(stderr);
			}
			buttonAction(window, options, button);
		}
		else if (options.advanced)
		{
			const auto step = [&](const char *slot) {
				const RetailButtonBox box = slotBounds(options, slot);
				const RetailButtonBox lower{box.left, (box.top + box.bottom) / 2, box.right, box.bottom};
				if (const Int by = lower.contains(pressX, pressY) ? stepAt(lower, x, y) : 0)
					adjustDetail(options, slot, by);
			};
			step(presetSlot);
			for (const char *slot : detailSlots)
				step(slot);
		}
		else
			for (const Gadget &gadget : gadgets)
			{
				const RetailButtonBox box = instanceBounds(options, gadget.instance);
				if (!box.contains(pressX, pressY) || !box.contains(x, y))
					continue;
				if (gadget.widget == Toggle)
					adjust(options, gadget, 1);
				else if (gadget.widget == Stepper && options.enabled(gadget.setting))
					options.openDropdown = gadget.setting;
			}
	}
	return MSG_HANDLED;
}

WindowMsgHandledType optionsSystem(GameWindow *window, UnsignedInt message, WindowMsgData state, WindowMsgData data)
{
	if (message == GWM_INPUT_FOCUS && state == TRUE)
	{
		*reinterpret_cast<Bool *>(data) = TRUE;
		return MSG_HANDLED;
	}
	if (message == GWM_DESTROY)
	{
		auto *options = static_cast<Options *>(window->winGetUserData());
		if (activeOptions == window)
		{
			activeOptions = nullptr;
			options->undoPreview();
		}
		delete options;
		window->winSetUserData(nullptr);
	}
	return MSG_IGNORED;
}
}

Bool retailOptionsOpen()
{
	return activeOptions != nullptr;
}

Bool openRetailOptions(GameWindow *returnWindow, Bool inMatch, Bool advanced)
{
	if (activeOptions)
		return TRUE;
	WinInstanceData data;
	data.m_style = GWS_USER_WINDOW;
	GameWindow *window = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_ABOVE, 0, 0,
		TheDisplay->getWidth(), TheDisplay->getHeight(), nullptr, &data);
	if (!window)
		return FALSE;
	auto *options = new Options(returnWindow, inMatch);
	window->winSetUserData(options);
	if (advanced)
		options->openCustom();
	window->winSetDrawFunc(drawOptions);
	window->winSetInputFunc(optionsInput);
	window->winSetSystemFunc(optionsSystem);
	if (inMatch && returnWindow)
		returnWindow->winHide(TRUE);
	TheWindowManager->winSetModal(window);
	TheWindowManager->winSetFocus(window);
	activeOptions = window;
	return TRUE;
}

void closeRetailOptionsFor(GameWindow *returnWindow)
{
	if (activeOptions && static_cast<Options *>(activeOptions->winGetUserData())->returnWindow == returnWindow)
	{
		static_cast<Options *>(activeOptions->winGetUserData())->undoPreview();
		destroyOptions(activeOptions, FALSE);
	}
}
