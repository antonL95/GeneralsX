#include "GameClient/AptTimeline.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <charconv>
#include <map>
#include <set>
#include <stdexcept>

namespace
{
	constexpr uint32_t kSignature = 0x09876543;
	constexpr size_t kMaxInstructions = 200000;

	enum Op : uint8_t
	{
		OpEnd = 0x00, OpPlay = 0x06, OpStop = 0x07, OpSetMember = 0x4F, OpPushFalse = 0x74, OpStringConcat = 0x21, OpGetProperty = 0x22, OpTrace = 0x26,
		OpAdd2 = 0x47, OpToString = 0x4B, OpPushZero = 0x59, OpPushOne = 0x5A, OpCallFuncPop = 0x5B,
		OpCallMethodPop = 0x5D, OpPushThisVar = 0x70, OpGotoFrame = 0x81, OpGetUrl = 0x83, OpSetRegister = 0x87,
		OpConstantPool = 0x88, OpSetTarget = 0x8B, OpGotoLabel = 0x8C, OpDefineFunction2 = 0x8E, OpTry = 0x8F,
		OpWith = 0x94, OpPushData = 0x96, OpBranchAlways = 0x99, OpDefineFunction = 0x9B, OpBranchIfTrue = 0x9D,
		OpGotoFrame2 = 0x9F, OpPushString = 0xA1, OpPushConstantByte = 0xA2, OpPushConstantWord = 0xA3,
		OpGetStringVar = 0xA4, OpGetStringMember = 0xA5, OpPushValueOfVar = 0xAE, OpGetNamedMember = 0xAF,
		OpCallNamedFuncPop = 0xB0, OpCallNamedMethodPop = 0xB2, OpPushFloat = 0xB4, OpPushByte = 0xB5,
		OpPushShort = 0xB6, OpPushLong = 0xB7, OpBranchIfFalse = 0xB8, OpPushRegister = 0xB9
	};

	struct Bytes
	{
		std::span<const uint8_t> data;

		void check(size_t pos, size_t length) const
		{
			if (pos > data.size() || length > data.size() - pos)
				throw std::runtime_error("APT offset outside file");
		}

		uint32_t u8(size_t pos) const
		{
			check(pos, 1);
			return data[pos];
		}

		uint32_t u16(size_t pos) const
		{
			check(pos, 2);
			return uint32_t(data[pos]) | uint32_t(data[pos + 1]) << 8;
		}

		uint32_t u32(size_t pos) const
		{
			check(pos, 4);
			return uint32_t(data[pos]) | uint32_t(data[pos + 1]) << 8 | uint32_t(data[pos + 2]) << 16 | uint32_t(data[pos + 3]) << 24;
		}

		Real real(size_t pos) const { return std::bit_cast<float>(u32(pos)); }

		std::string cstring(size_t start) const
		{
			if (!start)
				return {};
			check(start, 1);
			const auto first = data.begin() + start;
			const auto limit = first + std::min<size_t>(data.size() - start, 4096);
			const auto end = std::find(first, limit, uint8_t(0));
			if (end == limit)
				throw std::runtime_error("unterminated APT string");
			return std::string(first, end);
		}

		std::string string(size_t pos) const { return cstring(u32(pos)); }
	};

	struct Value
	{
		bool isText = false;
		bool isNumber = false;
		std::string text;
		double number = 0;
	};

	struct Instruction
	{
		uint8_t code = 0;
		Value value;
		std::string second;
	};

	Value constantValue(const Bytes &constants, uint32_t index)
	{
		Value value;
		if (index >= constants.u32(24))
			return value;
		const size_t entry = 32 + size_t(index) * 8;
		const uint32_t type = constants.u32(entry);
		if (type == 1)
		{
			value.isText = true;
			value.text = constants.cstring(constants.u32(entry + 4));
		}
		return value;
	}

	bool knownOpcode(uint8_t op)
	{
		static const std::set<uint8_t> known = {
			0x00, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14,
			0x15, 0x17, 0x18, 0x1C, 0x1D, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C,
			0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43,
			0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50, 0x51, 0x52, 0x53, 0x54, 0x55,
			0x56, 0x58, 0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
			0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x81, 0x83, 0x87, 0x88, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F,
			0x94, 0x96, 0x99, 0x9A, 0x9B, 0x9D, 0x9E, 0x9F, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xAE, 0xAF, 0xB0,
			0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9};
		return known.count(op) != 0;
	}

	bool alignedOpcode(uint8_t op)
	{
		switch (op)
		{
			case 0x9B: case 0x8E: case 0x88: case 0x9D: case 0x99: case 0x96: case 0x83: case 0x8C: case 0x87:
			case 0x8B: case 0x81: case 0x9F: case 0x94: case 0xA1: case 0xB8: case 0xA4: case 0xA6: case 0xA5: case 0xA7:
				return true;
			default:
				return false;
		}
	}

	bool noOperandOpcode(uint8_t op)
	{
		return (op < 0x80 && knownOpcode(op)) || op == 0x9A;
	}

	Value textValue(std::string text)
	{
		Value value;
		value.isText = true;
		value.text = std::move(text);
		return value;
	}

	Value numberValue(double number)
	{
		Value value;
		value.isNumber = true;
		value.number = number;
		return value;
	}

	size_t relative(size_t pos, int32_t offset)
	{
		const std::ptrdiff_t target = std::ptrdiff_t(pos) + offset;
		return target < 0 ? 0 : size_t(target);
	}

	std::vector<Instruction> scan(const Bytes &apt, const Bytes &constants, size_t start)
	{
		std::vector<Instruction> out;
		size_t pos = start;
		size_t furthest = start;
		std::vector<Value> pool;
		size_t count = 0;
		auto poolValue = [&](size_t index) { return index < pool.size() ? pool[index] : Value{}; };
		try
		{
			while (true)
			{
				if (++count > kMaxInstructions)
					return out;
				const uint8_t op = static_cast<uint8_t>(apt.u8(pos));
				++pos;
				if (!knownOpcode(op))
					return out;
				if (alignedOpcode(op))
					pos = (pos + 3) & ~size_t(3);
				if (op == OpEnd)
				{
					if (pos > furthest)
						return out;
					continue;
				}
				Instruction ins;
				ins.code = op;
				if (noOperandOpcode(op))
				{
					out.push_back(ins);
					continue;
				}
				if (op == 0x99 || op == 0x9D || op == 0xB8)
				{
					const int32_t offset = static_cast<int32_t>(apt.u32(pos));
					ins.value = numberValue(offset);
					pos += 4;
					furthest = std::max(furthest, relative(pos, offset));
				}
				else if (op == 0x81 || op == 0x87 || op == 0x9F || op == 0xB7)
				{
					ins.value = numberValue(static_cast<int32_t>(apt.u32(pos)));
					pos += 4;
				}
				else if (op == OpGetUrl)
				{
					ins.value = textValue(apt.string(pos));
					ins.second = apt.string(pos + 4);
					pos += 8;
				}
				else if (op == OpConstantPool || op == OpPushData)
				{
					const uint32_t n = apt.u32(pos);
					const uint32_t table = apt.u32(pos + 4);
					pos += 8;
					if (n > 65536)
						return out;
					if (op == OpConstantPool)
					{
						pool.clear();
						for (uint32_t i = 0; i < n; ++i)
							pool.push_back(constantValue(constants, apt.u32(table + 4 * i)));
					}
					else
					{
						for (uint32_t i = 0; i < n; ++i)
						{
							Instruction pushed;
							pushed.code = OpPushConstantByte;
							pushed.value = constantValue(constants, apt.u32(table + 4 * i));
							out.push_back(pushed);
						}
					}
					if (op == OpConstantPool)
						out.push_back(ins);
					continue;
				}
				else if (op == OpGotoLabel || op == OpSetTarget || op == OpPushString || op == 0xA4 || op == 0xA5 || op == 0xA6 || op == 0xA7)
				{
					ins.value = textValue(apt.string(pos));
					pos += 4;
				}
				else if (op == OpDefineFunction2 || op == OpDefineFunction)
				{
					ins.value = textValue(apt.string(pos));
					const size_t bodyAt = pos + (op == OpDefineFunction2 ? 16 : 12);
					const int32_t body = static_cast<int32_t>(apt.u32(bodyAt));
					pos = bodyAt + 4 + 8;
					furthest = std::max(furthest, relative(pos, body));
				}
				else if (op == OpPushConstantByte || op == OpPushConstantWord)
				{
					const size_t index = op == OpPushConstantByte ? apt.u8(pos) : apt.u16(pos);
					pos += op == OpPushConstantByte ? 1 : 2;
					ins.value = poolValue(index);
				}
				else if (op == OpPushValueOfVar || op == OpGetNamedMember || op == 0xB0 || op == 0xB1 || op == OpCallNamedMethodPop || op == 0xB3)
				{
					const size_t index = apt.u8(pos);
					pos += 1;
					ins.value = poolValue(index);
				}
				else if (op == OpPushByte || op == OpPushRegister)
				{
					ins.value = numberValue(apt.u8(pos));
					pos += 1;
				}
				else if (op == OpPushShort)
				{
					ins.value = numberValue(apt.u16(pos));
					pos += 2;
				}
				else if (op == OpPushFloat)
				{
					ins.value = numberValue(apt.real(pos));
					pos += 4;
				}
				else if (op == 0x8A || op == 0x8D || op == OpTry || op == OpWith || op == 0x9E)
				{
					out.push_back(ins);
					return out;
				}
				out.push_back(ins);
			}
		}
		catch (const std::runtime_error &)
		{
			return out;
		}
	}

	struct Arg
	{
		bool isText = false;
		std::string text;
		double number = 0;
	};

	bool isStringPush(const Instruction &ins)
	{
		return (ins.code == OpPushString || ins.code == OpPushConstantByte || ins.code == OpPushConstantWord) && ins.value.isText;
	}

	bool isNumberPush(const Instruction &ins)
	{
		return (ins.code == OpPushByte || ins.code == OpPushShort || ins.code == OpPushLong || ins.code == OpPushFloat) && ins.value.isNumber;
	}

	bool literal(const Instruction &ins, Arg &arg)
	{
		if (isStringPush(ins))
		{
			arg.isText = true;
			arg.text = ins.value.text;
			return true;
		}
		if (isNumberPush(ins))
		{
			arg.isText = false;
			arg.number = ins.value.number;
			return true;
		}
		return false;
	}

	bool matchArguments(const std::vector<Instruction> &ops, size_t i, std::vector<Arg> &args, size_t &next)
	{
		if (i < ops.size() && ops[i].code == OpPushZero)
		{
			next = i + 1;
			return true;
		}
		Arg arg;
		if (i + 1 < ops.size() && ops[i + 1].code == OpPushOne && literal(ops[i], arg))
		{
			args.push_back(arg);
			next = i + 2;
			return true;
		}
		return false;
	}

	struct Call
	{
		std::string object;
		std::string method;
		std::vector<Arg> args;
		size_t next = 0;
	};

	bool matchCall(const std::vector<Instruction> &ops, size_t i, Call &call)
	{
		size_t j = 0;
		if (!matchArguments(ops, i, call.args, j) || j >= ops.size())
			return false;
		if (ops[j].code == OpGetStringVar || ops[j].code == OpPushValueOfVar)
			call.object = ops[j].value.isText ? ops[j].value.text : std::string{};
		else if (ops[j].code == OpPushThisVar)
			call.object.clear();
		else
			return false;
		++j;
		if (j + 1 < ops.size() && isStringPush(ops[j]) && ops[j + 1].code == OpCallMethodPop)
		{
			call.method = ops[j].value.text;
			call.next = j + 2;
			return true;
		}
		if (j < ops.size() && ops[j].code == OpCallNamedMethodPop && ops[j].value.isText)
		{
			call.method = ops[j].value.text;
			call.next = j + 1;
			return true;
		}
		return false;
	}

	struct Function
	{
		std::string name;
		std::vector<Arg> args;
		size_t next = 0;
	};

	bool matchFunction(const std::vector<Instruction> &ops, size_t i, Function &function)
	{
		size_t j = 0;
		if (!matchArguments(ops, i, function.args, j))
			return false;
		if (j + 1 < ops.size() && isStringPush(ops[j]) && ops[j + 1].code == OpCallFuncPop)
		{
			function.name = ops[j].value.text;
			function.next = j + 2;
			return true;
		}
		if (j < ops.size() && ops[j].code == OpCallNamedFuncPop && ops[j].value.isText)
		{
			function.name = ops[j].value.text;
			function.next = j + 1;
			return true;
		}
		return false;
	}

	bool pureExpression(uint8_t code)
	{
		switch (code)
		{
			case OpPushString: case OpPushConstantByte: case OpPushConstantWord: case OpPushThisVar: case OpGetStringMember:
			case OpGetNamedMember: case OpAdd2: case OpPushByte: case OpPushShort: case OpGetProperty: case OpToString:
			case OpStringConcat: case OpPushValueOfVar: case OpGetStringVar: case OpPushOne: case OpPushZero:
				return true;
			default:
				return false;
		}
	}

	bool matchTrace(const std::vector<Instruction> &ops, size_t i, size_t &next)
	{
		size_t j = i;
		while (j < ops.size() && pureExpression(ops[j].code))
			++j;
		if (j > i && j < ops.size() && ops[j].code == OpTrace)
		{
			next = j + 1;
			return true;
		}
		return false;
	}

	AptAction makeAction(AptAction::Kind kind, std::string target = {}, std::string label = {}, Int frame = 0, std::string name = {})
	{
		AptAction action;
		action.kind = kind;
		action.target = std::move(target);
		action.label = std::move(label);
		action.frame = frame;
		action.name = std::move(name);
		return action;
	}

	bool matchTimelineStatement(const std::vector<Instruction> &ops, size_t i, AptAction &action, size_t &next)
	{
		size_t j = i;
		std::string target;
		if (ops[j].code == OpSetTarget)
		{
			target = ops[j].value.isText ? ops[j].value.text : std::string{};
			++j;
			if (j >= ops.size())
				return false;
		}
		const uint8_t code = ops[j].code;
		if (code == OpStop)
		{
			action = makeAction(AptAction::Kind::Stop, target);
			++j;
		}
		else if (code == OpPlay)
		{
			action = makeAction(AptAction::Kind::Play, target);
			++j;
		}
		else if (code == OpGotoLabel || code == OpGotoFrame)
		{
			const std::string label = code == OpGotoLabel && ops[j].value.isText ? ops[j].value.text : std::string{};
			const Int frame = code == OpGotoLabel ? 0 : static_cast<Int>(ops[j].value.number) + 1;
			++j;
			bool play = true;
			if (j < ops.size() && (ops[j].code == OpPlay || ops[j].code == OpStop))
			{
				play = ops[j].code == OpPlay;
				++j;
			}
			action = makeAction(play ? AptAction::Kind::GotoPlay : AptAction::Kind::GotoStop, target, label, frame);
		}
		else
			return false;
		if (!target.empty() && j < ops.size() && ops[j].code == OpSetTarget && ops[j].value.text.empty())
			++j;
		next = j;
		return true;
	}

	bool actionFromCall(const Call &call, AptAction &action)
	{
		const std::string &method = call.method;
		if ((method == "gotoAndPlay" || method == "gotoAndStop") && call.args.size() == 1)
		{
			const auto kind = method == "gotoAndPlay" ? AptAction::Kind::GotoPlay : AptAction::Kind::GotoStop;
			if (call.args[0].isText)
				action = makeAction(kind, call.object, call.args[0].text, 0);
			else
				action = makeAction(kind, call.object, {}, static_cast<Int>(call.args[0].number));
			return true;
		}
		if ((method == "play" || method == "stop") && call.args.empty())
		{
			action = makeAction(method == "play" ? AptAction::Kind::Play : AptAction::Kind::Stop, call.object);
			return true;
		}
		if (call.object == "_root" && method == "PlaySound" && call.args.size() == 1 && call.args[0].isText)
		{
			action = makeAction(AptAction::Kind::Sound, {}, call.args[0].text, 0, call.args[0].text);
			return true;
		}
		if (call.object == "_root")
		{
			const std::string label = !call.args.empty() && call.args[0].isText ? call.args[0].text : std::string{};
			action = makeAction(AptAction::Kind::EngineCall, {}, label, 0, method);
			return true;
		}
		return false;
	}

	bool hasControlFlow(const std::vector<Instruction> &ops)
	{
		for (const Instruction &ins : ops)
		{
			switch (ins.code)
			{
				case OpBranchAlways: case OpBranchIfTrue: case OpBranchIfFalse: case OpDefineFunction: case OpDefineFunction2:
				case OpTry: case OpWith:
					return true;
				default:
					break;
			}
		}
		return false;
	}

	bool startsWithNoCase(const std::string &text, std::string_view prefix)
	{
		if (text.size() < prefix.size())
			return false;
		for (size_t i = 0; i < prefix.size(); ++i)
			if (std::tolower(static_cast<unsigned char>(text[i])) != std::tolower(static_cast<unsigned char>(prefix[i])))
				return false;
		return true;
	}

	bool hidesThisSprite(const std::vector<Instruction> &ops)
	{
		for (size_t i = 0; i + 3 < ops.size(); ++i)
			if (ops[i].code == OpPushThisVar && ops[i + 1].value.isText && ops[i + 1].value.text == "_visible" &&
				ops[i + 2].code == OpPushFalse && ops[i + 3].code == OpSetMember)
				return true;
		return false;
	}

	std::string selfColorVar(const std::vector<Instruction> &ops)
	{
		std::vector<const Instruction *> list;
		list.reserve(ops.size());
		for (const Instruction &ins : ops)
			if (ins.code != OpConstantPool)
				list.push_back(&ins);
		for (size_t i = 0; i + 12 < list.size(); ++i)
		{
			if (!isStringPush(*list[i]) || list[i + 1]->code != OpPushThisVar || list[i + 2]->code != OpPushOne ||
				!isStringPush(*list[i + 3]) || list[i + 3]->value.text != "Color" ||
				list[i + 4]->code != 0x40 || list[i + 5]->code != 0x1D ||
				!isStringPush(*list[i + 6]) || list[i + 6]->value.text != "0x" ||
				list[i + 7]->code != OpPushValueOfVar || list[i + 7]->value.text != "_root" ||
				list[i + 8]->code != OpGetNamedMember || !list[i + 8]->value.isText ||
				list[i + 9]->code != OpAdd2 || list[i + 10]->code != OpPushOne ||
				list[i + 11]->code != OpPushValueOfVar || list[i + 11]->value.text != list[i]->value.text ||
				list[i + 12]->code != OpCallNamedMethodPop || list[i + 12]->value.text != "setRGB")
				continue;
			return list[i + 8]->value.text;
		}
		return {};
	}

	std::optional<uint32_t> parseRgbHex(std::string_view text)
	{
		if (text.starts_with("0x") || text.starts_with("0X"))
			text.remove_prefix(2);
		if (text.size() != 6)
			return std::nullopt;
		uint32_t rgb = 0;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), rgb, 16);
		if (error != std::errc{} || end != text.data() + text.size())
			return std::nullopt;
		return ((rgb >> 16) & 255u) | (rgb & 0xFF00u) | ((rgb & 255u) << 16);
	}

	std::map<std::string, uint32_t> readFrameColors(const Bytes &apt, const Bytes &constants, size_t root)
	{
		try
		{
			const size_t count = apt.u32(root + 8);
			const size_t frames = apt.u32(root + 12);
			if (!count || count > 16384)
				return {};
			const size_t items = apt.u32(frames);
			const size_t table = apt.u32(frames + 4);
			if (items > 16384)
				return {};
			std::map<std::string, uint32_t> colors;
			for (size_t i = 0; i < items; ++i)
			{
				const size_t item = apt.u32(table + 4 * i);
				if (!item || apt.u32(item) != 1)
					continue;
				const std::vector<Instruction> ops = scan(apt, constants, apt.u32(item + 4));
				for (size_t j = 0; j + 2 < ops.size(); ++j)
				{
					if (!isStringPush(ops[j]) || ops[j + 2].code != 0x1D)
						continue;
					const std::string &variable = ops[j].value.text;
					if (isStringPush(ops[j + 1]))
					{
						if (const auto rgb = parseRgbHex(ops[j + 1].value.text))
							colors[variable] = *rgb;
					}
					else if (ops[j + 1].code == OpPushValueOfVar && ops[j + 1].value.isText)
					{
						if (const auto source = colors.find(ops[j + 1].value.text); source != colors.end())
							colors[variable] = source->second;
					}
				}
			}
			return colors;
		}
		catch (const std::runtime_error &)
		{
			return {};
		}
	}

	std::vector<AptAction> classifyOps(std::vector<Instruction> ops)
	{
		ops.erase(std::remove_if(ops.begin(), ops.end(), [](const Instruction &ins) { return ins.code == OpConstantPool; }), ops.end());
		std::vector<AptAction> actions;
		if (ops.empty())
			return actions;
		if (hasControlFlow(ops))
			return {makeAction(AptAction::Kind::Scripted)};
		bool unknown = false;
		size_t i = 0;
		while (i < ops.size())
		{
			AptAction action;
			size_t next = 0;
			bool matched = false;
			if (matchTimelineStatement(ops, i, action, next))
				matched = true;
			else if (ops[i].code == OpGetUrl && ops[i].value.isText && startsWithNoCase(ops[i].value.text, "fscommand:"))
			{
				const std::string command = ops[i].value.text.substr(10);
				if (command == "PlaySound")
					action = makeAction(AptAction::Kind::Sound, {}, ops[i].second, 0, ops[i].second);
				else
					action = makeAction(AptAction::Kind::EngineCall, {}, ops[i].second, 0, command);
				next = i + 1;
				matched = true;
			}
			else
			{
				Call call;
				if (matchCall(ops, i, call) && actionFromCall(call, action))
				{
					next = call.next;
					matched = true;
				}
				if (!matched)
				{
					Function function;
					if (matchFunction(ops, i, function))
					{
						const std::string label = !function.args.empty() && function.args[0].isText ? function.args[0].text : std::string{};
						action = makeAction(AptAction::Kind::EngineCall, {}, label, 0, function.name);
						next = function.next;
						matched = true;
					}
				}
				if (!matched)
				{
					size_t traced = 0;
					if (matchTrace(ops, i, traced))
					{
						i = traced;
						continue;
					}
				}
			}
			if (!matched)
			{
				unknown = true;
				++i;
				continue;
			}
			if (unknown)
			{
				actions.push_back(makeAction(AptAction::Kind::Scripted));
				unknown = false;
			}
			actions.push_back(action);
			i = next;
		}
		if (unknown)
			actions.push_back(makeAction(AptAction::Kind::Scripted));
		return actions;
	}

	struct Parsed
	{
		std::vector<AptFrame> frames;
		std::vector<std::pair<std::string, Int>> labels;
	};

	AptFrame readFrame(const Bytes &apt, const Bytes &constants, size_t items, size_t table)
	{
		AptFrame frame;
		for (size_t i = 0; i < items; ++i)
		{
			const size_t ptr = apt.u32(table + 4 * i);
			if (!ptr)
				continue;
			const uint32_t kind = apt.u32(ptr);
			if (kind == 1)
			{
				std::vector<Instruction> ops = scan(apt, constants, apt.u32(ptr + 4));
				frame.hidesSelf = frame.hidesSelf || hidesThisSprite(ops);
				if (const std::string var = selfColorVar(ops); !var.empty())
					frame.colorVar = var;
				auto found = classifyOps(std::move(ops));
				frame.actions.insert(frame.actions.end(), found.begin(), found.end());
			}
			else if (kind == 3)
			{
				const size_t at = ptr + 4;
				const uint32_t flags = apt.u32(at);
				AptPlace place;
				place.flags = flags;
				place.depth = static_cast<Int>(apt.u32(at + 4));
				if (flags & 2)
					place.character = static_cast<Int>(apt.u32(at + 8));
				if (flags & 4)
				{
					for (Int k = 0; k < 4; ++k)
						place.matrix[k] = apt.real(at + 12 + 4 * k);
					for (Int k = 0; k < 2; ++k)
						place.translate[k] = apt.real(at + 28 + 4 * k);
				}
				if (flags & 8)
				{
					for (Int k = 0; k < 4; ++k)
					{
						place.mul[k] = Real(apt.u8(at + 36 + k)) / 255.0f;
						place.add[k] = Real(apt.u8(at + 40 + k)) / 255.0f;
					}
				}
				if (flags & 32)
					place.instance = apt.string(at + 48);
				if (flags & 64)
					place.clipDepth = static_cast<Int>(apt.u32(at + 52));
				if (flags & 128)
				{
					const size_t events = apt.u32(at + 56);
					if (events)
					{
						const size_t evCount = apt.u32(events);
						const size_t evTable = apt.u32(events + 4);
						if (evCount <= 32)
						{
							for (size_t k = 0; k < evCount; ++k)
							{
								const size_t ev = evTable + 12 * k;
								if ((apt.u32(ev) & 0xFFFFFFu) != 1)
									continue;
								const std::string var = selfColorVar(scan(apt, constants, apt.u32(ev + 8)));
								if (!var.empty())
								{
									place.colorVar = var;
									break;
								}
							}
						}
					}
				}
				frame.order.push_back(static_cast<Int>(frame.places.size()));
				frame.places.push_back(std::move(place));
			}
			else if (kind == 4)
			{
				frame.order.push_back(~static_cast<Int>(frame.removals.size()));
				frame.removals.push_back(static_cast<Int>(apt.u32(ptr + 4)));
			}
		}
		return frame;
	}

	Parsed readFrames(const Bytes &apt, const Bytes &constants, size_t at)
	{
		Parsed parsed;
		const size_t count = apt.u32(at);
		const size_t table = apt.u32(at + 4);
		if (count > 16384)
			throw std::runtime_error("APT list too long");
		for (size_t f = 0; f < count; ++f)
		{
			const size_t items = apt.u32(table + 8 * f);
			const size_t itemsTable = apt.u32(table + 8 * f + 4);
			if (items > 16384)
				throw std::runtime_error("APT list too long");
			apt.check(itemsTable, items * 4);
			AptFrame frame = readFrame(apt, constants, items, itemsTable);
			for (size_t i = 0; i < items; ++i)
			{
				const size_t ptr = apt.u32(itemsTable + 4 * i);
				if (ptr && apt.u32(ptr) == 2)
					parsed.labels.emplace_back(apt.string(ptr + 4), static_cast<Int>(f));
			}
			parsed.frames.push_back(std::move(frame));
		}
		return parsed;
	}

	std::string lower(std::string text)
	{
		for (char &c : text)
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		return text;
	}
}

AptAction classifyAptAction(std::span<const uint8_t> apt, size_t bytecodeOffset, std::span<const uint8_t> constants)
{
	const auto actions = classifyAptActions(apt, bytecodeOffset, constants);
	return actions.empty() ? makeAction(AptAction::Kind::Scripted) : actions.front();
}

std::vector<AptAction> classifyAptActions(std::span<const uint8_t> apt, size_t bytecodeOffset, std::span<const uint8_t> constants)
{
	return classifyOps(scan(Bytes{apt}, Bytes{constants}, bytecodeOffset));
}

std::optional<AptTimeline> AptTimeline::read(std::span<const uint8_t> aptData, std::span<const uint8_t> constantData, UnsignedInt character)
{
	static constexpr std::string_view kAptMagic = "Apt Data";
	static constexpr std::string_view kConstMagic = "Apt constant file";
	if (aptData.size() < kAptMagic.size() || !std::equal(kAptMagic.begin(), kAptMagic.end(), aptData.begin()))
		return std::nullopt;
	if (constantData.size() < 32 || !std::equal(kConstMagic.begin(), kConstMagic.end(), constantData.begin()))
		return std::nullopt;
	try
	{
		const Bytes apt{aptData};
		const Bytes constants{constantData};
		const size_t root = constants.u32(20);
		if (apt.u32(root) != 9 || apt.u32(root + 4) != kSignature)
			return std::nullopt;
		const size_t movie = root + 8;
		size_t holder = 0;
		if (character == 0)
			holder = root;
		else
		{
			const uint32_t count = apt.u32(movie + 12);
			const uint32_t table = apt.u32(movie + 16);
			if (character >= count)
				return std::nullopt;
			holder = apt.u32(table + 4 * character);
			if (!holder)
				return std::nullopt;
			if (holder != root)
			{
				if (apt.u32(holder + 4) != kSignature || apt.u32(holder) != 5)
					return std::nullopt;
			}
		}
		const size_t framesAt = holder == root ? movie : holder + 8;
		Parsed parsed = readFrames(apt, constants, framesAt);
		AptTimeline timeline;
		timeline.m_frames = std::move(parsed.frames);
		std::vector<std::pair<std::string, Int>> unique;
		for (auto &entry : parsed.labels)
		{
			const bool seen = std::any_of(unique.begin(), unique.end(), [&](const auto &e) { return e.first == entry.first; });
			if (!seen)
				unique.push_back(entry);
		}
		timeline.m_labels = std::move(unique);
		const uint32_t ms = apt.u32(movie + 28);
		timeline.m_frameTimeMs = ms ? ms : 33;
		timeline.m_frameColors = readFrameColors(apt, constants, root);
		return timeline;
	}
	catch (const std::runtime_error &)
	{
		return std::nullopt;
	}
}

AptTimeline AptTimeline::fromFrames(std::vector<AptFrame> frames, UnsignedInt frameTimeMs, std::vector<std::pair<std::string, Int>> labels)
{
	AptTimeline timeline;
	timeline.m_frames = std::move(frames);
	timeline.m_frameTimeMs = frameTimeMs;
	timeline.m_labels = std::move(labels);
	return timeline;
}

std::optional<Int> AptTimeline::labelFrame(std::string_view label) const
{
	for (const auto &entry : m_labels)
		if (entry.first == label)
			return entry.second;
	return std::nullopt;
}

Int AptTimeline::restFrame() const
{
	static constexpr std::array<std::string_view, 8> openLabels = {"_open", "open", "_show", "show", "_in", "in", "_fadein", "fadein"};
	std::vector<std::pair<std::string, Int>> lowered;
	for (const auto &entry : m_labels)
	{
		const std::string key = lower(entry.first);
		auto found = std::find_if(lowered.begin(), lowered.end(), [&](const auto &e) { return e.first == key; });
		if (found != lowered.end())
			found->second = entry.second;
		else
			lowered.emplace_back(key, entry.second);
	}
	Int start = 0;
	for (std::string_view name : openLabels)
	{
		auto found = std::find_if(lowered.begin(), lowered.end(), [&](const auto &e) { return e.first == name; });
		if (found != lowered.end())
		{
			start = found->second;
			break;
		}
	}
	for (Int index = start; index < frameCount(); ++index)
	{
		for (const AptAction &action : m_frames[static_cast<size_t>(index)].actions)
			if (action.kind == AptAction::Kind::Stop && action.target.empty())
				return index;
	}
	return start > 0 ? frameCount() - 1 : 0;
}
