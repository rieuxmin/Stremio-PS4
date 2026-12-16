#include "test.h"

#include "../src/core/json.h"
#include "../src/youtube/youtube_related.h"

TEST(youtube_related_request_is_bounded_and_targets_video) {
	http::Request request;
	CHECK(!youtube::make_related_request("invalid", request));
	CHECK(youtube::make_related_request("aqz-KE-bpKQ", request));
	CHECK_EQ(request.url, "https://www.youtube.com/youtubei/v1/next?prettyPrint=false");
	CHECK_EQ(Json::parse(request.body)["videoId"].as_string(), "aqz-KE-bpKQ");
}

TEST(youtube_related_only_uses_secondary_results) {
	const std::string body = R"({
		"videoId":"aqz-KE-bpKQ","title":{"simpleText":"Current"},
		"contents":{"twoColumnWatchNextResults":{"secondaryResults":{"secondaryResults":{"results":[
			{"compactVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Related"},
			"shortBylineText":{"simpleText":"Channel"},
			"thumbnail":{"thumbnails":[{"url":"https://i.ytimg.com/vi/dQw4w9WgXcQ/default.jpg","width":120}]}}}
		]}}}}
	})";
	const auto result = youtube::parse_related_response(body);
	CHECK(result.error.empty());
	CHECK_EQ(result.videos.size(), (size_t)1);
	CHECK_EQ(result.videos[0].id, "dQw4w9WgXcQ");
	CHECK_EQ(result.videos[0].title, "Related");
	CHECK(!youtube::parse_related_response("{}").error.empty());
	CHECK(!youtube::parse_related_response(std::string(6 * 1024 * 1024 + 1, ' ')).error.empty());
}

TEST(youtube_related_supports_current_lockup_renderers) {
	const auto result = youtube::parse_related_response(R"({
		"contents":{"twoColumnWatchNextResults":{"secondaryResults":{"secondaryResults":{"results":[
			{"lockupViewModel":{"contentId":"aqz-KE-bpKQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
			 "metadata":{"lockupMetadataViewModel":{"title":{"content":"A video"},
			   "metadata":{"contentMetadataViewModel":{"metadataRows":[{"metadataParts":[{"text":{"content":"A channel"}}]}]}}}},
			 "contentImage":{"thumbnailViewModel":{"image":{"sources":[
			   {"url":"https://i.ytimg.com/vi/aqz-KE-bpKQ/default.jpg","width":120},
			   {"url":"https://evil.example/a.jpg","width":999}]}}}}},
			{"lockupViewModel":{"contentId":"aqz-KE-bpKQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
			 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Duplicate"}}}}}
		]}}}}
	})");
	CHECK(result.error.empty());
	CHECK_EQ(result.videos.size(), (size_t)1);
	CHECK_EQ(result.videos[0].channel, "A channel");
	CHECK_EQ(result.videos[0].thumbnail, "https://i.ytimg.com/vi/aqz-KE-bpKQ/default.jpg");
}
