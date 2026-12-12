#pragma once

#include "RenderDevice.h"

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

namespace Render::VulkanShaders
{

constexpr std::uint32_t VertexUniformBinding = 0;
constexpr std::uint32_t PixelUniformBinding = 1;
constexpr std::uint32_t PixelTextureBinding = 2;
constexpr std::uint32_t VertexTextureBinding = 18;
constexpr std::uint32_t TextureSlotCount = 16;
constexpr std::uint32_t VertexInstanceBinding = 34;
constexpr std::uint32_t PixelInstanceBinding = 35;
constexpr std::uint32_t VertexStorageBinding = PixelInstanceBinding + 1;
constexpr std::uint32_t PixelStorageBinding = VertexStorageBinding + StorageSlotCount;
constexpr std::uint32_t BindingCount = PixelStorageBinding + StorageSlotCount;
static_assert(VertexInstanceBinding == VertexTextureBinding + TextureSlotCount);
constexpr std::uint32_t MissingAttributeBinding = MaxVertexStreams;
extern const float MissingAttribute[4];

enum class BindingKind : std::uint8_t
{
	Unused,
	Uniforms,
	InstanceUniforms,
	Storage,
	Texture2D,
	Cube,
	Volume
};

using BindingKinds = std::array<BindingKind, BindingCount>;

struct Shader
{
	VkShaderModule module = VK_NULL_HANDLE;
	ShaderStage stage = ShaderStage::Vertex;
	std::uint32_t inputs = 0;
	std::uint32_t integerInputs = 0;
	bool clipDistances = false;
	bool pointSize = false;
	BindingKinds bindings{};
};

struct Targets
{
	VkFormat color[MaxColorTargets] = {};
	VkFormat depth = VK_FORMAT_UNDEFINED;
	VkFormat stencil = VK_FORMAT_UNDEFINED;
};

struct PipelineFeatures
{
	bool depthClamp = false;
	bool fillModeNonSolid = false;
	bool clipDistances = false;
	bool defaultPointSize = false;
};

struct PipelineAudit
{
	Targets targets;
	VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineRasterizationStateCreateInfo raster{};
	VkPipelineMultisampleStateCreateInfo multisample{};
	VkPipelineDepthStencilStateCreateInfo depthStencil{};
	VkPipelineColorBlendAttachmentState blend{};
	std::array<VkVertexInputAttributeDescription, MaxVertexAttributes> attributes{};
	std::uint32_t attributeCount = 0;
};

struct SpirvInterface
{
	bool valid = false;
	std::uint32_t inputs = 0;
	std::uint32_t integerInputs = 0;
	bool clipDistances = false;
	bool pointSize = false;
	BindingKinds bindings{};
};

SpirvInterface Reflect(const std::uint32_t *words, std::size_t count);
VkFormat Vertex_Format(AttributeFormat format);
VkDescriptorSetLayout Make_Set_Layout(VkDevice device);
VkPipeline Make_Pipeline(VkDevice device, VkPipelineLayout layout, const PipelineDesc &desc, const Shader &vertex,
	const Shader *pixel, const VertexLayoutDesc &vertices, const Targets &targets, const PipelineFeatures &features,
	std::string *error, PipelineAudit *audit = nullptr);

class ShaderSet
{
public:
	ShaderId create(VkDevice device, const ShaderDesc &desc, bool clipDistances, std::string *error);
	void release(VkDevice device, ShaderId shader);
	void destroy(VkDevice device);
	const Shader *find(ShaderId shader) const;
	std::size_t size() const { return m_shaders.size(); }
	std::size_t modules() const { return m_modules.size(); }

private:
	struct Entry
	{
		Shader shader;
		std::pair<std::uint64_t, ShaderStage> key;
	};

	std::unordered_map<std::uint32_t, Entry> m_shaders;
	std::map<std::pair<std::uint64_t, ShaderStage>, std::pair<Shader, std::uint32_t>> m_modules;
	std::uint32_t m_next = 1;
};

}
