#include "RenderBonePalettes.h"

#include "htree.h"

#include <cstring>

namespace Render
{

std::optional<std::uint32_t> BonePalettes::Add(const HTreeClass &tree)
{
	const int count = tree.Num_Pivots();
	if (count <= 0)
		return std::nullopt;
	if (const auto found = Find(&tree, tree.Pose_Revision()))
		return found;
	Scratch.resize(count);
	for (int bone = 0; bone < count; ++bone)
	{
		const auto &matrix = tree.Get_Transform(bone);
		for (int row = 0; row < 3; ++row)
			std::memcpy(Scratch[bone].data() + row * 4, &matrix[row][0], 4 * sizeof(float));
	}
	return Add(&tree, tree.Pose_Revision(), Scratch);
}

}
