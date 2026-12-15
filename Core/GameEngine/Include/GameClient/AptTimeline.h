#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Precompiled/BaseTypes.h"

struct AptAction
{
	enum class Kind { Stop, Play, GotoStop, GotoPlay, Sound, EngineCall, Scripted };
	Kind kind = Kind::Scripted;
	std::string target;
	std::string label;
	Int frame = 0;
	std::string name;
};

struct AptPlace
{
	Int depth = 0;
	Int character = -1;
	std::string instance;
	Real matrix[4] = {1, 0, 0, 1};
	Real translate[2] = {0, 0};
	Real mul[4] = {1, 1, 1, 1};
	Real add[4] = {0, 0, 0, 0};
	UnsignedInt flags = 0;
	Int clipDepth = 0;
	std::string colorVar;
};

struct AptFrame
{
	std::vector<AptPlace> places;
	std::vector<Int> removals;
	std::vector<Int> order;
	std::vector<AptAction> actions;
	bool hidesSelf = false;
	std::string colorVar;
};

AptAction classifyAptAction(std::span<const uint8_t> apt, size_t bytecodeOffset, std::span<const uint8_t> constants);
std::vector<AptAction> classifyAptActions(std::span<const uint8_t> apt, size_t bytecodeOffset, std::span<const uint8_t> constants);

class AptTimeline
{
public:
	using Resolver = std::function<const AptTimeline *(Int character)>;

	static std::optional<AptTimeline> read(std::span<const uint8_t> apt, std::span<const uint8_t> constants, UnsignedInt character);

	Int frameCount() const { return static_cast<Int>(m_frames.size()); }
	std::optional<Int> labelFrame(std::string_view label) const;
	const AptFrame &frame(Int index) const { return m_frames[static_cast<size_t>(index)]; }
	UnsignedInt frameTimeMs() const { return m_frameTimeMs; }
	const std::vector<std::pair<std::string, Int>> &labels() const { return m_labels; }
	Int restFrame() const;

	void setResolver(Resolver resolver) { m_resolver = std::move(resolver); }
	const Resolver &resolver() const { return m_resolver; }
	void setMovieName(std::string name) { m_movieName = std::move(name); }
	const std::string &movieName() const { return m_movieName; }
	const std::map<std::string, uint32_t> &frameColors() const { return m_frameColors; }

	static AptTimeline fromFrames(std::vector<AptFrame> frames, UnsignedInt frameTimeMs, std::vector<std::pair<std::string, Int>> labels);

private:
	std::vector<AptFrame> m_frames;
	std::vector<std::pair<std::string, Int>> m_labels;
	UnsignedInt m_frameTimeMs = 33;
	Resolver m_resolver;
	std::string m_movieName;
	std::map<std::string, uint32_t> m_frameColors;
};
