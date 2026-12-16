#include "youtube_related.h"

#include "../core/json.h"

#include <memory>
#include <set>

namespace youtube {

bool make_related_request(const std::string &video_id, http::Request &request) {
	if (!valid_video_id(video_id) || !make_search_request(video_id, request)) return false;
	const Json search_body = Json::parse(request.body);
	Json body = Json::object();
	body.set("context", search_body["context"]);
	body.set("videoId", video_id);
	request.body = body.dump();
	request.url = "https://www.youtube.com/youtubei/v1/next?prettyPrint=false";
	request.priority = 1;
	return true;
}

SearchResult parse_related_response(const std::string &body) {
	SearchResult result;
	if (body.empty() || body.size() > 6 * 1024 * 1024) {
		result.error = "Related videos response is empty or too large";
		return result;
	}
	std::string error;
	const Json root = Json::parse(body, &error);
	if (!root.is_object()) {
		result.error = "Invalid related videos response";
		return result;
	}
	const Json &items = root["contents"]["twoColumnWatchNextResults"]["secondaryResults"]["secondaryResults"]["results"];
	if (!items.is_array()) {
		result.error = "Related videos are unavailable";
		return result;
	}
	std::set<std::string> seen;
	for (const Json &item : items.elements()) {
		if (result.videos.size() >= 30) break;
		Video video;
		const Json &lockup = item["lockupViewModel"];
		if (lockup["contentType"].as_string() == "LOCKUP_CONTENT_TYPE_VIDEO") {
			video.id = lockup["contentId"].as_string();
			const Json &metadata = lockup["metadata"]["lockupMetadataViewModel"];
			video.title = metadata["title"]["content"].as_string().substr(0, 512);
			video.channel = metadata["metadata"]["contentMetadataViewModel"]["metadataRows"][0]
					["metadataParts"][0]["text"]["content"].as_string().substr(0, 512);
			int width = -1;
			for (const Json &image : lockup["contentImage"]["thumbnailViewModel"]["image"]["sources"].elements()) {
				const std::string url = image["url"].as_string();
				const int candidate = static_cast<int>(image["width"].as_int());
				if (allowed_thumbnail_url(url) && candidate > width) {
					video.thumbnail = url;
					width = candidate;
				}
			}
		} else {
			Json wrapper = Json::object();
			wrapper.set("contents", item);
			SearchResult legacy = parse_search_response(wrapper.dump());
			if (!legacy.videos.empty()) video = std::move(legacy.videos.front());
		}
		if (valid_video_id(video.id) && !video.title.empty() && seen.insert(video.id).second) {
			result.videos.push_back(std::move(video));
		}
	}
	if (result.videos.empty()) result.error = "No related videos found";
	return result;
}

void related_async(const std::string &video_id, SearchCallback callback) {
	http::Request request;
	if (!make_related_request(video_id, request)) {
		SearchResult result;
		result.error = "Invalid YouTube video ID";
		if (callback) callback(std::move(result));
		return;
	}
	http::send(request,
			[callback](http::Response &response) {
				if (!callback) return;
				if (!response.payload) {
					SearchResult result;
					result.error = "Related videos request failed";
					callback(std::move(result));
					return;
				}
				callback(*std::static_pointer_cast<SearchResult>(response.payload));
			},
			[](http::Response &response) {
				auto result = std::make_shared<SearchResult>();
				if (response.ok()) *result = parse_related_response(response.body);
				else result->error = response.error.empty()
						? "Related videos request failed (HTTP " + std::to_string(response.status) + ")"
						: "Related videos request failed: " + response.error;
				response.payload = std::move(result);
			});
}

} // namespace youtube
