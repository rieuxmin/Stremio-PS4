// Addons tab: inspect installed Stremio add-ons, browse Official, Community,
// and STREMIO-ADDONS.NET catalogs via a 4-option dropdown menu selector,
// filter by capability (Streams, Catalogs, Subtitles, Meta), and
// install or manage add-ons via controller Options button and confirmation modals.
#pragma once

#include "../core/models.h"
#include "components.h"
#include "screen.h"
#include "tab_bar.h"
#include <memory>
#include <string>
#include <vector>

class AddonsScreen : public Screen {
public:
	enum SourceMode {
		SOURCE_INSTALLED = 0,
		SOURCE_OFFICIAL = 1,
		SOURCE_COMMUNITY = 2,
		SOURCE_STREMIO_ADDONS_NET = 3
	};

	AddonsScreen(Fonts &fonts, Navigator &nav);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum Zone { ZONE_CHIPS, ZONE_LIST, ZONE_BAR };

	struct Chip {
		std::string id;
		std::string label;
		float focus = 0;
	};

	struct Row {
		Addon addon;
		bool installed = false;
		float focus = 0;
	};

	void set_source_mode(SourceMode mode);
	std::string source_short_label(SourceMode mode) const;
	std::string source_header_title(SourceMode mode) const;
	const std::vector<Addon> &current_source_list() const;
	void rebuild_rows();
	void sync_account();
	void open_options_modal();
	void close_options_modal();
	void open_delete_confirm();
	void close_delete_confirm();
	void execute_delete_addon();
	void install_current_addon();
	void draw_source_dropdown(Renderer &r, float x, float y);
	void draw_options_modal(Renderer &r);
	void draw_confirm_modal(Renderer &r);

	Fonts &fonts_;
	Navigator &navigator_;
	tabs::TabBar bar_{ tabs::ADDONS };
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);

	Zone zone_ = ZONE_LIST;
	std::vector<Chip> chips_;
	int chip_focus_ = 0;
	SourceMode source_mode_ = SOURCE_INSTALLED;
	bool source_dropdown_open_ = false;
	int source_dropdown_sel_ = 0;
	std::string active_filter_;
	std::vector<Row> rows_;
	int selected_ = 0;
	float scroll_ = 0;

	// Options pop-up menu modal state
	bool options_modal_open_ = false;
	int options_selected_ = 0; // 0 = View Details, 1 = Uninstall/Install, 2 = Cancel

	// Follow-up delete confirmation prompt modal state
	bool confirm_modal_open_ = false;
	int confirm_selected_ = 0; // 0 = Cancel (safe default), 1 = Delete Add-on

	int seen_addons_rev_ = -1;
	int seen_community_rev_ = -1;
	int seen_profile_rev_ = -1;
};
