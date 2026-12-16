#include "youtube.h"

#include "../platform/platform.h"

#include <memory>
#include <set>

namespace youtube {

namespace {

template <typename Result, typename Callback, typename Parser>
void send_request(http::Request request, Callback callback, Parser parser) {
	http::send(request,
			[callback](http::Response &response) {
				if (!callback) return;
				if (!response.payload) {
					Result failure;
					failure.error = response.error.empty()
							? "YouTube request failed (HTTP " + std::to_string(response.status) + ")"
							: "YouTube request failed: " + response.error;
					callback(std::move(failure));
					return;
				}
				callback(*std::static_pointer_cast<Result>(response.payload));
			},
			[parser](http::Response &response) {
				auto parsed = std::make_shared<Result>();
				if (!response.ok()) {
					parsed->error = response.error.empty()
							? "YouTube request failed (HTTP " + std::to_string(response.status) + ")"
							: "YouTube request failed: " + response.error;
				} else {
					*parsed = parser(response.body);
				}
				response.payload = std::move(parsed);
			});
}

struct PlaylistLoader : std::enable_shared_from_this<PlaylistLoader> {
	SearchCallback callback;
	SearchResult result;
	std::set<std::string> tokens;
	int pages = 0;
	std::function<bool()> active;
	std::function<void(size_t)> progress;

	void send(http::Request request) {
		request.priority = 4;
		auto self = shared_from_this();
		send_request<PlaylistPage, std::function<void(PlaylistPage)>>(std::move(request), [self](PlaylistPage page) {
			if (self->active && !self->active()) return;
			self->pages++;
			if (!page.error.empty()) {
				if (self->result.videos.empty()) self->result.error = std::move(page.error);
				else {
					self->result.truncated = true;
					self->result.error = "Some playlist entries could not be loaded";
				}
				self->finish();
				return;
			}
			for (auto &video : page.videos) {
				if (self->result.videos.size() == MAX_PLAYLIST_RESULTS) {
					self->result.truncated = true;
					break;
				}
				self->result.videos.push_back(std::move(video));
			}
			if (self->progress) self->progress(self->result.videos.size());
			if (self->active && !self->active()) return;
			self->result.truncated = self->result.truncated || page.truncated;
			if (!page.continuation.empty()) {
				http::Request next;
				if (self->result.videos.size() >= MAX_PLAYLIST_RESULTS || self->pages >= 250 ||
						!self->tokens.insert(page.continuation).second ||
						!make_playlist_continuation_request(page.continuation, next)) {
					self->result.truncated = true;
				} else {
					self->send(std::move(next));
					return;
				}
			}
			self->finish();
		}, parse_playlist_page);
	}

	void finish() {
		if (callback) callback(std::move(result));
	}
};

} // namespace

void search_async(const std::string &query, SearchCallback callback) {
	http::Request request;
	if (!make_search_request(query, request)) {
		if (callback) callback(SearchResult{{}, "Enter a search term (100 characters maximum)"});
		return;
	}
	request.priority = 4;
	send_request<SearchResult>(std::move(request), std::move(callback), parse_search_response);
}

void search_videos_async(const std::string &query, bool popular, SearchCallback callback) {
	http::Request request;
	if (!make_video_search_request(query, popular, request)) {
		if (callback) callback(SearchResult{{}, "Enter a search term (100 characters maximum)"});
		return;
	}
	request.priority = 4;
	send_request<SearchResult>(std::move(request), std::move(callback), parse_search_response);
}

void search_playlists_async(const std::string &query, PlaylistSearchCallback callback) {
	http::Request request;
	if (!make_playlist_search_request(query, request)) {
		if (callback) callback(PlaylistSearchResult{{}, "Enter a search term (100 characters maximum)"});
		return;
	}
	request.priority = 4;
	send_request<PlaylistSearchResult>(std::move(request), std::move(callback), parse_playlist_search_response);
}

void search_more_async(const std::string &token, SearchCallback callback) {
	http::Request request;
	if (!make_search_continuation_request(token, request)) {
		if (callback) callback(SearchResult{{}, "Invalid search continuation"});
		return;
	}
	request.priority = 4;
	send_request<SearchResult>(std::move(request), std::move(callback), parse_search_response);
}

void search_more_playlists_async(const std::string &token, PlaylistSearchCallback callback) {
	http::Request request;
	if (!make_search_continuation_request(token, request)) {
		if (callback) callback(PlaylistSearchResult{{}, "Invalid search continuation"});
		return;
	}
	request.priority = 4;
	send_request<PlaylistSearchResult>(std::move(request), std::move(callback), parse_playlist_search_response);
}

void load_playlist_async(const std::string &playlist_id, SearchCallback callback,
		std::function<bool()> active, std::function<void(size_t)> progress) {
	if (active && !active()) return;
	http::Request request;
	if (!make_playlist_request(playlist_id, request)) {
		if (callback) callback(SearchResult{{}, "Invalid playlist ID"});
		return;
	}
	auto loader = std::make_shared<PlaylistLoader>();
	loader->callback = std::move(callback);
	loader->active = std::move(active);
	loader->progress = std::move(progress);
	loader->send(std::move(request));
}

void resolve_async(const std::string &video_id, ResolveCallback callback) {
	http::Request request;
	if (!make_player_request(video_id, request, PlayerClient::IosProducer)) {
		if (callback) callback(ResolvedStream{"", "", "", "Invalid YouTube video ID"});
		return;
	}
	request.priority = 5;
	send_request<ResolvedStream, ResolveCallback>(std::move(request),
			[video_id, callback](ResolvedStream result) {
				if (!result.url.empty()) {
					if (callback) callback(std::move(result));
					return;
				}
				http::Request fallback;
				make_player_request(video_id, fallback, PlayerClient::Android);
				fallback.priority = 5;
				send_request<ResolvedStream, ResolveCallback>(std::move(fallback),
						[callback, result](ResolvedStream alternative) {
							if (!callback) return;
							if (!alternative.url.empty()) callback(std::move(alternative));
							else if (!alternative.error.empty()) callback(std::move(alternative));
							else callback(result);
						},
						[video_id](const std::string &body) {
							return parse_player_response(body, video_id, PlayerClient::Android);
						});
			},
			[video_id](const std::string &body) {
				return parse_player_response(body, video_id, PlayerClient::IosProducer);
			});
}

} // namespace youtube
