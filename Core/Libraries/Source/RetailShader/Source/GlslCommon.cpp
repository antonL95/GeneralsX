#include "RetailShader/Glsl.h"

#include "RetailShader/Translator.h"

namespace RetailShader::Glsl
{

std::string uniformBlock(bool pixel, uint32_t floatRegisters, uint32_t intRegisters, bool clipPlanes)
{
	std::string registers;
	if (floatRegisters)
		registers += " vec4 c[" + std::to_string(floatRegisters) + "];";
	if (intRegisters)
		registers += " ivec4 i[" + std::to_string(intRegisters) + "];";
	return "layout(std140, set = 0, binding = " +
		std::to_string(pixel ? glslPixelConstantBinding : glslVertexConstantBinding) + ") uniform Constants {" + registers +
		" uint b; vec4 alphaTest; vec4 fogColor; vec4 fog; vec4 bumpMatrix[" + std::to_string(bumpStageCount) +
		"]; vec4 bumpLuminance[" + std::to_string(bumpStageCount) + "];" +
		(clipPlanes ? " vec4 clipPlanes[" + std::to_string(clipPlaneSlots) + "];" : std::string()) + " } U;\n";
}

std::string instanceBlock(bool pixel, uint32_t registers)
{
	return "layout(std140, set = 0, binding = " +
		std::to_string(pixel ? glslPixelInstanceBinding : glslVertexInstanceBinding) + ") uniform Instances { vec4 regs[" +
		std::to_string(registers) + "]; } I;\n";
}

std::string clipDistanceOutput()
{
	return "out float gl_ClipDistance[" + std::to_string(clipPlaneSlots) + "];\n";
}

std::string clipDistances(const std::string &position)
{
	std::string result;
	for (uint32_t plane = 0; plane < clipPlaneSlots; ++plane)
		result += "\tgl_ClipDistance[" + std::to_string(plane) + "] = dot(U.clipPlanes[" + std::to_string(plane) + "], " + position + ");\n";
	return result;
}

std::string alphaTestFunction()
{
	return "bool d_alpha_pass(float a, int unusedConstants)\n{\n"
		"\tif (U.alphaTest.x == 0.0) return true;\n"
		"\tfloat v = floor(clamp(a, 0.0, 1.0) * 255.0 + 0.5);\n\tfloat r = U.alphaTest.y;\n\tint f = int(U.alphaTest.z);\n"
		"\tif (f == 1) return false;\n\tif (f == 2) return v < r;\n\tif (f == 3) return v == r;\n"
		"\tif (f == 4) return v <= r;\n\tif (f == 5) return v > r;\n\tif (f == 6) return v != r;\n"
		"\tif (f == 7) return v >= r;\n\treturn true;\n}\n";
}

std::string fogFactorFunction()
{
	return "float d_fog_factor(float vertexFog, float depth, int unusedConstants)\n{\n"
		"\tint mode = int(U.fog.x);\n\tif (mode == 1) return clamp(vertexFog, 0.0, 1.0);\n"
		"\tif (mode == 2) return clamp(exp(-depth * U.fog.w), 0.0, 1.0);\n"
		"\tif (mode == 3) { float d = depth * U.fog.w; return clamp(exp(-d * d), 0.0, 1.0); }\n"
		"\tif (mode == 4) return clamp((U.fog.z - depth) / max(U.fog.z - U.fog.y, 1.0e-6), 0.0, 1.0);\n"
		"\treturn 1.0;\n}\n";
}

std::string samplerType(uint8_t kind)
{
	switch (static_cast<TextureKind>(kind))
	{
		case TextureKind::Cube: return "samplerCube";
		case TextureKind::Volume: return "sampler3D";
		default: return "sampler2D";
	}
}

}
