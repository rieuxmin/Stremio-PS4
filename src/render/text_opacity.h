#pragma once

#include <algorithm>

namespace render {

inline float mask_text_opacity(float opacity, float cutoff) {
	opacity = std::clamp(opacity, 0.0f, 1.0f);
	return cutoff > 0.0f ? (opacity >= cutoff ? 1.0f : 0.0f) : opacity;
}

} // namespace render
