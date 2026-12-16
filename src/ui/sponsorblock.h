// SponsorBlock consent, request construction, and bounded response parsing.
#pragma once

#include "../core/json.h"
#include "../net/http.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sponsorblock {

struct Segment {
	double start = 0.0;
	double end = 0.0;
	bool skipped = false;
};

struct ParsedResponse {
	bool valid = false;
	std::vector<Segment> segments;
};

inline int crossed_segment(const std::vector<Segment> &segments, double previous,
		double current, double max_advance, bool allow_zero_start = false) {
	const double advance = current - previous;
	if (!std::isfinite(previous) || !std::isfinite(current) ||
			!std::isfinite(max_advance) || advance <= 0.0 || advance > max_advance) return -1;
	for (size_t i = 0; i < segments.size(); ++i) {
		const Segment &segment = segments[i];
		const bool crossed_start = previous < segment.start && current >= segment.start;
		const bool playing_from_zero = allow_zero_start && segment.start == 0.0 &&
				current > previous;
		if (!segment.skipped && (crossed_start || playing_from_zero) &&
				current < segment.end) return (int)i;
	}
	return -1;
}

inline bool &preference_state() {
	static bool current = []() {
		std::string value;
		if (!platform::read_file(platform::data_dir() + "sponsorblock_enabled.txt", value)) return false;
		return value == "1" || value == "1\n" || value == "1\r\n";
	}();
	return current;
}

inline bool enabled() {
	return preference_state();
}

inline uint64_t &consent_revision_state() {
	static uint64_t revision = 0;
	return revision;
}

inline uint64_t consent_revision() {
	return consent_revision_state();
}

inline std::shared_ptr<http::CancellationToken> &request_cancellation_state() {
	static std::shared_ptr<http::CancellationToken> token =
			std::make_shared<http::CancellationToken>();
	return token;
}

inline std::shared_ptr<http::CancellationToken> request_cancellation_token() {
	return request_cancellation_state();
}

inline bool set_enabled(bool value) {
	if (!platform::write_file(platform::data_dir() + "sponsorblock_enabled.txt", value ? "1\n" : "0\n")) return false;
	if (preference_state() != value) {
		++consent_revision_state();
		if (value) {
			request_cancellation_state() = std::make_shared<http::CancellationToken>();
		} else {
			request_cancellation_state()->cancel();
		}
	}
	preference_state() = value;
	return true;
}

inline bool valid_video_id(const std::string &id) {
	if (id.size() != 11) return false;
	for (unsigned char c : id) {
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
				(c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
	}
	return true;
}

inline bool may_lookup(bool consent, bool external, const std::string &source, const std::string &video_id) {
	return consent && external && source == "YouTube" && valid_video_id(video_id);
}

inline std::string request_url(const std::string &video_id) {
	if (!valid_video_id(video_id)) return std::string();
	return "https://sponsor.ajay.app/api/skipSegments?videoID=" + video_id +
			"&categories=%5B%22sponsor%22%5D";
}

inline bool bounded_json_depth(const std::string &body) {
	size_t depth = 0;
	bool quoted = false, escaped = false;
	for (char c : body) {
		if (quoted) {
			if (escaped) escaped = false;
			else if (c == '\\') escaped = true;
			else if (c == '"') quoted = false;
			continue;
		}
		if (c == '"') quoted = true;
		else if (c == '[' || c == '{') {
			if (++depth > 64) return false;
		} else if (c == ']' || c == '}') {
			if (depth == 0) return false;
			--depth;
		}
	}
	return !quoted && depth == 0;
}

inline bool make_request(const std::string &video_id, http::Request &request) {
	const std::string url = request_url(video_id);
	static const std::string endpoint = "https://sponsor.ajay.app/api/skipSegments?videoID=";
	if (!enabled() || url.empty() || url.compare(0, endpoint.size(), endpoint) != 0) return false;
	request = http::Request();
	request.url = url;
	request.cancellation = request_cancellation_token();
	request.max_body = 256 * 1024;
	request.timeout_sec = 8;
	request.priority = 1;
	request.allow_redirects = false;
	request.headers.push_back("Accept: application/json");
	return true;
}

inline bool parse_segments(const std::string &body, std::vector<Segment> &segments) {
	static const size_t MAX_BODY = 256 * 1024;
	static const size_t MAX_SEGMENTS = 100;
	static const double MAX_TIME = 6.0 * 60.0 * 60.0;
	static const double MAX_SEGMENT_LENGTH = 10.0 * 60.0;
	segments.clear();
	if (body.empty() || body.size() > MAX_BODY || !bounded_json_depth(body)) return false;
	std::string error;
	const Json root = Json::parse(body, &error);
	if (!error.empty() || !root.is_array()) return false;

	if (root.size() > MAX_SEGMENTS) return false;
	const size_t count = root.size();
	segments.reserve(count);
	bool invalid_sponsor_entry = false;
	for (size_t i = 0; i < count; ++i) {
		const Json &item = root[i];
		if (!item.is_object()) return false;
		if (item["category"].as_string() != "sponsor" ||
				item["actionType"].as_string() != "skip") continue;
		const Json &range = item["segment"];
		if (!range.is_array() || range.size() != 2 ||
				!range[0].is_number() || !range[1].is_number()) {
			invalid_sponsor_entry = true;
			continue;
		}
		const double start = range[0].as_number();
		const double end = range[1].as_number();
		if (!std::isfinite(start) || !std::isfinite(end) || start < 0.0 ||
				end <= start || end > MAX_TIME || end - start > MAX_SEGMENT_LENGTH) {
			invalid_sponsor_entry = true;
			continue;
		}
		segments.push_back({ start, end, false });
	}
	if (invalid_sponsor_entry && segments.empty()) return false;
	std::sort(segments.begin(), segments.end(), [](const Segment &a, const Segment &b) {
		return a.start < b.start;
	});
	return true;
}

inline std::shared_ptr<ParsedResponse> parse_response_payload(const std::string &body) {
	std::shared_ptr<ParsedResponse> parsed = std::make_shared<ParsedResponse>();
	parsed->valid = parse_segments(body, parsed->segments);
	return parsed;
}

} // namespace sponsorblock
