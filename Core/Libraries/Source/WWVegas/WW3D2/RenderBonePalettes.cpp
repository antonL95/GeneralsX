#include "RenderBonePalettes.h"

#include "htree.h"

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

std::optional<std::uint32_t> BonePalettes::Add(const HTreeClass &tree)
{
	if (tree.Num_Pivots() <= 0)
		return std::nullopt;
	Scratch.resize(tree.Num_Pivots());
	for (int bone = 0; bone < tree.Num_Pivots(); ++bone)
	{
		const auto &matrix = tree.Get_Transform(bone);
		for (int row = 0; row < 3; ++row)
			std::memcpy(Scratch[bone].data() + row * 4, &matrix[row][0], 4 * sizeof(float));
	}
	return Add(&tree, Scratch);
}

std::optional<std::uint32_t> BonePalettes::Add(const void *tree, std::span<const BoneRows> rows)
{
	if (!Frame || rows.empty() || rows.size() > UINT32_MAX / sizeof(BoneRows) - Poses.size())
		return std::nullopt;
	const auto found = Latest.find(tree);
	if (found != Latest.end() && found->second.count == rows.size() &&
		std::memcmp(Poses.data() + found->second.first, rows.data(), rows.size_bytes()) == 0)
		return found->second.first;

	const auto first = static_cast<std::uint32_t>(Poses.size());
	Poses.insert(Poses.end(), rows.begin(), rows.end());
	Latest.insert_or_assign(tree, Palette{first, rows.size()});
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
