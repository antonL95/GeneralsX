#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

enum RegisterType : uint32_t
{
	RegTemp = 0,
	RegInput = 1,
	RegConst = 2,
	RegAddress = 3,
	RegTexture = 3,
	RegRasterOut = 4,
	RegAttrOut = 5,
	RegTexcoordOut = 6,
	RegOutput = 6,
	RegConstInt = 7,
	RegColorOut = 8,
	RegDepthOut = 9,
	RegSampler = 10,
	RegConst2 = 11,
	RegConst3 = 12,
	RegConst4 = 13,
	RegConstBool = 14,
	RegLoop = 15,
	RegTempFloat16 = 16,
	RegMisc = 17,
	RegLabel = 18,
	RegPredicate = 19
};

enum Opcode : uint32_t
{
	OpNop = 0x00, OpMov = 0x01, OpAdd = 0x02, OpSub = 0x03, OpMad = 0x04, OpMul = 0x05, OpRcp = 0x06,
	OpRsq = 0x07, OpDp3 = 0x08, OpDp4 = 0x09, OpMin = 0x0a, OpMax = 0x0b, OpSlt = 0x0c, OpSge = 0x0d,
	OpExp = 0x0e, OpLog = 0x0f, OpLit = 0x10, OpDst = 0x11, OpLrp = 0x12, OpFrc = 0x13,
	OpM4x4 = 0x14, OpM4x3 = 0x15, OpM3x4 = 0x16, OpM3x3 = 0x17, OpM3x2 = 0x18,
	OpCall = 0x19, OpCallnz = 0x1a, OpLoop = 0x1b, OpRet = 0x1c, OpEndLoop = 0x1d, OpLabel = 0x1e,
	OpDcl = 0x1f, OpPow = 0x20, OpCrs = 0x21, OpSgn = 0x22, OpAbs = 0x23, OpNrm = 0x24, OpSinCos = 0x25,
	OpRep = 0x26, OpEndRep = 0x27, OpIf = 0x28, OpIfc = 0x29, OpElse = 0x2a, OpEndIf = 0x2b,
	OpBreak = 0x2c, OpBreakc = 0x2d, OpMova = 0x2e, OpDefb = 0x2f, OpDefi = 0x30,
	OpTexcoord = 0x40, OpTexkill = 0x41, OpTex = 0x42, OpTexbem = 0x43, OpTexbeml = 0x44,
	OpTexreg2ar = 0x45, OpTexreg2gb = 0x46, OpTexm3x2pad = 0x47, OpTexm3x2tex = 0x48, OpTexm3x3pad = 0x49,
	OpTexm3x3tex = 0x4a, OpTexm3x3spec = 0x4c, OpTexm3x3vspec = 0x4d, OpExpp = 0x4e, OpLogp = 0x4f,
	OpCnd = 0x50, OpDef = 0x51, OpTexreg2rgb = 0x52, OpTexdp3tex = 0x53, OpTexm3x2depth = 0x54,
	OpTexdp3 = 0x55, OpTexm3x3 = 0x56, OpTexdepth = 0x57, OpCmp = 0x58, OpBem = 0x59, OpDp2Add = 0x5a,
	OpDsx = 0x5b, OpDsy = 0x5c, OpTexldd = 0x5d, OpSetp = 0x5e, OpTexldl = 0x5f, OpBreakp = 0x60,
	OpPhase = 0xfffd
};

enum SourceModifier : uint32_t
{
	ModNone = 0, ModNeg = 1, ModBias = 2, ModBiasNeg = 3, ModSign = 4, ModSignNeg = 5, ModComp = 6,
	ModX2 = 7, ModX2Neg = 8, ModDz = 9, ModDw = 10, ModAbs = 11, ModAbsNeg = 12, ModNot = 13
};

enum Usage : uint32_t
{
	UsagePosition = 0, UsageBlendWeight = 1, UsageBlendIndices = 2, UsageNormal = 3, UsagePointSize = 4,
	UsageTexcoord = 5, UsageTangent = 6, UsageBinormal = 7, UsageTessFactor = 8, UsagePositionT = 9,
	UsageColor = 10, UsageFog = 11, UsageDepth = 12, UsageSample = 13
};

enum class TextureKind : uint8_t
{
	Texture2D,
	Cube,
	Volume
};

struct Source
{
	uint32_t type = 0;
	uint32_t index = 0;
	std::array<uint8_t, 4> swizzle{0, 1, 2, 3};
	uint32_t modifier = ModNone;
	bool relative = false;
	uint32_t relativeType = RegAddress;
	uint32_t relativeIndex = 0;
	uint32_t relativeComponent = 0;
};

struct Destination
{
	uint32_t type = 0;
	uint32_t index = 0;
	uint32_t mask = 0xf;
	bool saturate = false;
	bool partial = false;
	bool centroid = false;
	int shift = 0;
};

struct Instruction
{
	uint32_t opcode = 0;
	uint32_t control = 0;
	bool coissue = false;
	bool predicated = false;
	bool predicateNot = false;
	std::array<uint8_t, 4> predicateSwizzle{0, 1, 2, 3};
	bool hasDestination = false;
	Destination destination;
	std::vector<Source> sources;
	uint32_t usage = 0;
	uint32_t usageIndex = 0;
	uint32_t samplerType = 0;
	std::array<uint32_t, 4> literal{};
};

struct Shader
{
	bool pixel = false;
	uint32_t major = 0;
	uint32_t minor = 0;
	std::vector<Instruction> code;
};

std::optional<Shader> decode(std::span<const uint32_t> tokens, std::string &error);
std::vector<uint32_t> tokensFromBytes(std::span<const uint8_t> bytes);
const char *opcodeName(uint32_t opcode);
std::string disassemble(const Shader &shader);
uint64_t bytecodeHash(std::span<const uint32_t> tokens);

}
