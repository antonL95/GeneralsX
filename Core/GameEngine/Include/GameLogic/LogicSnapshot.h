#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

struct LogicSnapshotEntry
{
	uint32_t frame = 0;
	float transform[12] = {};
	float earlierTransform[12] = {};
	float turretAngle[2] = {};
	float turretPitch[2] = {};
	uint8_t turretCount = 0;
	float modelScale = 1.0f;
	uint32_t containerId = 0;
	bool noPrevious = false;
};

struct LogicSnapshotPair
{
	const LogicSnapshotEntry* previous;
	const LogicSnapshotEntry* current;
};

class LogicSnapshot
{
public:
	void beginCapture(uint32_t frame);
	void record(uint32_t id, const LogicSnapshotEntry& entry);
	void endCapture();
	void resetFromCurrent();
	std::optional<LogicSnapshotPair> find(uint32_t id) const;
	size_t size() const;
	uint32_t capturedFrame() const;
	void clear();

private:
	struct Slot
	{
		uint32_t id = 0;
		LogicSnapshotEntry previous;
		LogicSnapshotEntry current;
	};

	std::vector<Slot> m_active;
	std::vector<Slot> m_staging;
	uint32_t m_capturedFrame = 0;
	uint32_t m_pendingFrame = 0;
	bool m_capturing = false;
};
