#pragma once

#include "GameClient/AptTimeline.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Precompiled/BaseTypes.h"

struct AptResolved
{
	std::string depthPath;
	std::string instancePath;
	std::string movie;
	Int character = -1;
	std::string instance;
	Real matrix[4] = {1, 0, 0, 1};
	Real translate[2] = {0, 0};
	Real mul[4] = {1, 1, 1, 1};
	Real add[4] = {0, 0, 0, 0};
	Int clipDepth = 0;
	bool isMask = false;
	bool hidden = false;
};

class AptPlayer
{
public:
	using Resolve = std::function<const AptTimeline *(Int character)>;

	AptPlayer(const AptTimeline &root, Resolve resolve);
	~AptPlayer();
	AptPlayer(const AptPlayer &) = delete;
	AptPlayer &operator=(const AptPlayer &) = delete;

	void placeAtRest(std::string_view instancePath);
	void play(std::string_view instancePath, std::string_view label);
	void gotoAndStop(std::string_view instancePath, std::string_view label);
	void playState(std::string_view instancePath, std::string_view label);
	std::string_view requestedLabel(std::string_view instancePath) const;
	void gotoFrameAndStop(std::string_view instancePath, Int frame);
	void gotoFrameAndPlay(std::string_view instancePath, Int frame);
	void playFrame(std::string_view instancePath, Int frame);
	void stopFrame(std::string_view instancePath, Int frame);
	void emitSound(std::string_view name);
	void setProgress(std::string_view instancePath, Real fraction);
	void advance(UnsignedInt elapsedMs);
	void step();
	const std::vector<AptResolved> &displayList() const;
	std::vector<AptResolved> displayList(std::string_view instancePath) const;
	std::optional<Int> restFrameOf(std::string_view instancePath) const;
	std::optional<Int> labelFrameOf(std::string_view instancePath, std::string_view label) const;
	std::vector<AptResolved> displayListAtFrame(std::string_view instancePath, Int frame) const;
	Int frameOf(std::string_view instancePath) const;
	bool isPlaying(std::string_view instancePath) const;
	std::vector<AptAction> takeEvents();
	UnsignedInt scriptedCount() const { return m_scripted; }

	using ScriptedHook = std::function<void(AptPlayer &player, std::string_view movie, std::string_view instancePath, Int frame)>;
	void setScriptedHook(ScriptedHook hook) { m_scriptedHook = std::move(hook); }
	void setPlaying(std::string_view instancePath, bool playing);
	void setVariable(std::string_view instancePath, std::string_view name, Real value);
	std::optional<Real> variable(std::string_view instancePath, std::string_view name) const;
	void startAlphaRamp(std::string_view instancePath, Real start, Real step, Real limit);
	std::optional<Real> alphaRamp(std::string_view instancePath) const;
	std::vector<std::vector<AptResolved>> playSegment(std::string_view instancePath, std::string_view label, size_t maxFrames);

private:
	struct Obj;
	struct Node;

	static Obj *childNamed(const Node &node, std::string_view part);
	Node *findAction(Node *node, const std::string &target) const;
	const AptTimeline *childTimeline(const Node &node, Int character) const;
	void request(std::string_view instancePath, std::string_view label, bool playing);
	void requestFrame(std::string_view instancePath, Int frame, bool playing);
	void applyPending();
	void dropPendingBelow(std::string_view instancePath);
	Node *placedNode(std::string_view instancePath) const;
	void rebuild(Node &node, Int upto);
	void enter(Node &node, Int index);
	void runActions(Node &node, Int index);
	void tick(Node &node);
	void rebuildRest(Node &node);
	void flushScripted();
	void stepRamps();
	void emit(const Node &node, const std::string &prefix, const std::string &namePrefix, const double matrix[4], const double translate[2], const double mul[4], const double add[4], bool masked, bool hidden, std::vector<AptResolved> &out) const;
	void emitTimelineAtFrame(const AptTimeline &timeline, Int frame, const std::string &prefix, const std::string &namePrefix, const double matrix[4], const double translate[2], const double mul[4], const double add[4], bool masked, bool hidden, std::vector<AptResolved> &out) const;
	bool resolveChain(std::string_view instancePath, bool rest, std::vector<Obj *> &chain);
	std::vector<AptResolved> snapshot(const std::vector<Obj *> &chain) const;

	Resolve m_resolve;
	std::unique_ptr<Node> m_root;
	UnsignedInt m_accumulated = 0;
	UnsignedInt m_scripted = 0;
	uint64_t m_serial = 0;
	std::vector<AptAction> m_events;
	struct ScriptedCall
	{
		std::string movie;
		std::string path;
		Int frame = 0;
	};
	struct Ramp
	{
		Real value = 0;
		Real step = 0;
		Real limit = 0;
	};
	struct Pending
	{
		std::string label;
		Int frame = -1;
		bool playing = true;
	};
	std::map<std::string, Pending, std::less<>> m_pending;
	ScriptedHook m_scriptedHook;
	std::vector<ScriptedCall> m_scriptedQueue;
	std::map<std::string, Real> m_variables;
	std::map<std::string, Ramp> m_ramps;
	mutable std::vector<AptResolved> m_cache;
};
