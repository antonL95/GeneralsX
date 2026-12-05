#include "MslContraction.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace ShaderTrial
{
namespace
{
struct Token
{
	std::string text;
	size_t offset = 0;
	bool word = false;
	bool number = false;
	bool attribute = false;
};

std::vector<Token> tokenize(const std::string &source)
{
	std::vector<Token> tokens;
	size_t index = 0;
	const auto at = [&](size_t offset) { return index + offset < source.size() ? source[index + offset] : '\0'; };
	while (index < source.size())
	{
		const char character = source[index];
		const size_t start = index;
		if (std::isspace(static_cast<unsigned char>(character)))
		{
			++index;
			continue;
		}
		if (character == '#' || (character == '/' && at(1) == '/'))
		{
			while (index < source.size() && source[index] != '\n')
				++index;
			continue;
		}
		if (character == '/' && at(1) == '*')
		{
			const size_t end = source.find("*/", index + 2);
			index = end == std::string::npos ? source.size() : end + 2;
			continue;
		}
		if (character == '[' && at(1) == '[')
		{
			const size_t end = source.find("]]", index + 2);
			index = end == std::string::npos ? source.size() : end + 2;
			tokens.push_back({source.substr(start + 2, index - start - 4), start, false, false, true});
			continue;
		}
		if (std::isalpha(static_cast<unsigned char>(character)) || character == '_')
		{
			while (index < source.size() && (std::isalnum(static_cast<unsigned char>(source[index])) || source[index] == '_'))
				++index;
			tokens.push_back({source.substr(start, index - start), start, true, false, false});
			continue;
		}
		if (std::isdigit(static_cast<unsigned char>(character)) || (character == '.' && std::isdigit(static_cast<unsigned char>(at(1)))))
		{
			const bool hex = character == '0' && (at(1) == 'x' || at(1) == 'X');
			while (index < source.size())
			{
				const char next = source[index];
				const bool exponentSign = !hex && (next == '-' || next == '+') && (source[index - 1] == 'e' || source[index - 1] == 'E');
				if (!std::isalnum(static_cast<unsigned char>(next)) && next != '.' && !exponentSign)
					break;
				++index;
			}
			tokens.push_back({source.substr(start, index - start), start, false, true, false});
			continue;
		}
		static const char *const pairs[] = {"&&", "||", "==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "<<", ">>", "++", "--", "->", "::"};
		bool matched = false;
		for (const char *pair : pairs)
			if (character == pair[0] && at(1) == pair[1])
			{
				tokens.push_back({pair, start, false, false, false});
				index += 2;
				matched = true;
				break;
			}
		if (matched)
			continue;
		tokens.push_back({std::string(1, character), start, false, false, false});
		++index;
	}
	return tokens;
}

struct Node
{
	enum class Kind
	{
		Name,
		Number,
		Paren,
		Unary,
		Binary,
		Assign,
		Ternary,
		Call,
		Index,
		Member,
		List
	};
	Kind kind = Kind::Name;
	std::string text;
	std::vector<std::unique_ptr<Node>> children;
	size_t first = 0;
	size_t last = 0;
};

using NodePointer = std::unique_ptr<Node>;

class Parser
{
public:
	Parser(const std::vector<Token> &tokens, size_t first, size_t last) : m_tokens(tokens), m_index(first), m_end(last) {}

	NodePointer whole()
	{
		auto node = assignment();
		if (m_index != m_end)
			throw std::runtime_error("unexpected " + m_tokens[m_index].text + " in " + text(m_index, m_end));
		return node;
	}

	std::vector<NodePointer> list()
	{
		std::vector<NodePointer> nodes;
		while (m_index < m_end)
		{
			nodes.push_back(assignment());
			if (m_index < m_end)
				expect(",");
		}
		return nodes;
	}

	std::string text(size_t first, size_t last) const
	{
		std::string out;
		for (size_t index = first; index < last && index < m_tokens.size(); ++index)
			out += m_tokens[index].text;
		return out;
	}

private:
	const std::vector<Token> &m_tokens;
	size_t m_index;
	size_t m_end;

	bool peek(std::string_view value) const { return m_index < m_end && m_tokens[m_index].text == value; }

	void expect(std::string_view value)
	{
		if (!peek(value))
			throw std::runtime_error("expected " + std::string(value) + " in " + text(m_index, m_end));
		++m_index;
	}

	NodePointer make(Node::Kind kind, std::string text, size_t first)
	{
		auto node = std::make_unique<Node>();
		node->kind = kind;
		node->text = std::move(text);
		node->first = first;
		return node;
	}

	NodePointer finish(NodePointer node)
	{
		node->last = m_index;
		return node;
	}

	NodePointer assignment()
	{
		const size_t first = m_index;
		auto left = ternary();
		if (peek("=") || peek("+=") || peek("-=") || peek("*=") || peek("/="))
		{
			auto node = make(Node::Kind::Assign, m_tokens[m_index++].text, first);
			node->children.push_back(std::move(left));
			node->children.push_back(assignment());
			return finish(std::move(node));
		}
		return left;
	}

	NodePointer ternary()
	{
		const size_t first = m_index;
		auto condition = binary(1);
		if (!peek("?"))
			return condition;
		++m_index;
		auto node = make(Node::Kind::Ternary, "?:", first);
		node->children.push_back(std::move(condition));
		node->children.push_back(assignment());
		expect(":");
		node->children.push_back(assignment());
		return finish(std::move(node));
	}

	static int precedence(std::string_view operation)
	{
		static const std::pair<std::string_view, int> table[] = {{"||", 1}, {"&&", 2}, {"|", 3}, {"^", 4}, {"&", 5}, {"==", 6}, {"!=", 6},
			{"<", 7}, {">", 7}, {"<=", 7}, {">=", 7}, {"<<", 8}, {">>", 8}, {"+", 9}, {"-", 9}, {"*", 10}, {"/", 10}, {"%", 10}};
		for (const auto &[name, level] : table)
			if (name == operation)
				return level;
		return 0;
	}

	NodePointer binary(int minimum)
	{
		const size_t first = m_index;
		auto left = unary();
		while (m_index < m_end)
		{
			const int level = precedence(m_tokens[m_index].text);
			if (level == 0 || level < minimum)
				break;
			auto node = make(Node::Kind::Binary, m_tokens[m_index++].text, first);
			node->children.push_back(std::move(left));
			node->children.push_back(binary(level + 1));
			left = finish(std::move(node));
		}
		return left;
	}

	NodePointer unary()
	{
		const size_t first = m_index;
		if (peek("-") || peek("+") || peek("!") || peek("~"))
		{
			auto node = make(Node::Kind::Unary, m_tokens[m_index++].text, first);
			node->children.push_back(unary());
			return finish(std::move(node));
		}
		return postfix();
	}

	void arguments(Node &node, std::string_view close)
	{
		while (!peek(close))
		{
			node.children.push_back(assignment());
			if (!peek(close))
				expect(",");
		}
		++m_index;
	}

	NodePointer postfix()
	{
		const size_t first = m_index;
		auto node = primary();
		while (m_index < m_end)
		{
			if (peek("("))
			{
				++m_index;
				auto call = make(Node::Kind::Call, "call", first);
				call->children.push_back(std::move(node));
				arguments(*call, ")");
				node = finish(std::move(call));
			}
			else if (peek("["))
			{
				++m_index;
				auto index = make(Node::Kind::Index, "[]", first);
				index->children.push_back(std::move(node));
				index->children.push_back(assignment());
				expect("]");
				node = finish(std::move(index));
			}
			else if (peek("."))
			{
				++m_index;
				if (m_index >= m_end || !m_tokens[m_index].word)
					throw std::runtime_error("member without name in " + text(first, m_end));
				auto member = make(Node::Kind::Member, m_tokens[m_index++].text, first);
				member->children.push_back(std::move(node));
				node = finish(std::move(member));
			}
			else
				break;
		}
		return node;
	}

	NodePointer primary()
	{
		const size_t first = m_index;
		if (m_index >= m_end)
			throw std::runtime_error("expression ends early in " + text(first, m_end));
		if (peek("("))
		{
			++m_index;
			auto node = make(Node::Kind::Paren, "()", first);
			node->children.push_back(assignment());
			expect(")");
			return finish(std::move(node));
		}
		if (peek("{"))
		{
			++m_index;
			auto node = make(Node::Kind::List, "{}", first);
			arguments(*node, "}");
			return finish(std::move(node));
		}
		const Token &token = m_tokens[m_index];
		if (token.number)
		{
			++m_index;
			return finish(make(Node::Kind::Number, token.text, first));
		}
		if (!token.word)
			throw std::runtime_error("unexpected " + token.text + " in " + text(first, m_end));
		std::string name = token.text;
		++m_index;
		while (peek("::") && m_index + 1 < m_end && m_tokens[m_index + 1].word)
		{
			name += "::" + m_tokens[m_index + 1].text;
			m_index += 2;
		}
		static const std::set<std::string_view> templates = {"as_type", "static_cast", "spvUnsafeArray"};
		if (templates.count(name) != 0 && peek("<"))
		{
			int depth = 0;
			do
			{
				if (peek("<"))
					++depth;
				else if (peek(">"))
					--depth;
				name += m_tokens[m_index].text;
				++m_index;
			} while (depth > 0 && m_index < m_end);
		}
		return finish(make(Node::Kind::Name, name, first));
	}
};

struct Type
{
	char base = 'f';
	uint32_t width = 1;
	uint32_t count = 0;
	std::string structName;
};

std::optional<Type> scalarType(std::string_view name)
{
	static const std::pair<std::string_view, char> bases[] = {{"float", 'f'}, {"half", 'h'}, {"int", 'i'}, {"uint", 'u'}, {"bool", 'b'},
		{"short", 's'}, {"ushort", 'w'}};
	for (const auto &[prefix, base] : bases)
	{
		if (name.rfind(prefix, 0) != 0)
			continue;
		const std::string_view rest = name.substr(prefix.size());
		if (rest.empty())
			return Type{base, 1, 0, {}};
		if (rest.size() == 1 && rest[0] >= '2' && rest[0] <= '4')
			return Type{base, static_cast<uint32_t>(rest[0] - '0'), 0, {}};
	}
	return std::nullopt;
}

struct Member
{
	std::string name;
	Type type;
	std::string attribute;
};

struct StructInfo
{
	std::vector<Member> members;
	const Member *find(const std::string &name) const
	{
		for (const auto &member : members)
			if (member.name == name)
				return &member;
		return nullptr;
	}
	size_t indexOf(const std::string &name) const
	{
		for (size_t index = 0; index < members.size(); ++index)
			if (members[index].name == name)
				return index;
		return members.size();
	}
};

struct Graph
{
	struct Entry
	{
		std::string op;
		std::vector<uint32_t> kids;
	};
	std::vector<Entry> entries;
	std::unordered_map<std::string, uint32_t> lookup;

	uint32_t intern(const std::string &op, std::vector<uint32_t> kids)
	{
		if ((op == "+" || op == "*" || op == "==" || op == "!=" || op == "min" || op == "max") && kids.size() == 2 && kids[0] > kids[1])
			std::swap(kids[0], kids[1]);
		std::string key = op;
		for (uint32_t kid : kids)
			key += "|" + std::to_string(kid);
		const auto found = lookup.find(key);
		if (found != lookup.end())
			return found->second;
		const uint32_t id = static_cast<uint32_t>(entries.size());
		entries.push_back({op, std::move(kids)});
		lookup.emplace(std::move(key), id);
		return id;
	}

	uint32_t constant(bool value) { return intern(value ? "true" : "false", {}); }

	uint32_t select(uint32_t condition, uint32_t whenTrue, uint32_t whenFalse, int depth = 0)
	{
		if (whenTrue == whenFalse)
			return whenTrue;
		const Entry entry = entries[condition];
		if (entry.op == "true")
			return whenTrue;
		if (entry.op == "false")
			return whenFalse;
		if (whenTrue == condition)
			whenTrue = constant(true);
		if (whenFalse == condition)
			whenFalse = constant(false);
		if (entry.op == "!")
			return select(entry.kids[0], whenFalse, whenTrue, depth + 1);
		if (entry.op == "sel" && depth < 64)
			return select(entry.kids[0], select(entry.kids[1], whenTrue, whenFalse, depth + 1), select(entry.kids[2], whenTrue, whenFalse, depth + 1), depth + 1);
		if (whenTrue == whenFalse)
			return whenTrue;
		return intern("sel", {condition, whenTrue, whenFalse});
	}

	std::string render(uint32_t id, int budget) const
	{
		const Entry &entry = entries[id];
		if (entry.kids.empty())
			return entry.op;
		if (budget <= 0)
			return "...";
		std::string out = entry.op + "(";
		for (size_t index = 0; index < entry.kids.size(); ++index)
			out += (index ? "," : "") + render(entry.kids[index], budget - 1);
		return out + ")";
	}
};

struct Value
{
	std::vector<uint32_t> lanes;
	char base = 'f';
	uint32_t elementWidth = 0;
	const StructInfo *structInfo = nullptr;
	std::string structPath;
	std::string bufferReference;
	uint32_t object = 0;
	std::string method;
};

struct Function
{
	struct Parameter
	{
		std::string name;
		bool writable = false;
		Type type;
	};
	std::vector<Parameter> parameters;
	size_t bodyFirst = 0;
	size_t bodyLast = 0;
};

struct Lane
{
	std::set<uint32_t> fusedWith;
	bool split = false;
};

struct Side
{
	std::map<uint32_t, Lane> occurrences;
	std::vector<uint32_t> roots;
};

class Evaluator
{
public:
	Evaluator(const std::vector<Token> &tokens, Graph &graph, Side &side, std::vector<std::pair<size_t, size_t>> *fusedSpans)
		: m_tokens(tokens), m_graph(graph), m_side(side), m_fusedSpans(fusedSpans)
	{
	}

	void run()
	{
		size_t index = 0;
		size_t entryHeader = 0, entryOpen = 0, entryClose = 0;
		bool haveEntry = false;
		while (index < m_tokens.size())
		{
			size_t open = index;
			while (open < m_tokens.size() && m_tokens[open].text != "{" && m_tokens[open].text != ";")
				++open;
			if (open >= m_tokens.size())
				break;
			if (m_tokens[open].text == ";")
			{
				global(index, open);
				index = open + 1;
				continue;
			}
			const size_t close = matching(open, "{", "}");
			if (m_tokens[index].text == "struct")
				structure(index + 1, open + 1, close);
			else if (open > index && m_tokens[open - 1].text == ")")
			{
				const size_t paren = matchingBackward(open - 1);
				const std::string name = m_tokens[paren - 1].text;
				bool entry = false;
				for (size_t cursor = index; cursor < paren; ++cursor)
					entry = entry || m_tokens[cursor].text == "vertex" || m_tokens[cursor].text == "fragment";
				if (entry)
				{
					entryHeader = paren;
					entryOpen = open;
					entryClose = close;
					haveEntry = true;
				}
				else
					m_functions[name] = function(paren, open, close);
			}
			index = close + 1;
			if (index < m_tokens.size() && m_tokens[index].text == ";")
				++index;
		}
		if (!haveEntry)
			throw std::runtime_error("no entry point");
		entry(entryHeader, entryOpen, entryClose);
	}

private:
	struct Frame
	{
		std::map<std::string, Value> variables;
		uint32_t path = 0;
		uint32_t alive = 0;
		std::vector<std::pair<uint32_t, Value>> returns;
		std::map<std::string, std::map<std::string, Value>> returnedStructs;
	};

	const std::vector<Token> &m_tokens;
	Graph &m_graph;
	Side &m_side;
	std::vector<std::pair<size_t, size_t>> *m_fusedSpans;
	std::map<std::string, StructInfo> m_structs;
	std::map<std::string, Function> m_functions;
	std::map<std::string, Value> m_globals;
	std::vector<Frame *> m_frames;
	int m_inlineDepth = 0;

	Frame &frame() { return *m_frames.back(); }

	size_t matching(size_t open, std::string_view left, std::string_view right) const
	{
		int depth = 0;
		for (size_t index = open; index < m_tokens.size(); ++index)
		{
			if (m_tokens[index].text == left)
				++depth;
			else if (m_tokens[index].text == right && --depth == 0)
				return index;
		}
		throw std::runtime_error("unbalanced " + std::string(left));
	}

	size_t matchingBackward(size_t close) const
	{
		int depth = 0;
		for (size_t index = close;; --index)
		{
			if (m_tokens[index].text == ")")
				++depth;
			else if (m_tokens[index].text == "(" && --depth == 0)
				return index;
			if (index == 0)
				throw std::runtime_error("unbalanced )");
		}
	}

	std::string text(size_t first, size_t last) const
	{
		std::string out;
		for (size_t index = first; index < last && index < m_tokens.size(); ++index)
			out += m_tokens[index].text + " ";
		return out;
	}

	struct Declaration
	{
		Type type;
		std::string name;
		std::string attribute;
		size_t initializer = 0;
		bool writable = false;
	};

	std::optional<Declaration> declaration(size_t first, size_t last) const
	{
		static const std::set<std::string_view> qualifiers = {"thread", "const", "constant", "device", "threadgroup", "static",
			"inline", "constexpr", "volatile"};
		Declaration out;
		size_t cursor = first;
		bool isConst = false;
		while (cursor < last && qualifiers.count(m_tokens[cursor].text) != 0)
		{
			isConst = isConst || m_tokens[cursor].text == "const" || m_tokens[cursor].text == "constant";
			++cursor;
		}
		if (cursor >= last || !m_tokens[cursor].word)
			return std::nullopt;
		std::string typeName = m_tokens[cursor].text;
		++cursor;
		uint32_t arrayCount = 0;
		if (typeName == "spvUnsafeArray" && cursor < last && m_tokens[cursor].text == "<")
		{
			const size_t close = matching(cursor, "<", ">");
			typeName = m_tokens[cursor + 1].text;
			arrayCount = static_cast<uint32_t>(std::strtoul(m_tokens[close - 1].text.c_str(), nullptr, 0));
			cursor = close + 1;
		}
		else if (cursor < last && m_tokens[cursor].text == "<" && (typeName.rfind("texture", 0) == 0 || typeName == "vec"))
			cursor = matching(cursor, "<", ">") + 1;
		bool reference = false;
		while (cursor < last && (m_tokens[cursor].text == "&" || m_tokens[cursor].text == "*"))
		{
			reference = true;
			++cursor;
		}
		if (cursor >= last || !m_tokens[cursor].word)
			return std::nullopt;
		const auto scalar = scalarType(typeName);
		if (scalar)
			out.type = *scalar;
		else if (m_structs.count(typeName) != 0)
			out.type.structName = typeName;
		else if (typeName.rfind("texture", 0) == 0 || typeName == "sampler" || typeName == "auto")
			out.type.structName = typeName;
		else
			return std::nullopt;
		out.name = m_tokens[cursor].text;
		++cursor;
		while (cursor < last && m_tokens[cursor].attribute)
			out.attribute = m_tokens[cursor++].text;
		while (cursor < last && m_tokens[cursor].text == "[")
		{
			const size_t close = matching(cursor, "[", "]");
			arrayCount = static_cast<uint32_t>(std::strtoul(m_tokens[cursor + 1].text.c_str(), nullptr, 0));
			cursor = close + 1;
		}
		while (cursor < last && m_tokens[cursor].attribute)
			out.attribute = m_tokens[cursor++].text;
		out.type.count = arrayCount;
		out.writable = reference && !isConst;
		if (cursor < last)
		{
			if (m_tokens[cursor].text != "=")
				return std::nullopt;
			out.initializer = cursor + 1;
		}
		return out;
	}

	void structure(size_t nameIndex, size_t first, size_t last)
	{
		StructInfo info;
		size_t start = first;
		for (size_t index = first; index < last; ++index)
			if (m_tokens[index].text == ";")
			{
				if (const auto member = declaration(start, index))
					info.members.push_back({member->name, member->type, member->attribute});
				start = index + 1;
			}
		m_structs[m_tokens[nameIndex].text] = std::move(info);
	}

	Function function(size_t paren, size_t open, size_t close)
	{
		Function out;
		out.bodyFirst = open + 1;
		out.bodyLast = close;
		const size_t end = matching(paren, "(", ")");
		size_t start = paren + 1;
		for (size_t index = paren + 1; index <= end; ++index)
			if (index == end || m_tokens[index].text == ",")
			{
				if (index > start)
				{
					const auto parameter = declaration(start, index);
					if (!parameter)
						throw std::runtime_error("parameter " + text(start, index));
					out.parameters.push_back({parameter->name, parameter->writable, parameter->type});
				}
				start = index + 1;
			}
		return out;
	}

	void global(size_t first, size_t last)
	{
		const auto declared = declaration(first, last);
		if (!declared || declared->initializer == 0)
			return;
		Frame scope;
		scope.path = m_graph.constant(true);
		scope.alive = scope.path;
		m_frames.push_back(&scope);
		m_globals[declared->name] = convert(evaluate(*Parser(m_tokens, declared->initializer, last).whole()), declared->type);
		m_frames.pop_back();
	}

	Value leafValue(const std::string &name, const Type &type)
	{
		Value value;
		value.base = type.base;
		const uint32_t elements = std::max<uint32_t>(type.count, 1);
		value.elementWidth = type.count ? type.width : 0;
		for (uint32_t element = 0; element < elements; ++element)
			for (uint32_t lane = 0; lane < type.width; ++lane)
				value.lanes.push_back(m_graph.intern(name + (type.count ? "[" + std::to_string(element) + "]" : "") +
					(type.width > 1 ? "." + std::to_string(lane) : ""), {}));
		return value;
	}

	Value zero(const Type &type)
	{
		Value value;
		value.base = type.base;
		value.elementWidth = type.count ? type.width : 0;
		value.lanes.assign(std::max<uint32_t>(type.count, 1) * type.width, m_graph.intern("c:" + std::string(1, type.base) + ":0", {}));
		return value;
	}

	void entry(size_t paren, size_t open, size_t close)
	{
		const Function header = function(paren, open, close);
		Frame scope;
		scope.path = m_graph.constant(true);
		scope.alive = scope.path;
		m_frames.push_back(&scope);
		const size_t end = matching(paren, "(", ")");
		size_t start = paren + 1;
		for (size_t index = paren + 1; index <= end; ++index)
			if (index == end || m_tokens[index].text == ",")
			{
				const auto parameter = declaration(start, index);
				start = index + 1;
				if (!parameter)
					continue;
				Value value;
				const auto info = m_structs.find(parameter->type.structName);
				if (info != m_structs.end())
				{
					value.structInfo = &info->second;
					value.structPath = parameter->attribute.empty() ? parameter->name : parameter->attribute;
				}
				else if (!parameter->type.structName.empty())
					value.lanes.push_back(m_graph.intern(parameter->type.structName + "@" + parameter->attribute, {}));
				else
					value = leafValue("builtin@" + parameter->attribute, parameter->type);
				scope.variables[parameter->name] = value;
			}
		block(header.bodyFirst, header.bodyLast);
		for (const auto &[path, members] : scope.returnedStructs)
			for (const auto &[name, value] : members)
				m_side.roots.insert(m_side.roots.end(), value.lanes.begin(), value.lanes.end());
		for (const auto &[condition, value] : scope.returns)
			m_side.roots.insert(m_side.roots.end(), value.lanes.begin(), value.lanes.end());
		m_frames.pop_back();
	}

	size_t statementEnd(size_t index, size_t last) const
	{
		int depth = 0;
		for (; index < last; ++index)
		{
			const std::string &token = m_tokens[index].text;
			if (token == "(" || token == "[" || token == "{")
				++depth;
			else if (token == ")" || token == "]" || token == "}")
				--depth;
			else if (token == ";" && depth == 0)
				return index;
		}
		throw std::runtime_error("statement without ;");
	}

	void block(size_t first, size_t last)
	{
		size_t index = first;
		while (index < last)
			index = statement(index, last);
	}

	uint32_t conjunction(uint32_t left, uint32_t right) { return m_graph.select(left, right, m_graph.constant(false)); }

	uint32_t negation(uint32_t value)
	{
		const auto &entry = m_graph.entries[value];
		if (entry.op == "!")
			return entry.kids[0];
		if (entry.op == "true")
			return m_graph.constant(false);
		if (entry.op == "false")
			return m_graph.constant(true);
		return m_graph.intern("!", {value});
	}

	size_t statement(size_t index, size_t last)
	{
		const std::string &head = m_tokens[index].text;
		if (head == "{")
		{
			const size_t close = matching(index, "{", "}");
			block(index + 1, close);
			return close + 1;
		}
		if (head == ";")
			return index + 1;
		if (head == "for")
			return loop(index, last);
		if (head == "while" || head == "do" || head == "switch")
			throw std::runtime_error("unsupported " + head);
		if (head == "if")
		{
			const size_t close = matching(index + 1, "(", ")");
			const Value condition = evaluate(*Parser(m_tokens, index + 2, close).whole());
			if (condition.lanes.size() != 1)
				throw std::runtime_error("vector if condition");
			const uint32_t test = condition.lanes[0];
			const size_t thenFirst = close + 1;
			const size_t thenLast = skip(thenFirst, last);
			size_t elseFirst = thenLast, elseLast = thenLast;
			if (thenLast < last && m_tokens[thenLast].text == "else")
			{
				elseFirst = thenLast + 1;
				elseLast = skip(elseFirst, last);
			}
			branch(test, thenFirst, thenLast, elseFirst, elseLast, last);
			return elseLast;
		}
		const size_t end = statementEnd(index, last);
		if (head == "return")
		{
			Value value;
			if (end > index + 1)
			{
				const auto node = Parser(m_tokens, index + 1, end).whole();
				if (node->kind == Node::Kind::Name && frame().variables.count(node->text) != 0 &&
					frame().variables[node->text].structInfo != nullptr && frame().variables[node->text].lanes.empty())
				{
					auto &members = frame().returnedStructs[node->text];
					for (const auto &[name, member] : frame().variables)
						if (name.rfind(node->text + ".", 0) == 0)
						{
							Value guarded = member;
							for (auto &lane : guarded.lanes)
								lane = m_graph.select(conjunction(frame().path, frame().alive), lane, m_graph.intern("unreached", {}));
							members[name] = guarded;
						}
				}
				else
					value = evaluate(*node);
			}
			frame().returns.push_back({conjunction(frame().path, frame().alive), value});
			frame().alive = m_graph.constant(false);
			return end + 1;
		}
		if (head == "discard_fragment")
		{
			m_side.roots.push_back(m_graph.intern("kill", {conjunction(frame().path, frame().alive)}));
			frame().alive = m_graph.constant(false);
			return end + 1;
		}
		if (head == "break" || head == "continue")
			throw std::runtime_error("unsupported " + head);
		simple(index, end);
		return end + 1;
	}

	std::optional<long long> folded(uint32_t id) const
	{
		const auto &entry = m_graph.entries[id];
		if (entry.op.rfind("c:i:", 0) == 0 || entry.op.rfind("c:u:", 0) == 0)
			return std::stoll(entry.op.substr(4));
		if ((entry.op == "min" || entry.op == "max" || entry.op == "+" || entry.op == "-") && entry.kids.size() == 2)
		{
			const auto a = folded(entry.kids[0]);
			const auto b = folded(entry.kids[1]);
			if (!a || !b)
				return std::nullopt;
			if (entry.op == "min")
				return std::min(*a, *b);
			if (entry.op == "max")
				return std::max(*a, *b);
			return entry.op == "+" ? *a + *b : *a - *b;
		}
		return std::nullopt;
	}

	size_t loop(size_t index, size_t last)
	{
		const size_t open = index + 1;
		const size_t close = matching(open, "(", ")");
		std::vector<size_t> semicolons;
		for (size_t cursor = open + 1; cursor < close; ++cursor)
			if (m_tokens[cursor].text == ";")
				semicolons.push_back(cursor);
		if (semicolons.size() != 2)
			throw std::runtime_error("for header");
		const auto counter = declaration(open + 1, semicolons[0]);
		if (!counter || counter->initializer == 0 || counter->type.base != 'i')
			throw std::runtime_error("for counter");
		const auto start = folded(evaluate(*Parser(m_tokens, counter->initializer, semicolons[0]).whole()).lanes.at(0));
		const size_t conditionFirst = semicolons[0] + 1;
		if (!start || m_tokens[conditionFirst].text != counter->name || m_tokens[conditionFirst + 1].text != "<")
			throw std::runtime_error("for condition");
		const auto end = folded(evaluate(*Parser(m_tokens, conditionFirst + 2, semicolons[1]).whole()).lanes.at(0));
		if (!end || *end - *start > 256 || close != semicolons[1] + 3 || m_tokens[semicolons[1] + 1].text != counter->name ||
			m_tokens[semicolons[1] + 2].text != "++")
			throw std::runtime_error("for bound or step");
		const size_t bodyLast = skip(close + 1, last);
		for (long long iteration = *start; iteration < *end; ++iteration)
		{
			Value value;
			value.base = 'i';
			value.lanes.push_back(m_graph.intern("c:i:" + std::to_string(iteration), {}));
			frame().variables[counter->name] = value;
			statement(close + 1, bodyLast);
		}
		frame().variables.erase(counter->name);
		return bodyLast;
	}

	size_t skip(size_t index, size_t last) const
	{
		if (index >= last)
			return index;
		const std::string &head = m_tokens[index].text;
		if (head == "{")
			return matching(index, "{", "}") + 1;
		if (head == "for")
			return skip(matching(index + 1, "(", ")") + 1, last);
		if (head == "if")
		{
			const size_t close = matching(index + 1, "(", ")");
			size_t next = skip(close + 1, last);
			if (next < last && m_tokens[next].text == "else")
				next = skip(next + 1, last);
			return next;
		}
		return statementEnd(index, last) + 1;
	}

	void branch(uint32_t test, size_t thenFirst, size_t thenLast, size_t elseFirst, size_t elseLast, size_t)
	{
		Frame &outer = frame();
		const auto saved = outer.variables;
		const uint32_t savedPath = outer.path;
		const uint32_t savedAlive = outer.alive;
		outer.path = conjunction(savedPath, test);
		block(thenFirst, thenLast);
		auto thenVariables = outer.variables;
		const uint32_t thenAlive = outer.alive;
		outer.variables = saved;
		outer.alive = savedAlive;
		outer.path = conjunction(savedPath, negation(test));
		block(elseFirst, elseLast);
		auto elseVariables = std::move(outer.variables);
		const uint32_t elseAlive = outer.alive;
		outer.path = savedPath;
		outer.variables.clear();
		const bool thenDead = m_graph.entries[thenAlive].op == "false";
		const bool elseDead = m_graph.entries[elseAlive].op == "false";
		for (const auto &[name, before] : saved)
		{
			const Value &whenTrue = thenVariables.count(name) ? thenVariables[name] : before;
			const Value &whenFalse = elseVariables.count(name) ? elseVariables[name] : before;
			if (thenDead)
				outer.variables[name] = whenFalse;
			else if (elseDead)
				outer.variables[name] = whenTrue;
			else
			{
				Value merged = whenTrue;
				for (size_t lane = 0; lane < merged.lanes.size() && lane < whenFalse.lanes.size(); ++lane)
					merged.lanes[lane] = m_graph.select(test, whenTrue.lanes[lane], whenFalse.lanes[lane]);
				outer.variables[name] = merged;
			}
		}
		outer.alive = m_graph.select(test, thenAlive, elseAlive);
	}

	void simple(size_t first, size_t last)
	{
		if (const auto declared = declaration(first, last))
		{
			Value value;
			const auto info = m_structs.find(declared->type.structName);
			if (info != m_structs.end())
			{
				value.structInfo = &info->second;
				value.structPath = declared->name;
				for (const auto &member : info->second.members)
					frame().variables[declared->name + "." + member.name] = zero(member.type);
			}
			else if (declared->type.structName == "auto" && declared->initializer != 0)
				value = evaluate(*Parser(m_tokens, declared->initializer, last).whole());
			else if (declared->initializer != 0)
			{
				const auto node = Parser(m_tokens, declared->initializer, last).whole();
				if (node->kind == Node::Kind::List && declared->type.count != 0)
				{
					value = zero(declared->type);
					value.lanes.clear();
					for (const auto &element : node->children)
					{
						const Value part = convert(evaluate(*element), Type{declared->type.base, declared->type.width, 0, {}});
						value.lanes.insert(value.lanes.end(), part.lanes.begin(), part.lanes.end());
					}
				}
				else
					value = convert(evaluate(*node), declared->type);
			}
			else
				value = zero(declared->type);
			frame().variables[declared->name] = value;
			return;
		}
		evaluate(*Parser(m_tokens, first, last).whole());
	}

	Value convert(Value value, const Type &type)
	{
		if (type.count != 0 || !type.structName.empty())
			return value;
		if (value.lanes.size() == 1 && type.width > 1)
			value.lanes.assign(type.width, uint32_t{value.lanes[0]});
		if (value.base != type.base)
		{
			for (auto &lane : value.lanes)
				lane = m_graph.intern(std::string("cast:") + type.base, {lane});
			value.base = type.base;
		}
		return value;
	}

	static const Node &peel(const Node &node)
	{
		const Node *current = &node;
		while (current->kind == Node::Kind::Paren)
			current = current->children[0].get();
		return *current;
	}

	const Node *syntacticProduct(const Node &node)
	{
		const Node *current = &peel(node);
		if (current->kind == Node::Kind::Unary && current->text == "-")
			current = &peel(*current->children[0]);
		while (current->kind == Node::Kind::Call && current->children.size() == 2 && current->children[0]->kind == Node::Kind::Name)
		{
			const auto type = scalarType(current->children[0]->text);
			if (!type)
				break;
			const Value inner = evaluate(*current->children[1]);
			if (inner.base != type->base || inner.lanes.size() != type->width)
				break;
			current = &peel(*current->children[1]);
		}
		return current->kind == Node::Kind::Binary && current->text == "*" ? current : nullptr;
	}

	void note(const Value &result, const Value *fusedOperand, const Node *product)
	{
		for (size_t index = 0; index < result.lanes.size(); ++index)
		{
			auto &entry = m_side.occurrences[result.lanes[index]];
			if (fusedOperand != nullptr)
				entry.fusedWith.insert(fusedOperand->lanes[fusedOperand->lanes.size() == 1 ? 0 : index]);
			else
				entry.split = true;
		}
		if (fusedOperand != nullptr && m_fusedSpans != nullptr && product != nullptr)
			m_fusedSpans->push_back({product->first, product->last});
	}

	Value arithmetic(const std::string &op, const Value &left, const Value &right)
	{
		Value out;
		const size_t width = std::max(left.lanes.size(), right.lanes.size());
		if (left.lanes.size() != width && left.lanes.size() != 1)
			throw std::runtime_error("width mismatch for " + op);
		if (right.lanes.size() != width && right.lanes.size() != 1)
			throw std::runtime_error("width mismatch for " + op);
		static const std::set<std::string_view> comparisons = {"==", "!=", "<", ">", "<=", ">=", "&&", "||"};
		out.base = comparisons.count(op) ? 'b' : (left.lanes.size() >= right.lanes.size() ? left.base : right.base);
		for (size_t lane = 0; lane < width; ++lane)
		{
			const uint32_t a = left.lanes[left.lanes.size() == 1 ? 0 : lane];
			const uint32_t b = right.lanes[right.lanes.size() == 1 ? 0 : lane];
			if (op == "&&")
				out.lanes.push_back(m_graph.select(a, b, m_graph.constant(false)));
			else if (op == "||")
				out.lanes.push_back(m_graph.select(a, m_graph.constant(true), b));
			else
				out.lanes.push_back(m_graph.intern(op, {a, b}));
		}
		return out;
	}

	Value binary(const Node &node)
	{
		const std::string &op = node.text;
		const Value left = evaluate(*node.children[0]);
		const Value right = evaluate(*node.children[1]);
		Value result = arithmetic(op, left, right);
		if (op == "+" || op == "-")
		{
			const Node *product = syntacticProduct(*node.children[0]);
			const Value *operand = product != nullptr ? &left : nullptr;
			if (product == nullptr)
			{
				product = syntacticProduct(*node.children[1]);
				operand = product != nullptr ? &right : nullptr;
			}
			note(result, operand, product);
		}
		return result;
	}

	Value number(const std::string &token)
	{
		Value value;
		const char last = static_cast<char>(std::tolower(static_cast<unsigned char>(token.back())));
		const bool hex = token.size() > 1 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X');
		const bool floating = !hex && (token.find('.') != std::string::npos || token.find('e') != std::string::npos ||
			token.find('E') != std::string::npos || last == 'f');
		if (floating)
		{
			const float parsed = std::strtof(token.c_str(), nullptr);
			uint32_t bits;
			std::memcpy(&bits, &parsed, 4);
			value.base = 'f';
			value.lanes.push_back(m_graph.intern("c:f:" + std::to_string(bits), {}));
			return value;
		}
		const unsigned long long parsed = std::strtoull(token.c_str(), nullptr, 0);
		value.base = last == 'u' ? 'u' : 'i';
		value.lanes.push_back(m_graph.intern(std::string("c:") + value.base + ":" + std::to_string(static_cast<uint32_t>(parsed)), {}));
		return value;
	}

	Value lookup(const std::string &name)
	{
		for (auto frame = m_frames.rbegin(); frame != m_frames.rend(); ++frame)
		{
			const auto found = (*frame)->variables.find(name);
			if (found != (*frame)->variables.end())
				return found->second;
			if (m_inlineDepth > 0)
				break;
		}
		const auto global = m_globals.find(name);
		if (global != m_globals.end())
			return global->second;
		if (name == "true" || name == "false")
		{
			Value value;
			value.base = 'b';
			value.lanes.push_back(m_graph.constant(name == "true"));
			return value;
		}
		throw std::runtime_error("unknown name " + name);
	}

	static bool isSwizzle(const std::string &name)
	{
		if (name.empty() || name.size() > 4)
			return false;
		const std::string_view xyzw = "xyzw", rgba = "rgba";
		return std::all_of(name.begin(), name.end(), [&](char c) { return xyzw.find(c) != std::string_view::npos; }) ||
			std::all_of(name.begin(), name.end(), [&](char c) { return rgba.find(c) != std::string_view::npos; });
	}

	static std::vector<size_t> swizzleLanes(const std::string &name)
	{
		std::vector<size_t> lanes;
		for (char c : name)
		{
			const size_t at = std::string_view("xyzw").find(c);
			lanes.push_back(at != std::string_view::npos ? at : std::string_view("rgba").find(c));
		}
		return lanes;
	}

	Value member(const Node &node)
	{
		const Value object = evaluate(*node.children[0]);
		const std::string &name = node.text;
		if (object.structInfo != nullptr)
		{
			const Member *field = object.structInfo->find(name);
			if (field == nullptr)
				throw std::runtime_error("no member " + name);
			const std::string path = object.structPath + "." + name;
			if (object.lanes.empty() && frame().variables.count(path) != 0)
				return frame().variables[path];
			const std::string key = object.structPath + "." + (field->attribute.empty() ? "m" + std::to_string(object.structInfo->indexOf(name)) : field->attribute);
			if (field->type.count != 0)
			{
				Value value;
				value.base = field->type.base;
				value.elementWidth = field->type.width;
				value.bufferReference = key;
				return value;
			}
			return leafValue(key, field->type);
		}
		if (!object.lanes.empty() && object.lanes.size() == 1 && object.base == 'f' && !isSwizzle(name))
		{
			Value value;
			value.object = object.lanes[0];
			value.method = name;
			return value;
		}
		if (object.lanes.size() == 1 && m_graph.entries[object.lanes[0]].op.find('@') != std::string::npos && !isSwizzle(name))
		{
			Value value;
			value.object = object.lanes[0];
			value.method = name;
			return value;
		}
		if (!isSwizzle(name))
			throw std::runtime_error("member " + name + " of a value");
		Value out;
		out.base = object.base;
		for (size_t lane : swizzleLanes(name))
		{
			if (lane >= object.lanes.size())
				throw std::runtime_error("swizzle out of range");
			out.lanes.push_back(object.lanes[lane]);
		}
		return out;
	}

	Value index(const Node &node)
	{
		const Value object = evaluate(*node.children[0]);
		const Value position = evaluate(*node.children[1]);
		if (position.lanes.size() != 1)
			throw std::runtime_error("vector index");
		const auto positionEntry = m_graph.entries[position.lanes[0]];
		const bool constantIndex = positionEntry.op.rfind("c:", 0) == 0;
		if (!object.bufferReference.empty())
		{
			Value value;
			value.base = object.base;
			const std::string where = constantIndex ? positionEntry.op.substr(4) : "#" + std::to_string(position.lanes[0]);
			for (uint32_t lane = 0; lane < object.elementWidth; ++lane)
				value.lanes.push_back(m_graph.intern(object.bufferReference + "[" + where + "]" + (object.elementWidth > 1 ? "." + std::to_string(lane) : ""), {}));
			return value;
		}
		const uint32_t width = object.elementWidth ? object.elementWidth : 1;
		Value value;
		value.base = object.base;
		if (object.elementWidth == 0)
		{
			if (!constantIndex)
				throw std::runtime_error("dynamic index into a vector");
			value.lanes.push_back(object.lanes.at(std::stoul(positionEntry.op.substr(4))));
			return value;
		}
		if (constantIndex)
		{
			const size_t element = std::stoul(positionEntry.op.substr(4));
			for (uint32_t lane = 0; lane < width; ++lane)
				value.lanes.push_back(object.lanes.at(element * width + lane));
			return value;
		}
		for (uint32_t lane = 0; lane < width; ++lane)
		{
			std::vector<uint32_t> kids{position.lanes[0]};
			for (size_t element = 0; element * width < object.lanes.size(); ++element)
				kids.push_back(object.lanes[element * width + lane]);
			value.lanes.push_back(m_graph.intern("index", kids));
		}
		return value;
	}

	Value call(const Node &node)
	{
		const Node &callee = *node.children[0];
		std::vector<Value> arguments;
		for (size_t index = 1; index < node.children.size(); ++index)
			arguments.push_back(evaluate(*node.children[index]));
		if (callee.kind == Node::Kind::Member)
		{
			const Value object = member(callee);
			if (object.method.empty())
				throw std::runtime_error("call of a member value");
			Value out;
			std::vector<uint32_t> kids{object.object};
			for (const auto &argument : arguments)
				kids.insert(kids.end(), argument.lanes.begin(), argument.lanes.end());
			for (uint32_t lane = 0; lane < 4; ++lane)
				out.lanes.push_back(m_graph.intern(object.method + "." + std::to_string(lane), kids));
			return out;
		}
		if (callee.kind != Node::Kind::Name)
			throw std::runtime_error("call of an expression");
		const std::string &name = callee.text;
		if (const auto type = scalarType(name))
		{
			Value out;
			out.base = type->base;
			for (const auto &argument : arguments)
			{
				const Value converted = convert(argument, Type{type->base, static_cast<uint32_t>(argument.lanes.size()), 0, {}});
				out.lanes.insert(out.lanes.end(), converted.lanes.begin(), converted.lanes.end());
			}
			if (out.lanes.size() == 1 && type->width > 1)
				out.lanes.assign(type->width, uint32_t{out.lanes[0]});
			if (out.lanes.size() != type->width)
				throw std::runtime_error("constructor width for " + name);
			return out;
		}
		if (name.rfind("as_type<", 0) == 0)
		{
			const std::string target = name.substr(8, name.size() - 9);
			const auto type = scalarType(target);
			if (!type || arguments.size() != 1)
				throw std::runtime_error("bitcast to " + target);
			Value out;
			out.base = type->base;
			for (uint32_t lane : arguments[0].lanes)
			{
				const std::string &op = m_graph.entries[lane].op;
				if (op.rfind("c:", 0) == 0 && type->base == 'f' && op[2] != 'f')
					out.lanes.push_back(m_graph.intern("c:f:" + op.substr(4), {}));
				else
					out.lanes.push_back(m_graph.intern(std::string("bitcast:") + type->base, {lane}));
			}
			return out;
		}
		if (name == "select" && arguments.size() == 3)
		{
			Value out = arguments[0];
			const size_t width = std::max({arguments[0].lanes.size(), arguments[1].lanes.size(), arguments[2].lanes.size()});
			out.lanes.clear();
			for (size_t lane = 0; lane < width; ++lane)
			{
				const auto pick = [&](const Value &value) { return value.lanes[value.lanes.size() == 1 ? 0 : lane]; };
				out.lanes.push_back(m_graph.select(pick(arguments[2]), pick(arguments[1]), pick(arguments[0])));
			}
			return out;
		}
		if (const auto found = m_functions.find(name); found != m_functions.end())
			return inlineCall(found->second, node, arguments);
		static const std::set<std::string_view> across = {"dot", "length", "distance", "normalize", "cross", "reflect", "any", "all"};
		std::string bare = name;
		for (const char *prefix : {"fast::", "precise::", "metal::"})
			if (bare.rfind(prefix, 0) == 0)
				bare = bare.substr(std::strlen(prefix));
		Value out;
		out.base = arguments.empty() ? 'f' : arguments[0].base;
		if (across.count(bare) != 0)
		{
			std::vector<uint32_t> kids;
			for (const auto &argument : arguments)
				kids.insert(kids.end(), argument.lanes.begin(), argument.lanes.end());
			const bool vectorResult = bare == "normalize" || bare == "cross" || bare == "reflect";
			const size_t width = vectorResult ? arguments[0].lanes.size() : 1;
			for (size_t lane = 0; lane < width; ++lane)
				out.lanes.push_back(m_graph.intern(name + (vectorResult ? "." + std::to_string(lane) : ""), kids));
			if (bare == "any" || bare == "all")
				out.base = 'b';
			return out;
		}
		size_t width = 1;
		for (const auto &argument : arguments)
			width = std::max(width, argument.lanes.size());
		for (size_t lane = 0; lane < width; ++lane)
		{
			std::vector<uint32_t> kids;
			for (const auto &argument : arguments)
				kids.push_back(argument.lanes[argument.lanes.size() == 1 ? 0 : lane]);
			out.lanes.push_back(m_graph.intern(name, kids));
		}
		return out;
	}

	Value inlineCall(const Function &function, const Node &node, const std::vector<Value> &arguments)
	{
		if (arguments.size() != function.parameters.size())
			throw std::runtime_error("argument count");
		if (m_inlineDepth > 32)
			throw std::runtime_error("inline depth");
		Frame scope;
		scope.path = m_graph.constant(true);
		scope.alive = scope.path;
		for (size_t index = 0; index < arguments.size(); ++index)
			scope.variables[function.parameters[index].name] = convert(arguments[index], function.parameters[index].type);
		m_frames.push_back(&scope);
		++m_inlineDepth;
		block(function.bodyFirst, function.bodyLast);
		--m_inlineDepth;
		m_frames.pop_back();
		for (size_t index = 0; index < arguments.size(); ++index)
			if (function.parameters[index].writable)
				assign(*node.children[index + 1], scope.variables[function.parameters[index].name]);
		if (scope.returns.empty())
			return {};
		Value result = scope.returns.back().second;
		for (size_t index = scope.returns.size() - 1; index-- > 0;)
		{
			const auto &[condition, value] = scope.returns[index];
			for (size_t lane = 0; lane < result.lanes.size() && lane < value.lanes.size(); ++lane)
				result.lanes[lane] = m_graph.select(condition, value.lanes[lane], result.lanes[lane]);
		}
		return result;
	}

	struct Target
	{
		std::string name;
		std::vector<size_t> lanes;
	};

	Target target(const Node &node)
	{
		const Node &current = peel(node);
		if (current.kind == Node::Kind::Name)
			return {current.text, {}};
		if (current.kind == Node::Kind::Member)
		{
			const Node &object = peel(*current.children[0]);
			if (object.kind == Node::Kind::Name)
			{
				const Value base = lookup(object.text);
				if (base.structInfo != nullptr)
					return {object.text + "." + current.text, {}};
			}
			Target outer = target(object);
			if (!isSwizzle(current.text))
			{
				if (outer.lanes.empty())
					return {outer.name + "." + current.text, {}};
				throw std::runtime_error("member of a swizzle");
			}
			const auto selected = swizzleLanes(current.text);
			Target out{outer.name, {}};
			for (size_t lane : selected)
				out.lanes.push_back(outer.lanes.empty() ? lane : outer.lanes.at(lane));
			return out;
		}
		if (current.kind == Node::Kind::Index)
		{
			Target outer = target(*current.children[0]);
			const Value position = evaluate(*current.children[1]);
			const auto &entry = m_graph.entries[position.lanes.at(0)];
			if (entry.op.rfind("c:", 0) != 0)
				throw std::runtime_error("dynamic index store");
			const size_t element = std::stoul(entry.op.substr(4));
			const Value base = lookupTarget(outer.name);
			const uint32_t width = base.elementWidth ? base.elementWidth : 1;
			Target out{outer.name, {}};
			for (uint32_t lane = 0; lane < width; ++lane)
				out.lanes.push_back(element * width + lane);
			return out;
		}
		throw std::runtime_error("unsupported store target");
	}

	Value lookupTarget(const std::string &name)
	{
		for (auto frame = m_frames.rbegin(); frame != m_frames.rend(); ++frame)
		{
			const auto found = (*frame)->variables.find(name);
			if (found != (*frame)->variables.end())
				return found->second;
			if (m_inlineDepth > 0)
				break;
		}
		throw std::runtime_error("store to unknown " + name);
	}

	void assign(const Node &node, const Value &value)
	{
		const Target where = target(node);
		Value current = lookupTarget(where.name);
		Value *slot = nullptr;
		for (auto frame = m_frames.rbegin(); frame != m_frames.rend(); ++frame)
		{
			const auto found = (*frame)->variables.find(where.name);
			if (found != (*frame)->variables.end())
			{
				slot = &found->second;
				break;
			}
			if (m_inlineDepth > 0)
				break;
		}
		if (where.lanes.empty())
		{
			Value stored = value;
			if (stored.lanes.size() == 1 && current.lanes.size() > 1)
				stored.lanes.assign(current.lanes.size(), uint32_t{stored.lanes[0]});
			stored.elementWidth = current.elementWidth;
			stored.base = current.base;
			*slot = stored;
			return;
		}
		for (size_t index = 0; index < where.lanes.size(); ++index)
			slot->lanes.at(where.lanes[index]) = value.lanes[value.lanes.size() == 1 ? 0 : index];
	}

	Value evaluate(const Node &node)
	{
		switch (node.kind)
		{
		case Node::Kind::Name:
			return lookup(node.text);
		case Node::Kind::Number:
			return number(node.text);
		case Node::Kind::Paren:
			return evaluate(*node.children[0]);
		case Node::Kind::Unary:
		{
			Value value = evaluate(*node.children[0]);
			if (node.text == "+")
				return value;
			for (auto &lane : value.lanes)
			{
				const std::string op = m_graph.entries[lane].op;
				if (node.text == "-" && op.rfind("c:f:", 0) == 0)
					lane = m_graph.intern("c:f:" + std::to_string(static_cast<uint32_t>(std::stoul(op.substr(4))) ^ 0x80000000u), {});
				else
					lane = node.text == "!" ? negation(lane) : m_graph.intern(node.text == "-" ? "neg" : node.text, {lane});
			}
			return value;
		}
		case Node::Kind::Binary:
			return binary(node);
		case Node::Kind::Assign:
		{
			if (node.text == "=")
			{
				const Value value = evaluate(*node.children[1]);
				assign(*node.children[0], value);
				return value;
			}
			const Value left = evaluate(*node.children[0]);
			const Value right = evaluate(*node.children[1]);
			const std::string op(1, node.text[0]);
			Value result = arithmetic(op, left, right);
			if (op == "+" || op == "-")
			{
				const Node *product = syntacticProduct(*node.children[1]);
				note(result, product != nullptr ? &right : nullptr, product);
			}
			assign(*node.children[0], result);
			return result;
		}
		case Node::Kind::Ternary:
		{
			const Value condition = evaluate(*node.children[0]);
			const Value whenTrue = evaluate(*node.children[1]);
			const Value whenFalse = evaluate(*node.children[2]);
			Value out = whenTrue.lanes.size() >= whenFalse.lanes.size() ? whenTrue : whenFalse;
			for (size_t lane = 0; lane < out.lanes.size(); ++lane)
				out.lanes[lane] = m_graph.select(condition.lanes[0], whenTrue.lanes[whenTrue.lanes.size() == 1 ? 0 : lane],
					whenFalse.lanes[whenFalse.lanes.size() == 1 ? 0 : lane]);
			return out;
		}
		case Node::Kind::Call:
			return call(node);
		case Node::Kind::Index:
			return index(node);
		case Node::Kind::Member:
			return member(node);
		case Node::Kind::List:
			throw std::runtime_error("initializer list in an expression");
		}
		throw std::runtime_error("node kind");
	}
};

struct Result
{
	std::map<uint32_t, Lane> candidates;
};

Result analyse(const std::string &msl, Graph &graph, std::vector<std::pair<size_t, size_t>> *fusedSpans, std::vector<Token> *tokensOut)
{
	auto tokens = tokenize(msl);
	Side side;
	Evaluator(tokens, graph, side, fusedSpans).run();
	Result result;
	std::vector<uint32_t> stack = side.roots;
	std::set<uint32_t> seen;
	while (!stack.empty())
	{
		const uint32_t id = stack.back();
		stack.pop_back();
		if (!seen.insert(id).second)
			continue;
		const auto &entry = graph.entries[id];
		for (uint32_t kid : entry.kids)
			stack.push_back(kid);
		if ((entry.op != "+" && entry.op != "-") || entry.kids.size() != 2)
			continue;
		bool hasProduct = false;
		for (uint32_t kid : entry.kids)
		{
			const auto &child = graph.entries[kid];
			hasProduct = hasProduct || child.op == "*" || (child.op == "neg" && graph.entries[child.kids[0]].op == "*");
		}
		if (!hasProduct)
			continue;
		const auto found = side.occurrences.find(id);
		result.candidates[id] = found != side.occurrences.end() ? found->second : Lane{{}, true};
	}
	if (tokensOut != nullptr)
		*tokensOut = std::move(tokens);
	return result;
}

std::string status(const Lane &lane, const Graph &graph)
{
	if (lane.fusedWith.empty())
		return "split";
	if (lane.split || lane.fusedWith.size() > 1)
		return "mixed";
	return "fused with " + graph.render(*lane.fusedWith.begin(), 40);
}
}

std::optional<ContractionComparison> compareContraction(const std::string &own, const std::string &reference, std::string &error)
{
	try
	{
		Graph graph;
		const Result ownResult = analyse(own, graph, nullptr, nullptr);
		const Result referenceResult = analyse(reference, graph, nullptr, nullptr);
		ContractionComparison out;
		for (const auto &[id, lane] : ownResult.candidates)
		{
			const auto other = referenceResult.candidates.find(id);
			if (other == referenceResult.candidates.end())
			{
				++out.onlyOwn;
				out.unmatched.push_back(std::string("own ") + status(lane, graph) + " " + graph.render(id, 40));
				continue;
			}
			if (status(lane, graph) != status(other->second, graph))
			{
				out.differences.push_back(std::string("own ") + status(lane, graph) + ", glslang " + status(other->second, graph) + ": " + graph.render(id, 40));
				continue;
			}
			++(lane.fusedWith.empty() ? out.splitBoth : out.fusedBoth);
		}
		for (const auto &[id, lane] : referenceResult.candidates)
			if (ownResult.candidates.count(id) == 0)
			{
				++out.onlyReference;
				out.unmatched.push_back(std::string("glslang ") + status(lane, graph) + " " + graph.render(id, 40));
			}
		return out;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

std::optional<std::string> splitFirstFusedProduct(const std::string &msl, std::string &error)
{
	try
	{
		Graph graph;
		std::vector<std::pair<size_t, size_t>> spans;
		std::vector<Token> tokens;
		analyse(msl, graph, &spans, &tokens);
		if (spans.empty())
			return std::nullopt;
		std::sort(spans.begin(), spans.end());
		const auto [first, last] = spans.front();
		size_t statement = first;
		while (statement > 0 && tokens[statement - 1].text != ";" && tokens[statement - 1].text != "{" && tokens[statement - 1].text != "}")
			--statement;
		const size_t begin = tokens[first].offset;
		const size_t end = tokens[last - 1].offset + tokens[last - 1].text.size();
		const std::string product = msl.substr(begin, end - begin);
		std::string out = msl;
		out.replace(begin, end - begin, "split_product");
		out.insert(tokens[statement].offset, "auto split_product = " + product + ";\n    ");
		return out;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}
}
