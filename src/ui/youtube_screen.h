#pragma once

#include "../youtube/youtube.h"
#include "card.h"
#include "screen.h"
#include "tab_bar.h"
#include "youtube_shortcuts.h"

#include <memory>
#include <string>
#include <vector>
#include <cstdint>

class YouTubeScreen : public Screen {
public:
	YouTubeScreen(Fonts &fonts, Navigator &nav);
	~YouTubeScreen() override = default;
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	enum Area { KEYBOARD, RESULTS, BAR };
	using SearchMode = youtube_ui::SearchMode;
	struct Key {
		std::string label, text;
		int col = 0, row = 0, span = 1;
		float focus = 0;
	};

	void build_keys();
	int key_at(int col, int row) const;
	void press_key(const Key &key);
	void move_keyboard(int dx, int dy);
	void move_results(int dx, int dy);
	void begin_search();
	void load_search_page(bool playlists, bool first);
	void finish_search_page(bool playlists, const std::string &requested,
			const std::string &continuation, const std::string &error, bool truncated);
	void update_search_status();
	void begin_playlist(const std::string &id, const std::string &title);
	void begin_playback();
	void invalidate_requests();

	Fonts &fonts_;
	Navigator &nav_;
	tabs::TabBar bar_{tabs::YOUTUBE};
	std::vector<Key> keys_;
	std::vector<youtube::Video> videos_;
	std::vector<youtube::Playlist> playlists_;
	std::vector<youtube::Video> saved_search_videos_;
	struct SearchCard { bool playlist; size_t index; };
	std::vector<SearchCard> search_cards_;
	youtube::SearchPagination video_paging_, playlist_paging_;
	std::vector<float> card_focus_;
	std::string query_, status_;
	Area area_ = KEYBOARD;
	int key_ = 0;
	int selected_ = 0;
	int saved_search_selection_ = 0;
	float result_scroll_ = 0;
	float header_hidden_ = 0;
	double cursor_time_ = 0;
	bool loading_ = false;
	bool resolving_ = false;
	bool uppercase_ = false;
	bool playlist_open_ = false;
	SearchMode mode_ = SearchMode::VIDEOS;
	std::string playlist_title_;
	uint64_t request_generation_ = 0;
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};
