#pragma once

#include <algorithm>

template <typename Polygon>
inline bool polygonSortsBefore(const Polygon &l, const Polygon &r)
{
	if (l.group != r.group)
		return l.group < r.group;
	if (l.mesh != r.mesh)
		return l.mesh;
	if (l.mesh && l.idx != r.idx)
		return l.idx < r.idx;
	return l.z < r.z;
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
