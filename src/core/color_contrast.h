#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace color_contrast {

inline double linear_channel(uint32_t value) {
	const double channel = value / 255.0;
	return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
}

inline double luminance(uint32_t hex) {
	return 0.2126 * linear_channel((hex >> 16) & 0xFF) +
			0.7152 * linear_channel((hex >> 8) & 0xFF) +
			0.0722 * linear_channel(hex & 0xFF);
}

inline double ratio(uint32_t foreground, uint32_t background) {
	const double a = luminance(foreground), b = luminance(background);
	return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

inline uint32_t best_text(uint32_t background) {
	return ratio(0xFFFFFF, background) >= ratio(0x090D14, background)
			? 0xFFFFFF : 0x090D14;
}

inline uint32_t rgb_hex(float red, float green, float blue) {
	const auto channel = [](float value) {
		return (uint32_t)(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
	};
	return (channel(red) << 16) | (channel(green) << 8) | channel(blue);
}

} // namespace color_contrast
