#pragma once

#include <cstddef>
#include <cstdint>

struct ClientStateHash
{
	enum Field : int
	{
		Ids,
		Conditions,
		Animation,
		Transform,
		Visibility,
		Shadow,
		Effects,
		Pending,
		Count
	};

	std::uint32_t value[Count];

	ClientStateHash()
	{
		for (int f = 0; f < Count; ++f)
			value[f] = 2166136261u;
	}

	void feed(Field field, const void* data, std::size_t size)
	{
		const unsigned char* bytes = static_cast<const unsigned char*>(data);
		std::uint32_t h = value[field];
		for (std::size_t i = 0; i < size; ++i)
		{
			h ^= bytes[i];
			h *= 16777619u;
		}
		value[field] = h;
	}

	template <typename T>
	void put(Field field, const T& v)
	{
		feed(field, &v, sizeof(v));
	}

	void putString(Field field, const char* text)
	{
		if (!text)
			text = "";
		std::size_t n = 0;
		while (text[n])
			++n;
		feed(field, text, n + 1);
	}

	void merge(const ClientStateHash& other)
	{
		for (int f = 0; f < Count; ++f)
			put(static_cast<Field>(f), other.value[f]);
	}

	std::uint32_t total() const
	{
		ClientStateHash all;
		for (int f = 0; f < Count; ++f)
			all.put(Ids, value[f]);
		return all.value[Ids];
	}

	static const char* fieldName(Field field)
	{
		static const char* const names[Count] = { "ids", "cond", "anim", "xform", "vis", "shadow", "fx", "pending" };
		return field >= 0 && field < Count ? names[field] : "?";
	}
};
