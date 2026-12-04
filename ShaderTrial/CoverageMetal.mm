#include "CoverageMetal.h"

#import <Metal/Metal.h>

namespace ShaderTrial
{

bool compileMsl(const std::string &source, std::string &error)
{
	static id<MTLDevice> device = MTLCreateSystemDefaultDevice();
	if (!device)
	{
		error = "no Metal device";
		return false;
	}
	@autoreleasepool
	{
		NSError *failure = nil;
		MTLCompileOptions *options = [MTLCompileOptions new];
		options.preserveInvariance = YES;
		id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()]
			options:options error:&failure];
		if (!library)
		{
			error = failure ? failure.localizedDescription.UTF8String : "unknown Metal error";
			return false;
		}
	}
	return true;
}

}
