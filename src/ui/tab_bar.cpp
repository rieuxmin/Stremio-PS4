#include "tab_bar.h"

#include "../core/profiles.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "addons_screen.h"
#include "discover_screen.h"
#include "home_screen.h"
#include "library_screen.h"
#include "search_screen.h"
#include "settings_screen.h"
#include "youtube_screen.h"

#include <algorithm>
#include <array>
#include <vector>

namespace tabs {

namespace {
using theme::S;
const float W = 1920, H = 1080;
const char *LABELS[COUNT] = { "Home", "Discover", "Search", "YouTube", "Library", "Addons", "Settings" };

std::vector<Tab> visible_tabs() {
	if (!stremio().logged_in()) return { YOUTUBE };
	std::vector<Tab> result = { HOME, DISCOVER, SEARCH, YOUTUBE, LIBRARY };
	result.push_back(ADDONS);
	result.push_back(SETTINGS);
	return result;
}
} // namespace

void open(Tab tab, Fonts &fonts, Navigator &nav) {
	Screen *s = nullptr;
	switch (tab) {
		case HOME: s = new HomeScreen(fonts, nav); break;
		case DISCOVER: s = new DiscoverScreen(fonts, nav); break;
		case SEARCH: s = new SearchScreen(fonts, nav); break;
		case YOUTUBE: s = new YouTubeScreen(fonts, nav); break;
		case LIBRARY: s = new LibraryScreen(fonts, nav); break;
		case ADDONS: s = new AddonsScreen(fonts, nav); break;
		default: s = new SettingsScreen(fonts, nav); break;
	}
	nav.replace_root(std::unique_ptr<Screen>(s));
}

bool TabBar::handle_shoulders(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	int step = 0;
	if (pressed & platform::BUTTON_R1) step = 1;
	if (pressed & platform::BUTTON_L1) step = -1;
	if (step == 0) return false;
	const std::vector<Tab> tabs = visible_tabs();
	auto current = std::find(tabs.begin(), tabs.end(), active_);
	if (current == tabs.end()) current = std::find(tabs.begin(), tabs.end(), DISCOVER);
	const int index = (int)std::distance(tabs.begin(), current);
	open(tabs[(size_t)((index + step + (int)tabs.size()) % (int)tabs.size())], fonts, nav);
	return true;
}

bool TabBar::handle_focused(uint32_t pressed, Fonts &fonts, Navigator &nav) {
	const std::vector<Tab> tabs = visible_tabs();
	auto current = std::find(tabs.begin(), tabs.end(), (Tab)index_);
	if (current == tabs.end()) current = std::find(tabs.begin(), tabs.end(), active_);
	int idx = current == tabs.end() ? 0 : (int)std::distance(tabs.begin(), current);
	if (pressed & platform::BUTTON_LEFT) idx = std::max(0, idx - 1);
	if (pressed & platform::BUTTON_RIGHT) idx = std::min((int)tabs.size() - 1, idx + 1);
	index_ = tabs[(size_t)idx];
	if ((pressed & platform::BUTTON_ACCEPT) && index_ != active_) {
		open((Tab)index_, fonts, nav);
		return true;
	}
	return false;
}

void TabBar::update(double dt, bool focused, bool visible) {
	if (!focused) index_ = active_; // re-entering the bar starts on the current tab
	for (int i = 0; i < COUNT; i++) focus_[i] = ui::approach(focus_[i], (focused && i == index_) ? 1.0f : 0.0f, dt);
	visibility_ = ui::approach(visibility_, (focused || visible) ? 1.0f : 0.0f, dt);
	toast_.update(dt);
}

void TabBar::draw(Renderer &r, Fonts &fonts) {
	const std::vector<Tab> tabs = visible_tabs();
	if (visibility_ > 0.001f) {
	r.push(0, 0, 1.0f, visibility_);
	r.vertical_fade(0, CONTENT_BOTTOM - S(18), W, H - CONTENT_BOTTOM + S(18), theme::BASE_100, 0.0f, 0.90f);

	const float box_w = (float)tabs.size() * TAB_W
			+ (tabs.empty() ? 0.0f : (float)(tabs.size() - 1) * TAB_GAP)
			+ 2 * BOX_PAD;
	const float box_x = (W - box_w) / 2;
	ui::glass_panel(r, box_x, BOX_Y, box_w, BOX_H, BOX_H / 2, theme::BASE_200, 0.65f, theme::BASE_300);
	// The focused tab last, so its ring isn't covered by its neighbours.
	for (int pass = 0; pass < 2; pass++) {
		for (size_t i = 0; i < tabs.size(); i++) {
			const Tab tab = tabs[i];
			if ((pass == 0) == (focus_[tab] > 0.5f)) continue;
			ui::chip(r, fonts.card_title, LABELS[tab], box_x + BOX_PAD + (float)i * (TAB_W + TAB_GAP),
					BOX_Y + BOX_PAD, TAB_W, TAB_H, tab == active_, focus_[tab], theme::BASE_200);
		}
	}
	// Shoulder-button marks at the ends of the dock.
	const float hy = BOX_Y + BOX_H / 2 + fonts.small.size() * 0.36f;
	ui::kbd(r, fonts.small, "L1", box_x - S(20) - ui::kbd_width(fonts.small, "L1"), hy);
	ui::kbd(r, fonts.small, "R1", box_x + box_w + S(20), hy);
	r.pop();
	}
	toast_.draw(r, fonts.body, W / 2, BOX_Y - S(76));

	// Clock and Kids badge stay fixed even when the dock is hidden.
	float top_right_x = W - S(120);
	const float pill_y = S(42);
	if (theme::clock_enabled()) {
		const std::string clk = theme::format_clock_time();
		const float tw = fonts.card_title.measure(clk);
		const float pad_x = S(20);
		const float pill_w = tw + pad_x * 2.0f;
		const float pill_h = S(44);
		const float pill_x = top_right_x - pill_w;
		r.rounded_rect(pill_x, pill_y, pill_w, pill_h, pill_h * 0.5f, theme::BASE_200);
		ui::glass_panel(r, pill_x, pill_y, pill_w, pill_h, pill_h * 0.5f, theme::BASE_200, 0.88f, theme::PRIMARY.with_alpha(0.45f));
		r.text(fonts.card_title, clk, pill_x + pad_x, pill_y + pill_h * 0.5f + S(8), theme::BASE_CONTENT);
		top_right_x = pill_x - S(14);
	}
	if (profiles::kids_mode()) {
		const int age = profiles::kids_max_age();
		const float kw = ui::kids_badge_width(fonts.small, age);
		ui::draw_kids_badge(r, fonts.small, age, top_right_x - kw, pill_y + S(6));
	}
}

} // namespace tabs
