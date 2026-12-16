#include "../src/ui/layout.h"
#include "../src/ui/player_screen.h"
#include "test.h"

TEST(ui_layout_keeps_horizontal_pills_inside_view) {
	const ui::layout::HorizontalPair pair =
			ui::layout::fit_horizontal_pair(120, 1800, 26, 1200, 600, 300, 300);
	CHECK_NEAR(pair.first_x, 120, 0.001);
	CHECK(pair.second_x >= pair.first_x + pair.first_width);
	CHECK(pair.second_x + pair.second_width <= 1800.001f);
	CHECK(pair.first_width >= 300);
	CHECK(pair.second_width >= 300);
}

TEST(ui_layout_fits_pills_when_minimums_exceed_narrow_view) {
	const ui::layout::HorizontalPair pair =
			ui::layout::fit_horizontal_pair(10, 90, 20, 200, 200, 60, 60);
	CHECK_NEAR(pair.second_x + pair.second_width, 90, 0.001);
	CHECK(pair.first_width < 60);
	CHECK(pair.second_width < 60);
}

TEST(ui_layout_clamps_scaled_panel_width) {
	CHECK_NEAR(ui::layout::fit_width(120, 2300, 1800), 1680, 0.001);
}

TEST(ui_grid_keeps_selected_row_in_visible_bounds) {
	using ui::layout::grid_first_visible_row;
	CHECK(grid_first_visible_row(0, 2, 3) == 0);
	CHECK(grid_first_visible_row(0, 3, 3) == 1);
	CHECK(grid_first_visible_row(5, 4, 3) == 4);
	CHECK(grid_first_visible_row(0, 4, 0) == 4);
}

TEST(ui_hidden_dock_reclaims_only_the_safe_viewport) {
	using ui::layout::dock_content_bottom;
	CHECK_NEAR(dock_content_bottom(900, 1050, 1), 900, 0.001);
	CHECK_NEAR(dock_content_bottom(900, 1050, 0), 1050, 0.001);
	CHECK_NEAR(dock_content_bottom(900, 1050, 0.5f), 975, 0.001);
	CHECK_NEAR(dock_content_bottom(900, 1050, -1), 1050, 0.001);
	CHECK_NEAR(dock_content_bottom(900, 1050, 2), 900, 0.001);
}

TEST(ui_scrolling_content_reclaims_header_space) {
	using ui::layout::scrolling_content_top;
	CHECK_NEAR(scrolling_content_top(100, 10, 1), 100, 0.001);
	CHECK_NEAR(scrolling_content_top(100, 10, 0.5f), 55, 0.001);
	CHECK_NEAR(scrolling_content_top(100, 10, 0), 10, 0.001);
	CHECK_NEAR(scrolling_content_top(100, 10, -1), 10, 0.001);
	CHECK_NEAR(scrolling_content_top(100, 10, 2), 100, 0.001);
}

TEST(ui_continuous_grid_scroll_keeps_focus_safe_and_restores_top) {
	using ui::layout::grid_scroll_target;
	const float top = 18, pitch = 200, card = 180, safe_top = 102, bottom = 1056, pad = 24;
	CHECK_NEAR(grid_scroll_target(0, top, 2, pitch, card, safe_top, bottom, pad), 0, 0.001);
	const float lower = grid_scroll_target(0, top, 6, pitch, card, safe_top, bottom, pad);
	CHECK_NEAR(top + 6 * pitch + card - lower, bottom - pad, 0.001);
	CHECK_NEAR(grid_scroll_target(lower, top, 6, pitch, card, safe_top, bottom, pad), lower, 0.001);
	const float upper = grid_scroll_target(lower, top, 1, pitch, card, safe_top, bottom, pad);
	CHECK_NEAR(top + pitch - upper, safe_top, 0.001);
	const float first = grid_scroll_target(upper, top, 0, pitch, card, safe_top, bottom, pad);
	CHECK_NEAR(top - first, safe_top, 0.001);
	CHECK_NEAR(grid_scroll_target(first, 270, 0, pitch, card, safe_top, bottom, pad), 0, 0.001);
}

TEST(player_related_navigation_handles_loading_edges_and_back) {
	using namespace player_ui;
	RelatedPanel panel;
	panel.focused = true;
	CHECK(panel.input(RelatedInput::Right, 0) == RelatedResult::Handled);
	CHECK(panel.input(RelatedInput::Accept, 0) == RelatedResult::Handled);
	CHECK(panel.selected == 0);
	CHECK(panel.input(RelatedInput::Left, 3) == RelatedResult::Handled);
	CHECK(panel.selected == 0);
	panel.input(RelatedInput::Right, 3);
	panel.input(RelatedInput::Right, 3);
	panel.input(RelatedInput::Right, 3);
	CHECK(panel.selected == 2);
	CHECK(panel.input(RelatedInput::Accept, 3) == RelatedResult::Play);
	CHECK(panel.input(RelatedInput::UpOrBack, 3) == RelatedResult::Closed);
	CHECK(!panel.focused);
}

TEST(player_related_slides_reversibly_and_fits_ui_scales) {
	using namespace player_ui;
	RelatedPanel panel;
	for (float scale : { 0.65f, 1.0f, 1.15f, 1.25f }) {
		const RelatedLayout hidden = related_layout(1920, 1080, scale, 0, 10, 0);
		const RelatedLayout shown = related_layout(1920, 1080, scale, 1, 10, 9);
		CHECK(hidden.top >= 1080);
		CHECK(shown.top < 1080);
		CHECK(shown.top + 16 * scale + shown.height <= 1080);
		CHECK(shown.left + shown.shown * shown.width + (shown.shown - 1) * shown.gap <= 1920 - shown.left + 0.01f);
		CHECK(shown.first <= 9 && 9 < shown.first + shown.shown);
		CHECK(shown.controls_shift > 0);
	}
	panel.focused = true;
	panel.animate(0.02);
	CHECK(panel.slide > 0 && panel.slide < 1);
	const float before = panel.slide;
	panel.focused = false;
	panel.animate(0.02);
	CHECK(panel.slide >= 0 && panel.slide < before);
	panel.focused = true;
	panel.animate(1.0);
	CHECK_NEAR(panel.slide, 1, 0.001);
}

TEST(player_subtitle_clearance_tracks_related_controls) {
	using namespace player_ui;
	for (float scale : { 0.65f, 1.0f, 1.25f }) {
		for (float slide : { 0.0f, 0.5f, 1.0f }) {
			const float shift = related_controls_shift(scale, slide);
			const float bottom = subtitle_bottom(1080, 1080, scale, 0, true, shift);
			CHECK_NEAR(bottom, 1080 - 250 * scale - shift, 0.001);
			CHECK_NEAR(shift, related_layout(1920, 1080, scale, slide, 10, 0).controls_shift, 0.001);
		}
		CHECK_NEAR(subtitle_bottom(1080, 1080, scale, 0, false, 0),
				1080 - 28 * scale, 0.001);
		CHECK_NEAR(subtitle_bottom(450, 1080, scale, 0, true,
				related_controls_shift(scale, 0.5f)), 450 - 28 * scale, 0.001);
	}
	CHECK_NEAR(subtitle_bottom(1080, 1080, 1, 600, true, 245), 480, 0.001);
}
