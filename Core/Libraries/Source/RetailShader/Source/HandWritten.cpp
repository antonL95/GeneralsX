#include "RetailShader/HandWritten.h"

#include "RetailShader/Glsl.h"

#include "HandWrittenSpirv.h"

#include <stdexcept>
#include <string>
#include <vector>

namespace RetailShader
{
namespace
{

constexpr uint64_t hashBloomExtract = 0xd52018d32cedbe06ull;
constexpr uint64_t hashBloomBlur4Tap = 0x3e75919bf6a787faull;
constexpr uint64_t hashBloomCompositeHdr = 0x6c594c6bd28a029cull;
constexpr uint64_t hashPostCopy = 0x72ff24ebd721eea8ull;
constexpr uint64_t hashBloomComposite = 0x9182f4f7896edfd5ull;
constexpr uint64_t hashToneMapOnly = 0xc9fd6d7d985ed10aull;
constexpr uint64_t hashPostFxaa = 0xca7afaa69476bb3full;
constexpr uint64_t hashGlowBlur4Tap = 0x115f95418a522e76ull;
constexpr uint64_t hashColorLookupAtlas = 0x8bec5f40d9ee1799ull;
constexpr uint64_t hashWaterReflection = 0x24ac028ba46d11f5ull;
constexpr uint64_t hashMonochrome = 0x9e46fe9d441ce685ull;
constexpr uint64_t hashWavePixel = 0xad5e44e9ec64fe58ull;
constexpr uint64_t hashWaveVertex = 0x2b5c232c439d3674ull;

std::string text(uint32_t value)
{
	return std::to_string(value);
}

Translation buildPixel(uint32_t minor, uint32_t floatConstants, const std::vector<uint32_t> &texcoords, bool diffuse,
	const std::vector<uint32_t> &textures, bool usesBumpMatrices, const std::string &body,
	const char *alphaTest = "\tif (!d_alpha_pass(oC0.w, 0)) discard;\n")
{
	Interface iface;
	iface.pixel = true;
	iface.major = 1;
	iface.minor = minor;
	iface.floatConstantsUsed = floatConstants;
	iface.usesBumpMatrices = usesBumpMatrices;

	std::string glsl = "#version 450\n" + Glsl::uniformBlock(true, floatConstants, 0) + Glsl::alphaTestFunction() +
		Glsl::fogFactorFunction();

	for (const uint32_t index : texcoords)
	{
		const uint32_t location = varyingTexcoord + index;
		glsl += "layout(location = " + text(location) + ") in vec4 in_l" + text(location) + ";\n";
		iface.varyings.push_back({location, UsageTexcoord, index});
	}
	if (diffuse)
	{
		glsl += "layout(location = " + text(varyingColor) + ") in vec4 in_l" + text(varyingColor) + ";\n";
		iface.varyings.push_back({varyingColor, UsageColor, 0});
	}
	glsl += "layout(location = " + text(varyingFog) + ") in vec4 in_l" + text(varyingFog) + ";\n";
	iface.varyings.push_back({varyingFog, UsageFog, 0});

	for (const uint32_t slot : textures)
	{
		glsl += "layout(set = 0, binding = " + text(glslPixelTextureBinding + slot) + ") uniform sampler2D smp" +
			text(slot) + ";\n";
		iface.textures.push_back({slot, TextureKind::Texture2D, false});
	}

	glsl += "layout(location = 0) out vec4 out_c0;\n"
		"void main()\n{\n" + body +
		"\toC0.xyz = mix(U.fogColor.xyz, oC0.xyz, d_fog_factor(in_l" + text(varyingFog) + ".x, 1.0 / gl_FragCoord.w, 0));\n"
		+ alphaTest +
		"\tout_c0 = oC0;\n"
		"}\n";

	return {std::move(glsl), {}, "main", std::move(iface)};
}

Translation terrainShadowCasterVertex(bool skinned, bool cutout)
{
	Interface iface;
	iface.major = 3;
	iface.inputs.push_back({0, UsagePosition, 0, true});
	iface.varyings.push_back({varyingTexcoord, UsageTexcoord, 0});
	iface.varyings.push_back({varyingFog, UsageFog, 0});
	if (skinned)
	{
		iface.inputs.push_back({10, UsagePosition, 1, true});
		iface.inputs.push_back({14, UsageBlendIndices, 0, true});
		iface.inputs.push_back({15, UsageBlendWeight, 0, true});
	}
	if (cutout)
	{
		iface.inputs.push_back({1, UsageTexcoord, 0, true});
		iface.varyings.push_back({varyingTexcoord + 1, UsageTexcoord, 1});
	}

	std::string glsl = "#version 450\n#define SKINNED " + text(skinned) + "\n#define CUTOUT " + text(cutout) + "\n";
	glsl += R"SHADOW(layout(location = 0) in vec3 position;
#if CUTOUT
layout(location = 1) in vec2 uv;
layout(location = 1) out vec4 in_l1;
#endif
layout(location = 0) out vec4 in_l0;
layout(location = 10) out vec4 in_l10;
invariant gl_Position;

layout(std140, set = 0, binding = 0) uniform ShadowProjection {
	vec4 x;
	vec4 y;
	vec4 z;
	vec4 texel;
} U;

struct ShadowInstance {
	uint palette;
	uint skinned;
	float world[12];
};

layout(std430, set = 0, binding = 37) readonly buffer ShadowInstances {
	ShadowInstance records[];
} instances;

#if SKINNED
layout(location = 10) in vec3 position1;
layout(location = 14) in vec2 bones;
layout(location = 15) in vec2 weights;
layout(std430, set = 0, binding = 36) readonly buffer ShadowPalettes {
	vec4 rows[];
} palettes;

vec3 pose(uint bone, vec3 point) {
	uint row = bone * 3u;
	vec4 p = vec4(point, 1.0);
	return vec3(dot(palettes.rows[row], p), dot(palettes.rows[row + 1u], p), dot(palettes.rows[row + 2u], p));
}
#else
vec3 rigidPosition(ShadowInstance instance, vec3 point) {
	vec4 p = vec4(point, 1.0);
	return vec3(
		dot(vec4(instance.world[0], instance.world[1], instance.world[2], instance.world[3]), p),
		dot(vec4(instance.world[4], instance.world[5], instance.world[6], instance.world[7]), p),
		dot(vec4(instance.world[8], instance.world[9], instance.world[10], instance.world[11]), p));
}
#endif

void main() {
	ShadowInstance instance = instances.records[gl_InstanceIndex];
#if SKINNED
	vec3 world = pose(instance.palette + uint(bones.x), position);
	if (weights.y != 0.0)
		world = world * weights.x + pose(instance.palette + uint(bones.y), position1) * weights.y;
#else
	vec3 world = rigidPosition(instance, position);
#endif
	vec4 p = vec4(world, 1.0);
	vec3 shadow = vec3(dot(U.x, p), dot(U.y, p), dot(U.z, p));
	gl_Position = vec4(2.0 * shadow.x - 1.0 - U.texel.x, 1.0 - 2.0 * shadow.y + U.texel.x, shadow.z, 1.0);
	in_l0 = vec4(shadow.z, 0.0, 0.0, 1.0);
	in_l10 = vec4(1.0, 0.0, 0.0, 0.0);
#if CUTOUT
	in_l1 = vec4(uv, 0.0, 1.0);
#endif
}
)SHADOW";
	return {std::move(glsl), {}, "main", std::move(iface)};
}

Translation terrainShadowDepth()
{
	return buildPixel(4, 1, {0}, false, {}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 oC0 = vec4(in_l0.xyz, 0.0);\n"
		"\tfloat scaled = oC0.x * c0.x * 8.0;\n"
		"\tscaled = scaled * c0.x * 8.0;\n"
		"\tscaled = scaled * c0.y * 4.0;\n"
		"\toC0.y = fract(scaled);\n"
		"\toC0.x = oC0.y * c0.z + oC0.x;\n"
		"\toC0.w = c0.x;\n");
}

Translation terrainShadowCutoutDepth()
{
	return buildPixel(4, 1, {0, 1}, false, {1}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 oC0 = vec4(in_l0.xyz, 0.0);\n"
		"\tvec4 cutout = texture(smp1, in_l1.xy);\n"
		"\tfloat scaled = oC0.x * c0.x * 8.0;\n"
		"\tscaled = scaled * c0.x * 8.0;\n"
		"\tscaled = scaled * c0.y * 4.0;\n"
		"\toC0.y = fract(scaled);\n"
		"\toC0.x = oC0.y * c0.z + oC0.x;\n"
		"\toC0.w = cutout.w;\n",
		"\tif (c0.z == 0.0) {\n"
		"\t\tif (U.alphaTest.x != 0.0 && !(oC0.w > U.alphaTest.y / 255.0)) discard;\n"
		"\t} else if (!d_alpha_pass(oC0.w, 0)) discard;\n");
}

Translation terrainShadowReceive()
{
	return buildPixel(4, 3, {0, 1, 2, 3}, false, {0, 1, 2, 3}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 c1 = clamp(U.c[1], -1.0, 1.0);\n"
		"\tvec4 c2 = clamp(U.c[2], -1.0, 1.0);\n"
		"\tvec3 coord = in_l0.xyz;\n"
		"\tvec4 s0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 s1 = texture(smp1, in_l1.xy);\n"
		"\tvec4 s2 = texture(smp2, in_l2.xy);\n"
		"\tvec4 s3 = texture(smp3, in_l3.xy);\n"
		"\tvec2 frac = fract(coord.xy * c2.x);\n"
		"\tfloat depth = coord.z - c0.y;\n"
		"\tfloat k0 = (depth - (s0.y * c0.x + s0.x)) >= 0.0 ? c0.z : c0.w;\n"
		"\tfloat k1 = (depth - (s1.y * c0.x + s1.x)) >= 0.0 ? c0.z : c0.w;\n"
		"\tfloat k2 = (depth - (s2.y * c0.x + s2.x)) >= 0.0 ? c0.z : c0.w;\n"
		"\tfloat k3 = (depth - (s3.y * c0.x + s3.x)) >= 0.0 ? c0.z : c0.w;\n"
		"\tfloat row0 = k0 + frac.x * (k1 - k0);\n"
		"\tfloat row1 = k2 + frac.x * (k3 - k2);\n"
		"\tfloat shade = row0 + frac.y * (row1 - row0);\n"
		"\tvec4 oC0 = vec4(shade * c1.xyz + c1.www, s0.w);\n");
}

Translation bloomExtract()
{
	return buildPixel(1, 0, {0}, false, {0}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec3 weights = vec3(uintBitsToFloat(0x3e991687u), uintBitsToFloat(0x3f1645a2u), uintBitsToFloat(0x3de978d5u));\n"
		"\tvec3 threshold = vec3(uintBitsToFloat(0x3f333333u));\n"
		"\tvec3 lum = vec3(dot(t0.xyz, weights));\n"
		"\tvec3 excess = clamp(lum - threshold, 0.0, 1.0);\n"
		"\tvec4 oC0 = vec4(t0.xyz * excess, 1.0);\n");
}

Translation bloomBlur4Tap()
{
	return buildPixel(1, 0, {0, 1, 2, 3}, false, {0, 1, 2, 3}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 t1 = texture(smp1, in_l1.xy);\n"
		"\tvec4 t2 = texture(smp2, in_l2.xy);\n"
		"\tvec4 t3 = texture(smp3, in_l3.xy);\n"
		"\tvec4 oC0 = ((t0 + t1) + (t2 + t3)) * 0.25;\n");
}

Translation bloomCompositeHdr()
{
	return buildPixel(1, 0, {0, 1}, false, {0, 1}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 t1 = texture(smp1, in_l1.xy);\n"
		"\tvec3 intensity = vec3(uintBitsToFloat(0x3f266666u));\n"
		"\tvec3 shoulder = vec3(uintBitsToFloat(0x3e4ccccdu));\n"
		"\tvec3 sum = t1.xyz * intensity + t0.xyz;\n"
		"\tvec3 factor = 1.0 - sum * shoulder;\n"
		"\tvec4 oC0 = vec4(sum * factor, t0.w);\n");
}

Translation postCopy()
{
	return buildPixel(1, 0, {0}, false, {0}, false,
		"\tvec4 oC0 = texture(smp0, in_l0.xy);\n");
}

Translation bloomComposite()
{
	return buildPixel(1, 0, {0, 1}, false, {0, 1}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 t1 = texture(smp1, in_l1.xy);\n"
		"\tvec3 intensity = vec3(uintBitsToFloat(0x3f266666u));\n"
		"\tvec4 oC0 = vec4(clamp(t1.xyz * intensity + t0.xyz, 0.0, 1.0), t0.w);\n");
}

Translation toneMapOnly()
{
	return buildPixel(1, 0, {0}, false, {0}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec3 shoulder = vec3(uintBitsToFloat(0x3e4ccccdu));\n"
		"\tvec3 factor = 1.0 - t0.xyz * shoulder;\n"
		"\tvec4 oC0 = vec4(t0.xyz * factor, t0.w);\n");
}

Translation postFxaa()
{
	return buildPixel(1, 0, {0, 1, 2, 3}, false, {0, 1, 2, 3}, false,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 t1 = texture(smp1, in_l1.xy);\n"
		"\tvec4 t2 = texture(smp2, in_l2.xy);\n"
		"\tvec4 t3 = texture(smp3, in_l3.xy);\n"
		"\tvec3 weights = vec3(uintBitsToFloat(0x3e991687u), uintBitsToFloat(0x3f1645a2u), uintBitsToFloat(0x3de978d5u));\n"
		"\tvec3 third = vec3(uintBitsToFloat(0x3eaaaaafu));\n"
		"\tvec3 avg = ((t1.xyz + t2.xyz) + t3.xyz) * third;\n"
		"\tfloat edge = dot(t1.xyz - t3.xyz, weights);\n"
		"\tvec4 oC0 = vec4(t0.xyz + vec3(edge) * (avg - t0.xyz), t0.w);\n");
}

Translation glowBlur4Tap()
{
	return buildPixel(1, 4, {0, 1, 2, 3}, false, {0, 1, 2, 3}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 c1 = clamp(U.c[1], -1.0, 1.0);\n"
		"\tvec4 c2 = clamp(U.c[2], -1.0, 1.0);\n"
		"\tvec4 c3 = clamp(U.c[3], -1.0, 1.0);\n"
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 t1 = texture(smp1, in_l1.xy);\n"
		"\tvec4 t2 = texture(smp2, in_l2.xy);\n"
		"\tvec4 t3 = texture(smp3, in_l3.xy);\n"
		"\tvec4 oC0 = t0 * c0;\n"
		"\toC0 = t1 * c1 + oC0;\n"
		"\toC0 = t2 * c2 + oC0;\n"
		"\toC0 = t3 * c3 + oC0;\n");
}

Translation colorLookupAtlas()
{
	return buildPixel(4, 3, {0}, false, {0, 1, 2}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 c1 = clamp(U.c[1], -1.0, 1.0);\n"
		"\tvec4 c2 = clamp(U.c[2], -1.0, 1.0);\n"
		"\tvec4 r0 = texture(smp0, in_l0.xy);\n"
		"\tfloat slice = (r0.z * c0.x + c0.y) * 8.0;\n"
		"\tslice = (slice * c0.x) * 4.0;\n"
		"\tfloat frac = fract(slice);\n"
		"\tfloat index = slice - frac;\n"
		"\tfloat u = r0.x * c1.x + c1.y;\n"
		"\tu = index * c2.x + u;\n"
		"\tvec3 coord1 = vec3(u, r0.y, r0.y);\n"
		"\tvec3 coord2 = coord1 + c2.xyz;\n"
		"\tvec4 lut1 = texture(smp1, coord1.xy);\n"
		"\tvec4 lut2 = texture(smp2, coord2.xy);\n"
		"\tvec3 graded = lut1.xyz + vec3(frac) * (lut2.xyz - lut1.xyz);\n"
		"\tvec4 oC0 = vec4(r0.xyz + vec3(c2.w) * (graded - r0.xyz), c0.w);\n");
}

Translation waterReflection()
{
	return buildPixel(1, 1, {0}, false, {0}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec2 uv = in_l0.w != 0.0 ? in_l0.xy / in_l0.w : in_l0.xy;\n"
		"\tvec4 t0 = texture(smp0, uv);\n"
		"\tfloat third = uintBitsToFloat(0x3eaaaaabu);\n"
		"\tfloat invLum = 1.0 - dot(t0.xyz, vec3(third));\n"
		"\tfloat doubled = invLum + invLum;\n"
		"\tfloat boosted = doubled + doubled;\n"
		"\tvec4 oC0 = vec4(1.0 - vec3(boosted) * c0.xyz, c0.w);\n");
}

Translation monochrome()
{
	return buildPixel(1, 3, {0}, false, {0}, false,
		"\tvec4 c0 = clamp(U.c[0], -1.0, 1.0);\n"
		"\tvec4 c1 = clamp(U.c[1], -1.0, 1.0);\n"
		"\tvec4 c2 = clamp(U.c[2], -1.0, 1.0);\n"
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 tinted = vec4(dot(t0.xyz, c0.xyz)) * c1;\n"
		"\tvec4 oC0 = t0 + c2 * (tinted - t0);\n");
}

Translation wavePixel()
{
	return buildPixel(1, 0, {0, 1}, true, {0, 1}, true,
		"\tvec4 t0 = texture(smp0, in_l0.xy);\n"
		"\tvec4 bm = U.bumpMatrix[1];\n"
		"\tvec2 uv1 = vec2(in_l1.x + bm.x * t0.x + bm.z * t0.y, in_l1.y + bm.y * t0.x + bm.w * t0.y);\n"
		"\tvec4 t1 = texture(smp1, uv1);\n"
		"\tvec4 oC0 = t1 * in_l" + text(varyingColor) + ";\n");
}

Translation waveVertex(bool clipPlanes)
{
	Interface iface;
	iface.pixel = false;
	iface.major = 1;
	iface.minor = 1;
	iface.floatConstantsUsed = 7;
	iface.inputs = {
		{0, UsagePosition, 0, true},
		{1, UsageColor, 0, true},
		{2, UsageTexcoord, 0, true}
	};

	std::string glsl = "#version 450\n" + Glsl::uniformBlock(false, 7, 0, clipPlanes) +
		"layout(location = 0) in vec4 in_v0;\n"
		"layout(location = 1) in vec4 in_v1;\n"
		"layout(location = 2) in vec4 in_v2;\n"
		"invariant gl_Position;\n";
	if (clipPlanes)
		glsl += Glsl::clipDistanceOutput();

	for (uint32_t i = 0; i < 8; ++i)
	{
		const uint32_t loc = varyingTexcoord + i;
		glsl += "layout(location = " + text(loc) + ") out vec4 out_l" + text(loc) + ";\n";
		iface.varyings.push_back({loc, UsageTexcoord, i});
	}
	for (uint32_t i = 0; i < 2; ++i)
	{
		const uint32_t loc = varyingColor + i;
		glsl += "layout(location = " + text(loc) + ") out vec4 out_l" + text(loc) + ";\n";
		iface.varyings.push_back({loc, UsageColor, i});
	}
	glsl += "layout(location = " + text(varyingFog) + ") out vec4 out_l" + text(varyingFog) + ";\n";
	iface.varyings.push_back({varyingFog, UsageFog, 0});

	glsl += "void main()\n{\n"
		"\tvec4 pos = vec4(dot(in_v0, U.c[2]), dot(in_v0, U.c[3]), dot(in_v0, U.c[4]), dot(in_v0, U.c[5]));\n"
		"\tgl_Position = pos;\n"
		+ (clipPlanes ? Glsl::clipDistances("pos") : std::string()) +
		"\tfloat invW = pos.w == 1.0 ? 1.0 : 1.0 / pos.w;\n"
		"\tvec2 proj = pos.xy * invW;\n"
		"\tout_l0 = in_v2;\n"
		"\tout_l1 = vec4(proj * U.c[6].xy + U.c[6].zw, 0.0, 0.0);\n"
		"\tout_l2 = vec4(0.0);\n"
		"\tout_l3 = vec4(0.0);\n"
		"\tout_l4 = vec4(0.0);\n"
		"\tout_l5 = vec4(0.0);\n"
		"\tout_l6 = vec4(0.0);\n"
		"\tout_l7 = vec4(0.0);\n"
		"\tout_l8 = clamp(in_v1, 0.0, 1.0);\n"
		"\tout_l9 = vec4(0.0);\n"
		"\tout_l10 = vec4(0.0);\n"
		"}\n";

	return {std::move(glsl), {}, "main", std::move(iface)};
}

Translation postQuadVertexGlsl()
{
	Interface iface;
	iface.pixel = false;
	iface.major = 1;
	iface.minor = 1;
	iface.floatConstantsUsed = postQuadShiftRegister + 1;

	std::string glsl = "#version 450\n" + Glsl::uniformBlock(false, iface.floatConstantsUsed, 0) + "invariant gl_Position;\n";
	std::string body;
	for (uint32_t tap = 0; tap < postQuadTaps; ++tap)
	{
		const uint32_t loc = varyingTexcoord + tap;
		glsl += "layout(location = " + text(loc) + ") out vec4 out_l" + text(loc) + ";\n";
		iface.varyings.push_back({loc, UsageTexcoord, tap});
		body += "\tout_l" + text(loc) + " = vec4(corner + U.c[" + text(tap) + "].xy, 0.0, 1.0);\n";
	}
	glsl += "layout(location = " + text(varyingFog) + ") out vec4 out_l" + text(varyingFog) + ";\n";
	iface.varyings.push_back({varyingFog, UsageFog, 0});

	const std::string shift = "U.c[" + text(postQuadShiftRegister) + "]";
	glsl += "void main()\n{\n"
		"\tvec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));\n"
		"\tgl_Position = vec4(corner.x * 2.0 - 1.0 - " + shift + ".x, 1.0 - corner.y * 2.0 + " + shift + ".y, 0.0, 1.0);\n" +
		body +
		"\tout_l" + text(varyingFog) + " = vec4(1.0);\n"
		"}\n";

	return {std::move(glsl), {}, "main", std::move(iface)};
}

}

uint64_t glslTextHash(std::string_view text)
{
	uint64_t hash = 0xcbf29ce484222325ull;
	for (const char c : text)
	{
		hash ^= static_cast<uint8_t>(c);
		hash *= 0x100000001b3ull;
	}
	return hash;
}

std::optional<std::vector<uint32_t>> handWrittenSpirv(std::string_view glsl)
{
	const uint64_t hash = glslTextHash(glsl);
	for (const auto &entry : HandWrittenSpirv::shaders)
		if (entry.glslHash == hash && entry.glslLength == glsl.size())
			return std::vector<uint32_t>(entry.words.begin(), entry.words.end());
	return std::nullopt;
}

namespace
{

std::optional<Translation> withOwnSpirv(Translation translation, const Options &options, std::string &error)
{
	if (options.spirvWriter != SpirvWriter::Own)
		return translation;
	auto words = handWrittenSpirv(translation.text);
	if (!words)
	{
		error = "hand written shader has no generated SPIR-V for its GLSL; regenerate HandWrittenSpirv.h";
		return std::nullopt;
	}
	translation.spirv = std::move(*words);
	return translation;
}

Translation handWrittenByHash(uint64_t hash, const Options &options, bool &found)
{
	found = true;
	switch (hash)
	{
		case terrainShadowDepthHash: return terrainShadowDepth();
		case terrainShadowCutoutDepthHash: return terrainShadowCutoutDepth();
		case terrainShadowReceiveHash: return terrainShadowReceive();
		case hashBloomExtract: return bloomExtract();
		case hashBloomBlur4Tap: return bloomBlur4Tap();
		case hashBloomCompositeHdr: return bloomCompositeHdr();
		case hashPostCopy: return postCopy();
		case hashBloomComposite: return bloomComposite();
		case hashToneMapOnly: return toneMapOnly();
		case hashPostFxaa: return postFxaa();
		case hashGlowBlur4Tap: return glowBlur4Tap();
		case hashColorLookupAtlas: return colorLookupAtlas();
		case hashWaterReflection: return waterReflection();
		case hashMonochrome: return monochrome();
		case hashWavePixel: return wavePixel();
		case hashWaveVertex: return waveVertex(options.clipPlanes);
	}
	found = false;
	return {};
}

}

Translation postQuadVertex(const Options &options)
{
	std::string error;
	auto translation = withOwnSpirv(postQuadVertexGlsl(), options, error);
	if (!translation)
		throw std::runtime_error(error);
	return std::move(*translation);
}

std::optional<Translation> handWrittenShader(std::span<const uint32_t> tokens, std::string &error, const Options &options)
{
	if (tokens.empty())
		return std::nullopt;
	return handWrittenShader(bytecodeHash(tokens), error, options);
}

std::optional<Translation> handWrittenShader(uint64_t sourceHash, std::string &error, const Options &options)
{
	bool found = false;
	auto translation = handWrittenByHash(sourceHash, options, found);
	if (!found)
		return std::nullopt;
	return withOwnSpirv(std::move(translation), options, error);
}

std::optional<Translation> shadowCasterVertex(bool skinned, bool cutout, std::string &error, const Options &options)
{
	return withOwnSpirv(terrainShadowCasterVertex(skinned, cutout), options, error);
}

std::vector<NamedTranslation> handWrittenShaders()
{
	return {
		{"TerrainShadowDepth", terrainShadowDepth()},
		{"TerrainShadowCutoutDepth", terrainShadowCutoutDepth()},
		{"TerrainShadowReceive", terrainShadowReceive()},
		{"TerrainShadowRigid", terrainShadowCasterVertex(false, false)},
		{"TerrainShadowRigidCutout", terrainShadowCasterVertex(false, true)},
		{"TerrainShadowSkinned", terrainShadowCasterVertex(true, false)},
		{"TerrainShadowSkinnedCutout", terrainShadowCasterVertex(true, true)},
		{"BloomExtract", bloomExtract()},
		{"BloomBlur4Tap", bloomBlur4Tap()},
		{"BloomCompositeHdr", bloomCompositeHdr()},
		{"PostCopy", postCopy()},
		{"BloomComposite", bloomComposite()},
		{"ToneMapOnly", toneMapOnly()},
		{"PostFxaa", postFxaa()},
		{"GlowBlur4Tap", glowBlur4Tap()},
		{"ColorLookupAtlas", colorLookupAtlas()},
		{"WaterReflection", waterReflection()},
		{"Monochrome", monochrome()},
		{"WavePixel", wavePixel()},
		{"WaveVertex", waveVertex(false)},
		{"WaveVertexClip", waveVertex(true)},
		{"PostQuadVertex", postQuadVertexGlsl()},
	};
}

}
