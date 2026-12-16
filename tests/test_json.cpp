#include "../src/core/json.h"
#include "../src/ui/sponsorblock.h"
#include "fakes.h"
#include "test.h"

TEST(sponsorblock_is_opt_in_and_uses_only_the_official_https_endpoint) {
	fake::reset();
	CHECK(!sponsorblock::enabled());
	CHECK(sponsorblock::valid_video_id("dQw4w9WgXcQ"));
	CHECK(!sponsorblock::valid_video_id("tt1234567"));
	CHECK(!sponsorblock::valid_video_id("dQw4w9WgXcQ/"));
	CHECK(!sponsorblock::valid_video_id("dQw4w9WgXcQ?x"));
	CHECK(!sponsorblock::may_lookup(false, true, "YouTube", "dQw4w9WgXcQ"));
	CHECK(!sponsorblock::may_lookup(true, false, "YouTube", "dQw4w9WgXcQ"));
	CHECK(!sponsorblock::may_lookup(true, true, "Stremio", "dQw4w9WgXcQ"));
	CHECK(sponsorblock::may_lookup(true, true, "YouTube", "dQw4w9WgXcQ"));
	CHECK_EQ(sponsorblock::request_url("dQw4w9WgXcQ"),
			"https://sponsor.ajay.app/api/skipSegments?videoID=dQw4w9WgXcQ&categories=%5B%22sponsor%22%5D");
	CHECK(sponsorblock::request_url("invalid").empty());

	http::Request request;
	CHECK(!sponsorblock::make_request("dQw4w9WgXcQ", request));
	const uint64_t initial_revision = sponsorblock::consent_revision();
	CHECK(sponsorblock::set_enabled(true));
	CHECK(sponsorblock::enabled());
	const uint64_t enabled_revision = sponsorblock::consent_revision();
	CHECK_NE(enabled_revision, initial_revision);
	CHECK(sponsorblock::make_request("dQw4w9WgXcQ", request));
	CHECK_EQ(request.url, sponsorblock::request_url("dQw4w9WgXcQ"));
	CHECK(!request.allow_redirects);
	CHECK_EQ(request.max_body, (size_t)(256 * 1024));
	CHECK(request.cancellation);
	const std::shared_ptr<http::CancellationToken> old_token = request.cancellation;
	CHECK(old_token->try_start());
	CHECK(old_token->try_start());
	CHECK(!old_token->cancelled());
	CHECK(!sponsorblock::make_request("invalid", request));

	CHECK(sponsorblock::set_enabled(false));
	CHECK(!sponsorblock::enabled());
	CHECK(old_token->cancelled());
	CHECK(!old_token->try_start());
	CHECK_NE(sponsorblock::consent_revision(), enabled_revision);
	CHECK(sponsorblock::set_enabled(true));
	CHECK_NE(sponsorblock::consent_revision(), enabled_revision);
	CHECK(sponsorblock::request_cancellation_token() != old_token);
	CHECK(sponsorblock::set_enabled(false));
}

TEST(sponsorblock_parser_accepts_only_bounded_sponsor_skip_segments) {
	const std::string body = R"([
		{"segment":[40,55],"category":"sponsor","actionType":"skip"},
		{"segment":[10,20],"category":"selfpromo","actionType":"skip"},
		{"segment":[60,70],"category":"sponsor","actionType":"chapter"},
		{"segment":[80,70],"category":"sponsor","actionType":"skip"},
		{"segment":[90,900],"category":"sponsor","actionType":"skip"},
		{"segment":[0,15],"category":"sponsor","actionType":"skip"}
	])";
	std::vector<sponsorblock::Segment> segments;
	CHECK(sponsorblock::parse_segments(body, segments));
	CHECK_EQ(segments.size(), (size_t)2);
	CHECK_NEAR(segments[0].start, 0.0, 0.001);
	CHECK_NEAR(segments[0].end, 15.0, 0.001);
	CHECK_NEAR(segments[1].start, 40.0, 0.001);
	CHECK_NEAR(segments[1].end, 55.0, 0.001);
	CHECK(!segments[0].skipped);
	const std::shared_ptr<sponsorblock::ParsedResponse> payload =
			sponsorblock::parse_response_payload(body);
	CHECK(payload && payload->valid);
	CHECK_EQ(payload->segments.size(), (size_t)2);
	CHECK(!sponsorblock::parse_response_payload("bad")->valid);
	CHECK(!sponsorblock::parse_response_payload(
			R"([{"category":"sponsor","actionType":"skip","segment":"invalid"}])")->valid);
	CHECK(!sponsorblock::parse_segments(std::string(256 * 1024 + 1, ' '), segments));
	const std::string deep_json = std::string(65, '[') + "0" + std::string(65, ']');
	CHECK(!sponsorblock::parse_segments(deep_json, segments));
	CHECK(!sponsorblock::parse_segments(R"({"segment":[1,2]})", segments));
	CHECK(!sponsorblock::parse_segments("[", segments));
	CHECK(segments.empty());
}

TEST(sponsorblock_only_skips_natural_forward_crossings) {
	const std::vector<sponsorblock::Segment> segments = {
		{ 20.0, 35.0, false },
		{ 60.0, 75.0, true }
	};
	CHECK_EQ(sponsorblock::crossed_segment(segments, 19.8, 20.1, 3.0), 0);
	CHECK_EQ(sponsorblock::crossed_segment(segments, 10.0, 25.0, 3.0), -1);
	CHECK_EQ(sponsorblock::crossed_segment(segments, 22.0, 22.5, 3.0), -1);
	CHECK_EQ(sponsorblock::crossed_segment(segments, 20.2, 19.9, 3.0), -1);
	CHECK_EQ(sponsorblock::crossed_segment(segments, 59.8, 60.1, 3.0), -1);
	CHECK_EQ(sponsorblock::crossed_segment(segments, 19.0, 20.1, 0.5), -1);

	std::vector<sponsorblock::Segment> from_zero = { { 0.0, 30.0, false } };
	CHECK_EQ(sponsorblock::crossed_segment(from_zero, 0.0, 0.1, 3.0, true), 0);
	CHECK_EQ(sponsorblock::crossed_segment(from_zero, 5.0, 5.1, 3.0, true), 0);
	CHECK_EQ(sponsorblock::crossed_segment(from_zero, 5.0, 5.1, 3.0), -1);
	CHECK_EQ(sponsorblock::crossed_segment(from_zero, 5.0, 0.0, 3.0, true), -1);
	from_zero[0].skipped = true;
	CHECK_EQ(sponsorblock::crossed_segment(from_zero, 5.0, 5.1, 3.0, true), -1);
}

TEST(json_parses_values) {
	std::string err;
	const Json j = Json::parse(R"({"a": 1.5, "b": [true, false, null], "c": "x\"y\\z", "d": {"e": -20}})", &err);
	CHECK_EQ(err, "");
	CHECK(j.is_object());
	CHECK_NEAR(j["a"].as_number(), 1.5, 1e-9);
	CHECK_EQ(j["b"].size(), (size_t)3);
	CHECK(j["b"][0].as_bool());
	CHECK(j["b"][2].is_null());
	CHECK_EQ(j["c"].as_string(), "x\"y\\z");
	CHECK_EQ(j["d"]["e"].as_int(), (int64_t)-20);
}

TEST(json_unicode_escapes) {
	const Json j = Json::parse(R"(["é", "😀", "\n\t"])");
	CHECK_EQ(j[0].as_string(), "\xC3\xA9");         // é
	CHECK_EQ(j[1].as_string(), "\xF0\x9F\x98\x80"); // 😀 (surrogate pair)
	CHECK_EQ(j[2].as_string(), "\n\t");
}

TEST(json_missing_and_mistyped_values_fall_back) {
	const Json j = Json::parse(R"({"n": "not a number"})");
	CHECK(j["missing"].is_null());
	CHECK(j["missing"]["deeper"].is_null());
	CHECK_EQ(j["n"].as_int(7), (int64_t)7);
	CHECK_EQ(j["missing"].as_string("fallback"), "fallback");
	CHECK_EQ(j["n"].size(), (size_t)0);
	CHECK(!j.has("missing"));
}

TEST(json_reports_errors) {
	for (const char *bad : { "", "{", "[1,]", "{\"a\" 1}", "tru", "\"unterminated", "[1] x" }) {
		std::string err;
		const Json j = Json::parse(bad, &err);
		if (err.empty()) test::fail(__FILE__, __LINE__, std::string("no error for: ") + bad);
		CHECK(j.is_null());
	}
}

TEST(json_round_trips) {
	Json o = Json::object();
	o.set("s", "a\"b\n").set("i", 42).set("big", (int64_t)1700000000000).set("f", 0.25).set("t", true).set("n", nullptr);
	Json arr = Json::array();
	arr.push(1);
	arr.push("two");
	o.set("arr", arr);
	std::string err;
	const Json back = Json::parse(o.dump(), &err);
	CHECK_EQ(err, "");
	CHECK_EQ(back["s"].as_string(), "a\"b\n");
	CHECK_EQ(back["i"].as_int(), (int64_t)42);
	CHECK_EQ(back["big"].as_int(), (int64_t)1700000000000); // ms timestamps must survive
	CHECK_NEAR(back["f"].as_number(), 0.25, 1e-12);
	CHECK(back["t"].as_bool());
	CHECK(back.has("n") && back["n"].is_null());
	CHECK_EQ(back["arr"][1].as_string(), "two");
	CHECK_EQ(back.dump(), o.dump());
}
