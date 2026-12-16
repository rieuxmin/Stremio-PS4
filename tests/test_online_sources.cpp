#include "../src/core/commons_wallpapers.h"
#include "../src/core/introdb.h"
#include "../src/core/wallpaper_rotation.h"
#include "../src/net/image_download_state.h"
#include "../src/core/color_contrast.h"
#include "../src/render/text_opacity.h"
#include "test.h"

TEST(new_wallpaper_download_is_not_mistaken_for_in_flight) {
	CHECK(images::can_start_download(false, images::DownloadState::LOADING));
	CHECK(!images::can_start_download(true, images::DownloadState::LOADING));
	CHECK(!images::can_start_download(true, images::DownloadState::READY));
	CHECK(images::can_start_download(true, images::DownloadState::FAILED));
}

TEST(introdb_shortens_unreliable_end_and_parses_units) {
	const Json response = Json::parse(R"({"data":[
		{"type":"intro","start_sec":60,"end_sec":100},
		{"type":"recap","start_ms":0,"end_ms":30000},
		{"type":"outro","start":200,"end":300}
	]})");
	const std::vector<introdb::Window> windows = introdb::parse_windows(response);
	CHECK_EQ(windows.size(), (size_t)2);
	CHECK_NEAR(windows[0].start_sec, 0.0, 0.001);
	CHECK_NEAR(windows[0].end_sec, 27.0, 0.001);
	CHECK(windows[0].recap);
	CHECK_NEAR(windows[1].start_sec, 60.0, 0.001);
	CHECK_NEAR(windows[1].end_sec, 97.0, 0.001);
	CHECK(!windows[1].recap);
}

TEST(introdb_rejects_malformed_and_too_short_windows) {
	const Json response = Json::parse(R"([
		{"start":-2,"end":40},
		{"start":5,"end":12},
		{"start":5,"end":950000},
		{"start_sec":30,"end_sec":20}
	])");
	CHECK(introdb::parse_windows(response).empty());
}

TEST(introdb_does_not_offer_skip_prompt_at_or_after_resumed_position) {
	CHECK(!introdb::should_offer_skip_intro(true, 92.0, 92.0));
	CHECK(!introdb::should_offer_skip_intro(true, 92.0, 88.0));
	CHECK(introdb::should_offer_skip_intro(true, 92.0, 86.9));
	CHECK(introdb::should_offer_skip_intro(false, 0.0, 92.0));
}

TEST(commons_wallpaper_requires_hd_landscape_and_reusable_license) {
	const Json response = Json::parse(R"({"query":{"pages":{
		"1":{"pageid":1,"title":"File:Allowed space wallpaper.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/allowed.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Allowed.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/allowed-thumb.jpg",
			"extmetadata":{"Artist":{"value":"<a>Example &amp; Author</a>"},"LicenseShortName":{"value":"CC BY-SA 4.0"},
				"LicenseUrl":{"value":"http://creativecommons.org/licenses/by-sa/4.0/"}}}]},
		"2":{"pageid":2,"title":"File:Too small space wallpaper.jpg","imageinfo":[{"width":1280,"height":720,
			"url":"https://upload.wikimedia.org/small.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Small.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/small.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC0"}}}]},
		"3":{"pageid":3,"title":"File:No reuse space wallpaper.jpg","imageinfo":[{"width":1920,"height":1080,
			"url":"https://upload.wikimedia.org/blocked.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Blocked.jpg",
			"extmetadata":{"LicenseShortName":{"value":"All rights reserved"}}}]}
	}}})");
	const std::vector<commons::Wallpaper> wallpapers = commons::parse_wallpapers(response);
	CHECK_EQ(wallpapers.size(), (size_t)1);
	if (!wallpapers.empty()) {
		CHECK_EQ(wallpapers[0].title, "Allowed space wallpaper.jpg");
		CHECK_EQ(wallpapers[0].width, 3840);
		CHECK_EQ(wallpapers[0].height, 2160);
		CHECK_EQ(wallpapers[0].image_url, "https://thumb.wikimedia.org/allowed-thumb.jpg");
		CHECK_EQ(wallpapers[0].author, "Example & Author");
		CHECK_EQ(wallpapers[0].license, "CC BY-SA 4.0");
		CHECK_EQ(wallpapers[0].license_url, "https://creativecommons.org/licenses/by-sa/4.0/");
	}
}

TEST(commons_wallpaper_accepts_nature_and_game_art_but_rejects_people_and_events) {
	const Json response = Json::parse(R"({"query":{"pages":{
		"10":{"pageid":10,"title":"File:Alpine landscape.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/alpine.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Alpine.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/alpine.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC BY 4.0"}}}]},
		"11":{"pageid":11,"title":"File:Pixel art video game scenery.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/game.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Game.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/game.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC BY 4.0"}}}]},
		"12":{"pageid":12,"title":"File:People at a mountain event.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/event.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Event.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/event.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC BY 4.0"}}}]},
		"13":{"pageid":13,"title":"File:Coastal landscape.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/coast.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Coast.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/coast.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC BY 4.0"},
				"ImageDescription":{"value":"A group of people walking along the coast."}}}]}
	}}})");
	const std::vector<commons::Wallpaper> wallpapers = commons::parse_wallpapers(response);
	CHECK_EQ(wallpapers.size(), (size_t)2);
	CHECK(!commons::suitable_wallpaper_title("Portrait of a woman in a forest"));
	CHECK(!commons::suitable_wallpaper("Mountain landscape", "A hiker at a mountain summit.", {}));
	CHECK(!commons::suitable_wallpaper("Aurora over mountains", "",
			{ "Category:Menschen in Landschaften" }));
}

TEST(commons_wallpaper_accepts_public_domain_and_filters_non_https) {
	const Json response = Json::parse(R"({"query":{"pages":{
		"4":{"pageid":4,"title":"File:Public space wallpaper.jpg","imageinfo":[{"width":1920,"height":1080,
			"url":"https://upload.wikimedia.org/public.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Public.jpg",
			"extmetadata":{"LicenseShortName":{"value":"Public domain"}}}]},
		"5":{"pageid":5,"title":"File:Unsafe URL space wallpaper.jpg","imageinfo":[{"width":1920,"height":1080,
			"url":"http://upload.wikimedia.org/unsafe.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Unsafe.jpg",
			"extmetadata":{"LicenseShortName":{"value":"CC0"}}}]}
	}}})");
	const std::vector<commons::Wallpaper> wallpapers = commons::parse_wallpapers(response);
	CHECK_EQ(wallpapers.size(), (size_t)1);
	if (!wallpapers.empty()) CHECK_EQ(wallpapers[0].page_id, (uint64_t)4);
}

TEST(commons_wallpaper_accepts_relevant_image_titles_without_wallpaper_keyword) {
	const Json response = Json::parse(R"({"query":{"pages":{
		"6":{"pageid":6,"title":"File:Andromeda Galaxy panorama.jpg","imageinfo":[{"width":3840,"height":2160,
			"url":"https://upload.wikimedia.org/andromeda.jpg","descriptionurl":"https://commons.wikimedia.org/wiki/File:Andromeda.jpg",
			"thumbwidth":1920,"thumbheight":1080,"thumburl":"https://thumb.wikimedia.org/andromeda-thumb.jpg",
			"extmetadata":{"LicenseShortName":{"value":"Public domain"}}}]}
	}}})");
	const std::vector<commons::Wallpaper> wallpapers = commons::parse_wallpapers(response);
	CHECK_EQ(wallpapers.size(), (size_t)1);
}

TEST(commons_wallpaper_rejects_noncommercial_and_no_derivatives) {
	CHECK(!commons::reuse_license("CC BY-NC-SA 4.0"));
	CHECK(!commons::reuse_license("CC BY-ND 4.0"));
	CHECK(commons::reuse_license("CC BY 4.0"));
}

TEST(commons_wallpaper_gallery_deduplicates_by_media_identity_and_paginates) {
	commons::Wallpaper first;
	first.page_id = 1;
	first.sha1 = "ABCDEF";
	first.image_url = "https://upload.wikimedia.org/a.jpg?width=1920";
	commons::Wallpaper duplicate = first;
	duplicate.page_id = 2;
	duplicate.sha1 = "abcdef";
	duplicate.image_url = "https://upload.wikimedia.org/other-thumb.jpg";
	commons::Wallpaper second = first;
	second.page_id = 3;
	second.sha1.clear();
	second.image_url = "https://upload.wikimedia.org/b.jpg?width=1920";
	std::vector<commons::Wallpaper> gallery;
	std::unordered_set<std::string> identities;
	CHECK_EQ(commons::append_unique_wallpapers(gallery, identities, { first, duplicate, second }, 20), (size_t)2);
	CHECK_EQ(gallery.size(), (size_t)2);
	CHECK_EQ(commons::canonical_image_identity(gallery[0]), "sha1:abcdef");

	std::vector<commons::Wallpaper> capped;
	std::unordered_set<std::string> capped_identities;
	std::vector<commons::Wallpaper> candidates;
	for (int i = 0; i < 22; i++) {
		commons::Wallpaper candidate;
		candidate.sha1 = "distinct-" + std::to_string(i);
		candidates.push_back(candidate);
	}
	CHECK_EQ(commons::append_unique_wallpapers(capped, capped_identities, candidates, 20), (size_t)20);
	CHECK_EQ(capped.size(), (size_t)20);

	const Json page = Json::parse(R"({"continue":{"gsroffset":50}})");
	CHECK_EQ(commons::next_search_offset(page, 0), (int64_t)50);
	CHECK_EQ(commons::next_search_offset(page, 50), (int64_t)0);
	CHECK_EQ(commons::next_search_offset(Json::object(), 50), (int64_t)0);
}

TEST(theme_palette_text_has_strong_contrast_and_player_text_does_not_fade_to_black) {
	CHECK_EQ(color_contrast::rgb_hex(0.5f, 0.25f, 1.0f), (uint32_t)0x8040FF);
	const uint32_t surfaces[] = {
		0x080D1C, 0x111C33, 0x223653, 0x09140F, 0x15251B, 0x2A4030,
		0x1A0D12, 0x2B1720, 0x4B2930, 0x07151C, 0x102832, 0x1C414B,
		0x120A1D, 0x211432, 0x39234F, 0x171107, 0x29200D, 0x463515,
		0x0B0B1C, 0x17172D, 0x2A2B4A, 0x180C08, 0x2B1710, 0x49271A,
		0x071714, 0x102B26, 0x1C4840, 0x180B18, 0x2B142B, 0x472249
	};
	for (uint32_t surface : surfaces) {
		CHECK(color_contrast::ratio(0xFFFFFF, surface) >= 4.5);
		CHECK(color_contrast::ratio(0xCBD5E1, surface) >= 4.5);
	}
	const uint32_t accents[] = {
		0x4F8CFF, 0x7CE38B, 0xFF8066, 0x43D9E8, 0xC477FF,
		0xE7B84B, 0x8585FF, 0xFF7547, 0x54D6A7, 0xF26BCB,
		0x9B71FF, 0x4FC3A1, 0xFFB35C, 0x54A9FF, 0x8B7CFF,
		0xF28E4B, 0x4DC2FF, 0xFFB547, 0x45B9C9, 0xA98BFF,
		0x55E6D0, 0xE4C95B, 0xD98CFF, 0xB5F36D, 0xFF76B7,
		0x67D6A4, 0xFF79C6, 0x8DE0A1, 0xE1A5FF, 0xF4A261,
		0xFFD166, 0xFFB86B, 0xFFDA76, 0xFFD36E, 0xF6C85F,
		0xF5D76E, 0xF4D35E, 0xFFE17A, 0xF6D365, 0xFFEAA1,
		0xFF5C7A, 0xFF6B6B, 0xFF4F69, 0xFF7185, 0xFF637D,
		0xF45B69, 0xFF5A5F, 0xF4485E, 0xFF6384, 0xFF5D73
	};
	for (uint32_t accent : accents) {
		CHECK(color_contrast::ratio(color_contrast::best_text(accent), accent) >= 4.5);
	}
	CHECK_NEAR(render::mask_text_opacity(0.7f, 0.25f), 1.0f, 0.001);
	CHECK_NEAR(render::mask_text_opacity(0.24f, 0.25f), 0.0f, 0.001);
	CHECK_NEAR(render::mask_text_opacity(0.24f, 0.0f), 0.24f, 0.001);
}

TEST(wallpaper_rotation_changes_every_45_seconds) {
	CHECK_EQ(wallpapers::rotation_index(0, 4), (size_t)0);
	CHECK_EQ(wallpapers::rotation_index(44.99, 4), (size_t)0);
	CHECK_EQ(wallpapers::rotation_index(45, 4), (size_t)1);
	CHECK_EQ(wallpapers::rotation_index(90, 4), (size_t)2);
	CHECK_EQ(wallpapers::rotation_index(180, 4), (size_t)0);
	CHECK_EQ(wallpapers::rotation_index(120, 1), (size_t)0);
}

TEST(wallpaper_refresh_obeys_daily_or_weekly_interval) {
	CHECK(!wallpapers::refresh_due(2000 + 86399, 2000, 1));
	CHECK(wallpapers::refresh_due(2000 + 86400, 2000, 1));
	CHECK(!wallpapers::refresh_due(2000 + 604799, 2000, 7));
	CHECK(wallpapers::refresh_due(2000 + 604800, 2000, 7));
	CHECK(wallpapers::refresh_due(1999, 2000, 7));
	CHECK(wallpapers::refresh_due(2000, 0, 1));
}

TEST(wallpaper_dpad_cycles_wrapped_gallery_indices) {
	CHECK_EQ(wallpapers::cycle_index(0, -1, 69), (size_t)68);
	CHECK_EQ(wallpapers::cycle_index(68, 1, 69), (size_t)0);
	CHECK_EQ(wallpapers::cycle_index(12, -1, 69), (size_t)11);
	CHECK_EQ(wallpapers::cycle_index(12, 1, 69), (size_t)13);
	CHECK_EQ(wallpapers::cycle_index(0, 1, 0), (size_t)0);
	const uint32_t directions = 0x0F;
	CHECK_EQ(wallpapers::direction_step(0x02, 0x0A, 0x05), 1);
	CHECK_EQ(wallpapers::direction_step(0x04, 0x0A, 0x05), -1);
	CHECK(!wallpapers::is_wake_input(directions, directions));
	CHECK(wallpapers::is_wake_input(directions | 0x10, directions));
}

TEST(wallpaper_clock_fades_slowly_and_repeats) {
	CHECK_NEAR(wallpapers::clock_opacity(0), wallpapers::clock_opacity(10), 0.001);
	CHECK(wallpapers::clock_opacity(2.5) > wallpapers::clock_opacity(0));
	CHECK(wallpapers::clock_opacity(7.5) < 0.05);
}
