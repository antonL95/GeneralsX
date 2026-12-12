#pragma once

#include <algorithm>

template <typename Polygon>
inline bool polygonSortsBefore(const Polygon &l, const Polygon &r)
{
	return l.group < r.group || (l.group == r.group && l.z < r.z);
}

inline float finitePolygonDepth(float z)
{
	return z == z ? z : 0.0f;
}

template <typename Iterator>
inline void sortPolygonsBackToFront(Iterator begin, Iterator end)
{
	using Polygon = typename std::iterator_traits<Iterator>::value_type;
	std::stable_sort(begin, end, polygonSortsBefore<Polygon>);
}
