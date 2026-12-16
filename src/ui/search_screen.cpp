#include "search_screen.h"

#include "../core/profiles.h"
#include "../core/stremio.h"
#include "../platform/platform.h"
#include "components.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {

using theme::S;

const float W = 1920;
const float MARGIN_X = 120;
const int KEY_COLS = 6;
const float SEARCH_DELAY = 0.32f;

CardRowLayout search_layout() {
	return { S(330), S(186), S(22), S(56), S(290), S(100) };
}

} // namespace

SearchScreen::SearchScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	build_keys();
	// Come back to the last search (e.g. after opening a result or clicking an actor).
	query_ = stremio().search_query();
	rebuild_rows();
	const int first = next_row_with_cards(rows_, -1, 1);
	if (!query_.empty() && first >= 0) {
		area_ = RESULTS;
		row_ = first;
	}
}

void SearchScreen::build_keys() {
	const std::string chars = "abcdefghijklmnopqrstuvwxyz0123456789";
	for (int i = 0; i < (int)chars.size(); i++) {
		const std::string c(1, chars[i]);
		keys_.push_back({ c, c, i % KEY_COLS, i / KEY_COLS, 1 });
	}
	const int last = (int)chars.size() / KEY_COLS;
	keys_.push_back({ "Space", " ", 0, last, 2 });
	keys_.push_back({ "Delete", "", 2, last, 2 });
	keys_.push_back({ "Clear", "", 4, last, 2 });
}

int SearchScreen::key_at(int col, int row) const {
	for (int i = 0; i < (int)keys_.size(); i++) {
		const Key &k = keys_[i];
		if (k.row == row && col >= k.col && col < k.col + k.span) return i;
	}
	return -1;
}

void SearchScreen::press_key(const Key &k) {
	if (k.label == "Delete") {
		if (!query_.empty()) query_.pop_back();
		cursor_time_ = 0;
		search_delay_ = SEARCH_DELAY;
	} else if (k.label == "Clear") {
		query_.clear();
		cursor_time_ = 0;
		search_delay_ = 0;
		stremio().search("");
	} else if (query_.size() < 80) {
		query_ += k.text;
		cursor_time_ = 0;
		search_delay_ = SEARCH_DELAY;
	}
}

void SearchScreen::move_keyboard(int dx, int dy) {
	const Key &k = keys_[key_];
	if (dx != 0) {
		const int col = dx > 0 ? k.col + k.span : k.col - 1;
		if (col >= KEY_COLS) { // off the right edge: into the results
			const int first = next_row_with_cards(rows_, -1, 1);
			if (first >= 0) {
				area_ = RESULTS;
				if (rows_[row_].cards.empty()) row_ = first;
			}
			return;
		}
		const int i = key_at(col, k.row);
		if (i >= 0) key_ = i;
		return;
	}
	const int rows = keys_.back().row + 1;
	const int row = k.row + dy;
	if (row >= rows) {
		area_ = BAR;
		return;
	}
	if (row < 0) {
		prev_area_ = KEYBOARD;
		area_ = FILTER;
		return;
	}
	const int i = key_at(k.col, row);
	if (i >= 0) key_ = i;
}

void SearchScreen::move_results(int dx, int dy) {
	CardRow &row = rows_[row_];
	if (dx != 0) {
		if (dx < 0 && row.selected == 0) {
			area_ = KEYBOARD; // off the left edge: back to the keyboard
			return;
		}
		row.selected = std::clamp(row.selected + dx, 0, (int)row.cards.size() - 1);
		return;
	}
	const int target = next_row_with_cards(rows_, row_, dy);
	if (target >= 0) {
		row_ = target;
	} else if (dy < 0) {
		prev_area_ = RESULTS;
		area_ = FILTER;
	} else if (dy > 0) {
		area_ = BAR;
	}
}

void SearchScreen::toggle_filter() {
	const bool next_mode = !stremio().search_person_only();
	stremio().set_search_person_only(next_mode);
	rebuild_rows();
	bar_.show_toast(next_mode ? "Filter: Actor / Director Filmography Only" : "Filter: All Results (Titles + Cast & Crew)");
}

void SearchScreen::rebuild_rows() {
	Stremio &s = stremio();
	seen_search_rev_ = s.search_rev;
	seen_profile_rev_ = profiles::revision();
	seen_kids_scan_rev_ = s.kids_scan_rev;
	const bool person_only = s.search_person_only();
	const std::vector<BoardRow> sr = s.search_results();
	bool has_person_rows = false;
	for (const BoardRow &b : sr) {
		if (b.is_person_row && !b.items.empty()) {
			has_person_rows = true;
			break;
		}
	}
	std::vector<CardRow> rows;
	for (const BoardRow &b : sr) {
		if (person_only && has_person_rows && !b.is_person_row) continue;
		CardRow row;
		if (CardRow::from_board(b, "Searching\xE2\x80\xA6", "Couldn't search this catalog: ", row)) rows.push_back(row);
	}
	carry_over(rows, rows_); // keep the position in rows that are still there
	rows_.swap(rows);
	// Until the user is in the results, focus (and scrolling) stays on the
	// first row with cards, whichever row's results arrive first.
	const int first = next_row_with_cards(rows_, -1, 1);
	if (area_ != RESULTS || row_ >= (int)rows_.size() || rows_[row_].cards.empty()) row_ = std::max(0, first);
	if (area_ == RESULTS && first < 0) area_ = KEYBOARD;
}

void SearchScreen::update(double dt, uint32_t pressed) {
	Stremio &s = stremio();
	if (seen_profile_rev_ != profiles::revision()) {
		query_ = s.search_query();
		rebuild_rows();
	} else if (s.search_rev != seen_search_rev_ || s.kids_scan_rev != seen_kids_scan_rev_) {
		rebuild_rows();
	}
	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;

	// □ deletes a typed character (backspace); △ adds a space; ○ clears the search query.
	if (pressed & platform::BUTTON_SQUARE) {
		if (!query_.empty()) {
			query_.pop_back();
			cursor_time_ = 0;
			search_delay_ = SEARCH_DELAY;
		}
	}
	if (pressed & platform::BUTTON_TRIANGLE) {
		if (query_.size() < 80) {
			query_ += ' ';
			cursor_time_ = 0;
			search_delay_ = SEARCH_DELAY;
		}
	}
	if ((pressed & (platform::BUTTON_OPTIONS | platform::BUTTON_R2)) && !query_.empty()) {
		search_delay_ = 0;
		stremio().search(query_);
	}
	if ((pressed & platform::BUTTON_BACK) && area_ != BAR) {
		if (!query_.empty() || !stremio().search_query().empty()) {
			query_.clear();
			cursor_time_ = 0;
			search_delay_ = 0;
			stremio().search("");
			bar_.show_toast("Cleared search");
		}
		if (area_ != KEYBOARD) area_ = KEYBOARD;
	}

	if (area_ == BAR) {
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
		if (pressed & platform::BUTTON_UP) area_ = KEYBOARD;
	} else if (area_ == FILTER) {
		if (pressed & platform::BUTTON_ACCEPT) {
			toggle_filter();
		}
		if (pressed & platform::BUTTON_DOWN) {
			const int first = next_row_with_cards(rows_, -1, 1);
			area_ = (prev_area_ == RESULTS && first >= 0) ? RESULTS : KEYBOARD;
		} else if (pressed & platform::BUTTON_RIGHT) {
			const int first = next_row_with_cards(rows_, -1, 1);
			if (first >= 0) {
				area_ = RESULTS;
				if (rows_[row_].cards.empty()) row_ = first;
			}
		} else if (pressed & platform::BUTTON_LEFT) {
			area_ = KEYBOARD;
		}
	} else if (area_ == KEYBOARD) {
		if (pressed & platform::BUTTON_LEFT) move_keyboard(-1, 0);
		if (pressed & platform::BUTTON_RIGHT) move_keyboard(1, 0);
		if (pressed & platform::BUTTON_UP) move_keyboard(0, -1);
		if (pressed & platform::BUTTON_DOWN) move_keyboard(0, 1);
		if ((pressed & platform::BUTTON_ACCEPT) && key_ >= 0 && key_ < (int)keys_.size()) press_key(keys_[key_]);
	} else {
		if (pressed & platform::BUTTON_LEFT) move_results(-1, 0);
		if (pressed & platform::BUTTON_RIGHT) move_results(1, 0);
		if (pressed & platform::BUTTON_UP) move_results(0, -1);
		if (pressed & platform::BUTTON_DOWN) move_results(0, 1);
		if ((pressed & platform::BUTTON_ACCEPT) && area_ == RESULTS && row_ >= 0 && row_ < (int)rows_.size() && !rows_[row_].cards.empty()) {
			const CardRow &row = rows_[row_];
			const int sel = std::clamp(row.selected, 0, (int)row.cards.size() - 1);
			open_details(row.cards[sel], fonts_, navigator_);
		}
	}

	if (search_delay_ > 0) {
		search_delay_ -= (float)dt;
		if (search_delay_ <= 0 && query_ != stremio().search_query()) stremio().search(query_);
	}
	cursor_time_ += (float)dt;

	const float top_y = S(150);
	const float key_s = S(56), key_gap = S(7);
	const float kb_w = KEY_COLS * key_s + (KEY_COLS - 1) * key_gap;
	const float results_x = MARGIN_X + kb_w + S(64);
	const float view_w = W - MARGIN_X - results_x;
	const CardRowLayout l = search_layout();

	filter_focus_ = ui::approach(filter_focus_, area_ == FILTER ? 1.0f : 0.0f, dt);
	for (int i = 0; i < (int)keys_.size(); i++) {
		keys_[i].focus = ui::approach(keys_[i].focus, (area_ == KEYBOARD && i == key_) ? 1.0f : 0.0f, dt);
	}
	for (int r = 0; r < (int)rows_.size(); r++) update_row(rows_[r], area_ == RESULTS && r == row_, l, view_w, dt);
	// Keep the focused row in view.
	float top = 0;
	for (int i = 0; i < row_ && i < (int)rows_.size(); i++) top += row_height(rows_[i], l);
	content_scroll_ = ui::follow(content_scroll_, top, l.height, tabs::CONTENT_BOTTOM - top_y - S(24), dt);
	bar_.update(dt, area_ == BAR);
}

void SearchScreen::draw(Renderer &r) {
	const float top_y = S(150);
	const float key_s = S(56), key_gap = S(7);
	const float kb_w = KEY_COLS * key_s + (KEY_COLS - 1) * key_gap;
	const float query_h = S(72);
	const float keys_top = top_y + query_h + S(24);
	const float results_x = MARGIN_X + kb_w + S(64);
	const float view_w = W - MARGIN_X - results_x;
	const CardRowLayout l = search_layout();
	const bool person_only = stremio().search_person_only();

	// Results (drawn first: the header and keyboard bands cover the overflow).
	if (rows_.empty()) {
		const bool searching = search_delay_ > 0 || query_ != stremio().search_query();
		const std::string hint = query_.empty()
				? (person_only ? "Search for an actor, director, or writer to view their filmography"
							   : "Search for movies, series, actors, or directors with the keyboard")
				: searching ? "Searching\xE2\x80\xA6"
							: (profiles::kids_mode() && stremio().is_kids_scan_active())
								? "Checking age ratings for Kids Mode\xE2\x80\xA6"
								: (person_only ? "No cast or director filmography found for \"" + query_ + "\""
											   : (profiles::kids_mode() ? "No Kids-approved results for \"" + query_ + "\""
																		: "No results for \"" + query_ + "\""));
		r.text(fonts_.body, fonts_.body.ellipsize(hint, view_w), results_x, top_y + S(40), theme::BASE_CONTENT_MUTED);
	}
	float y = top_y - content_scroll_;
	for (const CardRow &row : rows_) {
		const float h = row_height(row, l);
		if (y < tabs::CONTENT_BOTTOM && y + h > 0)
			draw_row(r, fonts_, row, l, results_x, y, view_w, S(100), tabs::CONTENT_BOTTOM - S(12));
		y += h;
	}

	// Keep the keyboard panel separate from the header and sized to its controls.
	const float hint_y = keys_top + (keys_.back().row + 1) * (key_s + key_gap) + S(20);
	const float panel_top = S(138);
	ui::glass_panel(r, MARGIN_X - S(18), panel_top, kb_w + S(36),
			hint_y + S(38) - panel_top, theme::RADIUS_BOX, theme::BASE_200, 0.88f, theme::BASE_300);
	ui::glass_panel(r, MARGIN_X - S(18), S(18), W - 2 * MARGIN_X + S(36),
			top_y - S(40), theme::RADIUS_BOX, theme::BASE_200, 0.90f, theme::BASE_300);
	const float title_w = r.text(fonts_.page_header, "Search", MARGIN_X, S(96), theme::BASE_CONTENT);
	float header_right_x = MARGIN_X + title_w + S(20);
	if (profiles::kids_mode()) {
		const float kb_h = ui::badge_height(fonts_.small);
		const float kb_y = S(96) - fonts_.page_header.size() * 0.36f - kb_h / 2;
		header_right_x += ui::draw_kids_badge(r, fonts_.small, profiles::kids_max_age(), header_right_x, kb_y) + S(16);
	}
	const std::string mode_badge = person_only ? "Filter: Actor / Director Only" : "Filter: Titles + Cast & Crew";
	const float chip_h = S(42);
	const float chip_w = ui::chip_width(fonts_.small, mode_badge);
	const float chip_x = header_right_x;
	const float available = W - MARGIN_X - chip_x;
	if (available >= S(180)) {
		const float chip_y = S(96) - fonts_.page_header.size() * 0.36f - chip_h / 2;
		const std::string fit_badge = fonts_.small.ellipsize(mode_badge, std::min(chip_w - fonts_.small.size(), available));
		const float fit_w = std::min(chip_w, available);
		ui::chip(r, fonts_.small, fit_badge, chip_x, chip_y, fit_w, chip_h, person_only, filter_focus_, theme::BASE_100);
	}

	// The query field (daisyUI input): ringed while typing.
	const float ring = area_ == KEYBOARD ? 1.0f : 0.0f;
	ui::begin_focus(r, MARGIN_X, top_y, kb_w, query_h, theme::RADIUS_FIELD, ring, 1.0f, theme::BASE_300);
	ui::glass_panel(r, MARGIN_X, top_y, kb_w, query_h, theme::RADIUS_FIELD,
			theme::BASE_200, 0.96f, theme::BASE_300);
	r.pop();
	const float qx = MARGIN_X + S(20), qy = top_y + query_h / 2 + S(10);
	if (query_.empty()) {
		r.text(fonts_.card_title, person_only ? "Type actor or director" : "Type title or actor", qx, qy, theme::BASE_CONTENT_MUTED);
	} else {
		const std::string shown = query_.size() > 26 ? "\xE2\x80\xA6" + query_.substr(query_.size() - 25) : query_;
		r.text(fonts_.card_title, shown, qx, qy, theme::BASE_CONTENT);
		if (std::fmod(cursor_time_, 1.0f) < 0.6f) {
			r.rect(qx + fonts_.card_title.measure(shown) + S(3), top_y + S(18), S(3), query_h - S(36), theme::PRIMARY);
		}
	}

	for (const Key &k : keys_) {
		const float x = MARGIN_X + k.col * (key_s + key_gap);
		const float ky = keys_top + k.row * (key_s + key_gap);
		const float w = k.span * key_s + (k.span - 1) * key_gap;
		const float f = k.focus;
		ui::begin_focus(r, x, ky, w, key_s, theme::RADIUS_FIELD, f);
		r.rounded_rect(x, ky, w, key_s, theme::RADIUS_FIELD,
				mix(theme::BASE_300, theme::PRIMARY, 0.35f * f).with_alpha(0.78f));
		Font &font = k.span > 1 ? fonts_.body : fonts_.card_title;
		r.text(font, k.label, x + (w - font.measure(k.label)) / 2, ky + key_s / 2 + font.size() * 0.36f, theme::BASE_CONTENT);
		r.pop(); // keys stay bright: the whole keyboard is one control
	}
	ui::hints(r, fonts_.small,
			{ { "\xC3\x97", area_ == FILTER ? "Toggle Filter" : "Enter" },
					{ "\xE2\x96\xA1", "Backspace" } },
			MARGIN_X, hint_y);
	ui::hints(r, fonts_.small,
			{
					{ "\xE2\x96\xB3", "Space" },
					{ "\xE2\x97\x8B", "Clear" } },
			MARGIN_X, hint_y + S(26));

	bar_.draw(r, fonts_);
}
