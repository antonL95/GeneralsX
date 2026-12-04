#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ShaderTrial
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
	RegConstInt = 7,
	RegColorOut = 8,
	RegDepthOut = 9,
	RegSampler = 10,
	RegConstBool = 14,
	RegLoop = 15,
	RegMisc = 17,
	RegPredicate = 19
};

enum Opcode : uint32_t
{
	OpNop = 0x00, OpMov = 0x01, OpAdd = 0x02, OpSub = 0x03, OpMad = 0x04, OpMul = 0x05, OpRcp = 0x06,
	OpRsq = 0x07, OpDp3 = 0x08, OpDp4 = 0x09, OpMin = 0x0a, OpMax = 0x0b, OpSlt = 0x0c, OpSge = 0x0d,
	OpExp = 0x0e, OpLog = 0x0f, OpLit = 0x10, OpDst = 0x11, OpLrp = 0x12, OpFrc = 0x13,
	OpM4x4 = 0x14, OpM4x3 = 0x15, OpM3x4 = 0x16, OpM3x3 = 0x17, OpM3x2 = 0x18,
	OpDcl = 0x1f, OpPow = 0x20, OpCrs = 0x21, OpSgn = 0x22, OpAbs = 0x23, OpNrm = 0x24, OpSinCos = 0x25,
	OpRep = 0x26, OpEndRep = 0x27, OpIf = 0x28, OpIfc = 0x29, OpElse = 0x2a, OpEndIf = 0x2b,
	OpBreak = 0x2c, OpBreakc = 0x2d, OpMova = 0x2e, OpDefb = 0x2f, OpDefi = 0x30,
	OpTexcoord = 0x40, OpTexkill = 0x41, OpTex = 0x42, OpExpp = 0x4e, OpLogp = 0x4f, OpCnd = 0x50,
	OpDef = 0x51, OpCmp = 0x58, OpDp2Add = 0x5a, OpPhase = 0xfffd
};

struct Source
{
	uint32_t type = 0;
	uint32_t index = 0;
	std::array<uint8_t, 4> swizzle{0, 1, 2, 3};
	uint32_t modifier = 0;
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
	int shift = 0;
};

struct Instruction
{
	uint32_t opcode = 0;
	uint32_t control = 0;
	bool hasDestination = false;
	Destination destination;
	std::vector<Source> sources;
	uint32_t usage = 0;
	uint32_t usageIndex = 0;
	uint32_t samplerType = 0;
	std::array<uint32_t, 4> literal{};
	bool predicated = false;
};

struct Shader
{
	bool pixel = false;
	uint32_t major = 0;
	uint32_t minor = 0;
	std::vector<Instruction> code;
};

std::optional<Shader> decode(std::span<const uint32_t> tokens, std::string &error);
const char *opcodeName(uint32_t opcode);
std::string disassemble(const Shader &shader);

}
