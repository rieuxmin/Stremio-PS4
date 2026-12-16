#pragma once

#include "json.h"

#include <vector>

namespace introdb {

struct Window {
	double start_sec = 0.0;
	double end_sec = 0.0;
	bool recap = false;
};

// Intro databases can report an end a few seconds late. Shorten every API
// window so the skip action errs on the side of leaving some intro unskipped.
constexpr double END_SAFETY_SECONDS = 3.0;

std::vector<Window> parse_windows(const Json &response);
bool should_offer_skip_intro(bool resumed, double resume_position, double position);

} // namespace introdb
