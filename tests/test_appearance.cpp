#include "../src/core/curated_wallpapers.h"
#include "../src/core/color_contrast.h"
#include "../src/core/wallpaper_rotation.h"
#include "../src/ui/screensaver.h"
#include "../src/ui/theme.h"
#include "../src/ui/theme_picker.h"
#include "fakes.h"
#include "test.h"

namespace fake {
extern std::string screensaver_loaded_key;
extern std::string screensaver_expected_sha1;
extern std::vector<std::string> screensaver_downloads;
extern bool screensaver_defer_downloads;
extern std::vector<std::function<void(bool, const std::string &)>> screensaver_callbacks;
}

TEST(appearance_scale_limits_migrate_old_settings_and_preserve_other_values) {
	fake::reset();
	fake::files["/fake/ui_scale.cfg"] = "scale=125\nhome_scale=50\nsub_color=2\n";
	theme::load_ui_scale();
	CHECK_EQ(theme::ui_scale_percent(), 105);
	CHECK_EQ(theme::home_scale_percent(), 70);
	CHECK_EQ(theme::subtitle_color_index(), 2);
	theme::set_ui_scale_percent(70);
	theme::set_home_scale_percent(105);
	theme::load_ui_scale();
	CHECK_EQ(theme::ui_scale_percent(), 70);
	CHECK_EQ(theme::home_scale_percent(), 105);
	CHECK_EQ(theme::subtitle_color_index(), 2);
	fake::files["/fake/ui_scale.cfg"] = "scale=65\nhome_scale=130\n";
	theme::load_ui_scale();
	CHECK_EQ(theme::ui_scale_percent(), 70);
	CHECK_EQ(theme::home_scale_percent(), 105);
	theme::set_ui_scale_percent(100, false);
	theme::set_home_scale_percent(100, false);
}

TEST(appearance_display_viewports_are_centered) {
	for (int i = 0; i < theme::display_resolution_count(); ++i) {
		theme::set_display_resolution(i, false);
		float x, y, w, h;
		theme::display_viewport_box(1920, 1080, x, y, w, h);
		CHECK_NEAR(x * 2 + w, 1920, 0.01f);
		CHECK_NEAR(y * 2 + h, 1080, 0.01f);
		CHECK(x >= 0 && y >= 0 && w > 0 && h > 0);
	}
	theme::set_display_resolution(0, false);
}

TEST(appearance_palette_preview_persistence_and_contrast) {
	fake::reset();
	theme::set_color_scheme(2, false);
	theme::set_subtitle_color_index(2, false);
	for (int i = 0; i < theme::color_scheme_count(); ++i)
		CHECK(theme::palette_is_readable(theme::palette_for_scheme(i)));
	theme::CustomPalette draft = theme::palette_for_scheme(2);
	CHECK(theme::palette_is_readable(draft));
	draft.background = 0x080C16;
	theme::palette_preview(2, draft);
	CHECK(!theme::custom_palette_active());
	CHECK_NE(theme::active_palette().background, draft.background);
	CHECK(theme::apply_palette(2, draft));
	CHECK(theme::custom_palette_active());
	CHECK(color_contrast::ratio(color_contrast::rgb_hex(theme::SECONDARY_CONTENT.r,
					theme::SECONDARY_CONTENT.g, theme::SECONDARY_CONTENT.b), draft.secondary) >= 4.5);
	CHECK(color_contrast::ratio(color_contrast::rgb_hex(theme::WARNING_CONTENT.r,
					theme::WARNING_CONTENT.g, theme::WARNING_CONTENT.b), draft.warning) >= 4.5);
	CHECK_EQ(theme::subtitle_color_index(), 2);
	theme::set_color_scheme(1, false);
	theme::set_subtitle_color_index(0, false);
	theme::load_ui_scale();
	CHECK_EQ(theme::color_scheme_index(), 2);
	CHECK(theme::custom_palette_active());
	CHECK_EQ(theme::active_palette().background, draft.background);
	CHECK_EQ(theme::subtitle_color_index(), 2);

	theme::CustomPalette bad = draft;
	bad.surface = 0xFFFFFF;
	CHECK(!theme::palette_is_readable(bad));
	CHECK(!theme::apply_palette(2, bad));
	CHECK_EQ(theme::active_palette().background, draft.background);
	bad = draft;
	bad.primary = bad.background;
	CHECK(!theme::palette_is_readable(bad));

	fake::fail_writes = true;
	draft.background = 0x050810;
	CHECK(!theme::apply_palette(2, draft));
	CHECK_NE(theme::active_palette().background, draft.background);
	fake::fail_writes = false;
	std::string &cfg = fake::files["/fake/ui_scale.cfg"];
	const size_t pos = cfg.find("theme_background=");
	CHECK(pos != std::string::npos);
	if (pos != std::string::npos) cfg.replace(pos + 17, 6, "ZZZZZZ");
	theme::load_ui_scale();
	CHECK(!theme::custom_palette_active());
	CHECK_EQ(theme::color_scheme_index(), 2);
	CHECK_EQ(theme::subtitle_color_index(), 2);
}

TEST(appearance_picker_boundaries_and_neutral_hue) {
	ThemePicker picker;
	picker.open(0xFF0000);
	picker.change_hue(-1);
	CHECK_EQ(picker.h, 359);
	picker.change_hue(2);
	CHECK_EQ(picker.h, 1);
	picker.move(1000, -1000);
	CHECK_EQ(picker.s, 100);
	CHECK_EQ(picker.v, 0);
	picker.change_hue(119);
	CHECK_EQ(picker.color(), 0u);
	picker.move(0, 100);
	CHECK_EQ(picker.h, 120);
	CHECK_EQ(picker.color(), 0x00FF00u);
	picker.coarse = true;
	picker.move(-1, -1);
	CHECK_EQ(picker.s, 95);
	CHECK_EQ(picker.v, 95);
	picker.reset();
	CHECK_EQ(picker.color(), 0xFF0000u);
}

TEST(appearance_reviewed_gallery_migration_and_preferences) {
	fake::reset();
	const auto &approved = wallpapers::CURATED[0];
	CHECK(wallpapers::curated_image(approved.page_id) != nullptr);
	CHECK(wallpapers::curated_image(987654321) == nullptr);
	CHECK(wallpapers::curated_image(42139922) == nullptr);
	CHECK(wallpapers::curated_image(72839215) == nullptr);
	CHECK(wallpapers::curated_image(169800629) == nullptr);
	CHECK(wallpapers::curated_image(159741127) != nullptr);
	CHECK(wallpapers::curated_image(109070864) != nullptr);
	CHECK(wallpapers::curated_image(109070864)->fit);
	CHECK_EQ(wallpapers::CURATED_COUNT, (size_t)48);
	for (const auto &image : wallpapers::CURATED) {
		const std::string category = image.category;
		CHECK(category == "Nature" || category == "Space" || category == "Art" ||
				category == "Music" || category == "Cars");
	}
	const auto fit = wallpapers::fit_rect(1920, 1440, 1920, 1080);
	CHECK_EQ(fit.x, 240.0f);
	CHECK_EQ(fit.y, 0.0f);
	CHECK_EQ(fit.width, 1440.0f);
	CHECK_EQ(fit.height, 1080.0f);
	CHECK(wallpapers::matches_reviewed_bytes("abc", "a9993e364706816aba3e25717850c26c9cd0d89d"));
	CHECK(!wallpapers::matches_reviewed_bytes("abd", "a9993e364706816aba3e25717850c26c9cd0d89d"));
	CHECK(!wallpapers::matches_reviewed_bytes("abc", ""));
	fake::files["/fake/screensaver_legacy.img"] = "untouched";
	fake::files["/fake/screensaver_123.img"] = "old";
	fake::files["/fake/screensaver_2561260.img"] = "cached";
	fake::files["/fake/screensaver_preferences.json"] = "{\"categories\":15}";
	fake::files["/fake/screensaver_wallpaper.json"] =
			"{\"filter_version\":1,\"wallpapers\":["
			"{\"file\":\"screensaver_123.img\",\"key\":\"screensaver://old\","
			"\"page_id\":123,\"title\":\"Unreviewed\"},"
			"{\"file\":\"screensaver_2561260.img\",\"key\":\"screensaver://approved\","
			"\"page_id\":2561260,\"title\":\"Untrusted metadata\"}]}";
	fake::screensaver_loaded_key.clear();
	const auto credits = screensaver::wallpaper_credits();
	CHECK_EQ(credits.size(), wallpapers::CURATED_COUNT);
	CHECK(screensaver::category_enabled(4));
	CHECK_EQ(credits[0].title, std::string(approved.title));
	CHECK(screensaver::cached_background().valid());
	CHECK_EQ(fake::screensaver_loaded_key, std::string("screensaver://approved"));
	CHECK_EQ(fake::screensaver_expected_sha1, std::string(approved.sha1));
	CHECK_EQ(fake::files["/fake/screensaver_legacy.img"], std::string("untouched"));
	CHECK_EQ(fake::files["/fake/screensaver_123.img"], std::string("old"));
	CHECK(screensaver::toggle_excluded(approved.page_id));
	CHECK(!screensaver::cached_background().valid());
	CHECK(screensaver::toggle_excluded(approved.page_id));
	fake::fail_writes = true;
	CHECK(!screensaver::toggle_category(1));
	CHECK(screensaver::category_enabled(1));
	fake::fail_writes = false;
	CHECK(screensaver::toggle_category(1));
	CHECK(!screensaver::cached_background().valid());
	CHECK(screensaver::toggle_category(1));
	for (int category = 0; category < 5; ++category) CHECK(screensaver::toggle_category(category));
	CHECK(!screensaver::cached_background().valid());
	for (int category = 0; category < 5; ++category) CHECK(screensaver::toggle_category(category));
	fake::screensaver_downloads.clear();
	screensaver::refresh_gallery();
	CHECK_EQ(fake::screensaver_downloads.size(), wallpapers::CURATED_COUNT - 1);
	for (const std::string &url : fake::screensaver_downloads) {
		CHECK_NE(url, std::string(approved.image_url));
		bool found = false;
		for (const auto &image : wallpapers::CURATED) if (url == image.image_url) found = true;
		CHECK(found);
	}
	CHECK_EQ(fake::files["/fake/screensaver_123.img"], std::string("old"));
	fake::screensaver_defer_downloads = true;
	fake::screensaver_callbacks.clear();
	screensaver::refresh_gallery();
	CHECK_EQ(fake::screensaver_callbacks.size(), (size_t)1);
	auto first = std::move(fake::screensaver_callbacks.front());
	fake::screensaver_callbacks.clear();
	first(true, "");
	CHECK_EQ(fake::screensaver_callbacks.size(), (size_t)1);
	CHECK(fake::files["/fake/screensaver_wallpaper.json"].find(
				std::to_string(wallpapers::CURATED[1].page_id)) != std::string::npos);
	fake::screensaver_defer_downloads = false;
	auto next = std::move(fake::screensaver_callbacks.front());
	fake::screensaver_callbacks.clear();
	next(false, "offline");
}
