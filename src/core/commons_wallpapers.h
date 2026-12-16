#pragma once

#include "json.h"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace commons {

struct Wallpaper {
	uint64_t page_id = 0;
	int width = 0;
	int height = 0;
	std::string title;
	std::string sha1;
	std::string image_description;
	std::vector<std::string> categories;
	std::string page_url;
	std::string image_url;
	std::string author;
	std::string license;
	std::string license_url;
};

std::vector<Wallpaper> parse_wallpapers(const Json &response);
std::string canonical_image_identity(const Wallpaper &wallpaper);
size_t append_unique_wallpapers(std::vector<Wallpaper> &destination, std::unordered_set<std::string> &identities,
		const std::vector<Wallpaper> &incoming, size_t limit);
int64_t next_search_offset(const Json &response, int64_t current_offset);
std::string clean_metadata(const std::string &html);
bool reuse_license(const std::string &license);
bool suitable_wallpaper_title(const std::string &title);
bool suitable_wallpaper(const std::string &title, const std::string &description,
		const std::vector<std::string> &categories);

} // namespace commons
