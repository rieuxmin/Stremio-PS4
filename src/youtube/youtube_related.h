#pragma once

#include "youtube.h"

namespace youtube {

bool make_related_request(const std::string &video_id, http::Request &request);
SearchResult parse_related_response(const std::string &body);
void related_async(const std::string &video_id, SearchCallback callback);

} // namespace youtube
