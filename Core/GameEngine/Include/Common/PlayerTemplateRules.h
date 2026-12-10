#pragma once

namespace PlayerTemplateRules
{
template <typename T>
inline const T& selectVariant(bool useMp, const T& mpValue, const T& spValue)
{
	return (useMp && !mpValue.empty()) ? mpValue : spValue;
}

inline int selectLevelVariant(bool useMp, int mpLevel, int spLevel)
{
	return (useMp && mpLevel > 0) ? mpLevel : spLevel;
}

}
