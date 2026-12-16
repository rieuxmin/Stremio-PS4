#pragma once

#include <algorithm>

namespace ui {
namespace layout {

struct HorizontalPair {
	float first_x;
	float first_width;
	float second_x;
	float second_width;
};

inline HorizontalPair fit_horizontal_pair(float left, float right, float gap,
		float first_width, float second_width, float min_first, float min_second) {
	const float available = std::max(0.0f, right - left);
	const float actual_gap = std::min(std::max(0.0f, gap), available);
	const float content = available - actual_gap;

	float first = std::max(0.0f, first_width);
	float second = std::max(0.0f, second_width);
	const float first_min = std::max(0.0f, min_first);
	const float second_min = std::max(0.0f, min_second);
	if (content < first_min + second_min) {
		const float min_total = first_min + second_min;
		first = min_total > 0 ? content * first_min / min_total : 0.0f;
		second = content - first;
	} else {
		first = std::clamp(first, first_min, content - second_min);
		second = std::clamp(second, second_min, content - first);
	}

	return { left, first, left + first + actual_gap, second };
}

inline float fit_width(float left, float desired, float right) {
	return std::clamp(desired, 0.0f, std::max(0.0f, right - left));
}

inline float dock_content_bottom(float visible_bottom, float hidden_bottom, float visibility) {
	return visible_bottom + (hidden_bottom - visible_bottom) * (1.0f - std::clamp(visibility, 0.0f, 1.0f));
}

inline float scrolling_content_top(float header_bottom, float safe_top, float header_opacity) {
	return safe_top + (header_bottom - safe_top) * std::clamp(header_opacity, 0.0f, 1.0f);
}

inline float grid_scroll_target(float scroll, float top, int selected_row, float pitch,
		float card_height, float focus_top, float bottom, float bottom_pad) {
	const float start = top + std::max(0, selected_row) * pitch - focus_top;
	const float view = std::max(card_height, bottom - focus_top - bottom_pad);
	if (start < scroll) scroll = start;
	if (start + card_height > scroll + view) scroll = start + card_height - view;
	return std::max(std::min(0.0f, top - focus_top), scroll);
}

inline int grid_first_visible_row(int first, int selected, int visible_rows) {
	visible_rows = std::max(1, visible_rows);
	first = std::max(0, first);
	selected = std::max(0, selected);
	if (selected < first) return selected;
	if (selected >= first + visible_rows) return selected - visible_rows + 1;
	return first;
}

} // namespace layout
} // namespace ui
