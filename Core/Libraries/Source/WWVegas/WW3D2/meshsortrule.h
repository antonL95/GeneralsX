#pragma once

inline bool blendRequiresSortFlag(bool dstBlendIsNotZero, bool alphaTestEnabled)
{
	return dstBlendIsNotZero && !alphaTestEnabled;
}

struct RetailMeshSortInputs
{
	bool sortFlag;
	bool additive;
	bool alphaBlend;
	bool shaderBlend;
	bool alphaTested;
	bool fades;
};

inline bool retailMeshNeedsSorting(const RetailMeshSortInputs &in)
{
	const bool cutoutOnly = in.alphaTested && in.shaderBlend && !in.fades;
	return in.sortFlag || (!in.additive && in.alphaBlend && !cutoutOnly);
}
