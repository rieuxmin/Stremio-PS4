#pragma once

#include <cstddef>
#include <cmath>
#include <cstdint>

namespace wallpapers {

constexpr double ROTATION_SECONDS = 45.0;

struct FitRect {
	float x, y, width, height;
};

inline FitRect fit_rect(float image_width, float image_height, float box_width, float box_height) {
	if (image_width <= 0 || image_height <= 0 || box_width <= 0 || box_height <= 0)
		return { 0, 0, 0, 0 };
	const float scale = std::fmin(box_width / image_width, box_height / image_height);
	const float width = image_width * scale;
	const float height = image_height * scale;
	return { (box_width - width) / 2, (box_height - height) / 2, width, height };
}

inline bool refresh_due(int64_t now, int64_t refreshed_at, int interval_days) {
	if (refreshed_at <= 0 || now < refreshed_at) return true;
	const int64_t interval = (interval_days == 1 ? 1 : 7) * 24LL * 60LL * 60LL;
	return now - refreshed_at >= interval;
}

inline size_t rotation_index(double elapsed_seconds, size_t count) {
	if (count < 2 || elapsed_seconds < ROTATION_SECONDS) return 0;
	return (size_t)(elapsed_seconds / ROTATION_SECONDS) % count;
}

inline size_t cycle_index(size_t current, int direction, size_t count) {
	if (count == 0) return 0;
	if (direction < 0) return current == 0 || current >= count ? count - 1 : current - 1;
	return current >= count - 1 ? 0 : current + 1;
}

inline int direction_step(uint32_t pressed, uint32_t forward, uint32_t backward) {
	if (pressed & forward) return 1;
	return (pressed & backward) ? -1 : 0;
}

inline bool is_wake_input(uint32_t pressed, uint32_t directions) {
	return (pressed & ~directions) != 0;
}

inline double clock_opacity(double elapsed_seconds) {
	const double phase = std::fmod(elapsed_seconds, 10.0) / 10.0;
	return 0.04 + 0.76 * (0.5 + 0.5 * std::sin(phase * 2.0 * 3.141592653589793));
}

} // namespace wallpapers
