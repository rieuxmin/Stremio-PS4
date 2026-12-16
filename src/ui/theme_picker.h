#pragma once

#include "theme.h"
#include <algorithm>
#include <cstdint>

struct ThemePicker {
	int h = 0, s = 0, v = 0;
	uint32_t original = 0;
	bool coarse = false;

	void open(uint32_t color) {
		original = color;
		coarse = false;
		reset();
	}

	void reset() { theme::rgb_hex_to_hsv(original, h, s, v); }

	void move(int ds, int dv) {
		const int step = coarse ? 5 : 1;
		s = std::clamp(s + ds * step, 0, 100);
		v = std::clamp(v + dv * step, 0, 100);
	}

	void change_hue(int delta) { h = ((h + delta) % 360 + 360) % 360; }
	int step() const { return coarse ? 5 : 1; }
	uint32_t color() const { return theme::hsv_to_rgb_hex(h, s, v); }
};
