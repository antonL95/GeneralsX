#pragma once

#include <cstddef>
#include <string>
#include <unordered_set>

class MissingNameSet
{
public:
	bool Contains(const char *name) const { return Names.find(name) != Names.end(); }
	void Add(const char *name) { Names.emplace(name); }
	void Clear() { Names.clear(); }
	std::size_t Size() const { return Names.size(); }

private:
	std::unordered_set<std::string> Names;
};
