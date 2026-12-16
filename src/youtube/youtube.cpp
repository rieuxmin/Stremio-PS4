#include "youtube.h"

#include "../core/json.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>

namespace youtube {

namespace {

constexpr size_t MAX_SEARCH_BODY = 6 * 1024 * 1024;
constexpr size_t MAX_PLAYER_BODY = 4 * 1024 * 1024;
constexpr size_t MAX_RESULTS = 30;
constexpr size_t MAX_TEXT = 512;

const char *WEB_AGENT =
		"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36";
const char *ANDROID_AGENT = "com.google.android.youtube/20.10.38 (Linux; U; Android 11) gzip";
const char *IOS_PRODUCER_AGENT =
		"com.google.ios.youtubeproducer/0.147.945 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)";
const char *WEB_VERSION = "2.20250923.01.00";
const char *ANDROID_VERSION = "20.10.38";
const char *IOS_PRODUCER_VERSION = "0.147.945";

std::string lower(std::string value) {
	for (char &ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return value;
}

bool has_suffix(const std::string &value, const char *suffix) {
	const size_t length = std::char_traits<char>::length(suffix);
	return value.size() > length && value.compare(value.size() - length, length, suffix) == 0;
}

std::string host_of_https_url(const std::string &url) {
	if (url.compare(0, 8, "https://") != 0) return {};
	const size_t start = 8;
	const size_t end = url.find_first_of("/?#", start);
	std::string authority = lower(url.substr(start, end == std::string::npos ? std::string::npos : end - start));
	if (authority.empty() || authority.find('@') != std::string::npos) return {};
	const size_t colon = authority.find(':');
	if (colon != std::string::npos) {
		if (authority.substr(colon) != ":443") return {};
		authority.resize(colon);
	}
	if (authority.empty() || authority.front() == '.' || authority.back() == '.' ||
			authority.find("..") != std::string::npos) return {};
	return authority;
}

std::string read_text(const Json &value) {
	if (value.is_string()) return value.as_string().substr(0, MAX_TEXT);
	if (!value["simpleText"].as_string().empty()) return value["simpleText"].as_string().substr(0, MAX_TEXT);
	if (!value["content"].as_string().empty()) return value["content"].as_string().substr(0, MAX_TEXT);
	std::string out;
	for (const Json &run : value["runs"].elements()) {
		const std::string part = run["text"].as_string();
		if (part.size() > MAX_TEXT - out.size()) {
			out.append(part, 0, MAX_TEXT - out.size());
			break;
		}
		out += part;
	}
	return out;
}

std::string best_thumbnail(const Json &value) {
	std::string best;
	int best_width = -1;
	const Json &images = value.has("sources") ? value["sources"] : value["thumbnails"];
	for (const Json &image : images.elements()) {
		const std::string url = image["url"].as_string();
		if (!allowed_thumbnail_url(url)) continue;
		const int width = static_cast<int>(image["width"].as_int());
		if (width >= best_width) {
			best = url;
			best_width = width;
		}
	}
	return best;
}

std::string lockup_byline(const Json &lockup) {
	const Json &rows = lockup["metadata"]["lockupMetadataViewModel"]["metadata"]["contentMetadataViewModel"]["metadataRows"];
	for (const Json &row : rows.elements()) {
		for (const Json &part : row["metadataParts"].elements()) {
			const std::string text = read_text(part["text"]);
			if (!text.empty()) return text;
		}
	}
	return {};
}

std::string lockup_thumbnail(const Json &lockup, bool playlist) {
	const Json &image = playlist
			? lockup["contentImage"]["collectionThumbnailViewModel"]["primaryThumbnail"]["thumbnailViewModel"]["image"]
			: lockup["contentImage"]["thumbnailViewModel"]["image"];
	return best_thumbnail(image);
}

bool add_video(const Json &renderer, SearchResult &result, std::set<std::string> &seen,
		size_t limit = MAX_RESULTS) {
	const std::string id = renderer["videoId"].as_string();
	const std::string title = read_text(renderer["title"]);
	if (!valid_video_id(id) || title.empty() || seen.count(id) || result.videos.size() >= limit) return false;
	Video video;
	video.id = id;
	video.title = title;
	video.channel = read_text(renderer["ownerText"]);
	if (video.channel.empty()) video.channel = read_text(renderer["shortBylineText"]);
	video.duration = read_text(renderer["lengthText"]);
	video.thumbnail = best_thumbnail(renderer["thumbnail"]);
	result.videos.push_back(std::move(video));
	seen.insert(id);
	return true;
}

bool collect_videos(const Json &value, SearchResult &result, std::set<std::string> &seen,
		size_t &nodes, int depth) {
	if (depth > 64 || ++nodes > 50000) {
		result.truncated = true;
		return false;
	}
	if (value.is_array()) {
		for (const Json &child : value.elements()) {
			collect_videos(child, result, seen, nodes, depth + 1);
			if (nodes > 50000) break;
		}
	} else if (value.is_object()) {
		if (value.has("videoId")) {
			if (result.videos.size() >= MAX_RESULTS && valid_video_id(value["videoId"].as_string()) &&
					!read_text(value["title"]).empty() && !seen.count(value["videoId"].as_string()))
				result.truncated = true;
			else add_video(value, result, seen);
		}
		for (const auto &entry : value.items()) {
			collect_videos(entry.second, result, seen, nodes, depth + 1);
			if (nodes > 50000) break;
		}
	}
	return false;
}

void collect_playlists(const Json &value, PlaylistSearchResult &result, std::set<std::string> &seen,
		size_t &nodes, int depth) {
	if (depth > 64 || ++nodes > 50000) {
		result.truncated = true;
		return;
	}
	if (value.is_array()) {
		for (const Json &child : value.elements()) collect_playlists(child, result, seen, nodes, depth + 1);
	} else if (value.is_object()) {
		if (value.has("lockupViewModel")) {
			const Json &lockup = value["lockupViewModel"];
			if (lockup["contentType"].as_string() == "LOCKUP_CONTENT_TYPE_PLAYLIST") {
				Playlist playlist;
				playlist.id = lockup["contentId"].as_string();
				playlist.title = read_text(lockup["metadata"]["lockupMetadataViewModel"]["title"]);
				playlist.channel = lockup_byline(lockup);
				playlist.thumbnail = lockup_thumbnail(lockup, true);
				if (valid_playlist_id(playlist.id) && !playlist.title.empty() && seen.insert(playlist.id).second) {
					if (result.playlists.size() < MAX_RESULTS) result.playlists.push_back(std::move(playlist));
					else result.truncated = true;
				}
			}
			return;
		}
		if (value.has("playlistRenderer")) {
			const Json &renderer = value["playlistRenderer"];
			Playlist playlist;
			playlist.id = renderer["playlistId"].as_string();
			playlist.title = read_text(renderer["title"]);
			playlist.channel = read_text(renderer["shortBylineText"]);
			playlist.count = read_text(renderer["videoCountText"]);
			if (playlist.count.empty()) playlist.count = renderer["videoCount"].as_string();
			playlist.thumbnail = best_thumbnail(renderer["thumbnail"]);
			if (playlist.thumbnail.empty()) {
				for (const Json &thumb : renderer["thumbnails"].elements()) {
					playlist.thumbnail = best_thumbnail(thumb);
					if (!playlist.thumbnail.empty()) break;
				}
			}
			if (valid_playlist_id(playlist.id) && !playlist.title.empty() && seen.insert(playlist.id).second) {
				if (result.playlists.size() < MAX_RESULTS) result.playlists.push_back(std::move(playlist));
				else result.truncated = true;
			}
			return;
		}
		for (const auto &entry : value.items()) collect_playlists(entry.second, result, seen, nodes, depth + 1);
	}
}

// Search continuation belongs to the primary section list, not nested shelves.
void search_continuation_items(const Json &items, std::string &token, bool &truncated) {
	for (const Json &item : items.elements()) {
		if (!item.has("continuationItemRenderer")) continue;
		const std::string next = item["continuationItemRenderer"]["continuationEndpoint"]
				["continuationCommand"]["token"].as_string();
		if (next.empty() || next.size() > 4096) truncated = true;
		else token = next;
	}
}

void search_continuation(const Json &root, std::string &token, bool &truncated) {
	search_continuation_items(root["contents"]["twoColumnSearchResultsRenderer"]["primaryContents"]
			["sectionListRenderer"]["contents"], token, truncated);
	for (const char *key : {"onResponseReceivedCommands", "onResponseReceivedActions"}) {
		for (const Json &action : root[key].elements()) {
			search_continuation_items(action["appendContinuationItemsAction"]["continuationItems"], token, truncated);
		}
	}
	if (truncated) token.clear();
}

void collect_playlist_videos(const Json &value, SearchResult &result, std::string &continuation,
		size_t &nodes, int depth);

void collect_playlist_items(const Json &items, SearchResult &result, std::string &continuation,
		size_t &nodes, int depth) {
	for (const Json &item : items.elements()) {
		const Json &lockup = item["lockupViewModel"];
		if (lockup["contentType"].as_string() == "LOCKUP_CONTENT_TYPE_VIDEO") {
			Video video;
			video.id = lockup["contentId"].as_string();
			video.title = read_text(lockup["metadata"]["lockupMetadataViewModel"]["title"]);
			video.channel = lockup_byline(lockup);
			video.thumbnail = lockup_thumbnail(lockup, false);
			if (valid_video_id(video.id) && !video.title.empty() && result.videos.size() < MAX_PLAYLIST_RESULTS)
				result.videos.push_back(std::move(video));
			else if (valid_video_id(video.id) && !video.title.empty()) result.truncated = true;
		} else if (item.has("continuationItemViewModel") || item.has("continuationItemRenderer")) {
			std::string token = item["continuationItemViewModel"]["continuationCommand"]["innertubeCommand"]
					["continuationCommand"]["token"].as_string();
			if (token.empty()) token = item["continuationItemRenderer"]["continuationEndpoint"]
					["continuationCommand"]["token"].as_string();
			if (token.size() <= 4096 && !token.empty()) continuation = token;
		} else {
			collect_playlist_videos(item, result, continuation, nodes, depth + 1);
		}
	}
}

void collect_playlist_videos(const Json &value, SearchResult &result, std::string &continuation,
		size_t &nodes, int depth) {
	if (depth > 64 || ++nodes > 50000) return;
	if (value.is_array()) {
		for (const Json &child : value.elements()) collect_playlist_videos(child, result, continuation, nodes, depth + 1);
	} else if (value.is_object()) {
		if (value.has("itemSectionRenderer")) {
			collect_playlist_items(value["itemSectionRenderer"]["contents"], result, continuation, nodes, depth + 1);
			return;
		}
		if (value.has("playlistVideoListRenderer")) {
			collect_playlist_items(value["playlistVideoListRenderer"]["contents"], result, continuation, nodes, depth + 1);
			return;
		}
		if (value.has("playlistVideoRenderer")) {
			// Duplicate videos in a playlist are meaningful, so do not deduplicate across entries.
			std::set<std::string> entry_seen;
			const Json &renderer = value["playlistVideoRenderer"];
			if (renderer["isPlayable"].as_bool(true)) {
				if (result.videos.size() >= MAX_PLAYLIST_RESULTS) result.truncated = true;
				else add_video(renderer, result, entry_seen, MAX_PLAYLIST_RESULTS);
			}
			return;
		}
		for (const auto &entry : value.items()) collect_playlist_videos(entry.second, result, continuation, nodes, depth + 1);
	}
}

Json make_context(const char *client_name, const char *client_version, const char *os_name,
		const char *os_version) {
	Json client = Json::object();
	client.set("clientName", client_name);
	client.set("clientVersion", client_version);
	client.set("hl", "en");
	client.set("gl", "US");
	if (os_name) client.set("osName", os_name);
	if (os_version) client.set("osVersion", os_version);
	// The ANDROID Innertube player client requires the SDK level to match
	// its declared Android OS version. Without it YouTube may return an OK
	// playability status but omit all progressive stream URLs.
	if (os_name && std::string(os_name) == "Android") client.set("androidSdkVersion", 30);
	Json context = Json::object();
	context.set("client", client);
	return context;
}

std::string api_url(const char *endpoint) {
	return std::string("https://www.youtube.com/youtubei/v1/") + endpoint + "?prettyPrint=false";
}

} // namespace

void SearchPagination::complete(const std::string &requested, const std::string &next,
		const std::string &failure, bool page_truncated, size_t count) {
	loading = false;
	error = failure;
	if (!failure.empty() && failure.find("No ") != 0) return;
	error.clear();
	++pages;
	if (!requested.empty()) tokens.insert(requested);
	continuation = next;
	if (page_truncated || (!next.empty() &&
			(count >= MAX_SEARCH_RESULTS || pages >= MAX_SEARCH_PAGES || tokens.count(next)))) {
		continuation.clear();
		truncated = true;
	}
}

bool valid_video_id(const std::string &id) {
	if (id.size() != 11) return false;
	for (unsigned char ch : id) {
		if (!std::isalnum(ch) && ch != '_' && ch != '-') return false;
	}
	return true;
}

bool valid_playlist_id(const std::string &id) {
	if (id.empty() || id.size() > 100) return false;
	for (unsigned char ch : id) {
		if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
				(ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
	}
	return true;
}

std::string playlist_id_from_input(const std::string &input) {
	if (valid_playlist_id(input)) return input;
	if (input.size() > 2048) return {};
	const std::string host = host_of_https_url(input);
	if (host != "youtube.com" && host != "www.youtube.com" && host != "m.youtube.com" &&
			host != "music.youtube.com" && host != "youtu.be") return {};
	const size_t query = input.find('?');
	if (query == std::string::npos) return {};
	const size_t first_fragment = input.find('#');
	if (first_fragment != std::string::npos && first_fragment < query) return {};
	const size_t fragment = input.find('#', query);
	const std::string params = input.substr(query + 1,
			fragment == std::string::npos ? std::string::npos : fragment - query - 1);
	std::string id;
	size_t start = 0;
	while (start <= params.size()) {
		const size_t end = params.find('&', start);
		const std::string param = params.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (param.compare(0, 5, "list=") == 0) {
			if (!id.empty()) return {};
			const std::string value = param.substr(5);
			for (size_t i = 0; i < value.size(); ++i) {
				if (value[i] != '%') {
					id += value[i];
					continue;
				}
				if (i + 2 >= value.size()) return {};
				auto hex = [](unsigned char ch) {
					if (ch >= '0' && ch <= '9') return static_cast<int>(ch - '0');
					if (ch >= 'a' && ch <= 'f') return static_cast<int>(ch - 'a' + 10);
					if (ch >= 'A' && ch <= 'F') return static_cast<int>(ch - 'A' + 10);
					return -1;
				};
				const int high = hex(value[i + 1]), low = hex(value[i + 2]);
				if (high < 0 || low < 0) return {};
				id += static_cast<char>(high * 16 + low);
				i += 2;
			}
			if (!valid_playlist_id(id)) return {};
		}
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return id;
}

bool allowed_thumbnail_url(const std::string &url) {
	if (url.size() > 2048) return false;
	const std::string host = host_of_https_url(url);
	return has_suffix(host, ".ytimg.com") || has_suffix(host, ".ggpht.com");
}

bool allowed_stream_url(const std::string &url) {
	const std::string host = host_of_https_url(url);
	return host == "googlevideo.com" || has_suffix(host, ".googlevideo.com");
}

SearchResult parse_search_response(const std::string &body) {
	SearchResult result;
	if (body.empty() || body.size() > MAX_SEARCH_BODY) {
		result.error = "YouTube search response is empty or too large";
		return result;
	}
	std::string parse_error;
	const Json root = Json::parse(body, &parse_error);
	if (root.is_null() || !root.is_object()) {
		result.error = "YouTube returned an invalid search response";
		return result;
	}
	if (root.has("error")) {
		result.error = "YouTube search is unavailable";
		return result;
	}
	std::set<std::string> seen;
	size_t nodes = 0;
	collect_videos(root, result, seen, nodes, 0);
	search_continuation(root, result.continuation, result.truncated);
	if (result.videos.empty() && result.continuation.empty() && !result.truncated) result.error = "No video results found";
	return result;
}

PlaylistSearchResult parse_playlist_search_response(const std::string &body) {
	PlaylistSearchResult result;
	if (body.empty() || body.size() > MAX_SEARCH_BODY) {
		result.error = "YouTube search response is empty or too large";
		return result;
	}
	std::string error;
	const Json root = Json::parse(body, &error);
	if (!root.is_object() || root.has("error")) {
		result.error = "YouTube playlist search is unavailable";
		return result;
	}
	std::set<std::string> seen;
	size_t nodes = 0;
	collect_playlists(root, result, seen, nodes, 0);
	search_continuation(root, result.continuation, result.truncated);
	if (result.playlists.empty() && result.continuation.empty() && !result.truncated) result.error = "No playlist results found";
	return result;
}

PlaylistPage parse_playlist_page(const std::string &body) {
	PlaylistPage page;
	if (body.empty() || body.size() > MAX_SEARCH_BODY) {
		page.error = "YouTube playlist response is empty or too large";
		return page;
	}
	std::string error;
	const Json root = Json::parse(body, &error);
	if (!root.is_object() || root.has("error")) {
		page.error = "YouTube playlist is unavailable";
		return page;
	}
	SearchResult result;
	size_t nodes = 0;
	const auto &actions = root["onResponseReceivedActions"].elements();
	bool appended = false;
	for (const Json &action : actions) {
		if (action.has("appendContinuationItemsAction")) {
			collect_playlist_items(action["appendContinuationItemsAction"]["continuationItems"], result,
					page.continuation, nodes, 0);
			appended = true;
		}
	}
	if (!appended) collect_playlist_videos(root, result, page.continuation, nodes, 0);
	page.videos = std::move(result.videos);
	page.truncated = result.truncated;
	if (page.videos.empty() && page.continuation.empty())
		page.error = "No playable entries found; playlist may be private or unavailable";
	return page;
}

SearchResult parse_playlist_response(const std::string &body) {
	PlaylistPage page = parse_playlist_page(body);
	SearchResult result;
	result.videos = std::move(page.videos);
	result.error = std::move(page.error);
	result.truncated = page.truncated || !page.continuation.empty();
	return result;
}

ResolvedStream parse_player_response(const std::string &body, const std::string &video_id, PlayerClient client) {
	ResolvedStream result;
	if (!valid_video_id(video_id)) {
		result.error = "Invalid YouTube video ID";
		return result;
	}
	if (body.empty() || body.size() > MAX_PLAYER_BODY) {
		result.error = "YouTube playback response is empty or too large";
		return result;
	}
	std::string parse_error;
	const Json root = Json::parse(body, &parse_error);
	if (root.is_null() || !root.is_object()) {
		result.error = "YouTube returned an invalid playback response";
		return result;
	}
	const Json &status = root["playabilityStatus"];
	if (status["status"].as_string() != "OK") {
		result.error = read_text(status["reason"]);
		if (result.error.empty()) result.error = "This video is unavailable anonymously";
		return result;
	}
	const Json &details = root["videoDetails"];
	result.title = details["title"].as_string();
	if (details["isLive"].as_bool() || details["isUpcoming"].as_bool()) {
		result.error = "Live streams are not supported";
		return result;
	}
	int best_height = -1;
	if (client == PlayerClient::IosProducer) {
		bool default_audio = false;
		for (const Json &format : root["streamingData"]["adaptiveFormats"].elements()) {
			const std::string mime = lower(format["mimeType"].as_string());
			const std::string url = format["url"].as_string();
			if (!allowed_stream_url(url)) continue;
			const int itag = static_cast<int>(format["itag"].as_int());
			const int height = static_cast<int>(format["height"].as_int());
			const int fps = static_cast<int>(format["fps"].as_int());
			if ((itag == 160 || itag == 133 || itag == 134 || itag == 135 || itag == 136) &&
					mime.find("video/mp4") == 0 && mime.find("avc1") != std::string::npos &&
					height > 0 && height <= 720 && fps <= 30 && height > best_height) {
				result.url = url;
				best_height = height;
			}
			const bool is_default = format["audioTrack"]["audioIsDefault"].as_bool();
			if (itag == 140 && mime.find("audio/mp4") == 0 && mime.find("mp4a.40.2") != std::string::npos &&
					!format["isDrc"].as_bool() && (result.audio_url.empty() || (is_default && !default_audio))) {
				result.audio_url = url;
				default_audio = is_default;
			}
		}
		if (!result.url.empty() && !result.audio_url.empty()) {
			result.user_agent = IOS_PRODUCER_AGENT;
			return result;
		}
		result.url.clear();
		result.audio_url.clear();
		result.error = "No supported separate H.264/AAC streams are available for this video";
		return result;
	}
	for (const Json &format : root["streamingData"]["formats"].elements()) {
		const std::string mime = lower(format["mimeType"].as_string());
		const std::string url = format["url"].as_string();
		const int height = static_cast<int>(format["height"].as_int());
		if (mime.find("video/mp4") == std::string::npos || mime.find("avc1") == std::string::npos ||
				mime.find("mp4a") == std::string::npos || !allowed_stream_url(url) ||
				height <= 0 || height > 720) continue;
		if (height > best_height) {
			result.url = url;
			best_height = height;
		}
	}
	if (result.url.empty()) {
		result.error = "No supported direct H.264/AAC stream is available for this video";
		return result;
	}
	result.user_agent = ANDROID_AGENT;
	return result;
}

bool make_search_request(const std::string &query, http::Request &request) {
	if (query.empty() || query.size() > 100) return false;
	Json body = Json::object();
	body.set("context", make_context("WEB", WEB_VERSION, nullptr, nullptr));
	body.set("query", query);
	request = http::Request();
	request.method = "POST";
	request.url = api_url("search");
	request.headers = {"Content-Type: application/json", std::string("User-Agent: ") + WEB_AGENT,
			"X-YouTube-Client-Name: 1", std::string("X-YouTube-Client-Version: ") + WEB_VERSION,
			"Origin: https://www.youtube.com"};
	request.body = body.dump();
	request.max_body = MAX_SEARCH_BODY;
	request.timeout_sec = 20;
	return true;
}

bool make_playlist_search_request(const std::string &query, http::Request &request) {
	if (!make_search_request(query, request)) return false;
	Json body = Json::parse(request.body);
	body.set("params", "EgIQAw%3D%3D");
	request.body = body.dump();
	return true;
}

bool make_video_search_request(const std::string &query, bool popular, http::Request &request) {
	if (!make_search_request(query, request)) return false;
	Json body = Json::parse(request.body);
	body.set("params", popular ? "CAMSAhAB" : "EgIQAQ%3D%3D");
	request.body = body.dump();
	return true;
}

bool make_search_continuation_request(const std::string &token, http::Request &request) {
	if (token.empty() || token.size() > 4096 || !make_search_request("search", request)) return false;
	Json body = Json::object();
	body.set("context", make_context("WEB", WEB_VERSION, nullptr, nullptr));
	body.set("continuation", token);
	request.body = body.dump();
	return true;
}

bool make_playlist_request(const std::string &playlist_id, http::Request &request) {
	if (!valid_playlist_id(playlist_id)) return false;
	if (!make_search_request("playlist", request)) return false;
	request.url = api_url("browse");
	Json body = Json::object();
	body.set("context", make_context("WEB", WEB_VERSION, nullptr, nullptr));
	body.set("browseId", "VL" + playlist_id);
	request.body = body.dump();
	return true;
}

bool make_playlist_continuation_request(const std::string &token, http::Request &request) {
	if (token.empty() || token.size() > 4096 || !make_playlist_request("PL", request)) return false;
	Json body = Json::object();
	body.set("context", make_context("WEB", WEB_VERSION, nullptr, nullptr));
	body.set("continuation", token);
	request.body = body.dump();
	return true;
}

bool make_player_request(const std::string &video_id, http::Request &request, PlayerClient client) {
	if (!valid_video_id(video_id)) return false;
	Json body = Json::object();
	const bool producer = client == PlayerClient::IosProducer;
	Json context = make_context(producer ? "IOS_PRODUCER" : "ANDROID",
			producer ? IOS_PRODUCER_VERSION : ANDROID_VERSION, producer ? "iPhone" : "Android",
			producer ? "18.3.2.22D82" : "11");
	if (producer) {
		Json profile = context["client"];
		profile.set("deviceMake", "Apple");
		profile.set("deviceModel", "iPhone16,2");
		profile.set("userAgent", IOS_PRODUCER_AGENT);
		context.set("client", profile);
	}
	body.set("context", context);
	body.set("videoId", video_id);
	request = http::Request();
	request.method = "POST";
	request.url = api_url("player");
	request.headers = {"Content-Type: application/json", std::string("User-Agent: ") + (producer ? IOS_PRODUCER_AGENT : ANDROID_AGENT),
			producer ? "X-YouTube-Client-Name: 92" : "X-YouTube-Client-Name: 3",
			std::string("X-YouTube-Client-Version: ") + (producer ? IOS_PRODUCER_VERSION : ANDROID_VERSION),
			"Origin: https://www.youtube.com"};
	request.body = body.dump();
	request.max_body = MAX_PLAYER_BODY;
	request.timeout_sec = 20;
	return true;
}

} // namespace youtube
