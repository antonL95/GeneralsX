#include "RenderBonePalettes.h"

#include <cstring>

namespace Render
{

static_assert(sizeof(BonePalettes::BoneRows) == 48);

void BonePalettes::Begin_Frame(std::uint64_t frame)
{
	if (Frame == frame)
		return;
	Frame = frame;
	Poses.clear();
	Latest.clear();
	Upload = {};
}

std::optional<std::uint32_t> BonePalettes::Find(const void *tree, std::uint64_t revision) const
{
	const auto found = Latest.find(tree);
	if (found == Latest.end() || found->second.revision != revision)
		return std::nullopt;
	return found->second.first;
}

std::optional<std::uint32_t> BonePalettes::Add(const void *tree, std::uint64_t revision, std::span<const BoneRows> rows)
{
	if (!Frame || rows.empty() || rows.size() > UINT32_MAX / sizeof(BoneRows) - Poses.size())
		return std::nullopt;
	const auto found = Latest.find(tree);
	if (found != Latest.end() && found->second.count == rows.size() &&
		std::memcmp(Poses.data() + found->second.first, rows.data(), rows.size_bytes()) == 0)
	{
		found->second.revision = revision;
		return found->second.first;
	}

	const auto first = static_cast<std::uint32_t>(Poses.size());
	Poses.insert(Poses.end(), rows.begin(), rows.end());
	Latest.insert_or_assign(tree, Palette{first, rows.size(), revision});
	return first;
}

StorageBinding BonePalettes::Binding() const
{
	if (Poses.empty())
		return {};
	const auto bytes = static_cast<std::uint32_t>(Rows().size_bytes());
	if (Upload.bytes == bytes)
		return Upload;
	const auto allocation = Layer.Allocate_Transient(BufferUsage::Storage, bytes);
	if (!allocation)
		return {};
	std::memcpy(allocation.cpu, Poses.data(), bytes);
	Upload = {allocation.buffer, allocation.offset, bytes};
	return Upload;
}

}
