#include "introdb.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace introdb {
namespace {

bool parse_segment(const Json &obj, double &start, double &end, bool &recap) {
	if (!obj.is_object()) return false;
	std::string type = obj["type"].as_string(obj["segment_type"].as_string(""));
	for (char &c : type) c = (char)tolower((unsigned char)c);
	if (type.find("outro") != std::string::npos || type.find("credit") != std::string::npos ||
			type.find("ending") != std::string::npos) return false;
	if (type.find("recap") != std::string::npos || type.find("previously") != std::string::npos) recap = true;

	auto read_pair = [&](const char *start_key, const char *end_key, double scale) {
		if (!(obj[start_key].is_number() || obj[start_key].is_null()) || !obj[end_key].is_number()) return false;
		start = obj[start_key].is_null() ? 0.0 : obj[start_key].as_number() / scale;
		end = obj[end_key].as_number() / scale;
		return std::isfinite(start) && std::isfinite(end) && end > start + 4.0;
	};
	if (read_pair("start_sec", "end_sec", 1.0)) return true;
	if (read_pair("start_ms", "end_ms", 1000.0)) return true;

	if (obj["start"].is_number() || obj["start"].is_null()) {
		if (!obj["end"].is_number()) return false;
		const double raw_start = obj["start"].is_null() ? 0.0 : obj["start"].as_number();
		const double raw_end = obj["end"].as_number();
		// In seconds, valid intro windows end well before 900 seconds. Larger
		// values in this schema are milliseconds.
		const double scale = raw_end >= 900.0 ? 1000.0 : 1.0;
		start = raw_start / scale;
		end = raw_end / scale;
		return std::isfinite(start) && std::isfinite(end) && end > start + 4.0;
	}
	return false;
}

void add_window(double start, double end, bool recap, std::vector<Window> &out) {
	if (start < 0.0 || end >= 900.0) return;
	end -= END_SAFETY_SECONDS;
	const double duration = end - start;
	if (duration < 6.0 || duration > 160.0) return;
	for (const Window &window : out) {
		if (window.recap == recap && std::fabs(window.start_sec - start) < 3.0 &&
				std::fabs(window.end_sec - end) < 3.0) return;
	}
	out.push_back({ start, end, recap });
}

void collect(const Json &value, int depth, std::vector<Window> &out) {
	if (depth > 4) return;
	if (value.is_array()) {
		for (size_t i = 0; i < value.size(); ++i) collect(value[i], depth + 1, out);
		return;
	}
	if (!value.is_object()) return;

	double start = -1.0, end = -1.0;
	bool recap = false;
	if (parse_segment(value, start, end, recap)) add_window(start, end, recap, out);

	static const char *const keys[] = {
		"recap", "recaps", "previously", "intro", "intros", "opening", "segments",
		"results", "data", "timestamps", "result", "media"
	};
	for (const char *key : keys) {
		const Json &nested = value[key];
		if (nested.is_array() || nested.is_object()) collect(nested, depth + 1, out);
	}
}

} // namespace

std::vector<Window> parse_windows(const Json &response) {
	std::vector<Window> windows;
	collect(response, 0, windows);
	std::sort(windows.begin(), windows.end(), [](const Window &a, const Window &b) {
		if (a.start_sec != b.start_sec) return a.start_sec < b.start_sec;
		return a.end_sec < b.end_sec;
	});
	return windows;
}

bool should_offer_skip_intro(bool resumed, double resume_position, double position) {
	return !resumed || position < resume_position - 5.0;
}

} // namespace introdb
