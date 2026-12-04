#import <Metal/Metal.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace
{
constexpr const char *ClipSource = R"(
#include <metal_stdlib>
using namespace metal;
struct ClipOut
{
	float4 position [[position]];
	float clip [[clip_distance]] [1];
};
vertex ClipOut clip_vertex(uint id [[vertex_id]], constant float *distances [[buffer(0)]])
{
	const float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
	ClipOut out;
	out.position = float4(corners[id], 0.5, 1.0);
	out.clip[0] = distances[id];
	return out;
}
fragment float4 clip_fragment()
{
	return float4(1.0, 1.0, 1.0, 1.0);
}
)";

constexpr std::uint32_t Size = 4;

struct ClipRig
{
	id<MTLDevice> device = nil;
	id<MTLCommandQueue> queue = nil;
	id<MTLRenderPipelineState> pipeline = nil;
};

ClipRig Make_Rig()
{
	ClipRig rig;
	rig.device = MTLCreateSystemDefaultDevice();
	if (!rig.device)
		return rig;
	rig.queue = [rig.device newCommandQueue];
	NSError *error = nil;
	MTLCompileOptions *options = [MTLCompileOptions new];
	id<MTLLibrary> library = [rig.device newLibraryWithSource:@(ClipSource) options:options error:&error];
	EXPECT_TRUE(library) << (error ? error.localizedDescription.UTF8String : "");
	if (!library)
		return rig;
	MTLRenderPipelineDescriptor *desc = [MTLRenderPipelineDescriptor new];
	desc.vertexFunction = [library newFunctionWithName:@"clip_vertex"];
	desc.fragmentFunction = [library newFunctionWithName:@"clip_fragment"];
	desc.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA8Unorm;
	rig.pipeline = [rig.device newRenderPipelineStateWithDescriptor:desc error:&error];
	EXPECT_TRUE(rig.pipeline) << (error ? error.localizedDescription.UTF8String : "");
	return rig;
}

std::uint32_t Covered_Pixels(const ClipRig &rig, const float (&distances)[3])
{
	MTLTextureDescriptor *textureDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
		width:Size height:Size mipmapped:NO];
	textureDesc.usage = MTLTextureUsageRenderTarget;
	textureDesc.storageMode = MTLStorageModeShared;
	id<MTLTexture> target = [rig.device newTextureWithDescriptor:textureDesc];
	MTLRenderPassDescriptor *pass = [MTLRenderPassDescriptor renderPassDescriptor];
	pass.colorAttachments[0].texture = target;
	pass.colorAttachments[0].loadAction = MTLLoadActionClear;
	pass.colorAttachments[0].storeAction = MTLStoreActionStore;
	pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0);
	id<MTLCommandBuffer> commands = [rig.queue commandBuffer];
	id<MTLRenderCommandEncoder> encoder = [commands renderCommandEncoderWithDescriptor:pass];
	[encoder setRenderPipelineState:rig.pipeline];
	[encoder setVertexBytes:distances length:sizeof(distances) atIndex:0];
	[encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
	[encoder endEncoding];
	[commands commit];
	[commands waitUntilCompleted];
	std::vector<std::uint32_t> pixels(Size * Size);
	[target getBytes:pixels.data() bytesPerRow:Size * 4 fromRegion:MTLRegionMake2D(0, 0, Size, Size) mipmapLevel:0];
	std::uint32_t covered = 0;
	for (std::uint32_t pixel : pixels)
		covered += pixel != 0 ? 1 : 0;
	return covered;
}

TEST(MetalClip, ZeroDistanceDoesNotClip)
{
	const ClipRig rig = Make_Rig();
	ASSERT_TRUE(rig.pipeline);
	EXPECT_EQ(Covered_Pixels(rig, {0.0f, 0.0f, 0.0f}), Size * Size);
}

TEST(MetalClip, NegativeDistanceClips)
{
	const ClipRig rig = Make_Rig();
	ASSERT_TRUE(rig.pipeline);
	EXPECT_EQ(Covered_Pixels(rig, {-1.0f, -1.0f, -1.0f}), 0u);
}

TEST(MetalClip, VertexOnThePlaneKeepsTheTriangle)
{
	const ClipRig rig = Make_Rig();
	ASSERT_TRUE(rig.pipeline);
	EXPECT_EQ(Covered_Pixels(rig, {0.0f, 1.0f, 1.0f}), Size * Size);
}
}
