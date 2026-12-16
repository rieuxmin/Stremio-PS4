#include "test.h"
#include "fakes.h"

#include "../src/youtube/youtube.h"
#include "../src/ui/youtube_shortcuts.h"

#include <algorithm>
#include <utility>

TEST(youtube_keyboard_shortcuts_match_dualshock_labels) {
	CHECK(youtube_ui::keyboard_shortcut(platform::BUTTON_TRIANGLE) == youtube_ui::KeyboardShortcut::SPACE);
	CHECK(youtube_ui::keyboard_shortcut(platform::BUTTON_SQUARE) == youtube_ui::KeyboardShortcut::BACKSPACE);
	CHECK(youtube_ui::keyboard_shortcut(platform::BUTTON_BACK) == youtube_ui::KeyboardShortcut::CLEAR);
	CHECK(youtube_ui::keyboard_shortcut(platform::BUTTON_ACCEPT) == youtube_ui::KeyboardShortcut::NONE);
}

TEST(youtube_full_width_grid_navigates_partial_rows_and_edges) {
	using youtube_ui::GridExit;
	using youtube_ui::move_result_grid;
	for (int columns : {4, 5, 6}) {
		const int count = columns + 2;
		CHECK(move_result_grid(0, count, columns, -1, 0).exit == GridExit::KEYBOARD);
		CHECK(move_result_grid(1, count, columns, 0, 1).selected == columns + 1);
		CHECK(move_result_grid(columns - 1, count, columns, 0, 1).selected == count - 1);
		CHECK(move_result_grid(count - 1, count, columns, 0, 1).exit == GridExit::BOTTOM);
		CHECK(move_result_grid(columns - 1, count, columns, 1, 0).selected == columns - 1);
		CHECK(move_result_grid(columns, count, columns, 0, -1).selected == 0);
	}
	CHECK(move_result_grid(0, 0, 5, 0, 1).exit == GridExit::KEYBOARD);
}

TEST(youtube_filter_modes_are_distinct_and_wrap) {
	using youtube_ui::SearchMode;
	SearchMode mode = SearchMode::VIDEOS;
	CHECK(youtube_ui::searches_videos(mode));
	CHECK(!youtube_ui::searches_playlists(mode));
	mode = youtube_ui::next_search_mode(mode);
	CHECK(mode == SearchMode::POPULAR);
	CHECK(youtube_ui::searches_videos(mode));
	CHECK(!youtube_ui::searches_playlists(mode));
	mode = youtube_ui::next_search_mode(mode);
	CHECK(mode == SearchMode::PLAYLISTS);
	CHECK(!youtube_ui::searches_videos(mode));
	CHECK(youtube_ui::searches_playlists(mode));
	mode = youtube_ui::next_search_mode(mode);
	CHECK(mode == SearchMode::ALL);
	CHECK(youtube_ui::searches_videos(mode) && youtube_ui::searches_playlists(mode));
	mode = youtube_ui::next_search_mode(mode);
	CHECK(mode == SearchMode::PLAYLIST_ID);
	CHECK(!youtube_ui::searches_videos(mode) && !youtube_ui::searches_playlists(mode));
	CHECK(youtube_ui::next_search_mode(mode) == SearchMode::VIDEOS);
}

TEST(youtube_video_filters_construct_distinct_requests) {
	http::Request request;
	CHECK(youtube::make_video_search_request("music", false, request));
	CHECK(request.body.find("\"params\":\"EgIQAQ%3D%3D\"") != std::string::npos);
	CHECK(youtube::make_video_search_request("music", true, request));
	CHECK(request.body.find("\"params\":\"CAMSAhAB\"") != std::string::npos);
	CHECK(!youtube::make_video_search_request("", true, request));
}

TEST(youtube_video_ids_and_urls_are_restricted) {
	CHECK(youtube::valid_video_id("dQw4w9WgXcQ"));
	CHECK(!youtube::valid_video_id("short"));
	CHECK(!youtube::valid_video_id("dQw4w9WgXcQ/"));
	CHECK(youtube::allowed_thumbnail_url("https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg"));
	CHECK(youtube::allowed_thumbnail_url("https://yt3.ggpht.com/a/avatar"));
	CHECK(!youtube::allowed_thumbnail_url("http://i.ytimg.com/bad.jpg"));
	CHECK(!youtube::allowed_thumbnail_url("https://ytimg.com.evil.example/image.jpg"));
	CHECK(!youtube::allowed_thumbnail_url("https://i.ytimg.com/" + std::string(2048, 'a')));
	CHECK(youtube::allowed_stream_url("https://rr1---sn.googlevideo.com/videoplayback?sig=secret"));
	CHECK(!youtube::allowed_stream_url("http://rr1---sn.googlevideo.com/video"));
	CHECK(!youtube::allowed_stream_url("https://googlevideo.com.evil.example/video"));
	CHECK(!youtube::allowed_stream_url("https://user@googlevideo.com/video"));
	CHECK(!youtube::allowed_stream_url("https://googlevideo.com:8443/video"));
}

TEST(youtube_search_response_is_bounded_and_parses_video_results) {
	const std::string body = R"({
		"contents":{"videoRenderer":{
			"videoId":"dQw4w9WgXcQ",
			"title":{"runs":[{"text":"Example video"}]},
			"ownerText":{"simpleText":"Example channel"},
			"lengthText":{"simpleText":"3:32"},
			"thumbnail":{"thumbnails":[
				{"url":"http://i.ytimg.com/bad.jpg","width":120},
				{"url":"https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg","width":480}
			]}
		}}
	})";
	const youtube::SearchResult result = youtube::parse_search_response(body);
	CHECK(result.error.empty());
	CHECK_EQ(result.videos.size(), (size_t)1);
	CHECK_EQ(result.videos[0].id, "dQw4w9WgXcQ");
	CHECK_EQ(result.videos[0].title, "Example video");
	CHECK_EQ(result.videos[0].channel, "Example channel");
	CHECK_EQ(result.videos[0].duration, "3:32");
	CHECK_EQ(result.videos[0].thumbnail, "https://i.ytimg.com/vi/dQw4w9WgXcQ/hqdefault.jpg");
	CHECK(!youtube::parse_search_response(std::string(6 * 1024 * 1024 + 1, ' ')).error.empty());
	CHECK(!youtube::parse_search_response("not json").error.empty());
}

TEST(youtube_search_pages_use_primary_and_appended_continuations) {
	const std::string initial = R"({"contents":{"twoColumnSearchResultsRenderer":{"primaryContents":{
		"sectionListRenderer":{"contents":[
			{"itemSectionRenderer":{"contents":[
				{"videoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Video"}}},
				{"playlistRenderer":{"playlistId":"PL123","title":{"simpleText":"List"}}},
				{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"nested"}}}}
			]}},
			{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"first"}}}}
		]}}}}})";
	const auto videos = youtube::parse_search_response(initial);
	const auto playlists = youtube::parse_playlist_search_response(initial);
	CHECK_EQ(videos.videos.size(), (size_t)1);
	CHECK_EQ(playlists.playlists.size(), (size_t)1);
	CHECK_EQ(videos.continuation, "first");
	CHECK_EQ(playlists.continuation, "first");
	const std::string next = R"({"onResponseReceivedCommands":[{"appendContinuationItemsAction":{
		"continuationItems":[{"itemSectionRenderer":{"contents":[
			{"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Second"}}},
			{"lockupViewModel":{"contentType":"LOCKUP_CONTENT_TYPE_PLAYLIST","contentId":"PL456",
				"metadata":{"lockupMetadataViewModel":{"title":{"content":"Next list"}}}}}
		]}},{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"second"}}}}]}}]})";
	CHECK_EQ(youtube::parse_search_response(next).videos[0].id, "abcdefghijk");
	CHECK_EQ(youtube::parse_search_response(next).continuation, "second");
	CHECK_EQ(youtube::parse_playlist_search_response(next).playlists[0].id, "PL456");
	CHECK_EQ(youtube::parse_playlist_search_response(next).continuation, "second");
	const std::string oversized = R"({"onResponseReceivedActions":[{"appendContinuationItemsAction":{"continuationItems":[{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":")" +
			std::string(4097, 'a') + R"("}}}}]}}]})";
	CHECK(youtube::parse_search_response(oversized).truncated);
	CHECK(youtube::parse_search_response(oversized).continuation.empty());
}

TEST(youtube_search_continuation_requests_are_bounded_and_async) {
	http::Request request;
	CHECK(!youtube::make_search_continuation_request("", request));
	CHECK(!youtube::make_search_continuation_request(std::string(4097, 'x'), request));
	CHECK(youtube::make_search_continuation_request("next", request));
	CHECK(request.url.find("/search?") != std::string::npos);
	CHECK(request.body.find("\"continuation\":\"next\"") != std::string::npos);
	CHECK(request.body.find("\"query\"") == std::string::npos);
	fake::reset();
	fake::handler = [](const http::Request &) {
		return fake::json(R"({"onResponseReceivedCommands":[{"appendContinuationItemsAction":{"continuationItems":[
			{"itemSectionRenderer":{"contents":[
				{"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Video"}}},
				{"playlistRenderer":{"playlistId":"PL456","title":{"simpleText":"Playlist"}}}
			]}}
		]}}]})");
	};
	youtube::SearchResult videos;
	youtube::PlaylistSearchResult playlists;
	youtube::search_more_async("video-token", [&](youtube::SearchResult value) { videos = std::move(value); });
	youtube::search_more_playlists_async("list-token", [&](youtube::PlaylistSearchResult value) { playlists = std::move(value); });
	fake::settle();
	CHECK_EQ(videos.videos.size(), (size_t)1);
	CHECK_EQ(playlists.playlists.size(), (size_t)1);
	CHECK_EQ(fake::requests.size(), (size_t)2);
	CHECK(fake::requests[0].body.find("video-token") != std::string::npos);
	CHECK(fake::requests[1].body.find("list-token") != std::string::npos);
}

TEST(youtube_search_pagination_bounds_cycles_and_preserves_retry) {
	youtube::SearchPagination paging;
	paging.complete("", "first", "", false, 20);
	CHECK_EQ(paging.continuation, "first");
	paging.complete("first", "", "HTTP failed", false, 20);
	CHECK_EQ(paging.continuation, "first");
	CHECK_EQ(paging.pages, (size_t)1);
	paging.complete("first", "second", "", false, 40);
	paging.complete("second", "first", "", false, 60);
	CHECK(paging.truncated);
	CHECK(paging.continuation.empty());
	youtube::SearchPagination bounded;
	bounded.complete("", "next", "", false, youtube::MAX_SEARCH_RESULTS);
	CHECK(bounded.truncated);
	CHECK(bounded.continuation.empty());
	youtube::SearchPagination pages;
	for (size_t i = 0; i < youtube::MAX_SEARCH_PAGES; ++i)
		pages.complete(i ? std::to_string(i) : "", std::to_string(i + 1), "", false, i);
	CHECK(pages.truncated);
	CHECK(pages.continuation.empty());
}

TEST(youtube_search_page_overflow_stops_instead_of_skipping_results) {
	std::string body = R"({"onResponseReceivedCommands":[{"appendContinuationItemsAction":{"continuationItems":[{"itemSectionRenderer":{"contents":[)";
	for (int i = 0; i < 31; ++i) {
		if (i) body += ",";
		std::string id = "abcdefghi";
		id += static_cast<char>('0' + i / 10);
		id += static_cast<char>('0' + i % 10);
		body += R"({"videoRenderer":{"videoId":")" + id + R"(","title":{"simpleText":"Result"}}})";
	}
	body += R"(]}},{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"next"}}}}]}}]})";
	const auto result = youtube::parse_search_response(body);
	CHECK_EQ(result.videos.size(), (size_t)30);
	CHECK(result.truncated);
	CHECK(result.continuation.empty());
	const auto empty = youtube::parse_search_response(R"({"onResponseReceivedActions":[{"appendContinuationItemsAction":{"continuationItems":[{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"next"}}}}]}}]})");
	CHECK(empty.error.empty());
	CHECK_EQ(empty.continuation, "next");
}

TEST(youtube_playlist_search_and_entries_are_bounded_and_ordered) {
	const auto results = youtube::parse_playlist_search_response(R"({
		"contents":[
			{"playlistRenderer":{"playlistId":"PL_case-123","title":{"simpleText":"Album"},
				"shortBylineText":{"runs":[{"text":"Artist"}]},"videoCount":"3",
				"thumbnails":[{"thumbnails":[{"url":"https://i.ytimg.com/vi/test/hqdefault.jpg","width":480}]}]}},
			{"playlistRenderer":{"playlistId":"PL_case-123","title":{"simpleText":"Duplicate"}}},
			{"playlistRenderer":{"playlistId":"bad/id","title":{"simpleText":"Invalid"}}},
			{"videoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Not a playlist"}}}
		]})");
	CHECK(results.error.empty());
	CHECK_EQ(results.playlists.size(), (size_t)1);
	CHECK_EQ(results.playlists[0].id, "PL_case-123");
	CHECK_EQ(results.playlists[0].channel, "Artist");
	CHECK_EQ(results.playlists[0].thumbnail, "https://i.ytimg.com/vi/test/hqdefault.jpg");
	const auto entries = youtube::parse_playlist_response(R"({"contents":[
		{"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"First"}}},
		{"playlistVideoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Private"},"isPlayable":false}},
		{"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Repeated"}}},
		{"videoRenderer":{"videoId":"abcdefghijk","title":{"simpleText":"Recommendation"}}}
	]})");
	CHECK(entries.error.empty());
	CHECK_EQ(entries.videos.size(), (size_t)2);
	CHECK_EQ(entries.videos[0].title, "First");
	CHECK_EQ(entries.videos[1].title, "Repeated");
	CHECK(!youtube::parse_playlist_response(R"({"error":{}})").error.empty());
	CHECK(!youtube::parse_playlist_response(std::string(6 * 1024 * 1024 + 1, ' ')).error.empty());
	CHECK(!youtube::parse_playlist_search_response("bad").error.empty());
}

TEST(youtube_playlist_requests_validate_ids_and_use_anonymous_browse) {
	CHECK(youtube::valid_playlist_id("PL_AbC-123"));
	CHECK(!youtube::valid_playlist_id("https://youtube.com/playlist?list=PL123"));
	CHECK(!youtube::valid_playlist_id("PL/123"));
	CHECK(!youtube::valid_playlist_id(std::string(101, 'a')));
	http::Request request;
	CHECK(youtube::make_playlist_search_request("album", request));
	CHECK(request.body.find("\"params\":\"EgIQAw%3D%3D\"") != std::string::npos);
	CHECK(youtube::make_playlist_request("PL_AbC-123", request));
	CHECK(request.url.rfind("https://www.youtube.com/youtubei/v1/browse?", 0) == 0);
	CHECK(request.body.find("\"browseId\":\"VLPL_AbC-123\"") != std::string::npos);
	CHECK(request.body.find("Authorization") == std::string::npos);
	CHECK(!youtube::make_playlist_request("PL/123", request));
}

TEST(youtube_playlist_inputs_accept_ids_and_safe_urls) {
	CHECK_EQ(youtube::playlist_id_from_input("PL_AbC-123"), "PL_AbC-123");
	CHECK_EQ(youtube::playlist_id_from_input("https://www.youtube.com/playlist?list=PL_AbC-123"),
			"PL_AbC-123");
	CHECK_EQ(youtube::playlist_id_from_input("https://m.youtube.com/watch?v=dQw4w9WgXcQ&list=PL%5F123#x"),
			"PL_123");
	CHECK_EQ(youtube::playlist_id_from_input("https://youtu.be/dQw4w9WgXcQ?list=PL123"), "PL123");
	CHECK(youtube::playlist_id_from_input("https://youtube.com.evil.example/playlist?list=PL123").empty());
	CHECK(youtube::playlist_id_from_input("https://youtube.com@evil.example/?list=PL123").empty());
	CHECK(youtube::playlist_id_from_input("http://youtube.com/playlist?list=PL123").empty());
	CHECK(youtube::playlist_id_from_input("https://youtube.com/#x?list=PL123").empty());
	CHECK(youtube::playlist_id_from_input("https://youtube.com/?list=PL123&list=PL456").empty());
	CHECK(youtube::playlist_id_from_input("https://youtube.com/?list=PL%2F123").empty());
}

TEST(youtube_playlist_loads_more_than_200_entries_and_can_be_cancelled) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		int page = 0;
		for (int i = 1; i < 4; ++i) {
			if (request.body.find("\"continuation\":\"p" + std::to_string(i) + "\"") != std::string::npos) page = i;
		}
		std::string body = "{\"playlistVideoListRenderer\":{\"contents\":[";
		for (int i = 0; i < 60; ++i) {
			if (i) body += ",";
			body += R"({"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Track"}}})";
		}
		if (page < 3) body += R"(,{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"p)"
				+ std::to_string(page + 1) + R"("}}}})";
		return fake::json(body + "]}}");
	};
	youtube::SearchResult entries;
	size_t progress = 0;
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult result) { entries = std::move(result); },
			{}, [&](size_t count) { progress = count; });
	fake::settle();
	CHECK_EQ(entries.videos.size(), (size_t)240);
	CHECK_EQ(progress, (size_t)240);
	CHECK(!entries.truncated);
	CHECK_EQ(fake::requests.size(), (size_t)4);

	fake::requests.clear();
	bool active = true;
	bool called = false;
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult) { called = true; },
			[&]() { return active; }, [&](size_t) { active = false; });
	fake::settle();
	CHECK(!called);
	CHECK_EQ(fake::requests.size(), (size_t)1);
	fake::requests.clear();
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult) { called = true; },
			[]() { return false; });
	CHECK(fake::requests.empty());
}

TEST(youtube_playlist_large_page_reports_safety_truncation) {
	std::string body = "{\"playlistVideoListRenderer\":{\"contents\":[";
	for (int i = 0; i < 5001; ++i) {
		if (i) body += ",";
		body += R"({"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Track"}}})";
	}
	const auto page = youtube::parse_playlist_page(body + "]}}");
	CHECK(page.error.empty());
	CHECK_EQ(page.videos.size(), (size_t)5000);
	CHECK(page.truncated);
}

TEST(youtube_modern_lockups_list_public_playlists_and_playlist_entries) {
	const auto playlists = youtube::parse_playlist_search_response(R"({"contents":[
		{"lockupViewModel":{"contentId":"PL_Case123","contentType":"LOCKUP_CONTENT_TYPE_PLAYLIST",
		 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Album"},"metadata":{"contentMetadataViewModel":{"metadataRows":[
			{"metadataParts":[{"text":{"content":"Artist"}}]}
		 ]}}}},"contentImage":{"collectionThumbnailViewModel":{"primaryThumbnail":{"thumbnailViewModel":{"image":{
			"sources":[{"url":"https://i.ytimg.com/vi/abc/hqdefault.jpg","width":400}]
		 }}}}}}},
		{"lockupViewModel":{"contentId":"dQw4w9WgXcQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
		 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Not a playlist"}}}}}
	]})");
	CHECK_EQ(playlists.playlists.size(), (size_t)1);
	CHECK_EQ(playlists.playlists[0].title, "Album");
	CHECK_EQ(playlists.playlists[0].channel, "Artist");
	CHECK_EQ(playlists.playlists[0].thumbnail, "https://i.ytimg.com/vi/abc/hqdefault.jpg");
	const auto videos = youtube::parse_playlist_response(R"({"contents":[
		{"itemSectionRenderer":{"contents":[
			{"lockupViewModel":{"contentId":"dQw4w9WgXcQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
			 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Track"}}},
			 "contentImage":{"thumbnailViewModel":{"image":{"sources":[
				{"url":"https://i.ytimg.com/vi/abc/hqdefault.jpg","width":400}]}}}}},
			{"lockupViewModel":{"contentId":"dQw4w9WgXcQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
			 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Again"}}}}}
		]}},
		{"lockupViewModel":{"contentId":"abcdefghijk","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
		 "metadata":{"lockupMetadataViewModel":{"title":{"content":"Unrelated"}}}}}
	]})");
	CHECK_EQ(videos.videos.size(), (size_t)2);
	CHECK_EQ(videos.videos[1].title, "Again");
	CHECK_EQ(videos.videos[0].thumbnail, "https://i.ytimg.com/vi/abc/hqdefault.jpg");
}

TEST(youtube_playlist_async_search_and_load) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		if (request.url.find("/search?") != std::string::npos)
			return fake::json(R"({"playlistRenderer":{"playlistId":"PL123","title":{"simpleText":"Album"}}})");
		return fake::json(R"({"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Track"}}})");
	};
	youtube::PlaylistSearchResult found;
	youtube::SearchResult entries;
	youtube::search_playlists_async("album", [&](youtube::PlaylistSearchResult result) { found = std::move(result); });
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult result) { entries = std::move(result); });
	fake::settle();
	CHECK_EQ(found.playlists.size(), (size_t)1);
	CHECK_EQ(entries.videos.size(), (size_t)1);
	CHECK_EQ(entries.videos[0].title, "Track");
	CHECK_EQ(fake::requests.size(), (size_t)2);
}

TEST(youtube_playlist_load_follows_scoped_continuations_and_preserves_order) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		if (request.body.find("\"continuation\":\"next-page\"") != std::string::npos) {
			return fake::json(R"({"contents":{"itemSectionRenderer":{"contents":[
				{"lockupViewModel":{"contentId":"abcdefghijk","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
				"metadata":{"lockupMetadataViewModel":{"title":{"content":"Old page"}}}}}]}},
				"onResponseReceivedActions":[{"appendContinuationItemsAction":{"continuationItems":[
				{"lockupViewModel":{"contentId":"dQw4w9WgXcQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
				"metadata":{"lockupMetadataViewModel":{"title":{"content":"Second"}}}}}
				]}}]})");
		}
		return fake::json(R"({"itemSectionRenderer":{"contents":[
			{"lockupViewModel":{"contentId":"dQw4w9WgXcQ","contentType":"LOCKUP_CONTENT_TYPE_VIDEO",
			 "metadata":{"lockupMetadataViewModel":{"title":{"content":"First"}}}}},
			{"continuationItemViewModel":{"continuationCommand":{"innertubeCommand":{"continuationCommand":{"token":"next-page"}}}}}
		]},"continuationItemViewModel":{"continuationCommand":{"innertubeCommand":{"continuationCommand":{"token":"unrelated"}}}}})");
	};
	youtube::SearchResult entries;
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult result) { entries = std::move(result); });
	fake::settle();
	CHECK_EQ(fake::requests.size(), (size_t)2);
	CHECK(entries.error.empty());
	CHECK(!entries.truncated);
	CHECK_EQ(entries.videos.size(), (size_t)2);
	if (entries.videos.size() != 2) return;
	CHECK_EQ(entries.videos[0].title, "First");
	CHECK_EQ(entries.videos[1].title, "Second");
}

TEST(youtube_playlist_continuation_failure_keeps_loaded_entries) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		if (request.body.find("\"continuation\"") != std::string::npos) return fake::json("{}", 500);
		return fake::json(R"({"playlistVideoListRenderer":{"contents":[
			{"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"First"}}},
			{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"next"}}}}
		]}})");
	};
	youtube::SearchResult entries;
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult result) { entries = std::move(result); });
	fake::settle();
	CHECK_EQ(entries.videos.size(), (size_t)1);
	CHECK(entries.truncated);
	CHECK(!entries.error.empty());
	CHECK_EQ(fake::requests.size(), (size_t)2);
}

TEST(youtube_playlist_stops_repeated_continuation_tokens) {
	fake::reset();
	fake::handler = [](const http::Request &) {
		return fake::json(R"({"playlistVideoListRenderer":{"contents":[
			{"playlistVideoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Track"}}},
			{"continuationItemRenderer":{"continuationEndpoint":{"continuationCommand":{"token":"same"}}}}
		]}})");
	};
	youtube::SearchResult entries;
	youtube::load_playlist_async("PL123", [&](youtube::SearchResult result) { entries = std::move(result); });
	fake::settle();
	CHECK_EQ(fake::requests.size(), (size_t)2);
	CHECK_EQ(entries.videos.size(), (size_t)2);
	CHECK(entries.truncated);
}

TEST(youtube_player_selects_only_direct_muxed_h264_aac_on_demand) {
	const std::string body = R"({
		"playabilityStatus":{"status":"OK"},
		"videoDetails":{"title":"Example video","isLive":false},
		"streamingData":{"formats":[
			{"height":720,"mimeType":"video/mp4; codecs=\"avc1.64001f, mp4a.40.2\"",
			 "url":"https://rr1---sn.googlevideo.com/720"},
			{"height":1080,"mimeType":"video/mp4; codecs=\"avc1.640028, mp4a.40.2\"",
			 "url":"https://rr1---sn.googlevideo.com/1080"},
			{"height":360,"mimeType":"video/mp4; codecs=\"avc1.42001e, mp4a.40.2\"",
			 "url":"https://rr1---sn.googlevideo.com/360"},
			{"height":480,"mimeType":"video/mp4; codecs=\"av01.0.08M.08, mp4a.40.2\"",
			 "url":"https://rr1---sn.googlevideo.com/av1"},
			{"height":480,"mimeType":"video/mp4; codecs=\"avc1.42001e, mp4a.40.2\"",
			 "signatureCipher":"opaque"}
		]}
	})";
	const youtube::ResolvedStream stream = youtube::parse_player_response(body, "dQw4w9WgXcQ");
	CHECK(stream.error.empty());
	CHECK_EQ(stream.title, "Example video");
	CHECK_EQ(stream.url, "https://rr1---sn.googlevideo.com/720");
	CHECK(!stream.user_agent.empty());

	const youtube::ResolvedStream live = youtube::parse_player_response(
			R"({"playabilityStatus":{"status":"OK"},"videoDetails":{"isLive":true},"streamingData":{}})",
			"dQw4w9WgXcQ");
	CHECK(live.url.empty());
	CHECK(live.error.find("Live") != std::string::npos);
}

TEST(youtube_player_selects_separate_h264_and_default_aac) {
	const std::string body = R"({
		"playabilityStatus":{"status":"OK"},
		"videoDetails":{"title":"Separate streams"},
		"streamingData":{"adaptiveFormats":[
			{"itag":135,"height":480,"fps":30,"mimeType":"video/mp4; codecs=\"avc1.4d401e\"",
			 "url":"https://v.googlevideo.com/480"},
			{"itag":136,"height":720,"fps":30,"mimeType":"video/mp4; codecs=\"avc1.4d401f\"",
			 "url":"https://v.googlevideo.com/720"},
			{"itag":136,"height":720,"fps":60,"mimeType":"video/mp4; codecs=\"avc1.4d401f\"",
			 "url":"https://v.googlevideo.com/60fps"},
			{"itag":136,"height":720,"mimeType":"video/mp4; codecs=\"avc1.4d401f\"",
			 "url":"https://googlevideo.com.evil.example/video"},
			{"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\"",
			 "url":"https://a.googlevideo.com/dub"},
			{"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\"",
			 "audioTrack":{"audioIsDefault":true},"url":"https://a.googlevideo.com/original"}
		]}
	})";
	const auto stream = youtube::parse_player_response(body, "dQw4w9WgXcQ", youtube::PlayerClient::IosProducer);
	CHECK(stream.error.empty());
	CHECK_EQ(stream.url, "https://v.googlevideo.com/720");
	CHECK_EQ(stream.audio_url, "https://a.googlevideo.com/original");
	CHECK(stream.user_agent.find("youtubeproducer") != std::string::npos);
	const auto missing_audio = youtube::parse_player_response(
			R"({"playabilityStatus":{"status":"OK"},"streamingData":{"adaptiveFormats":[{"itag":135,"height":480,"mimeType":"video/mp4; codecs=\"avc1.4d401e\"","url":"https://v.googlevideo.com/v"}]}})",
			"dQw4w9WgXcQ", youtube::PlayerClient::IosProducer);
	CHECK(missing_audio.url.empty());
	CHECK(!missing_audio.error.empty());
}

TEST(youtube_requests_use_anonymous_https_only_endpoints) {
	http::Request search;
	CHECK(youtube::make_search_request("a search", search));
	CHECK_EQ(search.method, "POST");
	CHECK(search.url.rfind("https://www.youtube.com/youtubei/v1/search?", 0) == 0);
	CHECK(search.body.find("\"query\":\"a search\"") != std::string::npos);
	CHECK(search.body.find("Authorization") == std::string::npos);
	CHECK(search.max_body <= 6 * 1024 * 1024);
	CHECK(!youtube::make_search_request("", search));

	http::Request player;
	CHECK(youtube::make_player_request("dQw4w9WgXcQ", player));
	CHECK(player.url.rfind("https://www.youtube.com/youtubei/v1/player?", 0) == 0);
	CHECK(player.body.find("\"androidSdkVersion\":30") != std::string::npos);
	CHECK(player.body.find("\"videoId\":\"dQw4w9WgXcQ\"") != std::string::npos);
	CHECK(player.body.find("Authorization") == std::string::npos);
	CHECK(!youtube::make_player_request("bad-id", player));
	CHECK(youtube::make_player_request("dQw4w9WgXcQ", player, youtube::PlayerClient::IosProducer));
	CHECK(player.body.find("\"clientName\":\"IOS_PRODUCER\"") != std::string::npos);
	CHECK(player.body.find("\"deviceModel\":\"iPhone16,2\"") != std::string::npos);
	CHECK(std::find(player.headers.begin(), player.headers.end(), "X-YouTube-Client-Name: 92") != player.headers.end());
}

TEST(youtube_async_search_and_resolution_return_parsed_results) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		if (request.url.find("/search?") != std::string::npos) {
			return fake::json(R"({"videoRenderer":{"videoId":"dQw4w9WgXcQ","title":{"simpleText":"Found"}}})");
		}
		return fake::json(R"({
			"playabilityStatus":{"status":"OK"},
			"videoDetails":{"title":"Found","isLive":false},
			"streamingData":{"adaptiveFormats":[
				{"itag":135,"height":480,"fps":30,"mimeType":"video/mp4; codecs=\"avc1.42001e\"",
				 "url":"https://rr1---sn.googlevideo.com/video"},
				{"itag":140,"mimeType":"audio/mp4; codecs=\"mp4a.40.2\"",
				 "url":"https://rr1---sn.googlevideo.com/audio"}
			]}
		})");
	};
	youtube::SearchResult found;
	bool search_called = false;
	youtube::search_async("query", [&](youtube::SearchResult result) {
		found = std::move(result);
		search_called = true;
	});
	CHECK_EQ(fake::requests.size(), (size_t)1);
	CHECK(fake::requests[0].headers.end() != std::find(fake::requests[0].headers.begin(),
			fake::requests[0].headers.end(), "Origin: https://www.youtube.com"));
	CHECK(std::none_of(fake::requests[0].headers.begin(), fake::requests[0].headers.end(),
			[](const std::string &header) { return header.rfind("Authorization:", 0) == 0; }));

	fake::settle();
	CHECK(search_called);
	CHECK_EQ(found.videos.size(), (size_t)1);
	CHECK_EQ(found.videos[0].title, "Found");

	youtube::ResolvedStream stream;
	bool resolve_called = false;
	youtube::resolve_async("dQw4w9WgXcQ", [&](youtube::ResolvedStream result) {
		stream = std::move(result);
		resolve_called = true;
	});
	fake::settle();
	CHECK(resolve_called);
	CHECK(stream.error.empty());
	CHECK_EQ(stream.url, "https://rr1---sn.googlevideo.com/video");
	CHECK_EQ(stream.audio_url, "https://rr1---sn.googlevideo.com/audio");
	CHECK_EQ(fake::requests.size(), (size_t)2);
}

TEST(youtube_resolution_falls_back_to_muxed_android) {
	fake::reset();
	fake::handler = [](const http::Request &request) {
		if (request.body.find("IOS_PRODUCER") != std::string::npos) {
			return fake::json(R"({"playabilityStatus":{"status":"OK"},"streamingData":{}})");
		}
		return fake::json(R"({"playabilityStatus":{"status":"OK"},"streamingData":{"formats":[
			{"height":360,"mimeType":"video/mp4; codecs=\"avc1.42001e, mp4a.40.2\"",
			 "url":"https://v.googlevideo.com/muxed"}]}})");
	};
	youtube::ResolvedStream stream;
	int calls = 0;
	youtube::resolve_async("dQw4w9WgXcQ", [&](youtube::ResolvedStream result) {
		stream = std::move(result);
		calls++;
	});
	fake::settle();
	CHECK_EQ(calls, 1);
	CHECK_EQ(fake::requests.size(), (size_t)2);
	CHECK_EQ(stream.url, "https://v.googlevideo.com/muxed");
	CHECK(stream.audio_url.empty());
	CHECK(stream.error.empty());
}
