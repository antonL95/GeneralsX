#include "MetalShaders.h"

#include "RetailShader/Msl.h"

#include <span>
#include <vector>

namespace Render::MetalShaders
{

const float MissingAttribute[4] = {0.0f, 0.0f, 0.0f, 1.0f};

namespace
{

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

MTLVertexFormat vertexFormat(AttributeFormat format)
{
	switch (format)
	{
	case AttributeFormat::Float1:
		return MTLVertexFormatFloat;
	case AttributeFormat::Float2:
		return MTLVertexFormatFloat2;
	case AttributeFormat::Float3:
		return MTLVertexFormatFloat3;
	case AttributeFormat::Float4:
		return MTLVertexFormatFloat4;
	case AttributeFormat::ColorBGRA8:
		return MTLVertexFormatUChar4Normalized_BGRA;
	case AttributeFormat::UByte4:
		return MTLVertexFormatUChar4;
	case AttributeFormat::UByte4Norm:
		return MTLVertexFormatUChar4Normalized;
	case AttributeFormat::Short2:
		return MTLVertexFormatShort2;
	case AttributeFormat::Short4:
		return MTLVertexFormatShort4;
	case AttributeFormat::Short2Norm:
		return MTLVertexFormatShort2Normalized;
	case AttributeFormat::Short4Norm:
		return MTLVertexFormatShort4Normalized;
	case AttributeFormat::Half2:
		return MTLVertexFormatHalf2;
	case AttributeFormat::Half4:
		return MTLVertexFormatHalf4;
	}
	return MTLVertexFormatInvalid;
}

MTLBlendFactor blendFactor(BlendFactor factor)
{
	switch (factor)
	{
	case BlendFactor::Zero:
		return MTLBlendFactorZero;
	case BlendFactor::One:
		return MTLBlendFactorOne;
	case BlendFactor::SourceColor:
		return MTLBlendFactorSourceColor;
	case BlendFactor::InverseSourceColor:
		return MTLBlendFactorOneMinusSourceColor;
	case BlendFactor::SourceAlpha:
		return MTLBlendFactorSourceAlpha;
	case BlendFactor::InverseSourceAlpha:
		return MTLBlendFactorOneMinusSourceAlpha;
	case BlendFactor::DestinationColor:
		return MTLBlendFactorDestinationColor;
	case BlendFactor::InverseDestinationColor:
		return MTLBlendFactorOneMinusDestinationColor;
	case BlendFactor::DestinationAlpha:
		return MTLBlendFactorDestinationAlpha;
	case BlendFactor::InverseDestinationAlpha:
		return MTLBlendFactorOneMinusDestinationAlpha;
	case BlendFactor::SourceAlphaSaturate:
		return MTLBlendFactorSourceAlphaSaturated;
	case BlendFactor::ConstantColor:
		return MTLBlendFactorBlendColor;
	case BlendFactor::InverseConstantColor:
		return MTLBlendFactorOneMinusBlendColor;
	}
	return MTLBlendFactorOne;
}

MTLBlendOperation blendOperation(BlendOperation operation)
{
	switch (operation)
	{
	case BlendOperation::Add:
		return MTLBlendOperationAdd;
	case BlendOperation::Subtract:
		return MTLBlendOperationSubtract;
	case BlendOperation::ReverseSubtract:
		return MTLBlendOperationReverseSubtract;
	case BlendOperation::Min:
		return MTLBlendOperationMin;
	case BlendOperation::Max:
		return MTLBlendOperationMax;
	}
	return MTLBlendOperationAdd;
}

MTLColorWriteMask writeMask(std::uint8_t mask)
{
	MTLColorWriteMask result = MTLColorWriteMaskNone;
	if (mask & ColorWriteRed)
		result |= MTLColorWriteMaskRed;
	if (mask & ColorWriteGreen)
		result |= MTLColorWriteMaskGreen;
	if (mask & ColorWriteBlue)
		result |= MTLColorWriteMaskBlue;
	if (mask & ColorWriteAlpha)
		result |= MTLColorWriteMaskAlpha;
	return result;
}

MTLCompareFunction compareFunction(CompareFunction compare)
{
	switch (compare)
	{
	case CompareFunction::Never:
		return MTLCompareFunctionNever;
	case CompareFunction::Less:
		return MTLCompareFunctionLess;
	case CompareFunction::Equal:
		return MTLCompareFunctionEqual;
	case CompareFunction::LessEqual:
		return MTLCompareFunctionLessEqual;
	case CompareFunction::Greater:
		return MTLCompareFunctionGreater;
	case CompareFunction::NotEqual:
		return MTLCompareFunctionNotEqual;
	case CompareFunction::GreaterEqual:
		return MTLCompareFunctionGreaterEqual;
	case CompareFunction::Always:
		return MTLCompareFunctionAlways;
	}
	return MTLCompareFunctionAlways;
}

MTLStencilOperation stencilOperation(StencilOperation operation)
{
	switch (operation)
	{
	case StencilOperation::Keep:
		return MTLStencilOperationKeep;
	case StencilOperation::Zero:
		return MTLStencilOperationZero;
	case StencilOperation::Replace:
		return MTLStencilOperationReplace;
	case StencilOperation::IncrementClamp:
		return MTLStencilOperationIncrementClamp;
	case StencilOperation::DecrementClamp:
		return MTLStencilOperationDecrementClamp;
	case StencilOperation::Invert:
		return MTLStencilOperationInvert;
	case StencilOperation::IncrementWrap:
		return MTLStencilOperationIncrementWrap;
	case StencilOperation::DecrementWrap:
		return MTLStencilOperationDecrementWrap;
	}
	return MTLStencilOperationKeep;
}

MTLStencilDescriptor *stencilFace(const StencilFace &face, std::uint8_t readMask, std::uint8_t writeMask)
{
	MTLStencilDescriptor *descriptor = [MTLStencilDescriptor new];
	descriptor.stencilCompareFunction = compareFunction(face.compare);
	descriptor.stencilFailureOperation = stencilOperation(face.fail);
	descriptor.depthFailureOperation = stencilOperation(face.depthFail);
	descriptor.depthStencilPassOperation = stencilOperation(face.pass);
	descriptor.readMask = readMask;
	descriptor.writeMask = writeMask;
	return descriptor;
}

MTLVertexDescriptor *vertexDescriptor(const VertexLayoutDesc &layout, id<MTLFunction> function, std::string *error)
{
	MTLVertexDescriptor *descriptor = [MTLVertexDescriptor vertexDescriptor];
	std::uint32_t present = 0;
	for (std::uint32_t i = 0; i < layout.attributeCount && i < MaxVertexAttributes; ++i)
	{
		const VertexAttribute &attribute = layout.attributes[i];
		if (attribute.location >= MaxVertexAttributes || attribute.stream >= layout.streamCount)
		{
			fail(error, "vertex attribute " + std::to_string(attribute.location) + " is outside the layout");
			return nil;
		}
		descriptor.attributes[attribute.location].format = vertexFormat(attribute.format);
		descriptor.attributes[attribute.location].offset = attribute.offset;
		descriptor.attributes[attribute.location].bufferIndex = StreamBufferBase + attribute.stream;
		present |= 1u << attribute.location;
	}
	for (std::uint32_t stream = 0; stream < layout.streamCount && stream < MaxVertexStreams; ++stream)
	{
		MTLVertexBufferLayoutDescriptor *buffer = descriptor.layouts[StreamBufferBase + stream];
		buffer.stride = layout.streams[stream].stride;
		buffer.stepFunction =
			layout.streams[stream].rate == StepRate::PerInstance ? MTLVertexStepFunctionPerInstance : MTLVertexStepFunctionPerVertex;
		buffer.stepRate = 1;
	}
	bool missing = false;
	for (MTLVertexAttribute *input in function.vertexAttributes)
	{
		if (!input.active || input.attributeIndex >= MaxVertexAttributes || (present & (1u << input.attributeIndex)))
			continue;
		descriptor.attributes[input.attributeIndex].format = MTLVertexFormatFloat4;
		descriptor.attributes[input.attributeIndex].offset = 0;
		descriptor.attributes[input.attributeIndex].bufferIndex = MissingAttributeBufferIndex;
		missing = true;
	}
	if (missing)
	{
		MTLVertexBufferLayoutDescriptor *buffer = descriptor.layouts[MissingAttributeBufferIndex];
		buffer.stride = sizeof(MissingAttribute);
		buffer.stepFunction = MTLVertexStepFunctionConstant;
		buffer.stepRate = 0;
	}
	return descriptor;
}

}

bool makeShader(id<MTLDevice> device, const ShaderDesc &desc, Shader &shader, std::string *error)
{
	if (desc.spirv == nullptr || desc.spirvWords == 0)
	{
		fail(error, "shader without SPIR-V");
		return false;
	}
	RetailShader::MslOptions contract;
	if (desc.stage == ShaderStage::Compute)
	{
		contract.compute = true;
		for (std::uint32_t binding = 0; binding <= ComputeStorageSlotCount; ++binding)
			contract.resources.push_back({0, binding, binding, false});
	}
	else
		contract = RetailShader::mslContract(desc.stage == ShaderStage::Pixel, desc.textureSlotMask);
	std::string message;
	const auto msl = RetailShader::mslFromSpirv(std::span<const std::uint32_t>(desc.spirv, desc.spirvWords),
		contract, message);
	if (!msl)
	{
		fail(error, "SPIR-V to MSL: " + message);
		return false;
	}
	@autoreleasepool
	{
		MTLCompileOptions *options = [MTLCompileOptions new];
		options.preserveInvariance = YES;
		options.mathMode = MTLMathModeSafe;
		NSError *failure = nil;
		Note_Creation("shader", desc.label ? desc.label : "");
		id<MTLLibrary> library = [device newLibraryWithSource:@(msl->text.c_str()) options:options error:&failure];
		if (library == nil)
		{
			fail(error, std::string("MSL compile: ") + (failure ? failure.localizedDescription.UTF8String : "unknown error"));
			return false;
		}
		id<MTLFunction> function = [library newFunctionWithName:@(msl->entry.c_str())];
		if (function == nil)
		{
			fail(error, "MSL entry " + msl->entry + " not found");
			return false;
		}
		if (desc.label)
			function.label = @(desc.label);
		shader.function = function;
		shader.stage = desc.stage;
	}
	return true;
}

id<MTLRenderPipelineState> makePipeline(id<MTLDevice> device, const PipelineDesc &desc, const Shader &vertex,
	const Shader *pixel, const VertexLayoutDesc &layout, const Targets &targets, std::string *error)
{
	if (vertex.stage != ShaderStage::Vertex || (pixel && pixel->stage != ShaderStage::Pixel))
	{
		fail(error, "pipeline shaders are in the wrong stages");
		return nil;
	}
	MTLRenderPipelineDescriptor *descriptor = [MTLRenderPipelineDescriptor new];
	descriptor.vertexFunction = vertex.function;
	descriptor.fragmentFunction = pixel ? pixel->function : nil;
	MTLVertexDescriptor *vertices = vertexDescriptor(layout, vertex.function, error);
	if (vertices == nil)
		return nil;
	descriptor.vertexDescriptor = vertices;
	for (std::uint32_t target = 0; target < desc.targets.colorCount && target < MaxColorTargets; ++target)
	{
		const ColorTargetBlend &blend = desc.blend[target];
		MTLRenderPipelineColorAttachmentDescriptor *attachment = descriptor.colorAttachments[target];
		attachment.pixelFormat = targets.color[target];
		attachment.writeMask = writeMask(blend.writeMask);
		attachment.blendingEnabled = blend.enabled;
		attachment.sourceRGBBlendFactor = blendFactor(blend.sourceColor);
		attachment.destinationRGBBlendFactor = blendFactor(blend.destinationColor);
		attachment.rgbBlendOperation = blendOperation(blend.colorOperation);
		attachment.sourceAlphaBlendFactor = blendFactor(blend.sourceAlpha);
		attachment.destinationAlphaBlendFactor = blendFactor(blend.destinationAlpha);
		attachment.alphaBlendOperation = blendOperation(blend.alphaOperation);
	}
	descriptor.depthAttachmentPixelFormat = targets.depth;
	descriptor.stencilAttachmentPixelFormat = targets.stencil;
	descriptor.rasterSampleCount = desc.targets.samples == 0 ? 1 : desc.targets.samples;
	descriptor.alphaToCoverageEnabled = desc.alphaToCoverage;
	if (desc.topology == Topology::PointList)
		descriptor.inputPrimitiveTopology = MTLPrimitiveTopologyClassPoint;
	else if (desc.topology == Topology::LineList || desc.topology == Topology::LineStrip)
		descriptor.inputPrimitiveTopology = MTLPrimitiveTopologyClassLine;
	else
		descriptor.inputPrimitiveTopology = MTLPrimitiveTopologyClassTriangle;
	if (desc.label)
		descriptor.label = @(desc.label);
	NSError *failure = nil;
	Note_Creation("pipe", desc.label ? desc.label : "");
	id<MTLRenderPipelineState> state = [device newRenderPipelineStateWithDescriptor:descriptor error:&failure];
	if (state == nil)
		fail(error, std::string("pipeline: ") + (failure ? failure.localizedDescription.UTF8String : "unknown error"));
	return state;
}

id<MTLDepthStencilState> makeDepthStencil(id<MTLDevice> device, const DepthStencilState &state, const Targets &targets)
{
	const bool depth = state.depthTest && targets.depth != MTLPixelFormatInvalid;
	MTLDepthStencilDescriptor *descriptor = [MTLDepthStencilDescriptor new];
	descriptor.depthCompareFunction = depth ? compareFunction(state.depthCompare) : MTLCompareFunctionAlways;
	descriptor.depthWriteEnabled = depth && state.depthWrite;
	if (state.stencilTest && targets.stencil != MTLPixelFormatInvalid)
	{
		descriptor.frontFaceStencil = stencilFace(state.front, state.stencilReadMask, state.stencilWriteMask);
		descriptor.backFaceStencil = stencilFace(state.back, state.stencilReadMask, state.stencilWriteMask);
	}
	return [device newDepthStencilStateWithDescriptor:descriptor];
}

MTLPrimitiveType primitiveFor(Topology topology)
{
	switch (topology)
	{
	case Topology::PointList:
		return MTLPrimitiveTypePoint;
	case Topology::LineList:
		return MTLPrimitiveTypeLine;
	case Topology::LineStrip:
		return MTLPrimitiveTypeLineStrip;
	case Topology::TriangleList:
	case Topology::TriangleFan:
		return MTLPrimitiveTypeTriangle;
	case Topology::TriangleStrip:
		return MTLPrimitiveTypeTriangleStrip;
	}
	return MTLPrimitiveTypeTriangle;
}

MTLCullMode cullFor(CullMode cull)
{
	switch (cull)
	{
	case CullMode::None:
		return MTLCullModeNone;
	case CullMode::Front:
		return MTLCullModeFront;
	case CullMode::Back:
		return MTLCullModeBack;
	}
	return MTLCullModeNone;
}

ShaderId ShaderSet::create(id<MTLDevice> device, const ShaderDesc &desc, std::string *error)
{
	const auto key = std::make_pair(spirvHash(desc.spirv, desc.spirv ? desc.spirvWords : 0), desc.stage);
	auto cached = m_functions.find(key);
	Shader shader;
	if (cached != m_functions.end())
	{
		shader.function = cached->second.first;
		shader.stage = desc.stage;
		++cached->second.second;
	}
	else
	{
		if (!makeShader(device, desc, shader, error))
			return {};
		m_functions.emplace(key, std::make_pair(shader.function, 1u));
	}
	const ShaderId id{m_next++};
	m_shaders.emplace(id.value, Entry{shader, key});
	return id;
}

void ShaderSet::release(ShaderId shader)
{
	const auto found = m_shaders.find(shader.value);
	if (found == m_shaders.end())
		return;
	const auto function = m_functions.find(found->second.key);
	if (function != m_functions.end() && --function->second.second == 0)
		m_functions.erase(function);
	m_shaders.erase(found);
}

const Shader *ShaderSet::find(ShaderId shader) const
{
	const auto found = m_shaders.find(shader.value);
	return found == m_shaders.end() ? nullptr : &found->second.shader;
}

}
