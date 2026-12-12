#pragma once

#include "RenderDevice.h"

#include <array>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

class HTreeClass;

namespace Render
{

class BonePalettes
{
public:
	using BoneRows = std::array<float, 12>;

	explicit BonePalettes(Device &device) : Layer(device) {}
	void Begin_Frame(std::uint64_t frame);
	std::optional<std::uint32_t> Add(const HTreeClass &tree);
	std::optional<std::uint32_t> Find(const void *tree, std::uint64_t revision) const;
	std::optional<std::uint32_t> Add(const void *tree, std::uint64_t revision, std::span<const BoneRows> rows);
	StorageBinding Binding() const;
	std::span<const BoneRows> Rows() const { return Poses; }

private:
	struct Palette
	{
		std::uint32_t first;
		std::size_t count;
		std::uint64_t revision;
	};

	Device &Layer;
	std::optional<std::uint64_t> Frame;
	std::vector<BoneRows> Poses;
	std::vector<BoneRows> Scratch;
	std::unordered_map<const void *, Palette> Latest;
	mutable StorageBinding Upload;
};

}
