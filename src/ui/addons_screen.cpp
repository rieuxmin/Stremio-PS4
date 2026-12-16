#include "addons_screen.h"
#include "../core/content_filter.h"
#include "../core/profiles.h"
#include "../core/stremio.h"
#include "../net/images.h"
#include "../net/urls.h"
#include "../platform/platform.h"
#include "components.h"
#include "theme.h"
#include <algorithm>
#include <cctype>

namespace {
using theme::S;
const float W = 1920;
const float H = 1080;
const float MARGIN_X = 120;

std::string pretty_word(const std::string &s) {
	if (s.empty()) return "Other";
	if (s == "tv") return "TV";
	std::string out = s;
	out[0] = (char)toupper((unsigned char)out[0]);
	for (size_t i = 1; i < out.size(); i++) {
		if (out[i] == '_' || out[i] == '-') out[i] = ' ';
	}
	return out;
}

size_t count_visible_addons(const std::vector<Addon> &list, bool kids) {
	if (!kids) return list.size();
	size_t n = 0;
	for (const Addon &a : list) {
		if (content_filter::is_kids_safe_addon(a)) ++n;
	}
	return n;
}

bool addon_has_resource(const Addon &a, const std::string &filter) {
	if (filter.empty()) return true;
	for (const std::string &r : a.resource_names()) {
		if (r == filter) return true;
	}
	return false;
}
} // namespace

AddonsScreen::AddonsScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), navigator_(nav) {
	chips_ = {
		{ "source", "Source: Installed \xE2\x96\xBE", 0 },
		{ "", "All Types", 0 },
		{ "stream", "Streams", 0 },
		{ "catalog", "Catalogs", 0 },
		{ "subtitles", "Subtitles", 0 },
		{ "meta", "Metadata", 0 },
		{ "sync", "Sync", 0 },
	};
	Stremio &s = stremio();
	s.fetch_official_addons();
	s.fetch_community_addons();
	s.fetch_stremio_addons_net();
	seen_addons_rev_ = s.addons_rev;
	seen_community_rev_ = s.community_addons_rev;
	seen_profile_rev_ = profiles::revision();
	rebuild_rows();
	if (rows_.empty()) zone_ = ZONE_CHIPS;
}

std::string AddonsScreen::source_short_label(SourceMode mode) const {
	switch (mode) {
	case SOURCE_INSTALLED: return "Installed";
	case SOURCE_OFFICIAL: return "Official";
	case SOURCE_COMMUNITY: return "Community";
	case SOURCE_STREMIO_ADDONS_NET: return "STREMIO-ADDONS.NET";
	}
	return "Installed";
}

std::string AddonsScreen::source_header_title(SourceMode mode) const {
	switch (mode) {
	case SOURCE_INSTALLED: return "Installed Addons";
	case SOURCE_OFFICIAL: return "Official Addons";
	case SOURCE_COMMUNITY: return "Community Addons";
	case SOURCE_STREMIO_ADDONS_NET: return "STREMIO-ADDONS.NET";
	}
	return "Installed Addons";
}

const std::vector<Addon> &AddonsScreen::current_source_list() const {
	Stremio &s = stremio();
	switch (source_mode_) {
	case SOURCE_INSTALLED: return s.addons();
	case SOURCE_OFFICIAL: return s.official_addons();
	case SOURCE_COMMUNITY: return s.community_addons();
	case SOURCE_STREMIO_ADDONS_NET: return s.stremio_addons_net();
	}
	return s.addons();
}

void AddonsScreen::set_source_mode(SourceMode mode) {
	source_mode_ = mode;
	source_dropdown_sel_ = (int)mode;
	if (!chips_.empty()) {
		chips_[0].label = "Source: " + source_short_label(mode) + " \xE2\x96\xBE";
	}
	selected_ = 0;
	scroll_ = 0;
	Stremio &s = stremio();
	if (mode == SOURCE_OFFICIAL) s.fetch_official_addons();
	else if (mode == SOURCE_COMMUNITY) s.fetch_community_addons();
	else if (mode == SOURCE_STREMIO_ADDONS_NET) s.fetch_stremio_addons_net();
	rebuild_rows();
}

void AddonsScreen::rebuild_rows() {
	Stremio &s = stremio();
	const bool kids = profiles::kids_mode();
	const std::vector<Addon> &source = current_source_list();
	std::vector<Row> next;
	for (const Addon &a : source) {
		if (kids && !content_filter::is_kids_safe_addon(a)) continue;
		if (addon_has_resource(a, active_filter_)) {
			next.push_back(Row{ a, s.is_addon_installed(a), 0.0f });
		}
	}
	for (size_t i = 0; i < next.size() && i < rows_.size(); i++) {
		next[i].focus = rows_[i].focus;
	}
	rows_.swap(next);
	if (rows_.empty()) {
		selected_ = 0;
		scroll_ = 0;
	} else {
		selected_ = std::clamp(selected_, 0, (int)rows_.size() - 1);
	}
}

void AddonsScreen::sync_account() {
	stremio().refresh();
	stremio().fetch_official_addons();
	stremio().fetch_community_addons();
	stremio().fetch_stremio_addons_net();
	bar_.show_toast("Syncing add-ons & catalogs\xE2\x80\xA6");
}

void AddonsScreen::open_options_modal() {
	if (rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) return;
	options_modal_open_ = true;
	options_selected_ = 0;
}

void AddonsScreen::close_options_modal() {
	options_modal_open_ = false;
	options_selected_ = 0;
}

void AddonsScreen::open_delete_confirm() {
	confirm_modal_open_ = true;
	confirm_selected_ = 0; // Default to Cancel for accidental press protection
}

void AddonsScreen::close_delete_confirm() {
	confirm_modal_open_ = false;
	confirm_selected_ = 0;
}

void AddonsScreen::execute_delete_addon() {
	if (rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) return;
	const Row &row = rows_[selected_];
	if (row.addon.is_protected || row.addon.id == "com.linvo.cinemeta") {
		bar_.show_toast(row.addon.name + " is a protected core add-on and cannot be removed");
		close_delete_confirm();
		close_options_modal();
		return;
	}
	std::weak_ptr<int> alive = alive_;
	const Addon addon = row.addon;
	const std::string name = row.addon.name;
	close_delete_confirm();
	close_options_modal();
	if (alive.expired()) return;
	stremio().uninstall_addon(addon, [this, alive, name](bool, const std::string &msg) {
		if (alive.expired()) return;
		rebuild_rows();
		bar_.show_toast(msg.empty() ? ("Deleted " + name) : msg);
	});
}

void AddonsScreen::install_current_addon() {
	if (rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) return;
	const Addon addon = rows_[selected_].addon;
	std::weak_ptr<int> alive = alive_;
	close_options_modal();
	if (alive.expired()) return;
	bar_.show_toast("Installing " + addon.name + "\xE2\x80\xA6");
	stremio().install_addon(addon, [this, alive](bool, const std::string &msg) {
		if (alive.expired()) return;
		rebuild_rows();
		if (!msg.empty()) bar_.show_toast(msg);
	});
}

void AddonsScreen::update(double dt, uint32_t pressed) {
	// 1. Follow-up confirmation modal has highest input priority
	if (confirm_modal_open_) {
		if (pressed & platform::BUTTON_BACK) {
			close_delete_confirm();
			return;
		}
		if (pressed & (platform::BUTTON_LEFT | platform::BUTTON_UP)) {
			confirm_selected_ = 0; // Cancel
		}
		if (pressed & (platform::BUTTON_RIGHT | platform::BUTTON_DOWN)) {
			confirm_selected_ = 1; // Delete Add-on
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (confirm_selected_ == 1) {
				execute_delete_addon();
			} else {
				close_delete_confirm();
			}
			return;
		}
		return;
	}

	// 2. Options pop-up modal
	if (options_modal_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_OPTIONS)) {
			close_options_modal();
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			options_selected_ = (options_selected_ - 1 + 3) % 3;
		}
		if (pressed & platform::BUTTON_DOWN) {
			options_selected_ = (options_selected_ + 1) % 3;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			if (rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) {
				close_options_modal();
				return;
			}
			const Row &row = rows_[selected_];
			if (options_selected_ == 0) {
				// View Details & Summary
				std::string info = row.addon.name + " v" + row.addon.version;
				if (!row.addon.description.empty()) info += " \xC2\xB7 " + row.addon.description;
				bar_.show_toast(info);
				close_options_modal();
			} else if (options_selected_ == 1) {
				// Uninstall if installed, or Install if not installed
				if (row.installed) {
					if (row.addon.is_protected || row.addon.id == "com.linvo.cinemeta") {
						bar_.show_toast(row.addon.name + " is a protected core add-on and cannot be removed");
						close_options_modal();
					} else {
						open_delete_confirm();
					}
				} else {
					install_current_addon();
				}
			} else {
				// Cancel
				close_options_modal();
			}
			return;
		}
		return;
	}

	// 3. Source selector dropdown menu (Installed / Official / Community / STREMIO-ADDONS.NET)
	if (source_dropdown_open_) {
		if (pressed & (platform::BUTTON_BACK | platform::BUTTON_SQUARE)) {
			source_dropdown_open_ = false;
			return;
		}
		if (pressed & platform::BUTTON_UP) {
			source_dropdown_sel_ = (source_dropdown_sel_ - 1 + 4) % 4;
		}
		if (pressed & platform::BUTTON_DOWN) {
			source_dropdown_sel_ = (source_dropdown_sel_ + 1) % 4;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			source_dropdown_open_ = false;
			set_source_mode((SourceMode)source_dropdown_sel_);
			bar_.show_toast("Showing " + source_header_title(source_mode_));
			return;
		}
		return;
	}

	if (bar_.handle_shoulders(pressed, fonts_, navigator_)) return;

	Stremio &s = stremio();
	if (s.addons_rev != seen_addons_rev_ || s.community_addons_rev != seen_community_rev_ ||
			profiles::revision() != seen_profile_rev_) {
		seen_addons_rev_ = s.addons_rev;
		seen_community_rev_ = s.community_addons_rev;
		seen_profile_rev_ = profiles::revision();
		rebuild_rows();
	}

	if (pressed & platform::BUTTON_TRIANGLE) {
		sync_account();
	}

	// Square opens the 4-source dropdown selector (or cycles when held/pressed)
	if (pressed & platform::BUTTON_SQUARE) {
		source_dropdown_sel_ = (int)source_mode_;
		source_dropdown_open_ = true;
		zone_ = ZONE_CHIPS;
		chip_focus_ = 0;
		return;
	}

	if (zone_ == ZONE_BAR) {
		if (bar_.handle_focused(pressed, fonts_, navigator_)) return;
		if (pressed & platform::BUTTON_UP) {
			zone_ = rows_.empty() ? ZONE_CHIPS : ZONE_LIST;
		}
	} else if (zone_ == ZONE_CHIPS) {
		if (pressed & platform::BUTTON_LEFT) chip_focus_ = std::max(0, chip_focus_ - 1);
		if (pressed & platform::BUTTON_RIGHT) chip_focus_ = std::min((int)chips_.size() - 1, chip_focus_ + 1);
		if (pressed & platform::BUTTON_DOWN) {
			zone_ = rows_.empty() ? ZONE_BAR : ZONE_LIST;
		}
		if (pressed & platform::BUTTON_ACCEPT) {
			const Chip &c = chips_[chip_focus_];
			if (c.id == "source") {
				source_dropdown_sel_ = (int)source_mode_;
				source_dropdown_open_ = true;
			} else if (c.id == "sync") {
				sync_account();
			} else if (active_filter_ != c.id) {
				active_filter_ = c.id;
				selected_ = 0;
				scroll_ = 0;
				rebuild_rows();
			}
		}
	} else if (zone_ == ZONE_LIST) {
		if (pressed & platform::BUTTON_UP) {
			if (selected_ > 0) {
				selected_--;
			} else {
				zone_ = ZONE_CHIPS;
			}
		}
		if (pressed & platform::BUTTON_DOWN) {
			if (selected_ + 1 < (int)rows_.size()) {
				selected_++;
			} else {
				zone_ = ZONE_BAR;
			}
		}
		if (pressed & platform::BUTTON_LEFT) {
			zone_ = ZONE_CHIPS;
		}
		// Controller OPTIONS button opens pop-up menu
		if (pressed & platform::BUTTON_OPTIONS) {
			open_options_modal();
		} else if (pressed & platform::BUTTON_ACCEPT) {
			// Cross on installed opens options modal; on uninstalled installs
			if (selected_ >= 0 && selected_ < (int)rows_.size()) {
				if (rows_[selected_].installed) {
					open_options_modal();
				} else {
					install_current_addon();
				}
			}
		}
	}

	for (int i = 0; i < (int)chips_.size(); i++) {
		const float t = (zone_ == ZONE_CHIPS && i == chip_focus_) ? 1.0f : 0.0f;
		chips_[i].focus = ui::approach(chips_[i].focus, t, dt);
	}
	for (int i = 0; i < (int)rows_.size(); i++) {
		const float t = (zone_ == ZONE_LIST && i == selected_) ? 1.0f : 0.0f;
		rows_[i].focus = ui::approach(rows_[i].focus, t, dt);
	}

	const float list_top = S(202);
	const float list_h = tabs::CONTENT_BOTTOM - list_top;
	const float row_h = S(92), row_gap = S(12);
	if (!rows_.empty()) {
		scroll_ = ui::follow(scroll_, selected_ * (row_h + row_gap), row_h, list_h, dt);
	}
	bar_.update(dt, zone_ == ZONE_BAR);
}

void AddonsScreen::draw_source_dropdown(Renderer &r, float x, float y) {
	if (!source_dropdown_open_) return;

	r.rect(0, 0, W, H, rgb(0x000000, 0.45f));

	Stremio &s = stremio();
	struct Item {
		SourceMode mode;
		std::string title;
		std::string sub;
		size_t count;
	};
	const bool kids = profiles::kids_mode();
	const Item items[4] = {
		{ SOURCE_INSTALLED, "Installed", "Add-ons active in your Stremio account", count_visible_addons(s.addons(), kids) },
		{ SOURCE_OFFICIAL, "Official", "Official Stremio core & catalog add-ons", count_visible_addons(s.official_addons(), kids) },
		{ SOURCE_COMMUNITY, "Community", "Curated & community Stremio add-ons", count_visible_addons(s.community_addons(), kids) },
		{ SOURCE_STREMIO_ADDONS_NET, "STREMIO-ADDONS.NET", "Live popular directory from stremio-addons.net", count_visible_addons(s.stremio_addons_net(), kids) },
	};

	const float dw = S(520);
	const float item_h = S(68), gap = S(8), pad = S(16);
	const float dh = pad * 2 + 4 * item_h + 3 * gap;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, x, y, dw, dh, R, theme::BASE_200, 0.97f, theme::PRIMARY);

	for (int i = 0; i < 4; i++) {
		const float iy = y + pad + i * (item_h + gap);
		const bool focused = (i == source_dropdown_sel_);
		const bool current = (items[i].mode == source_mode_);

		ui::begin_focus(r, x + pad, iy, dw - 2 * pad, item_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f, 1.02f, theme::PRIMARY);
		r.rounded_rect(x + pad, iy, dw - 2 * pad, item_h, theme::RADIUS_FIELD,
				focused ? theme::PRIMARY : (current ? mix(theme::BASE_300, theme::PRIMARY, 0.22f) : theme::BASE_300));

		const Color fg = focused ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT;
		const Color sub_fg = focused ? theme::PRIMARY_CONTENT.with_alpha(0.82f) : theme::BASE_CONTENT_MUTED;

		std::string title_line = items[i].title;
		if (current) title_line = "\xE2\x9C\x93 " + title_line;
		r.text(fonts_.card_title, title_line, x + pad + S(20), iy + S(29), fg);
		r.text(fonts_.small, items[i].sub, x + pad + S(20), iy + S(54), sub_fg);

		const std::string cnt_lbl = std::to_string(items[i].count);
		const float bw = ui::badge_width(fonts_.small, cnt_lbl);
		ui::badge(r, fonts_.small, cnt_lbl, x + dw - pad - bw - S(16),
				iy + (item_h - ui::badge_height(fonts_.small)) / 2,
				focused ? theme::BASE_100.with_alpha(0.28f) : theme::BASE_200,
				fg);

		ui::end_focus(r, x + pad, iy, dw - 2 * pad, item_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f);
	}
}

void AddonsScreen::draw_options_modal(Renderer &r) {
	if (!options_modal_open_ || rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) return;
	const Row &row = rows_[selected_];
	const Addon &a = row.addon;

	// Dark overlay backdrop
	r.rect(0, 0, W, H, rgb(0x000000, 0.65f));

	const float modal_w = S(680), modal_h = S(360);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.97f, theme::PRIMARY);

	// Header
	r.text(fonts_.section, a.name, mx + S(36), my + S(52), theme::BASE_CONTENT);
	r.text(fonts_.small, "Version " + (a.version.empty() ? "1.0.0" : a.version) + " \xC2\xB7 " + (row.installed ? "Installed" : source_short_label(source_mode_)), mx + S(36), my + S(84), theme::BASE_CONTENT_MUTED);

	const char *opt_labels[3] = {
		"View Details & Capabilities",
		row.installed ? "Delete / Uninstall Add-on" : "Install Add-on",
		"Cancel"
	};

	const float btn_y_start = my + S(116);
	const float btn_h = S(58), btn_gap = S(12);

	for (int i = 0; i < 3; i++) {
		const float by = btn_y_start + i * (btn_h + btn_gap);
		const bool focused = (i == options_selected_);
		const bool is_danger = (i == 1 && row.installed);
		const Color tone = is_danger ? theme::ERROR : theme::PRIMARY;

		ui::begin_focus(r, mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f, 1.02f, tone);
		r.rounded_rect(mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, is_danger ? mix(theme::BASE_300, theme::ERROR, 0.25f) : theme::BASE_300);
		r.text(fonts_.body, opt_labels[i], mx + S(60), by + btn_h / 2 + S(7), is_danger ? theme::ERROR : theme::BASE_CONTENT);
		ui::end_focus(r, mx + S(36), by, modal_w - S(72), btn_h, theme::RADIUS_FIELD, focused ? 1.0f : 0.0f);
	}

	ui::hints(r, fonts_.small, { { "\xC3\x97", "Select" }, { "\xE2\x97\x8B", "Cancel" } }, mx + S(36), my + modal_h - S(18));
}

void AddonsScreen::draw_confirm_modal(Renderer &r) {
	if (!confirm_modal_open_ || rows_.empty() || selected_ < 0 || selected_ >= (int)rows_.size()) return;
	const Row &row = rows_[selected_];

	// Dim backdrop
	r.rect(0, 0, W, H, rgb(0x000000, 0.75f));

	const float modal_w = S(720), modal_h = S(340);
	const float mx = (W - modal_w) / 2, my = (H - modal_h) / 2;
	const float R = theme::RADIUS_BOX;

	ui::glass_panel(r, mx, my, modal_w, modal_h, R, theme::BASE_200, 0.98f, theme::ERROR);

	// Title
	r.text(fonts_.page_header, "Delete Add-on?", mx + S(40), my + S(62), theme::ERROR);

	// Message
	const std::string line1 = "Are you sure you want to delete \"" + row.addon.name + "\"?";
	const std::string line2 = "This will remove its catalogs and streams from your library.";
	r.text(fonts_.body, fonts_.body.ellipsize(line1, modal_w - S(80)), mx + S(40), my + S(110), theme::BASE_CONTENT);
	r.text(fonts_.small, line2, mx + S(40), my + S(142), theme::BASE_CONTENT_MUTED);

	// Buttons: Cancel (0) and Delete Add-on (1)
	const float bw = (modal_w - S(100)) / 2;
	const float bh = S(60);
	const float by = my + modal_h - S(110);

	// Button 0: Cancel
	const float bx0 = mx + S(40);
	ui::begin_focus(r, bx0, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 0 ? 1.0f : 0.0f, 1.04f, theme::PRIMARY);
	r.rounded_rect(bx0, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 0 ? theme::PRIMARY : theme::BASE_300);
	const float cw = fonts_.body.measure("Cancel");
	r.text(fonts_.body, "Cancel", bx0 + (bw - cw) / 2, by + bh / 2 + S(7), confirm_selected_ == 0 ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT);
	ui::end_focus(r, bx0, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 0 ? 1.0f : 0.0f);

	// Button 1: Delete Add-on (Warning/Error)
	const float bx1 = bx0 + bw + S(20);
	ui::begin_focus(r, bx1, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 1 ? 1.0f : 0.0f, 1.04f, theme::ERROR);
	r.rounded_rect(bx1, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 1 ? theme::ERROR : mix(theme::BASE_300, theme::ERROR, 0.3f));
	const float dw = fonts_.body.measure("Delete Add-on");
	r.text(fonts_.body, "Delete Add-on", bx1 + (bw - dw) / 2, by + bh / 2 + S(7), confirm_selected_ == 1 ? theme::BASE_100 : theme::ERROR);
	ui::end_focus(r, bx1, by, bw, bh, theme::RADIUS_FIELD, confirm_selected_ == 1 ? 1.0f : 0.0f);

	ui::hints(r, fonts_.small, { { "\xE2\x97\x80 \xE2\x96\xB6", "Choose" }, { "\xC3\x97", "Confirm" }, { "\xE2\x97\x8B", "Back / Keep Add-on" } }, mx + S(40), my + modal_h - S(18));
}

void AddonsScreen::draw(Renderer &r) {
	Stremio &s = stremio();
	const float header_y = S(92);
	const float chip_y = S(122), chip_h = S(50), chip_gap = S(10);
	const float list_top = S(202);
	const float bottom = tabs::CONTENT_BOTTOM;

	auto draw_header_and_chips = [&]() {
		const std::string header_title = source_header_title(source_mode_);
		const float title_max_w = W - 2 * MARGIN_X - S(360);
		const std::string fit_title = fonts_.page_header.ellipsize(header_title, title_max_w);
		const float title_w = r.text(fonts_.page_header, fit_title, MARGIN_X, header_y, theme::BASE_CONTENT);

		const size_t installed_cnt = count_visible_addons(s.addons(), profiles::kids_mode());
		const std::string count_str = (source_mode_ == SOURCE_INSTALLED)
				? (std::to_string(rows_.size()) + " shown")
				: (std::to_string(rows_.size()) + " available \xC2\xB7 " + std::to_string(installed_cnt) + " installed");
		const float count_available = W - MARGIN_X - (MARGIN_X + title_w + S(20));
		const std::string fit_count = fonts_.small.ellipsize(count_str, std::max(S(80), count_available));
		float bx = MARGIN_X + title_w + S(20);
		const float by = header_y - fonts_.page_header.size() * 0.36f - ui::badge_height(fonts_.small) / 2;
		bx += ui::badge(r, fonts_.small, fit_count, bx, by,
				source_mode_ != SOURCE_INSTALLED ? theme::SECONDARY : theme::BASE_300,
				source_mode_ != SOURCE_INSTALLED ? theme::PRIMARY_CONTENT : theme::BASE_CONTENT) + S(12);
		if (profiles::kids_mode()) {
			ui::draw_kids_badge(r, fonts_.small, profiles::kids_max_age(), bx, by);
		}

		float cx = MARGIN_X;
		for (int i = 0; i < (int)chips_.size(); i++) {
			const Chip &c = chips_[i];
			bool active = false;
			if (c.id == "source") active = true;
			else if (c.id == "sync") active = false;
			else active = (active_filter_ == c.id);

			const float cw = std::max(S(100), ui::chip_width(fonts_.body, c.label));
			ui::chip(r, fonts_.body, c.label, cx, chip_y, cw, chip_h, active, c.focus);
			cx += cw + chip_gap;
		}
	};

	ui::glass_panel(r, MARGIN_X - S(18), S(18), W - 2 * MARGIN_X + S(36), S(166),
			theme::RADIUS_BOX, theme::BASE_200, 0.90f, theme::BASE_300);
	draw_header_and_chips();

	const float row_w = S(1040), row_h = S(92), row_gap = S(12);
	const float list_h = bottom - list_top;
	const float R = theme::RADIUS_FIELD;

	if (rows_.empty()) {
		std::string empty_msg = "No add-ons match the selected filter.";
		if (source_mode_ == SOURCE_STREMIO_ADDONS_NET && s.stremio_addons_net_loading()) {
			empty_msg = "Loading add-ons from stremio-addons.net\xE2\x80\xA6";
		} else if (source_mode_ == SOURCE_OFFICIAL && s.official_addons_loading()) {
			empty_msg = "Loading official Stremio add-ons\xE2\x80\xA6";
		} else if (source_mode_ == SOURCE_COMMUNITY && s.community_addons_loading()) {
			empty_msg = "Loading community add-ons\xE2\x80\xA6";
		}
		r.text(fonts_.body, empty_msg, MARGIN_X, list_top + S(60), theme::BASE_CONTENT_MUTED);
	} else {
		for (int i = 0; i < (int)rows_.size(); i++) {
			const Row &row = rows_[i];
			const float y = list_top + i * (row_h + row_gap) - scroll_;
			if (y + row_h < list_top - S(10) || y > bottom) {
				continue;
			}

			ui::begin_focus(r, MARGIN_X, y, row_w, row_h, R, row.focus, 1.02f, theme::PRIMARY);
			ui::glass_panel(r, MARGIN_X, y, row_w, row_h, R,
					theme::BASE_200, 0.90f, theme::BASE_300);

			// Addon logo / icon
			const float icon_sz = S(60);
			const float icon_x = MARGIN_X + S(16), icon_y = y + (row_h - icon_sz) / 2;
			r.rounded_rect(icon_x, icon_y, icon_sz, icon_sz, S(8), theme::BASE_300);
			if (!row.addon.logo.empty()) {
				const Texture &tex = images::get(row.addon.logo);
				if (tex.valid()) {
					r.image_cover(tex, icon_x, icon_y, icon_sz, icon_sz);
				}
			}

			// Name and Version
			const float text_x = icon_x + icon_sz + S(18);
			std::string name_line = row.addon.name;
			if (!row.addon.version.empty()) {
				name_line += "  v" + row.addon.version;
			}
			r.text(fonts_.card_title, fonts_.card_title.ellipsize(name_line, row_w - S(320)), text_x, y + S(36), theme::BASE_CONTENT);

			// Description
			if (!row.addon.description.empty()) {
				r.text(fonts_.small, fonts_.small.ellipsize(row.addon.description, row_w - S(320)), text_x, y + S(66), theme::BASE_CONTENT_MUTED);
			}

			// Right status badge
			const float right_x = MARGIN_X + row_w - S(20);
			if (row.installed) {
				const std::string lbl = (row.addon.is_protected || row.addon.is_official) ? "Official \xC2\xB7 Installed" : "Installed";
				const Color bg = row.addon.is_protected ? theme::BASE_300 : theme::ACCENT.with_alpha(0.25f);
				const Color fg = row.addon.is_protected ? theme::BASE_CONTENT : theme::ACCENT;
				const float bw = ui::badge_width(fonts_.small, lbl);
				ui::badge(r, fonts_.small, lbl, right_x - bw, y + (row_h - ui::badge_height(fonts_.small)) / 2, bg, fg);
			} else {
				const std::string lbl = "+ Install";
				const float bw = ui::badge_width(fonts_.small, lbl);
				ui::badge(r, fonts_.small, lbl, right_x - bw, y + (row_h - ui::badge_height(fonts_.small)) / 2, theme::PRIMARY.with_alpha(0.2f), theme::PRIMARY);
			}

			ui::end_focus(r, MARGIN_X, y, row_w, row_h, R, row.focus);
		}
	}

	// Right inspector panel
	const float panel_x = MARGIN_X + row_w + S(40);
	const float panel_w = W - panel_x - MARGIN_X;
	const float panel_h = list_h;
	ui::glass_panel(r, panel_x, list_top, panel_w, panel_h, theme::RADIUS_BOX,
			theme::BASE_200, 0.90f, theme::BASE_300);

	if (!rows_.empty() && selected_ >= 0 && selected_ < (int)rows_.size()) {
		const Row &sel_row = rows_[selected_];
		const Addon &sel = sel_row.addon;

		const float ix = panel_x + S(32);
		const float iw = panel_w - S(64);
		float iy = list_top + S(46);

		r.text(fonts_.section, fonts_.section.ellipsize(sel.name, iw), ix, iy, theme::BASE_CONTENT);
		iy += S(32);

		std::string meta_line = "Version " + (sel.version.empty() ? "1.0.0" : sel.version);
		if (sel_row.installed) meta_line += " \xC2\xB7 Installed";
		else meta_line += " \xC2\xB7 " + source_short_label(source_mode_);
		if (sel.is_official) meta_line += " \xC2\xB7 Official";
		if (sel.is_protected) meta_line += " \xC2\xB7 Core Add-on";
		r.text(fonts_.small, meta_line, ix, iy, theme::BASE_CONTENT_MUTED);
		iy += S(36);

		if (!sel.description.empty()) {
			const auto desc_lines = fonts_.body.wrap(sel.description, iw, 4);
			for (const std::string &l : desc_lines) {
				r.text(fonts_.body, l, ix, iy, theme::BASE_CONTENT);
				iy += S(26);
			}
			iy += S(14);
		}

		if (!sel.types.empty()) {
			r.text(fonts_.small, "SUPPORTED CONTENT", ix, iy, theme::BASE_CONTENT_MUTED);
			iy += S(12);
			float bx = ix;
			for (const std::string &t : sel.types) {
				const std::string lbl = pretty_word(t);
				const float bw = ui::badge(r, fonts_.small, lbl, bx, iy, theme::BASE_300, theme::BASE_CONTENT);
				bx += bw + S(10);
				if (bx > ix + iw - S(80)) break;
			}
			iy += ui::badge_height(fonts_.small) + S(24);
		}

		if (!sel.catalogs.empty() && iy + S(60) < list_top + panel_h - S(110)) {
			const bool kids = profiles::kids_mode();
			std::vector<const Catalog *> shown_cats;
			shown_cats.reserve(sel.catalogs.size());
			for (const Catalog &cat : sel.catalogs) {
				if (kids && (cat.type == "tv" || cat.type == "channel" || !content_filter::is_kids_safe_catalog_name(cat.name))) {
					continue;
				}
				shown_cats.push_back(&cat);
			}
			if (!shown_cats.empty()) {
				r.text(fonts_.small, "CATALOGS (" + std::to_string(shown_cats.size()) + ")", ix, iy, theme::BASE_CONTENT_MUTED);
				iy += S(26);
				for (size_t i = 0; i < shown_cats.size() && i < 3; i++) {
					if (iy > list_top + panel_h - S(110)) break;
					const Catalog &cat = *shown_cats[i];
					std::string line = pretty_word(cat.type) + " \xC2\xB7 " + (cat.name.empty() ? cat.id : cat.name);
					r.text(fonts_.body, fonts_.body.ellipsize(line, iw), ix, iy, theme::BASE_CONTENT);
					iy += S(28);
				}
			}
		}

		// Action banner at the bottom of the inspector panel
		const float action_y = list_top + panel_h - S(96);
		if (sel_row.installed) {
			if (sel.is_protected || sel.id == "com.linvo.cinemeta") {
				ui::badge(r, fonts_.body, "Official Core Add-on (Always Active)", ix, action_y, theme::BASE_300, theme::BASE_CONTENT_MUTED);
			} else {
				ui::badge(r, fonts_.body, "Press OPTIONS for Add-on Options / Delete", ix, action_y, theme::PRIMARY.with_alpha(0.3f), theme::BASE_CONTENT);
			}
		} else {
			ui::badge(r, fonts_.body, "Press \xC3\x97 to Install Add-on", ix, action_y, theme::PRIMARY, theme::PRIMARY_CONTENT);
		}

		if (!sel.transport_url.empty()) {
			const float url_y = list_top + panel_h - S(22);
			const std::string clean_url = urls::for_log(sel.transport_url);
			r.text(fonts_.small, fonts_.small.ellipsize("Manifest: " + clean_url, iw), ix, url_y, theme::BASE_CONTENT_MUTED);
		}

		const std::string x_hint = sel_row.installed ? "Add-on Options" : "Install";
		ui::hints(r, fonts_.small,
				{ { "\xC3\x97", x_hint },
				  { "OPTIONS", "Menu" },
				  { "\xE2\x96\xA1", "Source Menu" },
				  { "\xE2\x96\xB3", "Sync account" } },
				panel_x, list_top - S(18));
	}

	bar_.draw(r, fonts_);

	// Draw dropdown or modals on top if open
	if (source_dropdown_open_) {
		draw_source_dropdown(r, MARGIN_X, chip_y + chip_h + S(8));
	}
	if (options_modal_open_) {
		draw_options_modal(r);
	}
	if (confirm_modal_open_) {
		draw_confirm_modal(r);
	}
}
