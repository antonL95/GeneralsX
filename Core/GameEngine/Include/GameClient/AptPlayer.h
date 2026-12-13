#pragma once

#include "GameClient/AptTimeline.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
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
	void advance(UnsignedInt elapsedMs);
	const std::vector<AptResolved> &displayList() const;
	std::vector<AptResolved> displayList(std::string_view instancePath) const;
	Int frameOf(std::string_view instancePath) const;
	bool isPlaying(std::string_view instancePath) const;
	std::vector<AptAction> takeEvents();
	UnsignedInt scriptedCount() const { return m_scripted; }
	std::vector<std::vector<AptResolved>> playSegment(std::string_view instancePath, std::string_view label, size_t maxFrames);

private:
	struct Obj;
	struct Node;

	Node *findAction(Node *node, const std::string &target) const;
	const AptTimeline *childTimeline(const Node &node, Int character) const;
	void rebuild(Node &node, Int upto);
	void enter(Node &node, Int index);
	void runActions(Node &node, Int index);
	void tick(Node &node);
	void rebuildRest(Node &node);
	void emit(const Node &node, const std::string &prefix, const std::string &namePrefix, const double matrix[4], const double translate[2], const double mul[4], const double add[4], std::vector<AptResolved> &out) const;
	bool resolveChain(std::string_view instancePath, bool rest, std::vector<Obj *> &chain);
	std::vector<AptResolved> snapshot(const std::vector<Obj *> &chain) const;

	Resolve m_resolve;
	std::unique_ptr<Node> m_root;
	UnsignedInt m_accumulated = 0;
	UnsignedInt m_scripted = 0;
	uint64_t m_serial = 0;
	std::vector<AptAction> m_events;
	mutable std::vector<AptResolved> m_cache;
};
