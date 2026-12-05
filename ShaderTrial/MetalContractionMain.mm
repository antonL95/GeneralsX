#import <Metal/Metal.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#pragma clang fp contract(off)

namespace
{
struct Case
{
	const char *name;
	const char *body;
	const char *expected;
};

const Case cases[] = {
	{"one expression", "o[i] = a[i] * b[i] + c[i];", "fused"},
	{"split statement", "float p = a[i] * b[i];\n\to[i] = p + c[i];", "split"},
	{"parenthesised product", "o[i] = (a[i] * b[i]) + c[i];", "fused"},
	{"subtracted product", "o[i] = c[i] - a[i] * b[i];", "fused-subtracted"},
	{"negated product", "o[i] = -(a[i] * b[i]) + c[i];", "split-subtracted"},
	{"product behind a guard", "o[i] = (a[i] == 0.0 ? 0.0 : a[i] * b[i]) + c[i];", "split"},
	{"same type constructor", "o[i] = float(a[i] * b[i]) + c[i];", "fused"},
	{"split through a variable", "float p = a[i] * b[i];\n\tfloat q = p;\n\to[i] = q + c[i];", "split"},
	{"two products", "o[i] = a[i] * b[i] + c[i] * d[i];", "fused-left"},
	{"swizzle of a vector product", "float2 p = float2(a[i], c[i]) * float2(b[i], 1.0);\n\to[i] = (float2(a[i], c[i]) * float2(b[i], 1.0)).x + c[i];", "split"},
};

float rounded(float a, float b, float c)
{
	volatile float product = a * b;
	volatile float sum = product + c;
	return sum;
}

float roundedSubtract(float a, float b, float c)
{
	volatile float product = a * b;
	volatile float sum = c - product;
	return sum;
}
}

int main()
{
	@autoreleasepool
	{
		id<MTLDevice> device = MTLCreateSystemDefaultDevice();
		if (!device)
		{
			std::fprintf(stderr, "no Metal device\n");
			return 2;
		}
		const size_t count = 1u << 16;
		std::mt19937 random(12345);
		std::uniform_real_distribution<float> unit(-4.0f, 4.0f);
		std::vector<float> a(count), b(count), c(count), d(count);
		for (size_t i = 0; i < count; ++i)
		{
			a[i] = unit(random);
			b[i] = unit(random);
			d[i] = unit(random);
			c[i] = -a[i] * b[i] * (1.0f + unit(random) * 1e-3f);
		}
		const auto buffer = [&](const std::vector<float> &values) {
			return [device newBufferWithBytes:values.data() length:values.size() * sizeof(float) options:MTLResourceStorageModeShared];
		};
		id<MTLBuffer> inputs[4] = {buffer(a), buffer(b), buffer(c), buffer(d)};
		id<MTLBuffer> output = [device newBufferWithLength:count * sizeof(float) options:MTLResourceStorageModeShared];
		id<MTLCommandQueue> queue = [device newCommandQueue];
		unsigned failures = 0;
		for (const Case &test : cases)
		{
			const std::string source = std::string("#include <metal_stdlib>\nusing namespace metal;\n"
				"kernel void probe(device const float *a [[buffer(0)]], device const float *b [[buffer(1)]], device const float *c [[buffer(2)]], "
				"device const float *d [[buffer(3)]], device float *o [[buffer(4)]], uint i [[thread_position_in_grid]])\n{\n\t") +
				test.body + "\n}\n";
			MTLCompileOptions *options = [MTLCompileOptions new];
			options.preserveInvariance = YES;
			options.mathMode = MTLMathModeSafe;
			NSError *failure = nil;
			id<MTLLibrary> library = [device newLibraryWithSource:@(source.c_str()) options:options error:&failure];
			id<MTLComputePipelineState> pipeline = library ? [device newComputePipelineStateWithFunction:[library newFunctionWithName:@"probe"] error:&failure] : nil;
			if (!pipeline)
			{
				std::printf("case\t%s\tcompile failed: %s\n", test.name, failure ? failure.localizedDescription.UTF8String : "unknown");
				++failures;
				continue;
			}
			id<MTLCommandBuffer> commands = [queue commandBuffer];
			id<MTLComputeCommandEncoder> encoder = [commands computeCommandEncoder];
			[encoder setComputePipelineState:pipeline];
			for (NSUInteger index = 0; index < 4; ++index)
				[encoder setBuffer:inputs[index] offset:0 atIndex:index];
			[encoder setBuffer:output offset:0 atIndex:4];
			[encoder dispatchThreads:MTLSizeMake(count, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
			[encoder endEncoding];
			[commands commit];
			[commands waitUntilCompleted];
			const float *result = static_cast<const float *>(output.contents);
			unsigned matchFused = 0, matchSplit = 0, distinguishing = 0;
			const std::string expected = test.expected;
			for (size_t i = 0; i < count; ++i)
			{
				float fused, split;
				if (expected == "fused-subtracted" || expected == "split-subtracted")
				{
					fused = std::fma(-a[i], b[i], c[i]);
					split = roundedSubtract(a[i], b[i], c[i]);
				}
				else if (expected == "fused-left")
				{
					const float right = rounded(c[i], d[i], 0.0f);
					fused = std::fma(a[i], b[i], right);
					split = std::fma(c[i], d[i], rounded(a[i], b[i], 0.0f));
				}
				else
				{
					fused = std::fma(a[i], b[i], c[i]);
					split = rounded(a[i], b[i], c[i]);
				}
				if (std::memcmp(&fused, &split, 4) == 0)
					continue;
				++distinguishing;
				matchFused += std::memcmp(&result[i], &fused, 4) == 0;
				matchSplit += std::memcmp(&result[i], &split, 4) == 0;
			}
			const bool wantFused = expected.rfind("split", 0) != 0;
			const bool pass = distinguishing > 0 && (wantFused ? matchFused == distinguishing : matchSplit == distinguishing);
			std::printf("case\t%s\texpected=%s\tdistinguishing=%u\tas-fused=%u\tas-%s=%u\t%s\n", test.name, test.expected, distinguishing,
				matchFused, expected == "fused-left" ? "right-fused" : "split", matchSplit, pass ? "ok" : "FAIL");
			failures += !pass;
		}
		std::printf("contraction\tcases=%zu\tfailures=%u\n", std::size(cases), failures);
		return failures ? 1 : 0;
	}
}
