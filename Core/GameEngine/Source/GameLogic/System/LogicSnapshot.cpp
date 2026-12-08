#include "GameLogic/LogicSnapshot.h"

#include <algorithm>
#include <cstring>

namespace
{
constexpr uint8_t MAX_SNAPSHOT_TURRETS = 2;

LogicSnapshotEntry normalizeEntry(const LogicSnapshotEntry& src, uint32_t frame)
{
	LogicSnapshotEntry dst;
	std::memset(static_cast<void*>(&dst), 0, sizeof(dst));
	dst.frame = frame;
	std::memcpy(dst.transform, src.transform, sizeof(dst.transform));
	std::memcpy(dst.earlierTransform, src.earlierTransform, sizeof(dst.earlierTransform));
	std::memcpy(dst.turretAngle, src.turretAngle, sizeof(dst.turretAngle));
	std::memcpy(dst.turretPitch, src.turretPitch, sizeof(dst.turretPitch));
	dst.turretCount = src.turretCount > MAX_SNAPSHOT_TURRETS ? MAX_SNAPSHOT_TURRETS : src.turretCount;
	dst.modelScale = src.modelScale;
	dst.containerId = src.containerId;
	dst.noPrevious = src.noPrevious;
	return dst;
}
}

void LogicSnapshot::beginCapture(uint32_t frame)
{
	m_capturing = true;
	m_pendingFrame = frame;
	m_staging.clear();
	if (m_staging.capacity() < m_active.size())
		m_staging.reserve(m_active.size());
}

void LogicSnapshot::record(uint32_t id, const LogicSnapshotEntry& entry)
{
	if (!m_capturing)
		return;
	Slot slot;
	std::memset(static_cast<void*>(&slot), 0, sizeof(slot));
	slot.id = id;
	slot.current = normalizeEntry(entry, m_pendingFrame);
	m_staging.push_back(slot);
}

void LogicSnapshot::endCapture()
{
	if (!m_capturing)
		return;
	m_capturing = false;

	std::sort(m_staging.begin(), m_staging.end(), [](const Slot& a, const Slot& b) {
		return a.id < b.id;
	});

	size_t prevIndex = 0;
	for (Slot& slot : m_staging)
	{
		while (prevIndex < m_active.size() && m_active[prevIndex].id < slot.id)
			++prevIndex;

		if (prevIndex < m_active.size() && m_active[prevIndex].id == slot.id && !slot.current.noPrevious)
		{
			slot.previous = m_active[prevIndex].current;
			std::memcpy(
				slot.current.earlierTransform,
				m_active[prevIndex].previous.transform,
				sizeof(slot.current.earlierTransform));
			slot.current.noPrevious = false;
		}
		else
		{
			slot.current.noPrevious = true;
			std::memcpy(
				slot.current.earlierTransform,
				slot.current.transform,
				sizeof(slot.current.earlierTransform));
			slot.previous = slot.current;
		}
	}

	m_active.swap(m_staging);
	m_capturedFrame = m_pendingFrame;
}

void LogicSnapshot::resetFromCurrent()
{
	for (Slot& slot : m_active)
	{
		slot.current.noPrevious = true;
		std::memcpy(
			slot.current.earlierTransform,
			slot.current.transform,
			sizeof(slot.current.earlierTransform));
		slot.previous = slot.current;
	}
}

std::optional<LogicSnapshotPair> LogicSnapshot::find(uint32_t id) const
{
	auto it = std::lower_bound(m_active.begin(), m_active.end(), id, [](const Slot& slot, uint32_t key) {
		return slot.id < key;
	});
	if (it == m_active.end() || it->id != id)
		return std::nullopt;
	return LogicSnapshotPair{ &it->previous, &it->current };
}

size_t LogicSnapshot::size() const
{
	return m_active.size();
}

uint32_t LogicSnapshot::capturedFrame() const
{
	return m_capturedFrame;
}

void LogicSnapshot::clear()
{
	m_active.clear();
	m_staging.clear();
	m_capturedFrame = 0;
	m_pendingFrame = 0;
	m_capturing = false;
}
