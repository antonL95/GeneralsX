#include "VulkanShaders.h"

#include <array>
#include <vector>

namespace Render::VulkanShaders
{

const float MissingAttribute[4] = {0.0f, 0.0f, 0.0f, 1.0f};

namespace
{

constexpr std::uint32_t SpirvMagic = 0x07230203u;
constexpr std::uint32_t OpCapability = 17;
constexpr std::uint32_t OpTypeInt = 21;
constexpr std::uint32_t OpTypeFloat = 22;
constexpr std::uint32_t OpTypeVector = 23;
constexpr std::uint32_t OpTypeImage = 25;
constexpr std::uint32_t OpTypeSampledImage = 27;
constexpr std::uint32_t OpTypeStruct = 30;
constexpr std::uint32_t OpTypePointer = 32;
constexpr std::uint32_t OpConstant = 43;
constexpr std::uint32_t OpVariable = 59;
constexpr std::uint32_t OpAccessChain = 65;
constexpr std::uint32_t OpInBoundsAccessChain = 66;
constexpr std::uint32_t OpStore = 62;
constexpr std::uint32_t OpMemberDecorate = 72;
constexpr std::uint32_t BuiltInPointSize = 1;
constexpr std::uint32_t OpDecorate = 71;
constexpr std::uint32_t DecorationBuiltIn = 11;
constexpr std::uint32_t DecorationBufferBlock = 3;
constexpr std::uint32_t DecorationLocation = 30;
constexpr std::uint32_t DecorationBinding = 33;
constexpr std::uint32_t Dim2D = 1;
constexpr std::uint32_t Dim3D = 2;
constexpr std::uint32_t DimCube = 3;
constexpr std::uint32_t CapabilityClipDistance = 32;
constexpr std::uint32_t StorageClassUniformConstant = 0;
constexpr std::uint32_t StorageClassInput = 1;
constexpr std::uint32_t StorageClassUniform = 2;
constexpr std::uint32_t StorageClassOutput = 3;
constexpr std::uint32_t StorageClassStorageBuffer = 12;

void fail(std::string *error, const std::string &message)
{
	if (error)
		*error = message;
}

std::uint64_t spirvHash(const std::uint32_t *words, std::size_t count)
{
	std::uint64_t hash = 0xcbf29ce484222325ull;
	for (std::size_t i = 0; i < count; ++i)
		for (unsigned byte = 0; byte < 4; ++byte)
			hash = (hash ^ ((words[i] >> (byte * 8)) & 0xffu)) * 0x100000001b3ull;
	return hash;
}

struct AccessChain
{
	std::uint32_t result = 0;
	std::uint32_t base = 0;
	std::uint32_t firstIndex = 0;
};

BindingKind imageKind(std::uint32_t dim)
{
	switch (dim)
	{
	case Dim2D:
		return BindingKind::Texture2D;
	case Dim3D:
		return BindingKind::Volume;
	case DimCube:
		return BindingKind::Cube;
	}
	return BindingKind::Unused;
}

VkBlendFactor blendFactor(BlendFactor factor)
{
	switch (factor)
	{
	case BlendFactor::Zero:
		return VK_BLEND_FACTOR_ZERO;
	case BlendFactor::One:
		return VK_BLEND_FACTOR_ONE;
	case BlendFactor::SourceColor:
		return VK_BLEND_FACTOR_SRC_COLOR;
	case BlendFactor::InverseSourceColor:
		return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
	case BlendFactor::SourceAlpha:
		return VK_BLEND_FACTOR_SRC_ALPHA;
	case BlendFactor::InverseSourceAlpha:
		return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	case BlendFactor::DestinationColor:
		return VK_BLEND_FACTOR_DST_COLOR;
	case BlendFactor::InverseDestinationColor:
		return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
	case BlendFactor::DestinationAlpha:
		return VK_BLEND_FACTOR_DST_ALPHA;
	case BlendFactor::InverseDestinationAlpha:
		return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
	case BlendFactor::SourceAlphaSaturate:
		return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
	case BlendFactor::ConstantColor:
		return VK_BLEND_FACTOR_CONSTANT_COLOR;
	case BlendFactor::InverseConstantColor:
		return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
	}
	return VK_BLEND_FACTOR_ONE;
}

VkBlendOp blendOperation(BlendOperation operation)
{
	switch (operation)
	{
	case BlendOperation::Add:
		return VK_BLEND_OP_ADD;
	case BlendOperation::Subtract:
		return VK_BLEND_OP_SUBTRACT;
	case BlendOperation::ReverseSubtract:
		return VK_BLEND_OP_REVERSE_SUBTRACT;
	case BlendOperation::Min:
		return VK_BLEND_OP_MIN;
	case BlendOperation::Max:
		return VK_BLEND_OP_MAX;
	}
	return VK_BLEND_OP_ADD;
}

VkColorComponentFlags writeMask(std::uint8_t mask)
{
	VkColorComponentFlags result = 0;
	if (mask & ColorWriteRed)
		result |= VK_COLOR_COMPONENT_R_BIT;
	if (mask & ColorWriteGreen)
		result |= VK_COLOR_COMPONENT_G_BIT;
	if (mask & ColorWriteBlue)
		result |= VK_COLOR_COMPONENT_B_BIT;
	if (mask & ColorWriteAlpha)
		result |= VK_COLOR_COMPONENT_A_BIT;
	return result;
}

VkCompareOp compareOperation(CompareFunction compare)
{
	switch (compare)
	{
	case CompareFunction::Never:
		return VK_COMPARE_OP_NEVER;
	case CompareFunction::Less:
		return VK_COMPARE_OP_LESS;
	case CompareFunction::Equal:
		return VK_COMPARE_OP_EQUAL;
	case CompareFunction::LessEqual:
		return VK_COMPARE_OP_LESS_OR_EQUAL;
	case CompareFunction::Greater:
		return VK_COMPARE_OP_GREATER;
	case CompareFunction::NotEqual:
		return VK_COMPARE_OP_NOT_EQUAL;
	case CompareFunction::GreaterEqual:
		return VK_COMPARE_OP_GREATER_OR_EQUAL;
	case CompareFunction::Always:
		return VK_COMPARE_OP_ALWAYS;
	}
	return VK_COMPARE_OP_ALWAYS;
}

VkStencilOp stencilOperation(StencilOperation operation)
{
	switch (operation)
	{
	case StencilOperation::Keep:
		return VK_STENCIL_OP_KEEP;
	case StencilOperation::Zero:
		return VK_STENCIL_OP_ZERO;
	case StencilOperation::Replace:
		return VK_STENCIL_OP_REPLACE;
	case StencilOperation::IncrementClamp:
		return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
	case StencilOperation::DecrementClamp:
		return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
	case StencilOperation::Invert:
		return VK_STENCIL_OP_INVERT;
	case StencilOperation::IncrementWrap:
		return VK_STENCIL_OP_INCREMENT_AND_WRAP;
	case StencilOperation::DecrementWrap:
		return VK_STENCIL_OP_DECREMENT_AND_WRAP;
	}
	return VK_STENCIL_OP_KEEP;
}

VkStencilOpState stencilFace(const StencilFace &face, std::uint8_t readMask, std::uint8_t writeMask)
{
	VkStencilOpState state{};
	state.failOp = stencilOperation(face.fail);
	state.passOp = stencilOperation(face.pass);
	state.depthFailOp = stencilOperation(face.depthFail);
	state.compareOp = compareOperation(face.compare);
	state.compareMask = readMask;
	state.writeMask = writeMask;
	return state;
}

VkPrimitiveTopology topologyFor(Topology topology)
{
	switch (topology)
	{
	case Topology::PointList:
		return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
	case Topology::LineList:
		return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
	case Topology::LineStrip:
		return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
	case Topology::TriangleList:
		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	case Topology::TriangleStrip:
		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
	case Topology::TriangleFan:
		return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
	}
	return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
}

VkCullModeFlags cullFor(CullMode cull)
{
	switch (cull)
	{
	case CullMode::None:
		return VK_CULL_MODE_NONE;
	case CullMode::Front:
		return VK_CULL_MODE_FRONT_BIT;
	case CullMode::Back:
		return VK_CULL_MODE_BACK_BIT;
	}
	return VK_CULL_MODE_NONE;
}

VkSampleCountFlagBits sampleCount(std::uint32_t samples)
{
	switch (samples)
	{
	case 2:
		return VK_SAMPLE_COUNT_2_BIT;
	case 4:
		return VK_SAMPLE_COUNT_4_BIT;
	case 8:
		return VK_SAMPLE_COUNT_8_BIT;
	case 16:
		return VK_SAMPLE_COUNT_16_BIT;
	}
	return VK_SAMPLE_COUNT_1_BIT;
}

}

SpirvInterface Reflect(const std::uint32_t *words, std::size_t count)
{
	SpirvInterface result;
	if (words == nullptr || count < 5 || words[0] != SpirvMagic)
		return result;
	const std::uint32_t bound = words[3];
	if (bound == 0 || bound > (1u << 22))
		return result;
	std::vector<std::uint32_t> location(bound, ~0u);
	std::vector<std::uint8_t> builtIn(bound, 0);
	std::vector<std::uint32_t> pointee(bound, 0);
	std::vector<std::uint8_t> scalarKind(bound, 0);
	std::vector<std::uint32_t> binding(bound, ~0u);
	std::vector<BindingKind> resourceKind(bound, BindingKind::Unused);
	std::vector<bool> bufferBlock(bound);
	std::vector<bool> storageBuffer(bound);
	std::vector<std::uint32_t> inputs;
	std::vector<std::uint32_t> resources;
	std::vector<std::uint32_t> constant(bound, ~0u);
	std::vector<std::uint32_t> pointSizeMember(bound, ~0u);
	std::vector<std::uint8_t> pointSizeTarget(bound, 0);
	std::vector<std::uint8_t> stored(bound, 0);
	std::vector<std::uint32_t> outputs;
	std::vector<AccessChain> chains;
	std::size_t at = 5;
	while (at < count)
	{
		const std::uint32_t length = words[at] >> 16;
		const std::uint32_t opcode = words[at] & 0xffffu;
		if (length == 0 || at + length > count)
			return result;
		const std::uint32_t *operand = words + at + 1;
		if (opcode == OpCapability && length >= 2 && operand[0] == CapabilityClipDistance)
			result.clipDistances = true;
		else if (opcode == OpDecorate && length >= 3 && operand[0] < bound)
		{
			if (operand[1] == DecorationBufferBlock)
				bufferBlock[operand[0]] = true;
			else if (length < 4)
			{
				at += length;
				continue;
			}
			else if (operand[1] == DecorationLocation)
				location[operand[0]] = operand[2];
			else if (operand[1] == DecorationBuiltIn)
			{
				builtIn[operand[0]] = 1;
				if (operand[2] == BuiltInPointSize)
					pointSizeTarget[operand[0]] = 1;
			}
			else if (operand[1] == DecorationBinding)
				binding[operand[0]] = operand[2];
		}
		else if (opcode == OpMemberDecorate && length >= 5 && operand[0] < bound && operand[2] == DecorationBuiltIn &&
			operand[3] == BuiltInPointSize)
			pointSizeMember[operand[0]] = operand[1];
		else if (opcode == OpConstant && length >= 4 && operand[1] < bound)
			constant[operand[1]] = operand[2];
		else if ((opcode == OpAccessChain || opcode == OpInBoundsAccessChain) && length >= 5 && operand[1] < bound &&
			operand[2] < bound && operand[3] < bound)
			chains.push_back({operand[1], operand[2], operand[3]});
		else if (opcode == OpStore && length >= 3 && operand[0] < bound)
			stored[operand[0]] = 1;
		else if (opcode == OpTypeImage && length >= 4 && operand[0] < bound)
			resourceKind[operand[0]] = imageKind(operand[2]);
		else if (opcode == OpTypeSampledImage && length >= 3 && operand[0] < bound && operand[1] < bound)
			resourceKind[operand[0]] = resourceKind[operand[1]];
		else if (opcode == OpTypeStruct && length >= 2 && operand[0] < bound)
			resourceKind[operand[0]] = BindingKind::Uniforms;
		else if ((opcode == OpTypeFloat || opcode == OpTypeInt) && length >= 3 && operand[0] < bound)
			scalarKind[operand[0]] = opcode == OpTypeFloat ? 1 : 2;
		else if (opcode == OpTypeVector && length >= 4 && operand[0] < bound && operand[1] < bound)
			scalarKind[operand[0]] = scalarKind[operand[1]];
		else if (opcode == OpTypePointer && length >= 4 && operand[0] < bound)
			pointee[operand[0]] = operand[2];
		else if (opcode == OpVariable && length >= 4 && operand[1] < bound && operand[2] == StorageClassInput)
		{
			inputs.push_back(operand[1]);
			if (operand[0] < bound)
				pointee[operand[1]] = pointee[operand[0]];
		}
		else if (opcode == OpVariable && length >= 4 && operand[1] < bound && operand[0] < bound &&
			operand[2] == StorageClassOutput)
		{
			outputs.push_back(operand[1]);
			pointee[operand[1]] = pointee[operand[0]];
		}
		else if (opcode == OpVariable && length >= 4 && operand[1] < bound && operand[0] < bound &&
			(operand[2] == StorageClassUniformConstant || operand[2] == StorageClassUniform ||
				operand[2] == StorageClassStorageBuffer))
		{
			resources.push_back(operand[1]);
			pointee[operand[1]] = pointee[operand[0]];
			storageBuffer[operand[1]] = operand[2] == StorageClassStorageBuffer;
		}
		at += length;
	}
	for (const std::uint32_t input : inputs)
	{
		if (builtIn[input] || location[input] >= MaxVertexAttributes)
			continue;
		const std::uint32_t type = pointee[input];
		if (type < bound && scalarKind[type] == 2)
			result.integerInputs |= 1u << location[input];
		else
			result.inputs |= 1u << location[input];
	}
	for (const std::uint32_t output : outputs)
	{
		if (pointSizeTarget[output] && stored[output])
			result.pointSize = true;
		const std::uint32_t type = pointee[output];
		if (type >= bound || pointSizeMember[type] == ~0u)
			continue;
		for (const AccessChain &chain : chains)
			if (chain.base == output && constant[chain.firstIndex] == pointSizeMember[type] && stored[chain.result])
				result.pointSize = true;
	}
	for (const std::uint32_t resource : resources)
	{
		const std::uint32_t type = pointee[resource];
		if (binding[resource] >= BindingCount || type >= bound || resourceKind[type] == BindingKind::Unused)
			return result;
		BindingKind kind = resourceKind[type];
		const bool instance = binding[resource] == VertexInstanceBinding || binding[resource] == PixelInstanceBinding;
		if (bufferBlock[type] || storageBuffer[resource])
			kind = BindingKind::Storage;
		else if (instance && kind == BindingKind::Uniforms)
			kind = BindingKind::InstanceUniforms;
		result.bindings[binding[resource]] = kind;
	}
	result.valid = true;
	return result;
}

VkFormat Vertex_Format(AttributeFormat format)
{
	switch (format)
	{
	case AttributeFormat::Float1:
		return VK_FORMAT_R32_SFLOAT;
	case AttributeFormat::Float2:
		return VK_FORMAT_R32G32_SFLOAT;
	case AttributeFormat::Float3:
		return VK_FORMAT_R32G32B32_SFLOAT;
	case AttributeFormat::Float4:
		return VK_FORMAT_R32G32B32A32_SFLOAT;
	case AttributeFormat::ColorBGRA8:
		return VK_FORMAT_B8G8R8A8_UNORM;
	case AttributeFormat::UByte4:
		return VK_FORMAT_R8G8B8A8_USCALED;
	case AttributeFormat::UByte4Norm:
		return VK_FORMAT_R8G8B8A8_UNORM;
	case AttributeFormat::Short2:
		return VK_FORMAT_R16G16_SSCALED;
	case AttributeFormat::Short4:
		return VK_FORMAT_R16G16B16A16_SSCALED;
	case AttributeFormat::Short2Norm:
		return VK_FORMAT_R16G16_SNORM;
	case AttributeFormat::Short4Norm:
		return VK_FORMAT_R16G16B16A16_SNORM;
	case AttributeFormat::Half2:
		return VK_FORMAT_R16G16_SFLOAT;
	case AttributeFormat::Half4:
		return VK_FORMAT_R16G16B16A16_SFLOAT;
	}
	return VK_FORMAT_UNDEFINED;
}

VkDescriptorSetLayout Make_Set_Layout(VkDevice device)
{
	std::array<VkDescriptorSetLayoutBinding, BindingCount> bindings{};
	for (std::uint32_t i = 0; i < BindingCount; ++i)
	{
		VkDescriptorSetLayoutBinding &binding = bindings[i];
		binding.binding = i;
		binding.descriptorCount = 1;
		const bool vertexBlock = i == VertexUniformBinding || i == VertexInstanceBinding;
		if (i >= VertexStorageBinding)
		{
			binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			binding.stageFlags = i < PixelStorageBinding ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
		}
		else if (vertexBlock || i == PixelUniformBinding || i == PixelInstanceBinding)
		{
			binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			binding.stageFlags = vertexBlock ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
		}
		else
		{
			binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			binding.stageFlags = i >= VertexTextureBinding ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
		}
	}
	VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	info.bindingCount = BindingCount;
	info.pBindings = bindings.data();
	VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	if (vkCreateDescriptorSetLayout(device, &info, nullptr, &layout) != VK_SUCCESS)
		return VK_NULL_HANDLE;
	return layout;
}

VkPipeline Make_Pipeline(VkDevice device, VkPipelineLayout layout, const PipelineDesc &desc, const Shader &vertex,
	const Shader *pixel, const VertexLayoutDesc &vertices, const Targets &targets, const PipelineFeatures &features,
	std::string *error, PipelineAudit *audit)
{
	if (vertex.stage != ShaderStage::Vertex || (pixel && pixel->stage != ShaderStage::Pixel))
	{
		fail(error, "pipeline shaders are in the wrong stages");
		return VK_NULL_HANDLE;
	}
	if (desc.topology == Topology::PointList && !vertex.pointSize && !features.defaultPointSize)
	{
		fail(error, "points from a shader that does not write PointSize need maintenance5, which the device lacks");
		return VK_NULL_HANDLE;
	}
	if (desc.raster.fill == FillMode::Wireframe && !features.fillModeNonSolid)
	{
		fail(error, "wireframe needs fillModeNonSolid, which the device lacks");
		return VK_NULL_HANDLE;
	}
	std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
	stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertex.module;
	stages[0].pName = "main";
	if (pixel)
	{
		stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
		stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stages[1].module = pixel->module;
		stages[1].pName = "main";
	}

	std::array<VkVertexInputAttributeDescription, MaxVertexAttributes> attributes{};
	std::array<VkVertexInputBindingDescription, MaxVertexStreams + 1> bindings{};
	std::uint32_t attributeCount = 0;
	std::uint32_t bindingCount = 0;
	std::uint32_t present = 0;
	for (std::uint32_t i = 0; i < vertices.attributeCount && i < MaxVertexAttributes; ++i)
	{
		const VertexAttribute &attribute = vertices.attributes[i];
		if (attribute.location >= MaxVertexAttributes || attribute.stream >= vertices.streamCount ||
			(present & (1u << attribute.location)))
		{
			fail(error, "vertex attribute " + std::to_string(attribute.location) + " is outside the layout");
			return VK_NULL_HANDLE;
		}
		present |= 1u << attribute.location;
		if (!((vertex.inputs | vertex.integerInputs) & (1u << attribute.location)))
			continue;
		attributes[attributeCount++] = {attribute.location, attribute.stream, Vertex_Format(attribute.format), attribute.offset};
	}
	for (std::uint32_t stream = 0; stream < vertices.streamCount && stream < MaxVertexStreams; ++stream)
		bindings[bindingCount++] = {stream, vertices.streams[stream].stride,
			vertices.streams[stream].rate == StepRate::PerInstance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX};
	if (vertex.integerInputs & ~present)
	{
		fail(error, "the vertex shader reads an integer input the layout does not feed");
		return VK_NULL_HANDLE;
	}
	const std::uint32_t missing = vertex.inputs & ~present;
	if (missing)
	{
		bindings[bindingCount++] = {MissingAttributeBinding, 0, VK_VERTEX_INPUT_RATE_VERTEX};
		for (std::uint32_t location = 0; location < MaxVertexAttributes; ++location)
			if (missing & (1u << location))
				attributes[attributeCount++] = {location, MissingAttributeBinding, VK_FORMAT_R32G32B32A32_SFLOAT, 0};
	}
	VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vertexInput.vertexBindingDescriptionCount = bindingCount;
	vertexInput.pVertexBindingDescriptions = bindings.data();
	vertexInput.vertexAttributeDescriptionCount = attributeCount;
	vertexInput.pVertexAttributeDescriptions = attributes.data();

	VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	assembly.topology = topologyFor(desc.topology);

	VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	viewport.viewportCount = 1;
	viewport.scissorCount = 1;

	VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	raster.depthClampEnable = !desc.raster.depthClip && features.depthClamp ? VK_TRUE : VK_FALSE;
	raster.polygonMode = desc.raster.fill == FillMode::Wireframe ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
	raster.cullMode = cullFor(desc.raster.cull);
	raster.frontFace =
		desc.raster.frontFace == FrontFace::Clockwise ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
	raster.depthBiasEnable = desc.raster.depthBias ? VK_TRUE : VK_FALSE;
	raster.lineWidth = 1.0f;

	VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	multisample.rasterizationSamples = sampleCount(desc.targets.samples);
	multisample.alphaToCoverageEnable = desc.alphaToCoverage ? VK_TRUE : VK_FALSE;

	const bool hasDepth = targets.depth != VK_FORMAT_UNDEFINED;
	const bool hasStencil = targets.stencil != VK_FORMAT_UNDEFINED;
	VkPipelineDepthStencilStateCreateInfo depthStencil{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	depthStencil.depthTestEnable = hasDepth && desc.depthStencil.depthTest ? VK_TRUE : VK_FALSE;
	depthStencil.depthWriteEnable = hasDepth && desc.depthStencil.depthTest && desc.depthStencil.depthWrite ? VK_TRUE : VK_FALSE;
	depthStencil.depthCompareOp = compareOperation(desc.depthStencil.depthCompare);
	depthStencil.stencilTestEnable = hasStencil && desc.depthStencil.stencilTest ? VK_TRUE : VK_FALSE;
	depthStencil.front =
		stencilFace(desc.depthStencil.front, desc.depthStencil.stencilReadMask, desc.depthStencil.stencilWriteMask);
	depthStencil.back =
		stencilFace(desc.depthStencil.back, desc.depthStencil.stencilReadMask, desc.depthStencil.stencilWriteMask);

	const std::uint32_t colorCount = desc.targets.colorCount < MaxColorTargets ? desc.targets.colorCount : MaxColorTargets;
	std::array<VkPipelineColorBlendAttachmentState, MaxColorTargets> blends{};
	for (std::uint32_t target = 0; target < colorCount; ++target)
	{
		const ColorTargetBlend &blend = desc.blend[target];
		VkPipelineColorBlendAttachmentState &state = blends[target];
		state.blendEnable = blend.enabled ? VK_TRUE : VK_FALSE;
		state.srcColorBlendFactor = blendFactor(blend.sourceColor);
		state.dstColorBlendFactor = blendFactor(blend.destinationColor);
		state.colorBlendOp = blendOperation(blend.colorOperation);
		state.srcAlphaBlendFactor = blendFactor(blend.sourceAlpha);
		state.dstAlphaBlendFactor = blendFactor(blend.destinationAlpha);
		state.alphaBlendOp = blendOperation(blend.alphaOperation);
		state.colorWriteMask = writeMask(blend.writeMask);
	}
	VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	blend.attachmentCount = colorCount;
	blend.pAttachments = blends.data();

	const std::array<VkDynamicState, 5> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_DEPTH_BIAS, VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_BLEND_CONSTANTS};
	VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
	dynamic.dynamicStateCount = std::uint32_t(dynamicStates.size());
	dynamic.pDynamicStates = dynamicStates.data();

	VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
	rendering.colorAttachmentCount = colorCount;
	rendering.pColorAttachmentFormats = targets.color;
	rendering.depthAttachmentFormat = targets.depth;
	rendering.stencilAttachmentFormat = targets.stencil;

	VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	info.pNext = &rendering;
	info.stageCount = pixel ? 2 : 1;
	info.pStages = stages.data();
	info.pVertexInputState = &vertexInput;
	info.pInputAssemblyState = &assembly;
	info.pViewportState = &viewport;
	info.pRasterizationState = &raster;
	info.pMultisampleState = &multisample;
	info.pDepthStencilState = &depthStencil;
	info.pColorBlendState = &blend;
	info.pDynamicState = &dynamic;
	info.layout = layout;
	VkPipeline pipeline = VK_NULL_HANDLE;
	Note_Creation("pipe", desc.label ? desc.label : "");
	const VkResult result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
	if (result != VK_SUCCESS)
	{
		fail(error, "vkCreateGraphicsPipelines failed with " + std::to_string(int(result)));
		return VK_NULL_HANDLE;
	}
	if (audit)
		*audit = {targets, assembly.topology, raster, multisample, depthStencil, blends[0], attributes, attributeCount};
	return pipeline;
}

ShaderId ShaderSet::create(VkDevice device, const ShaderDesc &desc, bool clipDistances, std::string *error)
{
	if (desc.spirv == nullptr || desc.spirvWords == 0)
	{
		fail(error, "shader without SPIR-V");
		return {};
	}
	const auto key = std::make_pair(spirvHash(desc.spirv, desc.spirvWords), desc.stage);
	auto cached = m_modules.find(key);
	Shader shader;
	if (cached != m_modules.end())
		shader = cached->second.first;
	else
	{
		const SpirvInterface reflected = Reflect(desc.spirv, desc.spirvWords);
		if (!reflected.valid)
		{
			fail(error, "SPIR-V that does not parse");
			return {};
		}
		for (std::uint32_t binding = 0; binding < BindingCount; ++binding)
		{
			const BindingKind kind = reflected.bindings[binding];
			if (kind == BindingKind::Unused)
				continue;
			if (desc.stage == ShaderStage::Compute)
			{
				if ((binding == 0 && kind == BindingKind::Uniforms) ||
					(binding > 0 && binding <= ComputeStorageSlotCount && kind == BindingKind::Storage))
					continue;
				fail(error, "the compute shader uses binding " + std::to_string(binding) + " outside its layout");
				return {};
			}
			const bool vertexStage = desc.stage == ShaderStage::Vertex;
			const bool uniforms = binding == (vertexStage ? VertexUniformBinding : PixelUniformBinding);
			const std::uint32_t firstTexture = vertexStage ? VertexTextureBinding : PixelTextureBinding;
			const bool textures = binding >= firstTexture && binding < firstTexture + TextureSlotCount;
			const bool instance = binding == (vertexStage ? VertexInstanceBinding : PixelInstanceBinding);
			const std::uint32_t firstStorage = vertexStage ? VertexStorageBinding : PixelStorageBinding;
			const bool storage = binding >= firstStorage && binding < firstStorage + StorageSlotCount;
			if (uniforms != (kind == BindingKind::Uniforms) || instance != (kind == BindingKind::InstanceUniforms) ||
				storage != (kind == BindingKind::Storage) || (!uniforms && !instance && !textures && !storage))
			{
				fail(error, "the shader uses binding " + std::to_string(binding) + " outside its stage's layout");
				return {};
			}
		}
		if (reflected.clipDistances && !clipDistances)
		{
			fail(error, "the shader writes clip distances, which the device does not offer");
			return {};
		}
		VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		info.codeSize = desc.spirvWords * sizeof(std::uint32_t);
		info.pCode = desc.spirv;
		Note_Creation("shader", desc.label ? desc.label : "");
		const VkResult result = vkCreateShaderModule(device, &info, nullptr, &shader.module);
		if (result != VK_SUCCESS)
		{
			fail(error, "vkCreateShaderModule failed with " + std::to_string(int(result)));
			return {};
		}
		shader.stage = desc.stage;
		shader.inputs = desc.stage == ShaderStage::Vertex ? reflected.inputs : 0;
		shader.integerInputs = desc.stage == ShaderStage::Vertex ? reflected.integerInputs : 0;
		shader.clipDistances = reflected.clipDistances;
		shader.pointSize = reflected.pointSize;
		shader.bindings = reflected.bindings;
		m_modules.emplace(key, std::make_pair(shader, 0u));
		cached = m_modules.find(key);
	}
	std::uint32_t sampledSlots = 0;
	const std::uint32_t firstTexture = desc.stage == ShaderStage::Vertex ? VertexTextureBinding : PixelTextureBinding;
	for (std::uint32_t slot = 0; slot < TextureSlotCount; ++slot)
		if (shader.bindings[firstTexture + slot] != BindingKind::Unused)
			sampledSlots |= 1u << slot;
	if (desc.textureSlotMask != 0 && (sampledSlots & ~desc.textureSlotMask) != 0)
	{
		if (cached->second.second == 0)
		{
			vkDestroyShaderModule(device, shader.module, nullptr);
			m_modules.erase(cached);
		}
		fail(error, "the shader samples texture slots " + std::to_string(sampledSlots) + " outside its interface's slots " +
			std::to_string(desc.textureSlotMask));
		return {};
	}
	++cached->second.second;
	const ShaderId id{m_next++};
	m_shaders.emplace(id.value, Entry{shader, key});
	return id;
}

void ShaderSet::release(VkDevice device, ShaderId shader)
{
	const auto found = m_shaders.find(shader.value);
	if (found == m_shaders.end())
		return;
	const auto module = m_modules.find(found->second.key);
	if (module != m_modules.end() && --module->second.second == 0)
	{
		vkDestroyShaderModule(device, module->second.first.module, nullptr);
		m_modules.erase(module);
	}
	m_shaders.erase(found);
}

void ShaderSet::destroy(VkDevice device)
{
	for (auto &module : m_modules)
		vkDestroyShaderModule(device, module.second.first.module, nullptr);
	m_modules.clear();
	m_shaders.clear();
}

const Shader *ShaderSet::find(ShaderId shader) const
{
	const auto found = m_shaders.find(shader.value);
	return found == m_shaders.end() ? nullptr : &found->second.shader;
}

}
