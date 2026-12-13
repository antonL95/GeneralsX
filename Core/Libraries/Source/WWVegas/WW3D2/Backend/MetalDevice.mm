#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "RenderDevice.h"
#include "MetalShaders.h"
#include "RenderDrawRecording.h"
#include "RenderTransientChunks.h"
#include "RetailShader/Translator.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Render
{
namespace
{
constexpr std::uint32_t BackbufferTextureValue = 1;
constexpr NSUInteger VertexUniformBufferIndex = 1;
constexpr NSUInteger PixelUniformBufferIndex = 0;
constexpr NSUInteger VertexInstanceBufferIndex = RetailShader::mslVertexInstanceBuffer;
constexpr NSUInteger PixelInstanceBufferIndex = RetailShader::mslPixelInstanceBuffer;
constexpr NSUInteger VertexStreamBufferBase = 16;
constexpr NSUInteger PresentRampEntries = 256;

const char *const PresentSource = R"(
#include <metal_stdlib>
using namespace metal;

struct PresentOut
{
	float4 position [[position]];
	float2 uv;
};

vertex PresentOut presentVertex(uint id [[vertex_id]])
{
	const float2 uv = float2((id << 1) & 2, id & 2);
	PresentOut out;
	out.position = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
	out.uv = uv;
	return out;
}

fragment float4 presentFragment(PresentOut in [[stage_in]], texture2d<float> source [[texture(0)]],
	sampler sourceSampler [[sampler(0)]], texture2d<float> ramp [[texture(1)]], sampler rampSampler [[sampler(1)]],
	constant uint &useRamp [[buffer(0)]])
{
	float3 color = source.sample(sourceSampler, in.uv).rgb;
	if (useRamp != 0)
	{
		const float3 coordinate = (saturate(color) * 255.0 + 0.5) / 256.0;
		color = float3(ramp.sample(rampSampler, float2(coordinate.r, 0.5)).r,
			ramp.sample(rampSampler, float2(coordinate.g, 0.5)).g,
			ramp.sample(rampSampler, float2(coordinate.b, 0.5)).b);
	}
	return float4(color, 1.0);
}

fragment float depthCopyFragment(PresentOut in [[stage_in]], depth2d<float> source [[texture(0)]],
	constant uint4 &origin [[buffer(0)]])
{
	return source.read(uint2(in.position.xy) + origin.xy, origin.z);
}
)";

MTLPixelFormat Metal_Format(PixelFormat format)
{
	switch (format)
	{
	case PixelFormat::Undefined:
		return MTLPixelFormatInvalid;
	case PixelFormat::RGBA8:
		return MTLPixelFormatRGBA8Unorm;
	case PixelFormat::BGRA8:
	case PixelFormat::BGRX8:
		return MTLPixelFormatBGRA8Unorm;
	case PixelFormat::RGBA16Float:
		return MTLPixelFormatRGBA16Float;
	case PixelFormat::RGBA32Float:
		return MTLPixelFormatRGBA32Float;
	case PixelFormat::R8:
		return MTLPixelFormatR8Unorm;
	case PixelFormat::A8:
		return MTLPixelFormatA8Unorm;
	case PixelFormat::RG8Snorm:
		return MTLPixelFormatRG8Snorm;
	case PixelFormat::RGBA8Snorm:
		return MTLPixelFormatRGBA8Snorm;
	case PixelFormat::R32Float:
		return MTLPixelFormatR32Float;
	case PixelFormat::BC1:
		return MTLPixelFormatBC1_RGBA;
	case PixelFormat::BC2:
		return MTLPixelFormatBC2_RGBA;
	case PixelFormat::BC3:
		return MTLPixelFormatBC3_RGBA;
	case PixelFormat::Depth16:
		return MTLPixelFormatDepth16Unorm;
	case PixelFormat::Depth32Float:
		return MTLPixelFormatDepth32Float;
	case PixelFormat::Depth32FloatStencil8:
		return MTLPixelFormatDepth32Float_Stencil8;
	case PixelFormat::Depth24Stencil8:
		return MTLPixelFormatDepth24Unorm_Stencil8;
	case PixelFormat::BGR5A1:
	case PixelFormat::BGR5X1:
		return MTLPixelFormatBGR5A1Unorm;
	case PixelFormat::B5G6R5:
		return MTLPixelFormatB5G6R5Unorm;
	}
	return MTLPixelFormatInvalid;
}

MTLSamplerAddressMode Metal_Address(AddressMode mode)
{
	switch (mode)
	{
	case AddressMode::Wrap:
		return MTLSamplerAddressModeRepeat;
	case AddressMode::Mirror:
		return MTLSamplerAddressModeMirrorRepeat;
	case AddressMode::Clamp:
		return MTLSamplerAddressModeClampToEdge;
	case AddressMode::Border:
		return MTLSamplerAddressModeClampToBorderColor;
	case AddressMode::MirrorOnce:
		return MTLSamplerAddressModeMirrorClampToEdge;
	}
	return MTLSamplerAddressModeRepeat;
}

MTLSamplerMinMagFilter Metal_Filter(Filter filter)
{
	return filter == Filter::Nearest ? MTLSamplerMinMagFilterNearest : MTLSamplerMinMagFilterLinear;
}

MTLSamplerMipFilter Metal_Mip_Filter(MipFilter filter)
{
	switch (filter)
	{
	case MipFilter::None:
		return MTLSamplerMipFilterNotMipmapped;
	case MipFilter::Nearest:
		return MTLSamplerMipFilterNearest;
	case MipFilter::Linear:
		return MTLSamplerMipFilterLinear;
	}
	return MTLSamplerMipFilterNotMipmapped;
}

MTLSamplerBorderColor Metal_Border(BorderColor border)
{
	switch (border)
	{
	case BorderColor::TransparentBlack:
		return MTLSamplerBorderColorTransparentBlack;
	case BorderColor::OpaqueBlack:
		return MTLSamplerBorderColorOpaqueBlack;
	case BorderColor::OpaqueWhite:
		return MTLSamplerBorderColorOpaqueWhite;
	}
	return MTLSamplerBorderColorTransparentBlack;
}

MTLLoadAction Metal_Load(LoadAction action)
{
	switch (action)
	{
	case LoadAction::Load:
		return MTLLoadActionLoad;
	case LoadAction::Clear:
		return MTLLoadActionClear;
	case LoadAction::DontCare:
		return MTLLoadActionDontCare;
	}
	return MTLLoadActionLoad;
}

MTLStoreAction Metal_Store(StoreAction action, bool resolve)
{
	if (resolve)
		return action == StoreAction::Store ? MTLStoreActionStoreAndMultisampleResolve : MTLStoreActionMultisampleResolve;
	return action == StoreAction::Store ? MTLStoreActionStore : MTLStoreActionDontCare;
}

std::uint32_t Align(std::uint32_t value, std::uint32_t alignment)
{
	return (value + alignment - 1) / alignment * alignment;
}

std::uint32_t Blocks(std::uint32_t pixels, std::uint32_t block)
{
	return (pixels + block - 1) / block;
}

struct TextureEntry
{
	id<MTLTexture> texture;
	TextureDesc desc;
	id<MTLTexture> sampled;

	id<MTLTexture> Sampled() const { return sampled != nil ? sampled : texture; }
};

struct ReadbackEntry
{
	id<MTLBuffer> buffer;
	std::uint32_t rowBytes = 0;
	std::uint32_t rows = 0;
	std::atomic<bool> ready{false};
};

struct TransientChunk
{
	std::uint32_t id = 0;
	std::uint32_t length = 0;
	std::uint8_t *contents = nullptr;
};

struct FrameSlot
{
	std::vector<TransientChunk> chunks;
	std::size_t chunk = 0;
	std::uint32_t offset = 0;
};

using SamplerKey = std::array<std::uint32_t, 11>;

SamplerKey Sampler_Key(const SamplerDesc &desc)
{
	std::uint32_t bias = 0;
	std::uint32_t minLod = 0;
	std::uint32_t maxLod = 0;
	std::memcpy(&bias, &desc.mipLodBias, sizeof(bias));
	std::memcpy(&minLod, &desc.minLod, sizeof(minLod));
	std::memcpy(&maxLod, &desc.maxLod, sizeof(maxLod));
	return {static_cast<std::uint32_t>(desc.addressU), static_cast<std::uint32_t>(desc.addressV),
		static_cast<std::uint32_t>(desc.addressW), static_cast<std::uint32_t>(desc.minFilter),
		static_cast<std::uint32_t>(desc.magFilter), static_cast<std::uint32_t>(desc.mipFilter), Effective_Anisotropy(desc), bias,
		minLod, maxLod, static_cast<std::uint32_t>(desc.border)};
}

class MetalDevice final : public Device
{
public:
	MetalDevice(id<MTLDevice> device, CAMetalLayer *layer)
		: Gpu(device)
		, Layer(layer)
		, Queue([device newCommandQueue])
		, InFlight(dispatch_semaphore_create(FramesInFlight))
	{
		Capability.backendName = "metal";
		Capability.adapterName = Gpu.name.UTF8String;
		Capability.depth24Stencil8 = Gpu.depth24Stencil8PixelFormatSupported;
		Capability.depth32FloatStencil8 = true;
		Capability.bcTextures = Gpu.supportsBCTextureCompression;
		Capability.packed16 = [Gpu supportsFamily:MTLGPUFamilyApple1];
		Capability.depthClipControl = true;
		Capability.float32Filterable = Gpu.supports32BitFloatFiltering;
		Capability.float32Blendable = ![Gpu supportsFamily:MTLGPUFamilyApple1];
		Capability.shaderPipelines = true;
		Capability.maxTextureSize = 16384;
		Capability.maxAnisotropy = 16;
		Capability.sampleCountMask = 0;
		for (std::uint32_t bit = 0; bit < 4; ++bit)
			if ([Gpu supportsTextureSampleCount:1u << bit])
				Capability.sampleCountMask |= 1u << bit;
		Capability.uniformAlignment = 256;
		Capability.maxInstanceUniformBytes = MaxInstanceUniformBytes;
		if (Layer != nil)
		{
			Layer.device = Gpu;
			Layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
			Layer.framebufferOnly = YES;
		}
		else
		{
			Resize_Backbuffer(1, 1);
		}
	}

	~MetalDevice() override
	{
		if (Encoder != nil)
			[Encoder endEncoding];
		if (Blit != nil)
			[Blit endEncoding];
		if (Commands != nil)
			[Commands commit];
		if (Uploads != nil)
		{
			if (UploadBlit != nil)
				[UploadBlit endEncoding];
			[Uploads commit];
		}
		if (InFrame)
		{
			dispatch_semaphore_signal(InFlight);
			InFrame = false;
		}
		id<MTLCommandBuffer> drain = [Queue commandBuffer];
		[drain commit];
		[drain waitUntilCompleted];
		for (std::uint32_t i = 0; i < FramesInFlight; ++i)
			dispatch_semaphore_wait(InFlight, DISPATCH_TIME_FOREVER);
		for (std::uint32_t i = 0; i < FramesInFlight; ++i)
			dispatch_semaphore_signal(InFlight);
	}

	bool Ready(std::string *error)
	{
		NSError *failure = nil;
		id<MTLLibrary> library = [Gpu newLibraryWithSource:@(PresentSource) options:nil error:&failure];
		if (library == nil)
		{
			if (error)
				*error = std::string("present shader: ") + failure.localizedDescription.UTF8String;
			return false;
		}
		PresentVertex = [library newFunctionWithName:@"presentVertex"];
		PresentFragment = [library newFunctionWithName:@"presentFragment"];
		DepthCopyFragment = [library newFunctionWithName:@"depthCopyFragment"];
		MTLTextureDescriptor *rampDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Unorm
			width:PresentRampEntries height:1 mipmapped:NO];
		rampDesc.usage = MTLTextureUsageShaderRead;
		rampDesc.storageMode = MTLStorageModeShared;
		Ramp = [Gpu newTextureWithDescriptor:rampDesc];
		MTLSamplerDescriptor *linear = [[MTLSamplerDescriptor alloc] init];
		linear.minFilter = MTLSamplerMinMagFilterLinear;
		linear.magFilter = MTLSamplerMinMagFilterLinear;
		linear.sAddressMode = MTLSamplerAddressModeClampToEdge;
		linear.tAddressMode = MTLSamplerAddressModeClampToEdge;
		PresentLinear = [Gpu newSamplerStateWithDescriptor:linear];
		MTLSamplerDescriptor *nearest = [[MTLSamplerDescriptor alloc] init];
		nearest.sAddressMode = MTLSamplerAddressModeClampToEdge;
		nearest.tAddressMode = MTLSamplerAddressModeClampToEdge;
		PresentNearest = [Gpu newSamplerStateWithDescriptor:nearest];
		return PresentVertex != nil && PresentFragment != nil && DepthCopyFragment != nil && Ramp != nil;
	}

	const Capabilities &Caps() const override { return Capability; }

	BufferId Create_Buffer(const BufferDesc &desc) override
	{
		if (desc.bytes == 0)
			return {};
		id<MTLBuffer> buffer = [Gpu newBufferWithLength:desc.bytes options:MTLResourceStorageModePrivate];
		if (buffer == nil)
			return {};
		if (desc.label)
			buffer.label = @(desc.label);
		const BufferId id{NextId++};
		Buffers[id.value] = buffer;
		OwnedBytes += buffer.allocatedSize;
		if (desc.initialData)
			Update_Buffer(id, 0, desc.initialData, desc.bytes);
		return id;
	}

	void Update_Buffer(BufferId buffer, std::uint32_t offset, const void *data, std::uint32_t bytes) override
	{
		const auto found = Buffers.find(buffer.value);
		if (found == Buffers.end() || bytes == 0 || offset + bytes > found->second.length)
			return;
		id<MTLBuffer> staging = [Gpu newBufferWithBytes:data length:bytes options:MTLResourceStorageModeShared];
		if (staging == nil)
			return;
		[Upload_Encoder() copyFromBuffer:staging sourceOffset:0 toBuffer:found->second destinationOffset:offset size:bytes];
		Stats.uploadedBytes += bytes;
		if (!InFrame)
			++LooseUploadCount;
		Flush_Loose_Uploads();
	}

	void Release_Buffer(BufferId buffer) override
	{
		const auto found = Buffers.find(buffer.value);
		if (found == Buffers.end() || Transient.count(buffer.value) != 0)
			return;
		if (IndexBuffer.value == buffer.value)
		{
			IndexBuffer = {};
			CurrentIndexBuffer = nil;
		}
		OwnedBytes -= found->second.allocatedSize;
		Buffers.erase(found);
	}

	TextureId Create_Texture(const TextureDesc &desc) override
	{
		const MTLPixelFormat format = Metal_Format(desc.format);
		if (format == MTLPixelFormatInvalid || desc.width == 0 || desc.height == 0 || desc.levels == 0)
			return {};
		if (desc.format == PixelFormat::Depth24Stencil8 && !Capability.depth24Stencil8)
			return {};
		const FormatInfo info = Format_Info(desc.format);
		if (info.blockWidth > 1 && !Capability.bcTextures)
			return {};
		MTLTextureDescriptor *textureDesc = [[MTLTextureDescriptor alloc] init];
		textureDesc.pixelFormat = format;
		textureDesc.width = desc.width;
		textureDesc.height = desc.height;
		textureDesc.mipmapLevelCount = desc.levels;
		textureDesc.storageMode = MTLStorageModePrivate;
		switch (desc.kind)
		{
		case TextureKind::Texture2D:
			textureDesc.textureType = desc.samples > 1 ? MTLTextureType2DMultisample : MTLTextureType2D;
			textureDesc.sampleCount = desc.samples;
			break;
		case TextureKind::Cube:
			textureDesc.textureType = MTLTextureTypeCube;
			break;
		case TextureKind::Volume:
			textureDesc.textureType = MTLTextureType3D;
			textureDesc.depth = desc.depth;
			break;
		}
		MTLTextureUsage usage = 0;
		if (Has_Usage(desc.usage, TextureUsage::Sampled))
			usage |= MTLTextureUsageShaderRead;
		if (Has_Usage(desc.usage, TextureUsage::ColorTarget) || Has_Usage(desc.usage, TextureUsage::DepthTarget))
			usage |= MTLTextureUsageRenderTarget;
		if (info.depth)
			usage |= MTLTextureUsageShaderRead;
		const bool opaqueFormat = desc.format == PixelFormat::BGRX8 || desc.format == PixelFormat::BGR5X1;
		const bool r32FloatFormat = desc.format == PixelFormat::R32Float;
		const MTLTextureSwizzleChannels swizzle = r32FloatFormat
			? MTLTextureSwizzleChannelsMake(MTLTextureSwizzleRed, MTLTextureSwizzleOne, MTLTextureSwizzleOne, MTLTextureSwizzleOne)
			: MTLTextureSwizzleChannelsMake(MTLTextureSwizzleRed, MTLTextureSwizzleGreen, MTLTextureSwizzleBlue, MTLTextureSwizzleOne);
		const bool needsSwizzle = opaqueFormat || r32FloatFormat;
		const bool swizzleView = needsSwizzle && (usage & MTLTextureUsageRenderTarget) != 0;
		if (swizzleView)
			usage |= MTLTextureUsagePixelFormatView;
		else if (needsSwizzle)
			textureDesc.swizzle = swizzle;
		textureDesc.usage = usage;
		id<MTLTexture> texture = [Gpu newTextureWithDescriptor:textureDesc];
		if (texture == nil)
			return {};
		id<MTLTexture> sampled = nil;
		if (swizzleView)
		{
			const NSUInteger slices = desc.kind == TextureKind::Cube ? 6 : 1;
			sampled = [texture newTextureViewWithPixelFormat:format textureType:textureDesc.textureType
				levels:NSMakeRange(0, desc.levels) slices:NSMakeRange(0, slices) swizzle:swizzle];
			if (sampled == nil)
				return {};
		}
		if (desc.label)
			texture.label = @(desc.label);
		const TextureId id{NextId++};
		Textures[id.value] = {texture, desc, sampled};
		OwnedBytes += texture.allocatedSize;
		return id;
	}

	void Upload_Texture(TextureId texture, const TextureRegion &region, const void *data, std::uint32_t rowPitch,
		std::uint32_t slicePitch) override
	{
		const TextureEntry *entry = Find_Texture(texture);
		if (entry == nullptr || data == nullptr || region.width == 0 || region.height == 0 || region.depth == 0)
			return;
		const FormatInfo info = Format_Info(entry->desc.format);
		const std::uint32_t rows = Blocks(region.height, info.blockHeight);
		const std::uint32_t imageBytes = slicePitch != 0 ? slicePitch : rowPitch * rows;
		const std::uint32_t bytes = imageBytes * region.depth;
		id<MTLBuffer> staging = [Gpu newBufferWithBytes:data length:bytes options:MTLResourceStorageModeShared];
		if (staging == nil)
			return;
		[Upload_Encoder() copyFromBuffer:staging sourceOffset:0 sourceBytesPerRow:rowPitch sourceBytesPerImage:imageBytes
			sourceSize:MTLSizeMake(region.width, region.height, region.depth) toTexture:entry->texture
			destinationSlice:region.slice destinationLevel:region.level
			destinationOrigin:MTLOriginMake(region.x, region.y, region.z)];
		Stats.uploadedBytes += bytes;
		if (!InFrame)
			++LooseUploadCount;
		Flush_Loose_Uploads();
	}

	std::uint64_t Flush_Uploads() override
	{
		if (InFrame || LooseUploadCount == 0)
			return 0;
		Flush_Loose_Uploads();
		id<MTLCommandBuffer> fence = [Queue commandBuffer];
		[fence commit];
		[fence waitUntilCompleted];
		const auto submitted = LooseUploadCount;
		LooseUploadCount = 0;
		return submitted;
	}

	void Release_Texture(TextureId texture) override
	{
		const auto found = Textures.find(texture.value);
		if (found == Textures.end() || texture.value == BackbufferTextureValue)
			return;
		OwnedBytes -= found->second.texture.allocatedSize;
		Textures.erase(found);
	}

	SamplerId Create_Sampler(const SamplerDesc &desc) override
	{
		const SamplerKey key = Sampler_Key(desc);
		const auto found = SamplerIds.find(key);
		if (found != SamplerIds.end())
			return found->second;
		MTLSamplerDescriptor *samplerDesc = [[MTLSamplerDescriptor alloc] init];
		samplerDesc.sAddressMode = Metal_Address(desc.addressU);
		samplerDesc.tAddressMode = Metal_Address(desc.addressV);
		samplerDesc.rAddressMode = Metal_Address(desc.addressW);
		samplerDesc.minFilter = Metal_Filter(desc.minFilter);
		samplerDesc.magFilter = Metal_Filter(desc.magFilter);
		samplerDesc.mipFilter = Metal_Mip_Filter(desc.mipFilter);
		samplerDesc.maxAnisotropy = std::clamp<std::uint32_t>(Effective_Anisotropy(desc), 1, Capability.maxAnisotropy);
		samplerDesc.lodMinClamp = desc.minLod;
		samplerDesc.lodMaxClamp = desc.maxLod;
		samplerDesc.borderColor = Metal_Border(desc.border);
		id<MTLSamplerState> sampler = [Gpu newSamplerStateWithDescriptor:samplerDesc];
		if (sampler == nil)
			return {};
		const SamplerId id{NextId++};
		Samplers[id.value] = {sampler, Uses_Linear_Filter(desc)};
		SamplerIds[key] = id;
		return id;
	}

	ShaderId Create_Shader(const ShaderDesc &desc, std::string *error) override
	{
		return Shaders.create(Gpu, desc, error);
	}

	void Release_Shader(ShaderId shader) override { Shaders.release(shader); }

	VertexLayoutId Create_Vertex_Layout(const VertexLayoutDesc &desc) override
	{
		if (desc.attributeCount > MaxVertexAttributes || desc.streamCount > MaxVertexStreams)
			return {};
		const VertexLayoutId id{NextId++};
		Layouts[id.value] = desc;
		return id;
	}

	PipelineId Create_Pipeline(const PipelineDesc &desc, std::string *error) override
	{
		if (!Supports_Target_Blend(Capability, desc))
		{
			if (error)
				*error = "Metal float32 render targets do not support blending";
			return {};
		}
		if (desc.topology == Topology::PointList || desc.topology == Topology::TriangleFan)
		{
			if (error)
				*error = "point lists and triangle fans are not drawn by the Metal backend";
			return {};
		}
		static_assert(MetalShaders::StreamBufferBase == VertexStreamBufferBase);
		const MetalShaders::Shader *vertex = Shaders.find(desc.vertexShader);
		const MetalShaders::Shader *pixel = desc.pixelShader ? Shaders.find(desc.pixelShader) : nullptr;
		const auto layout = Layouts.find(desc.vertexLayout.value);
		if (vertex == nullptr || (desc.pixelShader && pixel == nullptr) || (desc.vertexLayout && layout == Layouts.end()))
		{
			if (error)
				*error = "pipeline names a shader or vertex layout that does not exist";
			return {};
		}
		MetalShaders::Targets targets;
		for (std::uint32_t i = 0; i < MaxColorTargets; ++i)
			targets.color[i] = Metal_Format(desc.targets.color[i]);
		targets.depth = Metal_Format(desc.targets.depth);
		targets.stencil = Format_Info(desc.targets.depth).stencil ? targets.depth : MTLPixelFormatInvalid;
		PipelineEntry entry;
		entry.state = MetalShaders::makePipeline(Gpu, desc, *vertex, pixel,
			layout == Layouts.end() ? VertexLayoutDesc{} : layout->second, targets, error);
		if (entry.state == nil)
			return {};
		entry.depthStencil = MetalShaders::makeDepthStencil(Gpu, desc.depthStencil, targets);
		entry.primitive = MetalShaders::primitiveFor(desc.topology);
		entry.cull = MetalShaders::cullFor(desc.raster.cull);
		entry.winding = desc.raster.frontFace == FrontFace::Clockwise ? MTLWindingClockwise : MTLWindingCounterClockwise;
		entry.fill = desc.raster.fill == FillMode::Wireframe ? MTLTriangleFillModeLines : MTLTriangleFillModeFill;
		entry.depthClip = desc.raster.depthClip ? MTLDepthClipModeClip : MTLDepthClipModeClamp;
		entry.recorded = {desc, desc.label ? desc.label : ""};
		entry.recorded.desc.label = nullptr;
		const PipelineId id{NextId++};
		Pipelines[id.value] = entry;
		return id;
	}

	std::uint32_t Pipeline_Cache_Size() const override { return static_cast<std::uint32_t>(Pipelines.size()); }

	PipelineId Create_Compute_Pipeline(ShaderId shaderId, std::string *error) override
	{
		const auto *shader = Shaders.find(shaderId);
		if (!shader || shader->stage != ShaderStage::Compute)
		{
			if (error)
				*error = "Metal compute pipeline requires a compute shader";
			return {};
		}
		NSError *failure = nil;
		Note_Creation("compute pipeline", "");
		id<MTLComputePipelineState> pipeline = [Gpu newComputePipelineStateWithFunction:shader->function error:&failure];
		if (pipeline == nil || pipeline.maxTotalThreadsPerThreadgroup < ComputeThreadsPerGroup)
		{
			if (error)
				*error = failure ? failure.localizedDescription.UTF8String : "Metal cannot run the compute group size";
			return {};
		}
		const PipelineId id{NextId++};
		ComputePipelines[id.value] = pipeline;
		return id;
	}

	void Dispatch(PipelineId pipelineId, std::span<const StorageBinding> storage,
		const UniformBinding &uniforms, std::uint32_t groups) override
	{
		const auto pipeline = ComputePipelines.find(pipelineId.value);
		if (!InFrame || Encoder != nil || groups == 0 || pipeline == ComputePipelines.end() ||
			storage.size() > ComputeStorageSlotCount)
			return;

		std::array<id<MTLBuffer>, ComputeStorageSlotCount> buffers{};
		for (std::size_t slot = 0; slot < storage.size(); ++slot)
		{
			const auto &binding = storage[slot];
			const auto found = Buffers.find(binding.buffer.value);
			if (found == Buffers.end() || binding.offset % Capability.storageAlignment ||
				binding.offset >= found->second.length || binding.bytes > found->second.length - binding.offset)
				return;
			buffers[slot] = found->second;
		}
		const auto uniform = Buffers.find(uniforms.buffer.value);
		if (uniforms.buffer && (uniform == Buffers.end() || uniforms.offset % Capability.uniformAlignment ||
			uniforms.offset >= uniform->second.length || uniforms.bytes > uniform->second.length - uniforms.offset))
			return;
		if (Blit != nil)
		{
			[Blit endEncoding];
			Blit = nil;
		}
		id<MTLComputeCommandEncoder> encoder = [Commands computeCommandEncoder];
		[encoder setComputePipelineState:pipeline->second];
		if (uniforms.buffer)
			[encoder setBuffer:uniform->second offset:uniforms.offset atIndex:0];
		for (std::size_t slot = 0; slot < storage.size(); ++slot)
			[encoder setBuffer:buffers[slot] offset:storage[slot].offset atIndex:slot + 1];
		[encoder dispatchThreadgroups:MTLSizeMake(groups, 1, 1)
			threadsPerThreadgroup:MTLSizeMake(ComputeThreadsPerGroup, 1, 1)];
		[encoder endEncoding];
	}

	FrameWaitStats Take_Frame_Wait_Stats() override
	{
		const FrameWaitStats taken = WaitStats;
		WaitStats = {};
		return taken;
	}

	void Begin_Frame() override
	{
		if (InFrame)
			return;
		const auto waitStart = std::chrono::steady_clock::now();
		dispatch_semaphore_wait(InFlight, DISPATCH_TIME_FOREVER);
		InFrame = true;
		FrameStart = std::chrono::steady_clock::now();
		WaitStats.inFlightMs += std::chrono::duration<double, std::milli>(FrameStart - waitStart).count();
		DrawableSkipped = false;
		FirstPassSeen = false;
		Stats = {};
		Recording.sequence = 0;
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		slot.chunk = 0;
		slot.offset = 0;
		Uploads = [Queue commandBuffer];
		[Uploads enqueue];
		Commands = [Queue commandBuffer];
		[Commands enqueue];
	}

	void End_Frame() override
	{
		if (!InFrame)
			return;
		End_Open_Encoders();
		if (UploadBlit != nil)
		{
			[UploadBlit endEncoding];
			UploadBlit = nil;
		}
		[Uploads commit];
		Uploads = nil;
		if (Drawable != nil)
			[Commands presentDrawable:Drawable];
		Drawable = nil;
		dispatch_semaphore_t semaphore = InFlight;
		std::atomic<double> *gpu = &GpuMilliseconds;
		[Commands addCompletedHandler:^(id<MTLCommandBuffer> buffer) {
			gpu->store((buffer.GPUEndTime - buffer.GPUStartTime) * 1000.0, std::memory_order_relaxed);
			dispatch_semaphore_signal(semaphore);
		}];
		[Commands commit];
		Commands = nil;
		const auto frameEnd = std::chrono::steady_clock::now();
		Stats.frameSpanMilliseconds = std::chrono::duration<double, std::milli>(frameEnd - FrameStart).count();
		Stats.cpuMilliseconds =
			FirstPassSeen ? std::chrono::duration<double, std::milli>(frameEnd - FirstPassStart).count() : 0.0;
		Stats.gpuMilliseconds = GpuMilliseconds.load(std::memory_order_relaxed);
		Stats.gpuAllocatedBytes = Gpu.currentAllocatedSize;
		Stats.ownedBytes = OwnedBytes;
		TransientPeakBytes = std::max(TransientPeakBytes, Stats.transientBytes);
		Stats.transientHeldBytes = TransientHeldBytes;
		Stats.transientPeakBytes = TransientPeakBytes;
		Finished = Stats;
		InFrame = false;
		++FrameIndex;
	}

	std::uint64_t Frame_Index() const override { return FrameIndex; }

	TextureId Backbuffer() const override { return TextureId{BackbufferTextureValue}; }

	void Resize_Backbuffer(std::uint32_t width, std::uint32_t height) override
	{
		width = std::max<std::uint32_t>(width, 1);
		height = std::max<std::uint32_t>(height, 1);
		BackbufferWidth = width;
		BackbufferHeight = height;
		if (Layer != nil)
		{
			Layer.drawableSize = CGSizeMake(width, height);
			return;
		}
		MTLTextureDescriptor *desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
			width:width height:height mipmapped:NO];
		desc.storageMode = MTLStorageModePrivate;
		desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
		TextureDesc layerDesc;
		layerDesc.format = PixelFormat::BGRA8;
		layerDesc.width = width;
		layerDesc.height = height;
		layerDesc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource;
		const auto previous = Textures.find(BackbufferTextureValue);
		if (previous != Textures.end())
			OwnedBytes -= previous->second.texture.allocatedSize;
		id<MTLTexture> backbuffer = [Gpu newTextureWithDescriptor:desc];
		OwnedBytes += backbuffer.allocatedSize;
		Textures[BackbufferTextureValue] = {backbuffer, layerDesc, nil};
	}

	TransientAllocation Allocate_Transient(BufferUsage usage, std::uint32_t bytes) override
	{
		const auto alignment = usage == BufferUsage::Storage ?
			std::max(Capability.uniformAlignment, Capability.storageAlignment) : Capability.uniformAlignment;
		if (!InFrame || bytes == 0 || bytes > UINT32_MAX - (alignment - 1))
			return {};
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		const std::uint32_t size = Align(bytes, alignment);
		while (slot.chunk < slot.chunks.size())
		{
			if (std::uint64_t(slot.offset) + size <= slot.chunks[slot.chunk].length)
				break;
			++slot.chunk;
			slot.offset = 0;
		}
		if (slot.chunk == slot.chunks.size())
		{
			id<MTLBuffer> chunk = [Gpu newBufferWithLength:Transient_Chunk_Bytes(slot.chunks.size(), size)
				options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined];
			if (chunk == nil)
				return {};
			const std::uint32_t id = NextId++;
			Buffers[id] = chunk;
			OwnedBytes += chunk.allocatedSize;
			TransientHeldBytes += chunk.length;
			Transient.insert({id, true});
			slot.chunks.push_back({id, static_cast<std::uint32_t>(chunk.length), static_cast<std::uint8_t *>(chunk.contents)});
			slot.offset = 0;
		}
		const TransientChunk &current = slot.chunks[slot.chunk];
		TransientAllocation allocation;
		allocation.buffer = BufferId{current.id};
		allocation.offset = slot.offset;
		allocation.cpu = current.contents + slot.offset;
		slot.offset += size;
		Stats.transientBytes += size;
		return allocation;
	}

	void Begin_Pass(const PassDesc &desc) override
	{
		if (!InFrame)
			return;
		if (!FirstPassSeen)
		{
			FirstPassSeen = true;
			FirstPassStart = std::chrono::steady_clock::now();
		}
		End_Open_Encoders();
		MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
		TargetWidth = 0;
		TargetHeight = 0;
		for (std::uint32_t i = 0; i < desc.colorCount && i < MaxColorTargets; ++i)
		{
			const ColorAttachment &color = desc.color[i];
			id<MTLTexture> target = Target_Texture(color.texture);
			if (target == nil)
				return;
			id<MTLTexture> resolve = color.resolveTarget ? Target_Texture(color.resolveTarget) : nil;
			pass.colorAttachments[i].texture = target;
			pass.colorAttachments[i].level = color.level;
			pass.colorAttachments[i].slice = color.slice;
			pass.colorAttachments[i].loadAction = Metal_Load(color.load);
			pass.colorAttachments[i].storeAction = Metal_Store(color.store, resolve != nil);
			pass.colorAttachments[i].resolveTexture = resolve;
			pass.colorAttachments[i].clearColor =
				MTLClearColorMake(color.clearColor[0], color.clearColor[1], color.clearColor[2], color.clearColor[3]);
			Note_Target_Size(target, color.level);
		}
		if (desc.depth.texture)
		{
			const TextureEntry *entry = Find_Texture(desc.depth.texture);
			if (entry == nullptr)
				return;
			const FormatInfo info = Format_Info(entry->desc.format);
			pass.depthAttachment.texture = entry->texture;
			pass.depthAttachment.loadAction = Metal_Load(desc.depth.depthLoad);
			pass.depthAttachment.storeAction = Metal_Store(desc.depth.depthStore, false);
			pass.depthAttachment.clearDepth = desc.depth.clearDepth;
			if (info.stencil)
			{
				pass.stencilAttachment.texture = entry->texture;
				pass.stencilAttachment.loadAction = Metal_Load(desc.depth.stencilLoad);
				pass.stencilAttachment.storeAction = Metal_Store(desc.depth.stencilStore, false);
				pass.stencilAttachment.clearStencil = desc.depth.clearStencil;
			}
			Note_Target_Size(entry->texture, 0);
		}
		Encoder = [Commands renderCommandEncoderWithDescriptor:pass];
		[Encoder setVertexBytes:MetalShaders::MissingAttribute length:sizeof(MetalShaders::MissingAttribute) atIndex:MetalShaders::MissingAttributeBufferIndex];
		if (desc.label)
			Encoder.label = @(desc.label);
		CurrentPipeline = {};
		CurrentPipelineEntry = nullptr;
		CurrentIndexBuffer = nil;
		IndexBuffer = {};
		Recording.Begin_Pass(Recorder ? desc.label : nullptr, TargetWidth, TargetHeight);
		RecordedUniforms = {};
		BoundStorage = {};
		BoundStorageLength = {};
		RecordedVertexTextures = {};
		RecordedPixelTextures = {};
		++Stats.passes;
	}

	void End_Pass() override
	{
		if (Encoder != nil)
		{
			[Encoder endEncoding];
			Encoder = nil;
		}
		CurrentPipeline = {};
		CurrentPipelineEntry = nullptr;
		CurrentIndexBuffer = nil;
	}

	void Set_Pipeline(PipelineId pipeline) override
	{
		if (Encoder == nil || pipeline.value == CurrentPipeline.value)
			return;
		const auto found = Pipelines.find(pipeline.value);
		if (found == Pipelines.end())
			return;
		[Encoder setRenderPipelineState:found->second.state];
		[Encoder setDepthStencilState:found->second.depthStencil];
		[Encoder setCullMode:found->second.cull];
		[Encoder setFrontFacingWinding:found->second.winding];
		[Encoder setTriangleFillMode:found->second.fill];
		[Encoder setDepthClipMode:found->second.depthClip];
		CurrentPipeline = pipeline;
		CurrentPipelineEntry = &found->second;
		++Stats.pipelineChanges;
	}

	void Set_Viewport(const Viewport &viewport) override
	{
		if (Encoder == nil)
			return;
		const MTLViewport metal = {viewport.x + ViewportPixelCenterShift, viewport.y + ViewportPixelCenterShift, viewport.width,
			viewport.height, viewport.minDepth, viewport.maxDepth};
		[Encoder setViewport:metal];
		Recording.viewport = viewport;
	}

	void Set_Scissor(const ScissorRect &scissor) override
	{
		if (Encoder == nil)
			return;
		const std::int64_t left = std::clamp<std::int64_t>(scissor.x, 0, TargetWidth);
		const std::int64_t top = std::clamp<std::int64_t>(scissor.y, 0, TargetHeight);
		const std::int64_t right = std::clamp<std::int64_t>(std::int64_t(scissor.x) + scissor.width, left, TargetWidth);
		const std::int64_t bottom = std::clamp<std::int64_t>(std::int64_t(scissor.y) + scissor.height, top, TargetHeight);
		[Encoder setScissorRect:(MTLScissorRect){NSUInteger(left), NSUInteger(top), NSUInteger(right - left),
			NSUInteger(bottom - top)}];
		Recording.scissor = {std::int32_t(left), std::int32_t(top), std::uint32_t(right - left),
			std::uint32_t(bottom - top)};
	}

	void Set_Depth_Bias(const DepthBias &bias) override
	{
		if (Encoder == nil)
			return;
		[Encoder setDepthBias:bias.constant slopeScale:bias.slope clamp:bias.clamp];
		Recording.depthBias = bias;
	}

	void Set_Stencil_Reference(std::uint8_t reference) override
	{
		if (Encoder == nil)
			return;
		[Encoder setStencilReferenceValue:reference];
		Recording.stencilReference = reference;
	}

	void Set_Blend_Constant(const float color[4]) override
	{
		if (Encoder != nil)
			[Encoder setBlendColorRed:color[0] green:color[1] blue:color[2] alpha:color[3]];
	}

	void Set_Vertex_Buffers(std::uint32_t firstStream, const VertexBufferBinding *bindings, std::uint32_t count) override
	{
		if (Encoder == nil)
			return;
		for (std::uint32_t i = 0; i < count && firstStream + i < MaxVertexStreams; ++i)
		{
			const auto found = Buffers.find(bindings[i].buffer.value);
			[Encoder setVertexBuffer:found == Buffers.end() ? nil : found->second offset:bindings[i].offset
				atIndex:VertexStreamBufferBase + firstStream + i];
			Recording.vertices[firstStream + i] = found == Buffers.end() ? VertexBufferBinding{} : bindings[i];
		}
	}

	void Set_Index_Buffer(BufferId buffer, std::uint32_t offset, IndexFormat format) override
	{
		if (IndexBuffer.value != buffer.value)
		{
			const auto found = Buffers.find(buffer.value);
			CurrentIndexBuffer = found == Buffers.end() ? nil : found->second;
		}
		IndexBuffer = buffer;
		IndexOffset = offset;
		Indices = format;
	}

	void Set_Uniforms(ShaderStage stage, const UniformBinding &binding) override
	{
		if (Encoder == nil)
			return;
		const std::size_t slot = stage == ShaderStage::Vertex ? 0 : 1;
		const UniformBinding &prev = RecordedUniforms[slot];
		if (binding.buffer.value != 0 && prev.buffer.value == binding.buffer.value)
		{
			if (prev.offset != binding.offset)
			{
				if (stage == ShaderStage::Vertex)
					[Encoder setVertexBufferOffset:binding.offset atIndex:VertexUniformBufferIndex];
				else
					[Encoder setFragmentBufferOffset:binding.offset atIndex:PixelUniformBufferIndex];
			}
			RecordedUniforms[slot] = binding;
			return;
		}
		const auto found = Buffers.find(binding.buffer.value);
		id<MTLBuffer> buffer = found == Buffers.end() ? nil : found->second;
		if (stage == ShaderStage::Vertex)
			[Encoder setVertexBuffer:buffer offset:binding.offset atIndex:VertexUniformBufferIndex];
		else
			[Encoder setFragmentBuffer:buffer offset:binding.offset atIndex:PixelUniformBufferIndex];
		RecordedUniforms[slot] = buffer ? binding : UniformBinding{};
	}

	void Set_Instance_Uniforms(ShaderStage stage, const UniformBinding &binding) override
	{
		if (Encoder == nil)
			return;
		const auto found = Buffers.find(binding.buffer.value);
		id<MTLBuffer> buffer = found == Buffers.end() ? nil : found->second;
		if (stage == ShaderStage::Vertex)
			[Encoder setVertexBuffer:buffer offset:binding.offset atIndex:VertexInstanceBufferIndex];
		else
			[Encoder setFragmentBuffer:buffer offset:binding.offset atIndex:PixelInstanceBufferIndex];
	}

	void Set_Storage(ShaderStage stage, std::uint32_t slot, const StorageBinding &binding) override
	{
		static_assert(StorageSlotCount == RetailShader::glslStorageSlotCount);
		static_assert(RetailShader::mslStorageBuffer + StorageSlotCount <= VertexStreamBufferBase);
		if (Encoder == nil || slot >= StorageSlotCount)
			return;
		const std::size_t cacheSlot = (stage == ShaderStage::Vertex ? 0 : StorageSlotCount) + slot;
		const auto index = RetailShader::mslStorageBuffer + slot;
		const StorageBinding &prev = BoundStorage[cacheSlot];
		if (binding.buffer.value != 0 && prev.buffer.value == binding.buffer.value &&
			binding.offset % Capability.storageAlignment == 0 &&
			binding.offset < BoundStorageLength[cacheSlot] &&
			binding.bytes <= BoundStorageLength[cacheSlot] - binding.offset)
		{
			if (prev.offset != binding.offset)
			{
				if (stage == ShaderStage::Vertex)
					[Encoder setVertexBufferOffset:binding.offset atIndex:index];
				else
					[Encoder setFragmentBufferOffset:binding.offset atIndex:index];
			}
			BoundStorage[cacheSlot] = binding;
			return;
		}
		const auto found = Buffers.find(binding.buffer.value);
		id<MTLBuffer> buffer = found == Buffers.end() ? nil : found->second;
		std::uint64_t length = buffer ? buffer.length : 0;
		if (binding.offset % Capability.storageAlignment || binding.offset >= length ||
			binding.bytes > length - binding.offset)
		{
			buffer = nil;
			length = 0;
		}
		const auto offset = buffer ? binding.offset : 0;
		if (stage == ShaderStage::Vertex)
			[Encoder setVertexBuffer:buffer offset:offset atIndex:index];
		else
			[Encoder setFragmentBuffer:buffer offset:offset atIndex:index];
		BoundStorage[cacheSlot] = buffer ? binding : StorageBinding{};
		BoundStorageLength[cacheSlot] = length;
	}

	bool Set_Textures(ShaderStage stage, std::uint32_t firstSlot, const TextureBinding *bindings, std::uint32_t count) override
	{
		if (Encoder == nil)
			return false;
		const std::uint32_t slots = stage == ShaderStage::Vertex ? MaxVertexTextures : MaxPixelTextures;
		auto *recorded = stage == ShaderStage::Vertex ? RecordedVertexTextures.data() : RecordedPixelTextures.data();
		for (std::uint32_t i = 0; i < count && firstSlot + i < slots; ++i)
		{
			const auto &binding = bindings[i];
			auto &slot = recorded[firstSlot + i];
			if (binding.texture.value == slot.texture.value && binding.sampler.value == slot.sampler.value)
				continue;
			const TextureEntry *entry = binding.texture.value ? Find_Texture(binding.texture) : nullptr;
			const auto sampler = binding.sampler.value ? Samplers.find(binding.sampler.value) : Samplers.end();
			if (entry && sampler != Samplers.end() && !Supports_Texture_Filter(Capability, entry->desc.format, sampler->second.linear))
			{
				std::fprintf(stderr, "Metal float32 texture does not support linear filtering, slot %u\n", firstSlot + i);
				return false;
			}
			id<MTLTexture> texture = entry ? entry->Sampled() : nil;
			id<MTLSamplerState> state = sampler == Samplers.end() ? nil : sampler->second.state;
			if (stage == ShaderStage::Vertex)
			{
				[Encoder setVertexTexture:texture atIndex:firstSlot + i];
				[Encoder setVertexSamplerState:state atIndex:firstSlot + i];
			}
			else
			{
				[Encoder setFragmentTexture:texture atIndex:firstSlot + i];
				[Encoder setFragmentSamplerState:state atIndex:firstSlot + i];
			}
			slot = {texture ? binding.texture : TextureId{}, state ? binding.sampler : SamplerId{}};
		}
		return true;
	}

	void Draw(const DrawArguments &arguments) override
	{
		if (Encoder == nil || CurrentPipelineEntry == nullptr || arguments.vertexCount == 0)
			return;
		[Encoder drawPrimitives:CurrentPipelineEntry->primitive vertexStart:arguments.firstVertex vertexCount:arguments.vertexCount
			instanceCount:arguments.instanceCount baseInstance:arguments.firstInstance];
		++Stats.draws;
		++DrawSequence;
		if (Recorder)
		{
			DrawRecord record;
			record.drawArguments = arguments;
			Record_Draw(record, *CurrentPipelineEntry);
		}
	}

	void Draw_Indexed(const DrawIndexedArguments &arguments) override
	{
		Try_Draw_Indexed(arguments);
	}

	bool Try_Draw_Indexed(const DrawIndexedArguments &arguments) override
	{
		if (Encoder == nil || CurrentPipelineEntry == nullptr || CurrentIndexBuffer == nil || arguments.indexCount == 0)
			return false;
		const bool wide = Indices == IndexFormat::UInt32;
		[Encoder drawIndexedPrimitives:CurrentPipelineEntry->primitive indexCount:arguments.indexCount
			indexType:wide ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16 indexBuffer:CurrentIndexBuffer
			indexBufferOffset:IndexOffset + arguments.firstIndex * (wide ? 4 : 2) instanceCount:arguments.instanceCount
			baseVertex:arguments.baseVertex baseInstance:arguments.firstInstance];
		++Stats.draws;
		++DrawSequence;
		if (Recorder)
		{
			DrawRecord record;
			record.indexed = true;
			record.indexBuffer = IndexBuffer;
			record.indexOffset = IndexOffset;
			record.indexFormat = Indices;
			record.arguments = arguments;
			Record_Draw(record, *CurrentPipelineEntry);
		}
		return true;
	}

	void Copy_Texture(TextureId source, const TextureRegion &sourceRegion, TextureId destination,
		const TextureRegion &destinationRegion) override
	{
		const TextureEntry *from = Find_Texture(source);
		const TextureEntry *to = Find_Texture(destination);
		if (from == nullptr || to == nullptr || Encoder != nil)
			return;
		[Copy_Encoder() copyFromTexture:from->texture sourceSlice:sourceRegion.slice sourceLevel:sourceRegion.level
			sourceOrigin:MTLOriginMake(sourceRegion.x, sourceRegion.y, sourceRegion.z)
			sourceSize:MTLSizeMake(sourceRegion.width, sourceRegion.height, sourceRegion.depth) toTexture:to->texture
			destinationSlice:destinationRegion.slice destinationLevel:destinationRegion.level
			destinationOrigin:MTLOriginMake(destinationRegion.x, destinationRegion.y, destinationRegion.z)];
		Flush_Loose_Copies();
	}

	ReadbackId Read_Texture(TextureId texture, const TextureRegion &region) override
	{
		const TextureEntry *entry = Find_Texture(texture);
		if (entry == nullptr || Encoder != nil || region.width == 0 || region.height == 0 || region.depth == 0 ||
			entry->desc.samples > 1)
			return {};
		const FormatInfo info = Format_Info(entry->desc.format);
		if (info.depth)
			return Read_Depth(*entry, region);
		if (info.blockBytes == 0)
			return {};
		auto readback = std::make_shared<ReadbackEntry>();
		readback->rowBytes = Blocks(region.width, info.blockWidth) * info.blockBytes;
		const std::uint32_t imageRows = Blocks(region.height, info.blockHeight);
		readback->rows = imageRows * region.depth;
		readback->buffer = [Gpu newBufferWithLength:readback->rowBytes * readback->rows options:MTLResourceStorageModeShared];
		[Copy_Encoder() copyFromTexture:entry->texture sourceSlice:region.slice sourceLevel:region.level
			sourceOrigin:MTLOriginMake(region.x, region.y, region.z)
			sourceSize:MTLSizeMake(region.width, region.height, region.depth) toBuffer:readback->buffer
			destinationOffset:0 destinationBytesPerRow:readback->rowBytes
			destinationBytesPerImage:readback->rowBytes * imageRows];
		id<MTLCommandBuffer> owner = InFrame ? Commands : LooseCopies;
		[owner addCompletedHandler:^(id<MTLCommandBuffer>) {
			readback->ready.store(true);
		}];
		Flush_Loose_Copies();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	bool Copy_Buffer(BufferId source, BufferId destination, std::uint32_t bytes) override
	{
		const auto from = Buffers.find(source.value), to = Buffers.find(destination.value);
		if (Encoder != nil || from == Buffers.end() || to == Buffers.end() || source.value == destination.value ||
			bytes == 0 || bytes > from->second.length || bytes > to->second.length)
			return false;
		[Copy_Encoder() copyFromBuffer:from->second sourceOffset:0 toBuffer:to->second destinationOffset:0 size:bytes];
		Flush_Loose_Copies();
		return true;
	}

	ReadbackId Read_Buffer(BufferId buffer, std::uint32_t offset, std::uint32_t bytes) override
	{
		const auto found = Buffers.find(buffer.value);
		if (found == Buffers.end() || Encoder != nil || bytes == 0 || offset > found->second.length ||
			bytes > found->second.length - offset)
			return {};
		auto readback = std::make_shared<ReadbackEntry>();
		readback->rowBytes = bytes;
		readback->rows = 1;
		readback->buffer = [Gpu newBufferWithLength:bytes options:MTLResourceStorageModeShared];
		[Copy_Encoder() copyFromBuffer:found->second sourceOffset:offset toBuffer:readback->buffer destinationOffset:0
			size:bytes];
		id<MTLCommandBuffer> owner = InFrame ? Commands : LooseCopies;
		[owner addCompletedHandler:^(id<MTLCommandBuffer>) {
			readback->ready.store(true);
		}];
		Flush_Loose_Copies();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	ReadbackId Read_Depth(const TextureEntry &entry, const TextureRegion &region)
	{
		if (entry.desc.kind != TextureKind::Texture2D || entry.desc.samples > 1 || region.depth != 1 || region.slice != 0 ||
			region.level >= entry.desc.levels)
			return {};
		const std::uint32_t levelWidth = std::max(1u, entry.desc.width >> region.level);
		const std::uint32_t levelHeight = std::max(1u, entry.desc.height >> region.level);
		if (region.x + region.width > levelWidth || region.y + region.height > levelHeight)
			return {};
		id<MTLRenderPipelineState> pipeline = Depth_Copy_Pipeline();
		if (pipeline == nil)
			return {};
		MTLTextureDescriptor *copyDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR32Float
			width:region.width height:region.height mipmapped:NO];
		copyDesc.usage = MTLTextureUsageRenderTarget;
		copyDesc.storageMode = MTLStorageModePrivate;
		id<MTLTexture> copy = [Gpu newTextureWithDescriptor:copyDesc];
		if (copy == nil)
			return {};
		if (Blit != nil)
		{
			[Blit endEncoding];
			Blit = nil;
		}
		if (!InFrame && LooseCopies == nil)
			LooseCopies = [Queue commandBuffer];
		id<MTLCommandBuffer> owner = InFrame ? Commands : LooseCopies;
		MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
		pass.colorAttachments[0].texture = copy;
		pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
		pass.colorAttachments[0].storeAction = MTLStoreActionStore;
		id<MTLRenderCommandEncoder> encoder = [owner renderCommandEncoderWithDescriptor:pass];
		encoder.label = @"depth readback";
		[encoder setRenderPipelineState:pipeline];
		[encoder setFragmentTexture:entry.texture atIndex:0];
		const std::uint32_t origin[4] = {region.x, region.y, region.level, 0};
		[encoder setFragmentBytes:origin length:sizeof(origin) atIndex:0];
		[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		[encoder endEncoding];
		auto readback = std::make_shared<ReadbackEntry>();
		readback->rowBytes = region.width * 4;
		readback->rows = region.height;
		readback->buffer = [Gpu newBufferWithLength:readback->rowBytes * readback->rows options:MTLResourceStorageModeShared];
		[Copy_Encoder() copyFromTexture:copy sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
			sourceSize:MTLSizeMake(region.width, region.height, 1) toBuffer:readback->buffer destinationOffset:0
			destinationBytesPerRow:readback->rowBytes destinationBytesPerImage:readback->rowBytes * readback->rows];
		[owner addCompletedHandler:^(id<MTLCommandBuffer>) {
			readback->ready.store(true);
		}];
		Flush_Loose_Copies();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	id<MTLRenderPipelineState> Depth_Copy_Pipeline()
	{
		if (DepthCopyPipeline != nil)
			return DepthCopyPipeline;
		MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
		desc.vertexFunction = PresentVertex;
		desc.fragmentFunction = DepthCopyFragment;
		desc.colorAttachments[0].pixelFormat = MTLPixelFormatR32Float;
		NSError *failure = nil;
		DepthCopyPipeline = [Gpu newRenderPipelineStateWithDescriptor:desc error:&failure];
		return DepthCopyPipeline;
	}

	bool Readback_Ready(ReadbackId readback) const override
	{
		const auto found = Readbacks.find(readback.value);
		return found != Readbacks.end() && found->second->ready.load();
	}

	bool Take_Readback(ReadbackId readback, void *destination, std::uint32_t rowPitch) override
	{
		const auto found = Readbacks.find(readback.value);
		if (found == Readbacks.end() || !found->second->ready.load())
			return false;
		const ReadbackEntry &entry = *found->second;
		const auto *source = static_cast<const std::uint8_t *>(entry.buffer.contents);
		auto *target = static_cast<std::uint8_t *>(destination);
		for (std::uint32_t row = 0; row < entry.rows; ++row)
			std::memcpy(target + std::size_t(row) * rowPitch, source + std::size_t(row) * entry.rowBytes, entry.rowBytes);
		Readbacks.erase(found);
		return true;
	}

	void Present_Texture(const PresentDesc &desc) override
	{
		const TextureEntry *source = Find_Texture(desc.source);
		if (!InFrame || source == nullptr)
			return;
		End_Open_Encoders();
		id<MTLTexture> target = Target_Texture(Backbuffer());
		if (target == nil)
			return;
		id<MTLRenderPipelineState> pipeline = Present_Pipeline(target.pixelFormat);
		if (pipeline == nil)
			return;
		const std::uint32_t useRamp = desc.gammaRamp != nullptr ? 1 : 0;
		if (useRamp)
			Load_Ramp(desc.gammaRamp);
		MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
		pass.colorAttachments[0].texture = target;
		pass.colorAttachments[0].loadAction = MTLLoadActionClear;
		pass.colorAttachments[0].storeAction = MTLStoreActionStore;
		pass.colorAttachments[0].clearColor =
			MTLClearColorMake(desc.clearColor[0], desc.clearColor[1], desc.clearColor[2], desc.clearColor[3]);
		id<MTLRenderCommandEncoder> encoder = [Commands renderCommandEncoderWithDescriptor:pass];
		encoder.label = @"present";
		const std::int64_t left = std::clamp<std::int64_t>(desc.destination.x, 0, target.width);
		const std::int64_t top = std::clamp<std::int64_t>(desc.destination.y, 0, target.height);
		const std::int64_t right =
			std::clamp<std::int64_t>(std::int64_t(desc.destination.x) + desc.destination.width, left, target.width);
		const std::int64_t bottom =
			std::clamp<std::int64_t>(std::int64_t(desc.destination.y) + desc.destination.height, top, target.height);
		if (right > left && bottom > top)
		{
			const bool exact = std::uint64_t(right - left) == source->texture.width &&
				std::uint64_t(bottom - top) == source->texture.height;
			[encoder setRenderPipelineState:pipeline];
			[encoder setViewport:(MTLViewport){double(desc.destination.x), double(desc.destination.y),
				double(desc.destination.width), double(desc.destination.height), 0.0, 1.0}];
			[encoder setScissorRect:(MTLScissorRect){NSUInteger(left), NSUInteger(top), NSUInteger(right - left),
				NSUInteger(bottom - top)}];
			[encoder setFragmentTexture:source->Sampled() atIndex:0];
			[encoder setFragmentSamplerState:exact ? PresentNearest : PresentLinear atIndex:0];
			[encoder setFragmentTexture:Ramp atIndex:1];
			[encoder setFragmentSamplerState:PresentLinear atIndex:1];
			[encoder setFragmentBytes:&useRamp length:sizeof(useRamp) atIndex:0];
			[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
		}
		[encoder endEncoding];
		++Stats.passes;
	}

	void Push_Label(const char *label) override
	{
		NSString *text = @(label ? label : "");
		if (Encoder != nil)
			[Encoder pushDebugGroup:text];
		else if (Commands != nil)
			[Commands pushDebugGroup:text];
		LabelOnEncoder.push_back(Encoder != nil);
		if (Recorder)
			Recording.labels.emplace_back(label ? label : "");
	}

	void Pop_Label() override
	{
		if (LabelOnEncoder.empty())
			return;
		const bool onEncoder = LabelOnEncoder.back();
		LabelOnEncoder.pop_back();
		if (!Recording.labels.empty())
			Recording.labels.pop_back();
		if (onEncoder && Encoder != nil)
			[Encoder popDebugGroup];
		else if (!onEncoder && Commands != nil)
			[Commands popDebugGroup];
	}

	void Set_Recorder(DrawRecorder *recorder) override
	{
		Recorder = recorder;
		if (!Recorder)
			Recording.labels.clear();
	}

	const FrameStats &Last_Frame_Stats() const override { return Finished; }

private:
	struct PipelineEntry
	{
		id<MTLRenderPipelineState> state;
		id<MTLDepthStencilState> depthStencil;
		MTLPrimitiveType primitive = MTLPrimitiveTypeTriangle;
		MTLCullMode cull = MTLCullModeNone;
		MTLWinding winding = MTLWindingClockwise;
		MTLTriangleFillMode fill = MTLTriangleFillModeFill;
		MTLDepthClipMode depthClip = MTLDepthClipModeClip;
		RecordedPipeline recorded;
	};

	void Record_Draw(DrawRecord record, const PipelineEntry &pipeline)
	{
		record.pipeline = CurrentPipeline;
		const auto layout = Layouts.find(pipeline.recorded.desc.vertexLayout.value);
		Recording.Emit(*Recorder, record, pipeline.recorded, layout == Layouts.end() ? nullptr : &layout->second,
			RecordedVertexTextures.data(), RecordedPixelTextures.data(), RecordedUniforms,
			[this](BufferId id, std::uint32_t offset, std::uint32_t bytes) -> const void * {
				if (bytes == 0 || Transient.count(id.value) == 0)
					return nullptr;
				const auto found = Buffers.find(id.value);
				if (found == Buffers.end() || offset >= found->second.length || bytes > found->second.length - offset)
					return nullptr;
				return static_cast<const std::uint8_t *>(found->second.contents) + offset;
			});
	}

	const TextureEntry *Find_Texture(TextureId texture) const
	{
		const auto found = Textures.find(texture.value);
		return found == Textures.end() ? nullptr : &found->second;
	}

	id<MTLTexture> Target_Texture(TextureId texture)
	{
		if (texture.value == BackbufferTextureValue && Layer != nil)
		{
			if (Drawable == nil && !DrawableSkipped)
			{
				const CGSize size = Layer.drawableSize;
				if (Window_Minimized() || size.width < 1.0 || size.height < 1.0)
				{
					DrawableSkipped = true;
					++WaitStats.skippedFrames;
					return nil;
				}
				const auto acquireStart = std::chrono::steady_clock::now();
				Drawable = [Layer nextDrawable];
				WaitStats.acquireMs +=
					std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - acquireStart).count();
				if (Drawable == nil)
				{
					DrawableSkipped = true;
					++WaitStats.skippedFrames;
				}
			}
			return Drawable.texture;
		}
		const TextureEntry *entry = Find_Texture(texture);
		return entry ? entry->texture : nil;
	}

	void Note_Target_Size(id<MTLTexture> texture, std::uint32_t level)
	{
		TargetWidth = std::max<std::uint32_t>(1, std::uint32_t(texture.width) >> level);
		TargetHeight = std::max<std::uint32_t>(1, std::uint32_t(texture.height) >> level);
	}

	id<MTLBlitCommandEncoder> Upload_Encoder()
	{
		if (InFrame)
		{
			if (UploadBlit == nil)
				UploadBlit = [Uploads blitCommandEncoder];
			return UploadBlit;
		}
		if (LooseUploads == nil)
			LooseUploads = [Queue commandBuffer];
		if (UploadBlit == nil)
			UploadBlit = [LooseUploads blitCommandEncoder];
		return UploadBlit;
	}

	void Flush_Loose_Uploads()
	{
		if (InFrame || LooseUploads == nil)
			return;
		[UploadBlit endEncoding];
		UploadBlit = nil;
		[LooseUploads commit];
		LooseUploads = nil;
	}

	id<MTLBlitCommandEncoder> Copy_Encoder()
	{
		if (InFrame)
		{
			if (Blit == nil)
				Blit = [Commands blitCommandEncoder];
			return Blit;
		}
		if (LooseCopies == nil)
			LooseCopies = [Queue commandBuffer];
		if (Blit == nil)
			Blit = [LooseCopies blitCommandEncoder];
		return Blit;
	}

	void Flush_Loose_Copies()
	{
		if (InFrame || LooseCopies == nil)
			return;
		[Blit endEncoding];
		Blit = nil;
		[LooseCopies commit];
		LooseCopies = nil;
	}

	void End_Open_Encoders()
	{
		if (Encoder != nil)
		{
			[Encoder endEncoding];
			Encoder = nil;
		}
		if (Blit != nil)
		{
			[Blit endEncoding];
			Blit = nil;
		}
	}

	id<MTLRenderPipelineState> Present_Pipeline(MTLPixelFormat format)
	{
		const auto found = PresentPipelines.find(format);
		if (found != PresentPipelines.end())
			return found->second;
		MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
		desc.vertexFunction = PresentVertex;
		desc.fragmentFunction = PresentFragment;
		desc.colorAttachments[0].pixelFormat = format;
		NSError *failure = nil;
		id<MTLRenderPipelineState> state = [Gpu newRenderPipelineStateWithDescriptor:desc error:&failure];
		PresentPipelines[format] = state;
		return state;
	}

	void Load_Ramp(const std::uint16_t *ramp)
	{
		std::array<std::uint16_t, PresentRampEntries * 4> texels{};
		for (NSUInteger i = 0; i < PresentRampEntries; ++i)
		{
			texels[i * 4 + 0] = ramp[i];
			texels[i * 4 + 1] = ramp[PresentRampEntries + i];
			texels[i * 4 + 2] = ramp[PresentRampEntries * 2 + i];
			texels[i * 4 + 3] = 0xFFFF;
		}
		if (texels == LoadedRamp)
			return;
		LoadedRamp = texels;
		id<MTLTexture> next = [Gpu newTextureWithDescriptor:[MTLTextureDescriptor
			texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Unorm width:PresentRampEntries height:1 mipmapped:NO]];
		[next replaceRegion:MTLRegionMake2D(0, 0, PresentRampEntries, 1) mipmapLevel:0 withBytes:texels.data()
			bytesPerRow:PresentRampEntries * 8];
		Ramp = next;
	}

	id<MTLDevice> Gpu;
	CAMetalLayer *Layer;
	id<MTLCommandQueue> Queue;
	dispatch_semaphore_t InFlight;
	FrameWaitStats WaitStats;
	bool DrawableSkipped = false;
	Capabilities Capability;

	id<MTLCommandBuffer> Commands;
	id<MTLCommandBuffer> Uploads;
	id<MTLCommandBuffer> LooseUploads;
	id<MTLCommandBuffer> LooseCopies;
	id<MTLRenderCommandEncoder> Encoder;
	id<MTLBlitCommandEncoder> Blit;
	id<MTLBlitCommandEncoder> UploadBlit;
	id<CAMetalDrawable> Drawable;

	std::unordered_map<std::uint32_t, id<MTLBuffer>> Buffers;
	std::unordered_map<std::uint32_t, bool> Transient;
	std::unordered_map<std::uint32_t, TextureEntry> Textures;
	struct SamplerEntry
	{
		id<MTLSamplerState> state;
		bool linear;
	};
	std::unordered_map<std::uint32_t, SamplerEntry> Samplers;
	std::map<SamplerKey, SamplerId> SamplerIds;
	std::unordered_map<std::uint32_t, VertexLayoutDesc> Layouts;
	std::unordered_map<std::uint32_t, PipelineEntry> Pipelines;
	std::unordered_map<std::uint32_t, id<MTLComputePipelineState>> ComputePipelines;
	MetalShaders::ShaderSet Shaders;
	std::unordered_map<std::uint32_t, std::shared_ptr<ReadbackEntry>> Readbacks;
	std::unordered_map<NSUInteger, id<MTLRenderPipelineState>> PresentPipelines;
	std::array<FrameSlot, FramesInFlight> Slots;

	id<MTLFunction> PresentVertex;
	id<MTLFunction> PresentFragment;
	id<MTLFunction> DepthCopyFragment;
	id<MTLRenderPipelineState> DepthCopyPipeline;
	id<MTLTexture> Ramp;
	std::array<std::uint16_t, PresentRampEntries * 4> LoadedRamp{};
	id<MTLSamplerState> PresentLinear;
	id<MTLSamplerState> PresentNearest;

	std::uint32_t NextId = BackbufferTextureValue + 1;
	std::uint64_t OwnedBytes = 0;
	std::uint64_t TransientHeldBytes = 0;
	std::uint64_t TransientPeakBytes = 0;
	std::uint64_t FrameIndex = 0;
	bool InFrame = false;
	std::uint64_t LooseUploadCount = 0;
	std::uint32_t BackbufferWidth = 0;
	std::uint32_t BackbufferHeight = 0;
	std::uint32_t TargetWidth = 0;
	std::uint32_t TargetHeight = 0;
	PipelineId CurrentPipeline;
	const PipelineEntry *CurrentPipelineEntry = nullptr;
	BufferId IndexBuffer;
	id<MTLBuffer> CurrentIndexBuffer = nil;
	std::uint32_t IndexOffset = 0;
	IndexFormat Indices = IndexFormat::UInt16;
	std::vector<bool> LabelOnEncoder;
	DrawRecorder *Recorder = nullptr;
	DrawRecording Recording;
	std::array<UniformBinding, 2> RecordedUniforms{};
	std::array<StorageBinding, StorageSlotCount * 2> BoundStorage{};
	std::array<std::uint64_t, StorageSlotCount * 2> BoundStorageLength{};
	std::array<TextureBinding, MaxVertexTextures> RecordedVertexTextures{};
	std::array<TextureBinding, MaxPixelTextures> RecordedPixelTextures{};
	FrameStats Stats;
	FrameStats Finished;
	std::chrono::steady_clock::time_point FrameStart;
	std::chrono::steady_clock::time_point FirstPassStart;
	bool FirstPassSeen = false;
	std::atomic<double> GpuMilliseconds{0.0};
};
}

std::unique_ptr<Device> Create_Metal_Device(void *nativeWindow, bool offscreen, std::string *error)
{
	id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
	if (gpu == nil)
	{
		if (error)
			*error = "no Metal device";
		return nullptr;
	}
	CAMetalLayer *layer = offscreen ? nil : (__bridge CAMetalLayer *)nativeWindow;
	if (!offscreen && layer == nil)
	{
		if (error)
			*error = "the Metal backend needs a CAMetalLayer";
		return nullptr;
	}
	auto device = std::make_unique<MetalDevice>(gpu, layer);
	if (!device->Ready(error))
		return nullptr;
	return device;
}
}
