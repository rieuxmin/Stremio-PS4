// Anonymous YouTube search and direct on-demand playback.
#pragma once

#include "../net/http.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace youtube {

constexpr size_t MAX_PLAYLIST_RESULTS = 5000;
constexpr size_t MAX_SEARCH_RESULTS = 200;
constexpr size_t MAX_SEARCH_PAGES = 20;

struct SearchPagination {
	std::string continuation, error;
	std::set<std::string> tokens, ids;
	size_t pages = 0;
	bool loading = false, truncated = false;
	void complete(const std::string &requested, const std::string &next,
			const std::string &failure, bool page_truncated, size_t count);
};

struct Video {
	std::string id;
	std::string title;
	std::string channel;
	std::string duration;
	std::string thumbnail;
};

struct SearchResult {
	std::vector<Video> videos;
	std::string error;
	bool truncated = false;
	std::string continuation;
};

struct PlaylistPage {
	std::vector<Video> videos;
	std::string continuation;
	std::string error;
	bool truncated = false;
};

struct Playlist {
	std::string id;
	std::string title;
	std::string channel;
	std::string count;
	std::string thumbnail;
};

struct PlaylistSearchResult {
	std::vector<Playlist> playlists;
	std::string error;
	std::string continuation;
	bool truncated = false;
};

struct ResolvedStream {
	std::string url;
	std::string title;
	std::string user_agent;
	std::string error;
	std::string audio_url;
};

enum class PlayerClient { Android, IosProducer };

bool valid_video_id(const std::string &id);
bool valid_playlist_id(const std::string &id);
std::string playlist_id_from_input(const std::string &input);
bool allowed_thumbnail_url(const std::string &url);
bool allowed_stream_url(const std::string &url);

SearchResult parse_search_response(const std::string &body);
PlaylistSearchResult parse_playlist_search_response(const std::string &body);
SearchResult parse_playlist_response(const std::string &body);
PlaylistPage parse_playlist_page(const std::string &body);
ResolvedStream parse_player_response(const std::string &body, const std::string &video_id,
		PlayerClient client = PlayerClient::Android);
bool make_search_request(const std::string &query, http::Request &request);
bool make_video_search_request(const std::string &query, bool popular, http::Request &request);
bool make_playlist_search_request(const std::string &query, http::Request &request);
bool make_search_continuation_request(const std::string &token, http::Request &request);
bool make_playlist_request(const std::string &playlist_id, http::Request &request);
bool make_playlist_continuation_request(const std::string &token, http::Request &request);
bool make_player_request(const std::string &video_id, http::Request &request,
		PlayerClient client = PlayerClient::Android);

using SearchCallback = std::function<void(SearchResult)>;
using PlaylistSearchCallback = std::function<void(PlaylistSearchResult)>;
using ResolveCallback = std::function<void(ResolvedStream)>;

void search_async(const std::string &query, SearchCallback callback);
void search_videos_async(const std::string &query, bool popular, SearchCallback callback);
void search_playlists_async(const std::string &query, PlaylistSearchCallback callback);
void search_more_async(const std::string &token, SearchCallback callback);
void search_more_playlists_async(const std::string &token, PlaylistSearchCallback callback);
void load_playlist_async(const std::string &playlist_id, SearchCallback callback,
		std::function<bool()> active = {}, std::function<void(size_t)> progress = {});
void resolve_async(const std::string &video_id, ResolveCallback callback);

} // namespace youtube
