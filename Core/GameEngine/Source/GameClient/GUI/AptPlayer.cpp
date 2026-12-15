#include "GameClient/AptPlayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace
{
	constexpr UnsignedInt kMaxTicksPerAdvance = 1000;

	struct Props
	{
		bool hasCharacter = false;
		Int character = -1;
		std::array<Real, 4> matrix{1, 0, 0, 1};
		std::array<Real, 2> translate{0, 0};
		std::array<Real, 4> mul{1, 1, 1, 1};
		std::array<Real, 4> add{0, 0, 0, 0};
		std::string name;
		Int clipDepth = 0;
		std::string colorVar;
	};

	void applyPlace(Props &props, const AptPlace &place)
	{
		if (!(place.flags & 1))
			props = Props{};
		if (place.flags & 2)
		{
			props.hasCharacter = true;
			props.character = place.character;
		}
		if (place.flags & 4)
		{
			std::copy(place.matrix, place.matrix + 4, props.matrix.begin());
			std::copy(place.translate, place.translate + 2, props.translate.begin());
		}
		if (place.flags & 8)
		{
			std::copy(place.mul, place.mul + 4, props.mul.begin());
			std::copy(place.add, place.add + 4, props.add.begin());
		}
		if (place.flags & 32)
			props.name = place.instance;
		if (place.flags & 64)
			props.clipDepth = place.clipDepth;
		if (place.flags & 128)
			props.colorVar = place.colorVar;
	}

	void applyFrame(std::map<Int, Props> &placed, const AptFrame &frame)
	{
		for (Int entry : frame.order)
		{
			if (entry >= 0)
			{
				const AptPlace &place = frame.places[static_cast<size_t>(entry)];
				applyPlace(placed[place.depth], place);
			}
			else
				placed.erase(frame.removals[static_cast<size_t>(~entry)]);
		}
	}

	std::vector<std::string_view> splitPath(std::string_view path, char separator)
	{
		std::vector<std::string_view> parts;
		size_t start = 0;
		while (start <= path.size())
		{
			const size_t end = path.find(separator, start);
			const std::string_view part = path.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
			if (!part.empty())
				parts.push_back(part);
			if (end == std::string_view::npos)
				break;
			start = end + 1;
		}
		return parts;
	}

	void compose(const double parent[4], const double parentT[2], const double child[4], const double childT[2], double out[4], double outT[2])
	{
		out[0] = parent[0] * child[0] + parent[2] * child[1];
		out[1] = parent[1] * child[0] + parent[3] * child[1];
		out[2] = parent[0] * child[2] + parent[2] * child[3];
		out[3] = parent[1] * child[2] + parent[3] * child[3];
		outT[0] = parent[0] * childT[0] + parent[2] * childT[1] + parentT[0];
		outT[1] = parent[1] * childT[0] + parent[3] * childT[1] + parentT[1];
	}

	void applyFrameColor(const std::map<std::string, uint32_t> &colors, const std::string &placeVar,
		const AptTimeline *child, const double parentMul[4], const double parentAdd[4], double cmul[4], double cadd[4])
	{
		if (colors.empty())
			return;
		const std::string &var = !placeVar.empty() ? placeVar :
			(child && child->frameCount() > 0 ? child->frame(0).colorVar : placeVar);
		if (var.empty())
			return;
		const auto found = colors.find(var);
		if (found == colors.end())
			return;
		const uint32_t rgb = found->second;
		for (int i = 0; i < 3; ++i)
		{
			cadd[i] = parentAdd[i] + parentMul[i] * (static_cast<double>((rgb >> (i * 8)) & 255u) / 255.0);
			cmul[i] = 0.0;
		}
	}
}

struct AptPlayer::Node
{
	const AptTimeline *timeline = nullptr;
	Node *holder = nullptr;
	Int current = -1;
	bool playing = true;
	Int pending = -1;
	std::string path;
	std::string requested;
	std::map<Int, std::unique_ptr<Obj>> display;
};

struct AptPlayer::Obj
{
	uint64_t serial = 0;
	Int depth = 0;
	Int character = -1;
	std::string name;
	std::array<Real, 4> matrix{1, 0, 0, 1};
	std::array<Real, 2> translate{0, 0};
	std::array<Real, 4> mul{1, 1, 1, 1};
	std::array<Real, 4> add{0, 0, 0, 0};
	Int clipDepth = 0;
	std::string colorVar;
	std::unique_ptr<Node> node;
};

AptPlayer::AptPlayer(const AptTimeline &root, Resolve resolve) : m_resolve(std::move(resolve)), m_root(std::make_unique<Node>())
{
	m_root->timeline = &root;
}

AptPlayer::~AptPlayer() = default;

const AptTimeline *AptPlayer::childTimeline(const Node &node, Int character) const
{
	if (node.timeline->resolver())
		return node.timeline->resolver()(character);
	return m_resolve ? m_resolve(character) : nullptr;
}

void AptPlayer::rebuild(Node &node, Int upto)
{
	std::map<Int, Props> placed;
	const Int last = std::min(upto, node.timeline->frameCount() - 1);
	for (Int index = 0; index <= last; ++index)
		applyFrame(placed, node.timeline->frame(index));
	std::map<Int, std::unique_ptr<Obj>> fresh;
	std::vector<Obj *> created;
	for (auto &[depth, props] : placed)
	{
		if (!props.hasCharacter)
			continue;
		std::unique_ptr<Obj> obj;
		auto previous = node.display.find(depth);
		if (previous != node.display.end() && previous->second->character == props.character)
		{
			obj = std::move(previous->second);
		}
		else
		{
			obj = std::make_unique<Obj>();
			obj->serial = ++m_serial;
			obj->depth = depth;
			obj->character = props.character;
			if (const AptTimeline *child = childTimeline(node, props.character))
			{
				obj->node = std::make_unique<Node>();
				obj->node->timeline = child;
				obj->node->holder = &node;
				obj->node->path = node.path.empty() ? props.name : node.path + "/" + props.name;
			}
			created.push_back(obj.get());
		}
		obj->name = props.name;
		obj->matrix = props.matrix;
		obj->translate = props.translate;
		obj->mul = props.mul;
		obj->add = props.add;
		obj->clipDepth = props.clipDepth;
		obj->colorVar = props.colorVar;
		fresh[depth] = std::move(obj);
	}
	node.display = std::move(fresh);
	for (Obj *obj : created)
		if (obj->node)
			enter(*obj->node, 0);
}

void AptPlayer::enter(Node &node, Int index)
{
	rebuild(node, index);
	node.current = index;
	runActions(node, index);
}

AptPlayer::Node *AptPlayer::findAction(Node *node, const std::string &target) const
{
	if (target.empty())
		return node;
	if (target == "_parent")
		return node->holder;
	if (target == "_root")
		return m_root.get();
	Node *current = node;
	for (std::string_view part : splitPath(target, '.'))
	{
		Node *found = nullptr;
		for (auto &[depth, obj] : current->display)
		{
			if (obj->name == part && obj->node)
			{
				found = obj->node.get();
				break;
			}
		}
		if (!found)
			return nullptr;
		current = found;
	}
	return current;
}

void AptPlayer::runActions(Node &node, Int index)
{
	if (index < 0 || index >= node.timeline->frameCount())
		return;
	const std::vector<AptAction> &actions = node.timeline->frame(index).actions;
	for (const AptAction &action : actions)
	{
		if (action.kind == AptAction::Kind::Scripted)
		{
			++m_scripted;
			if (m_scriptedHook)
				m_scriptedQueue.push_back({m_root->timeline->movieName(), node.path, index + 1});
			continue;
		}
		if (action.kind == AptAction::Kind::Sound || action.kind == AptAction::Kind::EngineCall)
		{
			m_events.push_back(action);
			continue;
		}
		Node *target = findAction(&node, action.target);
		if (!target)
			continue;
		if (action.kind == AptAction::Kind::Stop)
			target->playing = false;
		else if (action.kind == AptAction::Kind::Play)
			target->playing = true;
		else
		{
			if (!action.label.empty())
			{
				const auto frame = target->timeline->labelFrame(action.label);
				if (!frame)
					continue;
				target->pending = *frame;
			}
			else
			{
				const Int frame = action.frame - 1;
				if (frame < 0 || frame >= target->timeline->frameCount())
					continue;
				target->pending = frame;
			}
			dropPendingBelow(target->path);
			target->playing = action.kind == AptAction::Kind::GotoPlay;
		}
	}
}

void AptPlayer::tick(Node &node)
{
	std::vector<std::pair<Int, uint64_t>> existing;
	for (auto &[depth, obj] : node.display)
		existing.emplace_back(depth, obj->serial);
	Int index = -1;
	const Int count = node.timeline->frameCount();
	if (node.pending >= 0)
	{
		index = node.pending;
		node.pending = -1;
	}
	else if (node.playing && (count > 1 || node.current < 0) && count > 0)
		index = (node.current + 1) % count;
	if (index >= 0)
		enter(node, index);
	for (const auto &[depth, serial] : existing)
	{
		auto found = node.display.find(depth);
		if (found != node.display.end() && found->second->serial == serial && found->second->node)
			tick(*found->second->node);
	}
}

void AptPlayer::rebuildRest(Node &node)
{
	enter(node, node.timeline->restFrame());
	node.playing = false;
	node.pending = -1;
}

bool AptPlayer::resolveChain(std::string_view instancePath, bool rest, std::vector<Obj *> &chain)
{
	chain.clear();
	Node *current = m_root.get();
	if (rest)
		rebuildRest(*current);
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		Obj *found = childNamed(*current, part);
		if (!found && rest)
		{
			std::map<Int, Props> placed;
			std::optional<Int> frame;
			for (Int index = 0; index < current->timeline->frameCount() && !frame; ++index)
			{
				applyFrame(placed, current->timeline->frame(index));
				for (const auto &[depth, props] : placed)
					if (props.name == part)
					{
						frame = index;
						break;
					}
			}
			if (!frame)
				return false;
			enter(*current, *frame);
			current->playing = false;
			current->pending = -1;
			found = childNamed(*current, part);
		}
		if (!found)
			return false;
		chain.push_back(found);
		current = found->node.get();
		if (rest)
			rebuildRest(*current);
	}
	return true;
}

void AptPlayer::placeAtRest(std::string_view instancePath)
{
	std::vector<Obj *> chain;
	resolveChain(instancePath, true, chain);
}

void AptPlayer::play(std::string_view instancePath, std::string_view label)
{
	request(instancePath, label, true);
}

void AptPlayer::gotoAndStop(std::string_view instancePath, std::string_view label)
{
	request(instancePath, label, false);
}

void AptPlayer::playState(std::string_view instancePath, std::string_view label)
{
	if (label.empty() || requestedLabel(instancePath) == label)
		return;
	request(instancePath, label, true);
}

std::string_view AptPlayer::requestedLabel(std::string_view instancePath) const
{
	const auto found = m_pending.find(instancePath);
	if (found != m_pending.end())
		return found->second.label;
	const Node *node = placedNode(instancePath);
	return node ? std::string_view(node->requested) : std::string_view();
}

AptPlayer::Node *AptPlayer::placedNode(std::string_view instancePath) const
{
	Node *current = m_root.get();
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		const Obj *found = childNamed(*current, part);
		if (!found)
			return nullptr;
		current = found->node.get();
	}
	return current;
}

void AptPlayer::request(std::string_view instancePath, std::string_view label, bool playing)
{
	dropPendingBelow(instancePath);
	Node *node = placedNode(instancePath);
	if (!node)
	{
		m_pending.insert_or_assign(std::string(instancePath), Pending{std::string(label), -1, playing});
		return;
	}
	if (const auto found = m_pending.find(instancePath); found != m_pending.end())
		m_pending.erase(found);
	const auto frame = node->timeline->labelFrame(label);
	if (!frame)
		return;
	node->requested = label;
	node->pending = *frame;
	node->playing = playing;
}

void AptPlayer::playFrame(std::string_view instancePath, Int frame)
{
	requestFrame(instancePath, frame, true);
}

void AptPlayer::stopFrame(std::string_view instancePath, Int frame)
{
	requestFrame(instancePath, frame, false);
}

void AptPlayer::requestFrame(std::string_view instancePath, Int frame, bool playing)
{
	if (frame < 1)
		return;
	const Int index = frame - 1;
	dropPendingBelow(instancePath);
	Node *node = placedNode(instancePath);
	if (!node)
	{
		m_pending.insert_or_assign(std::string(instancePath), Pending{{}, index, playing});
		return;
	}
	if (const auto found = m_pending.find(instancePath); found != m_pending.end())
		m_pending.erase(found);
	const Int count = node->timeline->frameCount();
	if (count <= 0)
		return;
	const Int clamped = std::clamp(index, 0, count - 1);
	node->requested.clear();
	node->pending = clamped;
	node->playing = playing;
}

void AptPlayer::applyPending()
{
	std::vector<std::string> paths;
	for (const auto &entry : m_pending)
		paths.push_back(entry.first);
	for (const std::string &path : paths)
	{
		const auto found = m_pending.find(path);
		Node *node = found == m_pending.end() ? nullptr : placedNode(path);
		if (!node)
			continue;
		const Pending pending = found->second;
		m_pending.erase(found);
		if (pending.frame >= 0)
		{
			const Int count = node->timeline->frameCount();
			if (count <= 0)
				continue;
			const Int clamped = std::clamp(pending.frame, 0, count - 1);
			node->requested.clear();
			node->playing = pending.playing;
			node->pending = -1;
			enter(*node, clamped);
			continue;
		}
		const auto frame = node->timeline->labelFrame(pending.label);
		if (!frame)
			continue;
		node->requested = pending.label;
		node->playing = pending.playing;
		node->pending = -1;
		enter(*node, *frame);
	}
}

void AptPlayer::dropPendingBelow(std::string_view instancePath)
{
	const std::string prefix = instancePath.empty() ? std::string() : std::string(instancePath) + "/";
	std::erase_if(m_pending, [&](const auto &entry) {
		return entry.first != instancePath && entry.first.starts_with(prefix);
	});
}

void AptPlayer::gotoFrameAndStop(std::string_view instancePath, Int frame)
{
	std::vector<Obj *> chain;
	if (!resolveChain(instancePath, false, chain))
		return;
	Node *node = chain.empty() ? m_root.get() : chain.back()->node.get();
	const Int count = node->timeline->frameCount();
	if (count <= 0)
		return;
	const Int clamped = std::clamp(frame, 0, count - 1);
	if (node->current == clamped && !node->playing && node->pending < 0)
		return;
	dropPendingBelow(instancePath);
	node->requested.clear();
	node->pending = clamped;
	node->playing = false;
}

void AptPlayer::gotoFrameAndPlay(std::string_view instancePath, Int frame)
{
	std::vector<Obj *> chain;
	if (!resolveChain(instancePath, false, chain))
		return;
	Node *node = chain.empty() ? m_root.get() : chain.back()->node.get();
	const Int count = node->timeline->frameCount();
	if (count <= 0)
		return;
	dropPendingBelow(instancePath);
	node->requested.clear();
	node->pending = std::clamp(frame, 0, count - 1);
	node->playing = true;
}

void AptPlayer::emitSound(std::string_view name)
{
	if (name.empty())
		return;
	AptAction event;
	event.kind = AptAction::Kind::Sound;
	event.name = std::string(name);
	m_events.push_back(std::move(event));
}

void AptPlayer::setProgress(std::string_view instancePath, Real fraction)
{
	std::vector<Obj *> chain;
	if (!resolveChain(instancePath, false, chain))
		return;
	Node *node = chain.empty() ? m_root.get() : chain.back()->node.get();
	const Int count = node->timeline->frameCount();
	if (count <= 0)
		return;
	const Real clamped = std::clamp(fraction, 0.0f, 1.0f);
	const Int target = static_cast<Int>(std::round(clamped * static_cast<Real>(count - 1)));
	if (node->current == target && !node->playing && node->pending < 0)
		return;
	dropPendingBelow(instancePath);
	node->requested.clear();
	node->pending = target;
	node->playing = false;
}

void AptPlayer::advance(UnsignedInt elapsedMs)
{
	const UnsignedInt frameMs = std::max<UnsignedInt>(1, m_root->timeline->frameTimeMs());
	m_accumulated += elapsedMs;
	UnsignedInt ticks = 0;
	while (m_accumulated >= frameMs && ticks < kMaxTicksPerAdvance)
	{
		m_accumulated -= frameMs;
		++ticks;
		tick(*m_root);
		applyPending();
		stepRamps();
		flushScripted();
	}
	if (ticks == kMaxTicksPerAdvance)
		m_accumulated = 0;
}

void AptPlayer::step()
{
	const UnsignedInt accumulated = m_accumulated;
	m_accumulated = 0;
	advance(std::max<UnsignedInt>(1, m_root->timeline->frameTimeMs()));
	m_accumulated = accumulated;
}

void AptPlayer::flushScripted()
{
	if (m_scriptedQueue.empty())
		return;
	std::vector<ScriptedCall> calls;
	calls.swap(m_scriptedQueue);
	for (const ScriptedCall &call : calls)
		if (m_scriptedHook)
			m_scriptedHook(*this, call.movie, call.path, call.frame);
}

void AptPlayer::stepRamps()
{
	for (auto &[path, ramp] : m_ramps)
	{
		if (ramp.step > 0)
			ramp.value = std::min(ramp.limit, ramp.value + ramp.step);
		else
			ramp.value = std::max(ramp.limit, ramp.value + ramp.step);
	}
}

void AptPlayer::setPlaying(std::string_view instancePath, bool playing)
{
	std::vector<Obj *> chain;
	if (!resolveChain(instancePath, false, chain))
		return;
	Node *node = chain.empty() ? m_root.get() : chain.back()->node.get();
	node->playing = playing;
}

void AptPlayer::setVariable(std::string_view instancePath, std::string_view name, Real value)
{
	m_variables[std::string(instancePath) + "#" + std::string(name)] = value;
}

std::optional<Real> AptPlayer::variable(std::string_view instancePath, std::string_view name) const
{
	const auto found = m_variables.find(std::string(instancePath) + "#" + std::string(name));
	if (found == m_variables.end())
		return std::nullopt;
	return found->second;
}

void AptPlayer::startAlphaRamp(std::string_view instancePath, Real start, Real step, Real limit)
{
	m_ramps[std::string(instancePath)] = Ramp{start, step, limit};
}

std::optional<Real> AptPlayer::alphaRamp(std::string_view instancePath) const
{
	const auto found = m_ramps.find(std::string(instancePath));
	if (found == m_ramps.end())
		return std::nullopt;
	return found->second.value;
}

void AptPlayer::emit(const Node &node, const std::string &prefix, const std::string &namePrefix, const double matrix[4], const double translate[2], const double mul[4], const double add[4], bool masked, bool hidden, std::vector<AptResolved> &out) const
{
	for (const auto &[depth, obj] : node.display)
	{
		const double childMatrix[4] = {obj->matrix[0], obj->matrix[1], obj->matrix[2], obj->matrix[3]};
		const double childT[2] = {obj->translate[0], obj->translate[1]};
		double m[4], t[2];
		compose(matrix, translate, childMatrix, childT, m, t);
		double cmul[4], cadd[4];
		for (int i = 0; i < 4; ++i)
		{
			cmul[i] = mul[i] * obj->mul[i];
			cadd[i] = add[i] + mul[i] * obj->add[i];
		}
		applyFrameColor(m_root->timeline->frameColors(), obj->colorVar, obj->node ? obj->node->timeline : nullptr, mul, add, cmul, cadd);
		AptResolved resolved;
		resolved.depthPath = prefix + std::to_string(depth);
		resolved.instancePath = namePrefix + (obj->name.empty() ? "@" + std::to_string(depth) : obj->name);
		if (const auto ramp = m_ramps.find(resolved.instancePath); ramp != m_ramps.end())
			cmul[3] *= std::clamp(static_cast<double>(ramp->second.value) / 100.0, 0.0, 1.0);
		resolved.movie = node.timeline->movieName();
		resolved.character = obj->character;
		resolved.instance = obj->name;
		for (int i = 0; i < 4; ++i)
		{
			resolved.matrix[i] = static_cast<Real>(m[i]);
			resolved.mul[i] = static_cast<Real>(cmul[i]);
			resolved.add[i] = static_cast<Real>(cadd[i]);
		}
		resolved.translate[0] = static_cast<Real>(t[0]);
		resolved.translate[1] = static_cast<Real>(t[1]);
		const bool isMasked = masked || obj->clipDepth > 0;
		resolved.clipDepth = obj->clipDepth;
		resolved.isMask = isMasked;
		const bool isHidden = hidden || (obj->node && obj->node->timeline->frameCount() > 0 && obj->node->timeline->frame(0).hidesSelf);
		resolved.hidden = isHidden;
		out.push_back(resolved);
		if (obj->node)
			emit(*obj->node, resolved.depthPath + "/", resolved.instancePath + "/", m, t, cmul, cadd, isMasked, isHidden, out);
	}
}

std::vector<AptResolved> AptPlayer::snapshot(const std::vector<Obj *> &chain) const
{
	double matrix[4] = {1, 0, 0, 1}, translate[2] = {0, 0};
	double mul[4] = {1, 1, 1, 1}, add[4] = {0, 0, 0, 0};
	for (const Obj *obj : chain)
	{
		const double childMatrix[4] = {obj->matrix[0], obj->matrix[1], obj->matrix[2], obj->matrix[3]};
		const double childT[2] = {obj->translate[0], obj->translate[1]};
		double m[4], t[2];
		compose(matrix, translate, childMatrix, childT, m, t);
		std::copy(m, m + 4, matrix);
		std::copy(t, t + 2, translate);
		double cmul[4], cadd[4];
		for (int i = 0; i < 4; ++i)
		{
			cmul[i] = mul[i] * obj->mul[i];
			cadd[i] = add[i] + mul[i] * obj->add[i];
		}
		applyFrameColor(m_root->timeline->frameColors(), obj->colorVar, obj->node ? obj->node->timeline : nullptr, mul, add, cmul, cadd);
		std::copy(cmul, cmul + 4, mul);
		std::copy(cadd, cadd + 4, add);
	}
	const Node &node = chain.empty() ? *m_root : *chain.back()->node;
	std::vector<AptResolved> out;
	emit(node, std::string{}, std::string{}, matrix, translate, mul, add, false, false, out);
	return out;
}

const std::vector<AptResolved> &AptPlayer::displayList() const
{
	m_cache = displayList(std::string_view{});
	return m_cache;
}

std::vector<AptResolved> AptPlayer::displayList(std::string_view instancePath) const
{
	std::vector<Obj *> chain;
	Node *current = m_root.get();
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		Obj *found = nullptr;
		for (auto &[depth, obj] : current->display)
			if (obj->name == part && obj->node)
			{
				found = obj.get();
				break;
			}
		if (!found)
			return {};
		chain.push_back(found);
		current = found->node.get();
	}
	return snapshot(chain);
}

void AptPlayer::emitTimelineAtFrame(const AptTimeline &timeline, Int frame, const std::string &prefix, const std::string &namePrefix, const double matrix[4], const double translate[2], const double mul[4], const double add[4], bool masked, bool hidden, std::vector<AptResolved> &out) const
{
	if (frame < 0 || frame >= timeline.frameCount())
		return;
	std::map<Int, Props> placed;
	for (Int i = 0; i <= frame; ++i)
		applyFrame(placed, timeline.frame(i));
	const auto &resolver = timeline.resolver();
	for (const auto &[depth, props] : placed)
	{
		if (!props.hasCharacter)
			continue;
		const double childMatrix[4] = {props.matrix[0], props.matrix[1], props.matrix[2], props.matrix[3]};
		const double childT[2] = {props.translate[0], props.translate[1]};
		double m[4], t[2];
		compose(matrix, translate, childMatrix, childT, m, t);
		double cmul[4], cadd[4];
		for (int i = 0; i < 4; ++i)
		{
			cmul[i] = mul[i] * props.mul[i];
			cadd[i] = add[i] + mul[i] * props.add[i];
		}
		const AptTimeline *child = resolver ? resolver(props.character) : (m_resolve ? m_resolve(props.character) : nullptr);
		applyFrameColor(m_root->timeline->frameColors(), props.colorVar, child, mul, add, cmul, cadd);
		AptResolved resolved;
		resolved.depthPath = prefix + std::to_string(depth);
		resolved.instancePath = namePrefix + (props.name.empty() ? "@" + std::to_string(depth) : props.name);
		resolved.movie = timeline.movieName();
		resolved.character = props.character;
		resolved.instance = props.name;
		for (int i = 0; i < 4; ++i)
		{
			resolved.matrix[i] = static_cast<Real>(m[i]);
			resolved.mul[i] = static_cast<Real>(cmul[i]);
			resolved.add[i] = static_cast<Real>(cadd[i]);
		}
		resolved.translate[0] = static_cast<Real>(t[0]);
		resolved.translate[1] = static_cast<Real>(t[1]);
		const bool isMasked = masked || props.clipDepth > 0;
		resolved.clipDepth = props.clipDepth;
		resolved.isMask = isMasked;
		const bool isHidden = hidden || (child && child->frameCount() > 0 && child->frame(0).hidesSelf);
		resolved.hidden = isHidden;
		out.push_back(resolved);
		if (child)
			emitTimelineAtFrame(*child, child->restFrame(), resolved.depthPath + "/", resolved.instancePath + "/", m, t, cmul, cadd, isMasked, isHidden, out);
	}
}

std::optional<Int> AptPlayer::restFrameOf(std::string_view instancePath) const
{
	const Node *node = placedNode(instancePath);
	if (!node || !node->timeline || node->timeline->frameCount() <= 0)
		return std::nullopt;
	return node->timeline->restFrame();
}

std::optional<Int> AptPlayer::labelFrameOf(std::string_view instancePath, std::string_view label) const
{
	const Node *node = placedNode(instancePath);
	if (!node || !node->timeline)
		return std::nullopt;
	return node->timeline->labelFrame(label);
}

std::vector<AptResolved> AptPlayer::displayListAtFrame(std::string_view instancePath, Int frame) const
{
	Node *current = m_root.get();
	double matrix[4] = {1, 0, 0, 1}, translate[2] = {0, 0};
	double mul[4] = {1, 1, 1, 1}, add[4] = {0, 0, 0, 0};
	std::string depthPrefix;
	std::string namePrefix;
	bool masked = false;
	bool hidden = false;
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		const Obj *found = childNamed(*current, part);
		if (!found || !found->node)
			return {};
		const double childMatrix[4] = {found->matrix[0], found->matrix[1], found->matrix[2], found->matrix[3]};
		const double childT[2] = {found->translate[0], found->translate[1]};
		double m[4], t[2];
		compose(matrix, translate, childMatrix, childT, m, t);
		std::copy(m, m + 4, matrix);
		std::copy(t, t + 2, translate);
		double cmul[4], cadd[4];
		for (int i = 0; i < 4; ++i)
		{
			cmul[i] = mul[i] * found->mul[i];
			cadd[i] = add[i] + mul[i] * found->add[i];
		}
		applyFrameColor(m_root->timeline->frameColors(), found->colorVar, found->node->timeline, mul, add, cmul, cadd);
		std::copy(cmul, cmul + 4, mul);
		std::copy(cadd, cadd + 4, add);
		depthPrefix += std::to_string(found->depth) + "/";
		namePrefix += (found->name.empty() ? "@" + std::to_string(found->depth) : found->name) + "/";
		masked = masked || found->clipDepth > 0;
		hidden = hidden || (found->node->timeline->frameCount() > 0 && found->node->timeline->frame(0).hidesSelf);
		current = found->node.get();
	}
	if (!current || !current->timeline)
		return {};
	std::vector<AptResolved> out;
	emitTimelineAtFrame(*current->timeline, frame, depthPrefix, namePrefix, matrix, translate, mul, add, masked, hidden, out);
	return out;
}

AptPlayer::Obj *AptPlayer::childNamed(const Node &node, std::string_view part)
{
	for (const auto &[depth, obj] : node.display)
		if (obj->node && (obj->name.empty() ? "@" + std::to_string(depth) == part : obj->name == part))
			return obj.get();
	return nullptr;
}

Int AptPlayer::frameOf(std::string_view instancePath) const
{
	Node *current = m_root.get();
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		const Obj *found = childNamed(*current, part);
		if (!found)
			return -1;
		current = found->node.get();
	}
	return current->current;
}

bool AptPlayer::isPlaying(std::string_view instancePath) const
{
	Node *current = m_root.get();
	for (std::string_view part : splitPath(instancePath, '/'))
	{
		const Obj *found = childNamed(*current, part);
		if (!found)
			return false;
		current = found->node.get();
	}
	return current->playing || current->pending >= 0;
}

std::vector<AptAction> AptPlayer::takeEvents()
{
	std::vector<AptAction> events;
	events.swap(m_events);
	return events;
}

std::vector<std::vector<AptResolved>> AptPlayer::playSegment(std::string_view instancePath, std::string_view label, size_t maxFrames)
{
	std::vector<std::vector<AptResolved>> frames;
	std::vector<Obj *> chain;
	if (!resolveChain(instancePath, true, chain))
		return frames;
	Node *target = chain.empty() ? m_root.get() : chain.back()->node.get();
	const auto labelFrame = target->timeline->labelFrame(label);
	if (!labelFrame)
		return frames;
	target->pending = *labelFrame;
	target->playing = true;
	while (frames.size() < maxFrames)
	{
		tick(*m_root);
		if (!resolveChain(instancePath, false, chain))
			break;
		frames.push_back(snapshot(chain));
		Node *current = chain.empty() ? m_root.get() : chain.back()->node.get();
		if (current != target)
			break;
		if (!current->playing && current->pending < 0)
			break;
	}
	return frames;
}
