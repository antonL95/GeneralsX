#include "GpuRun.h"

#import <Metal/Metal.h>

#include <cstring>

namespace ShaderTrial
{
namespace
{

MTLVertexFormat formatFor(unsigned source)
{
	switch (source)
	{
		case 0: case 1: case 6: case 7: return MTLVertexFormatFloat3;
		case 2: case 3: return MTLVertexFormatFloat2;
		case 4: return MTLVertexFormatUChar4Normalized_BGRA;
	}
	return MTLVertexFormatInvalid;
}

constexpr unsigned trialStreamBuffer = 0;

MTLVertexFormat formatFor(const VertexAttribute &attribute)
{
	switch (attribute.format)
	{
		case AttributeFormat::FromSource: return formatFor(attribute.source);
		case AttributeFormat::Float1: return MTLVertexFormatFloat;
		case AttributeFormat::Float2: return MTLVertexFormatFloat2;
		case AttributeFormat::Float3: return MTLVertexFormatFloat3;
		case AttributeFormat::Float4: return MTLVertexFormatFloat4;
		case AttributeFormat::Color: return MTLVertexFormatUChar4Normalized_BGRA;
	}
	return MTLVertexFormatInvalid;
}

size_t offsetFor(unsigned source)
{
	switch (source)
	{
		case 0: return offsetof(CapturedVertex, position);
		case 1: return offsetof(CapturedVertex, normal);
		case 2: return offsetof(CapturedVertex, uv);
		case 3: return offsetof(CapturedVertex, uv1);
		case 4: return offsetof(CapturedVertex, color);
		case 6: return offsetof(CapturedVertex, tangent);
		case 7: return offsetof(CapturedVertex, bitangent);
	}
	return 0;
}

MTLSamplerAddressMode addressFor(const CapturedSampler &sampler, uint32_t state)
{
	for (const auto &[key, value] : sampler.states)
		if (key == state)
			return value == 3 ? MTLSamplerAddressModeClampToEdge : MTLSamplerAddressModeRepeat;
	return MTLSamplerAddressModeRepeat;
}

std::string describe(NSError *error)
{
	return error ? std::string(error.localizedDescription.UTF8String) : std::string("unknown Metal error");
}

}

std::optional<Frame> renderMetal(const Capture &capture, const GpuProgram &program, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height, std::string &error)
{
	@autoreleasepool
	{
		id<MTLDevice> device = MTLCreateSystemDefaultDevice();
		if (!device)
		{
			error = "no Metal device";
			return std::nullopt;
		}
		NSError *failure = nil;
		MTLCompileOptions *options = [MTLCompileOptions new];
		options.preserveInvariance = YES;
		options.mathMode = MTLMathModeSafe;
		id<MTLLibrary> vertexLibrary = [device newLibraryWithSource:[NSString stringWithUTF8String:program.vertexMsl.c_str()]
			options:options error:&failure];
		if (!vertexLibrary)
		{
			error = "vertex MSL: " + describe(failure);
			return std::nullopt;
		}
		id<MTLLibrary> pixelLibrary = [device newLibraryWithSource:[NSString stringWithUTF8String:program.pixelMsl.c_str()]
			options:options error:&failure];
		if (!pixelLibrary)
		{
			error = "pixel MSL: " + describe(failure);
			return std::nullopt;
		}

		MTLVertexDescriptor *vertexDescriptor = [MTLVertexDescriptor vertexDescriptor];
		for (const auto &attribute : program.attributes)
		{
			vertexDescriptor.attributes[attribute.location].format = formatFor(attribute);
			vertexDescriptor.attributes[attribute.location].offset =
				attribute.format == AttributeFormat::FromSource ? offsetFor(attribute.source) : attribute.offset;
			vertexDescriptor.attributes[attribute.location].bufferIndex = trialStreamBuffer;
		}
		vertexDescriptor.layouts[trialStreamBuffer].stride = program.stream ? program.stream->stride : sizeof(CapturedVertex);

		MTLRenderPipelineDescriptor *pipelineDescriptor = [MTLRenderPipelineDescriptor new];
		MTLFunctionConstantValues *constants = [MTLFunctionConstantValues new];
		pipelineDescriptor.vertexFunction = [vertexLibrary newFunctionWithName:
			[NSString stringWithUTF8String:program.vertexEntry.c_str()] constantValues:constants error:&failure];
		pipelineDescriptor.fragmentFunction = [pixelLibrary newFunctionWithName:
			[NSString stringWithUTF8String:program.pixelEntry.c_str()] constantValues:constants error:&failure];
		if (!pipelineDescriptor.vertexFunction || !pipelineDescriptor.fragmentFunction)
		{
			error = "Metal entry point: " + describe(failure);
			return std::nullopt;
		}
		pipelineDescriptor.vertexDescriptor = vertexDescriptor;
		pipelineDescriptor.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA32Float;
		pipelineDescriptor.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
		id<MTLRenderPipelineState> pipeline = [device newRenderPipelineStateWithDescriptor:pipelineDescriptor error:&failure];
		if (!pipeline)
		{
			error = "pipeline: " + describe(failure);
			return std::nullopt;
		}
		MTLDepthStencilDescriptor *depthDescriptor = [MTLDepthStencilDescriptor new];
		depthDescriptor.depthCompareFunction = MTLCompareFunctionLess;
		depthDescriptor.depthWriteEnabled = YES;
		id<MTLDepthStencilState> depthState = [device newDepthStencilStateWithDescriptor:depthDescriptor];

		MTLTextureDescriptor *colorDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float
			width:width height:height mipmapped:NO];
		colorDescriptor.usage = MTLTextureUsageRenderTarget;
		colorDescriptor.storageMode = MTLStorageModePrivate;
		id<MTLTexture> color = [device newTextureWithDescriptor:colorDescriptor];
		MTLTextureDescriptor *depthTextureDescriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
			width:width height:height mipmapped:NO];
		depthTextureDescriptor.usage = MTLTextureUsageRenderTarget;
		depthTextureDescriptor.storageMode = MTLStorageModePrivate;
		id<MTLTexture> depth = [device newTextureWithDescriptor:depthTextureDescriptor];

		id<MTLBuffer> vertices = program.stream ?
			[device newBufferWithBytes:program.stream->bytes.data() length:program.stream->bytes.size()
				options:MTLResourceStorageModeShared] :
			[device newBufferWithBytes:capture.vertices.data() length:capture.vertices.size() * sizeof(CapturedVertex)
				options:MTLResourceStorageModeShared];
		id<MTLBuffer> indices = [device newBufferWithBytes:capture.indices.data()
			length:capture.indices.size() * sizeof(uint32_t) options:MTLResourceStorageModeShared];
		const size_t rowBytes = static_cast<size_t>(width) * 16;
		id<MTLBuffer> readback = [device newBufferWithLength:rowBytes * height options:MTLResourceStorageModeShared];

		std::vector<id<MTLTexture>> textures;
		std::vector<id<MTLSamplerState>> samplers;
		for (const auto &sampler : capture.samplers)
		{
			MTLTextureDescriptor *descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
				width:sampler.image.width height:sampler.image.height mipmapped:NO];
			if (sampler.image.volume)
			{
				descriptor.textureType = MTLTextureType3D;
				descriptor.depth = sampler.image.depth;
			}
			id<MTLTexture> texture = [device newTextureWithDescriptor:descriptor];
			[texture replaceRegion:MTLRegionMake3D(0, 0, 0, sampler.image.width, sampler.image.height, sampler.image.depth)
				mipmapLevel:0 slice:0 withBytes:sampler.image.rgba.data() bytesPerRow:sampler.image.width * 4
				bytesPerImage:sampler.image.width * sampler.image.height * 4];
			textures.push_back(texture);
			MTLSamplerDescriptor *samplerDescriptor = [MTLSamplerDescriptor new];
			samplerDescriptor.minFilter = MTLSamplerMinMagFilterLinear;
			samplerDescriptor.magFilter = MTLSamplerMinMagFilterLinear;
			samplerDescriptor.mipFilter = MTLSamplerMipFilterNotMipmapped;
			samplerDescriptor.sAddressMode = addressFor(sampler, 1);
			samplerDescriptor.tAddressMode = addressFor(sampler, 2);
			samplerDescriptor.rAddressMode = addressFor(sampler, 3);
			samplers.push_back([device newSamplerStateWithDescriptor:samplerDescriptor]);
		}

		id<MTLCommandQueue> queue = [device newCommandQueue];
		id<MTLCommandBuffer> commands = [queue commandBuffer];
		MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
		pass.colorAttachments[0].texture = color;
		pass.colorAttachments[0].loadAction = MTLLoadActionClear;
		pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
		pass.colorAttachments[0].storeAction = MTLStoreActionStore;
		pass.depthAttachment.texture = depth;
		pass.depthAttachment.loadAction = MTLLoadActionClear;
		pass.depthAttachment.clearDepth = 1.0;
		pass.depthAttachment.storeAction = MTLStoreActionDontCare;
		id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
		[encoder setRenderPipelineState:pipeline];
		[encoder setDepthStencilState:depthState];
		[encoder setCullMode:MTLCullModeNone];
		[encoder setVertexBuffer:vertices offset:0 atIndex:trialStreamBuffer];
		if (program.buffers.empty())
		{
			[encoder setVertexBytes:&vsConstants length:sizeof(vsConstants) atIndex:program.vertexConstantBinding];
			[encoder setFragmentBytes:&psConstants length:sizeof(psConstants) atIndex:program.pixelConstantBinding];
		}
		for (const auto &uniform : program.buffers)
		{
			id<MTLBuffer> buffer = [device newBufferWithBytes:uniform.bytes.data() length:uniform.bytes.size()
				options:MTLResourceStorageModeShared];
			if (uniform.vertex)
				[encoder setVertexBuffer:buffer offset:0 atIndex:uniform.metalVertexIndex];
			if (uniform.pixel)
				[encoder setFragmentBuffer:buffer offset:0 atIndex:uniform.metalPixelIndex];
		}
		if (!program.push.empty())
		{
			[encoder setVertexBytes:program.push.data() length:program.push.size() atIndex:program.pushMetalVertexIndex];
			[encoder setFragmentBytes:program.push.data() length:program.push.size() atIndex:program.pushMetalPixelIndex];
		}
		if (program.crop)
		{
			const auto &[scaleX, scaleY, offsetX, offsetY] = *program.crop;
			MTLViewport viewport;
			viewport.width = double(scaleX) * width;
			viewport.originX = double(offsetX + 1.0f - scaleX) * 0.5 * width;
			viewport.height = double(scaleY) * height;
			viewport.originY = double(1.0f - offsetY) * 0.5 * height - double(scaleY) * 0.5 * height;
			viewport.znear = 0.0;
			viewport.zfar = 1.0;
			[encoder setViewport:viewport];
		}
		for (size_t i = 0; i < capture.samplers.size(); ++i)
		{
			unsigned index = capture.samplers[i].slot;
			for (const auto &[slot, binding] : program.textureBindings)
				if (slot == capture.samplers[i].slot)
					index = binding;
			[encoder setFragmentTexture:textures[i] atIndex:index];
			[encoder setFragmentSamplerState:samplers[i] atIndex:index];
		}
		[encoder drawIndexedPrimitives:MTLPrimitiveTypeTriangle indexCount:capture.indices.size()
			indexType:MTLIndexTypeUInt32 indexBuffer:indices indexBufferOffset:0];
		[encoder endEncoding];
		id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
		[blit copyFromTexture:color sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
			sourceSize:MTLSizeMake(width, height, 1) toBuffer:readback destinationOffset:0
			destinationBytesPerRow:rowBytes destinationBytesPerImage:rowBytes * height];
		[blit endEncoding];
		[commands commit];
		[commands waitUntilCompleted];
		if (commands.error)
		{
			error = "command buffer: " + describe(commands.error);
			return std::nullopt;
		}
		Frame frame;
		frame.width = width;
		frame.height = height;
		frame.rgba.resize(static_cast<size_t>(width) * height * 4);
		std::memcpy(frame.rgba.data(), readback.contents, frame.rgba.size() * sizeof(float));
		return frame;
	}
}

}
