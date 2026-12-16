#include "commons_wallpapers.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace commons {
namespace {

std::string lower(std::string value) {
	for (char &c : value) c = (char)tolower((unsigned char)c);
	return value;
}

std::string metadata_value(const Json &metadata, const char *key) {
	return clean_metadata(metadata[key]["value"].as_string(""));
}

bool https_url(const std::string &url) {
	return url.compare(0, 8, "https://") == 0;
}

bool wikimedia_image_url(const std::string &url) {
	const size_t host_start = 8;
	const size_t host_end = url.find('/', host_start);
	if (host_end == std::string::npos) return false;
	const std::string host = lower(url.substr(host_start, host_end - host_start));
	return host == "upload.wikimedia.org" || host == "thumb.wikimedia.org";
}

bool suitable_title(const std::string &title, const std::string &description,
		const std::vector<std::string> &categories) {
	const std::string name = lower(title);
	std::string searchable = name + " " + lower(description);
	for (const std::string &category : categories) searchable += " " + lower(category);
	auto has_term = [&](const char *term) {
		const std::string token(term);
		size_t pos = searchable.find(token);
		while (pos != std::string::npos) {
			const size_t end = pos + token.size();
			const bool left_ok = pos == 0 || !std::isalnum((unsigned char)searchable[pos - 1]);
			const bool right_ok = end == searchable.size() || !std::isalnum((unsigned char)searchable[end]) ||
					(searchable[end] == 's' && (end + 1 == searchable.size() ||
							!std::isalnum((unsigned char)searchable[end + 1])));
			if (left_ok && right_ok) return true;
			pos = searchable.find(token, pos + 1);
		}
		return false;
	};
	static const char *const unwanted[] = {
		"office", "portrait", "people", "person", "persons", "human", "man", "men", "woman", "women",
		"family", "families", "child", "children", "boy", "girl", "teen", "selfie", "headshot",
		"actor", "actress", "tourist", "tourists", "hiker", "hikers", "hiking", "climber", "climbers",
		"crowd", "audience", "event", "meeting", "conference", "concert", "festival", "ceremony",
		"wedding", "staff", "worker", "workers", "politician", "sports", "football match", "rally",
		"exhibition", "graduation", "photograph of a person", "photographs of people", "human figure",
		"people in", "with people", "photographs of men", "photographs of women", "menschen",
		"personne", "personnes", "personas", "pessoas", "persone", "mensen"
	};
	for (const char *term : unwanted) if (has_term(term)) return false;
	static const char *const subjects[] = {
		"space", "galaxy", "cosmic", "black hole", "nebula", "planet", "jupiter",
		"saturn", "mars", "earth", "moon", "sun", "star", "universe", "solar",
		"comet", "asteroid", "eclipse", "aurora", "exoplanet", "constellation",
		"telescope", "observatory", "deep field", "hubble", "webb", "night sky",
		"supernova", "neutron star", "nasa", "cosmos", "astronomy", "chajnantor",
		"dscovr", "noaa", "landscape", "nature", "mountain", "forest", "ocean",
		"waterfall", "island", "desert", "coast", "river", "alpine", "national park",
		"cave", "fantasy landscape", "science fiction landscape", "video game", "gaming",
		"pixel art", "game scenery", "game art", "comic", "comics", "illustration"
	};
	for (const char *subject : subjects) {
		const std::string token(subject);
		size_t pos = name.find(token);
		while (pos != std::string::npos) {
			const size_t end = pos + token.size();
			if ((pos == 0 || !std::isalnum((unsigned char)name[pos - 1])) &&
					(end == name.size() || !std::isalnum((unsigned char)name[end]) ||
						(name[end] == 's' && (end + 1 == name.size() ||
								!std::isalnum((unsigned char)name[end + 1]))))) return true;
			pos = name.find(token, pos + 1);
		}
	}
	return false;
}

bool supported_image_url(const std::string &url) {
	std::string path = lower(url.substr(0, url.find('?')));
	return (path.size() >= 4 && (path.compare(path.size() - 4, 4, ".jpg") == 0 ||
				path.compare(path.size() - 4, 4, ".png") == 0)) ||
			(path.size() >= 5 && (path.compare(path.size() - 5, 5, ".jpeg") == 0 ||
				path.compare(path.size() - 5, 5, ".webp") == 0));
}

} // namespace

std::string clean_metadata(const std::string &html) {
	std::string out;
	out.reserve(html.size());
	bool in_tag = false;
	for (char c : html) {
		if (c == '<') {
			in_tag = true;
			continue;
		}
		if (c == '>') {
			in_tag = false;
			continue;
		}
		if (!in_tag) out.push_back(c);
	}
	const std::pair<const char *, const char *> entities[] = {
		{ "&amp;", "&" }, { "&quot;", "\"" }, { "&#39;", "'" }, { "&apos;", "'" },
		{ "&lt;", "<" }, { "&gt;", ">" }, { "&nbsp;", " " }, { "&#160;", " " }
	};
	for (const auto &entity : entities) {
		size_t pos = 0;
		while ((pos = out.find(entity.first, pos)) != std::string::npos) {
			out.replace(pos, std::char_traits<char>::length(entity.first), entity.second);
			pos += std::char_traits<char>::length(entity.second);
		}
	}
	size_t first = out.find_first_not_of(" \t\r\n");
	size_t last = out.find_last_not_of(" \t\r\n");
	return first == std::string::npos ? std::string() : out.substr(first, last - first + 1);
}

bool reuse_license(const std::string &license) {
	const std::string name = lower(license);
	if (name.find("noncommercial") != std::string::npos || name.find("non-commercial") != std::string::npos ||
			name.find("-nc") != std::string::npos || name.find("-nd") != std::string::npos ||
			name.find("no derivatives") != std::string::npos || name.find("all rights reserved") != std::string::npos) {
		return false;
	}
	return name.find("public domain") != std::string::npos ||
			name == "pd" || name.find("cc0") != std::string::npos ||
			name.find("cc by-sa") != std::string::npos ||
			name.find("cc by ") != std::string::npos ||
			name.find("cc by-") != std::string::npos ||
			name.find("gnu free documentation license") != std::string::npos ||
			name == "gpl" || name.find("gnu general public license") != std::string::npos;
}

bool suitable_wallpaper_title(const std::string &title) {
	return suitable_title(title, "", {});
}

bool suitable_wallpaper(const std::string &title, const std::string &description,
		const std::vector<std::string> &categories) {
	return suitable_title(title, description, categories);
}

std::vector<Wallpaper> parse_wallpapers(const Json &response) {
	std::vector<Wallpaper> wallpapers;
	const Json &pages = response["query"]["pages"];
	if (!pages.is_object()) return wallpapers;
	for (const auto &entry : pages.items()) {
		const Json &page = entry.second;
		const Json &image_info = page["imageinfo"];
		if (!image_info.is_array() || image_info.size() == 0) continue;
		const Json &info = image_info[0];
		Wallpaper wallpaper;
		wallpaper.page_id = (uint64_t)page["pageid"].as_int();
		wallpaper.width = (int)info["width"].as_int();
		wallpaper.height = (int)info["height"].as_int();
		wallpaper.title = page["title"].as_string("");
		if (wallpaper.title.compare(0, 5, "File:") == 0) wallpaper.title.erase(0, 5);
		wallpaper.sha1 = info["sha1"].as_string("");
		wallpaper.page_url = info["descriptionurl"].as_string("");
		wallpaper.image_url = info["thumburl"].as_string(info["url"].as_string(""));
		const int download_width = (int)info["thumbwidth"].as_int(wallpaper.width);
		const int download_height = (int)info["thumbheight"].as_int(wallpaper.height);
		const Json &metadata = info["extmetadata"];
		wallpaper.author = metadata_value(metadata, "Artist");
		wallpaper.license = metadata_value(metadata, "LicenseShortName");
		wallpaper.license_url = metadata_value(metadata, "LicenseUrl");
		if (wallpaper.author.empty()) wallpaper.author = metadata_value(metadata, "Credit");
		wallpaper.image_description = metadata_value(metadata, "ImageDescription");
		if (page["categories"].is_array()) {
			for (const Json &category : page["categories"].elements()) {
				const std::string name = category["title"].as_string("");
				if (!name.empty()) wallpaper.categories.push_back(name);
			}
		}

		if (wallpaper.page_id == 0 || wallpaper.width < 1920 || wallpaper.height < 1080 ||
				wallpaper.width <= wallpaper.height || wallpaper.width > 4096 || wallpaper.height > 4096 ||
				(int64_t)wallpaper.width * wallpaper.height > 4096LL * 4096LL ||
				download_width < 1920 || download_height < 1080 ||
				!https_url(wallpaper.page_url) || !https_url(wallpaper.image_url) ||
				!wikimedia_image_url(wallpaper.image_url) ||
				!supported_image_url(wallpaper.image_url) ||
				!suitable_wallpaper(wallpaper.title, wallpaper.image_description, wallpaper.categories) ||
				!reuse_license(wallpaper.license)) continue;
		if (wallpaper.author.empty()) wallpaper.author = "Author not listed";
		if (wallpaper.license_url.compare(0, 7, "http://") == 0) {
			wallpaper.license_url.replace(0, 7, "https://");
		}
		wallpapers.push_back(std::move(wallpaper));
	}
	std::sort(wallpapers.begin(), wallpapers.end(), [](const Wallpaper &a, const Wallpaper &b) {
		return a.page_id < b.page_id;
	});
	return wallpapers;
}

std::string canonical_image_identity(const Wallpaper &wallpaper) {
	if (!wallpaper.sha1.empty()) return "sha1:" + lower(wallpaper.sha1);
	std::string url = wallpaper.image_url;
	const size_t query = url.find_first_of("?#");
	if (query != std::string::npos) url.erase(query);
	return url.empty() ? "title:" + lower(wallpaper.title) : "url:" + url;
}

size_t append_unique_wallpapers(std::vector<Wallpaper> &destination,
		std::unordered_set<std::string> &identities, const std::vector<Wallpaper> &incoming, size_t limit) {
	size_t added = 0;
	for (const Wallpaper &wallpaper : incoming) {
		if (destination.size() >= limit) break;
		if (identities.insert(canonical_image_identity(wallpaper)).second) {
			destination.push_back(wallpaper);
			added++;
		}
	}
	return added;
}

int64_t next_search_offset(const Json &response, int64_t current_offset) {
	const int64_t next = response["continue"]["gsroffset"].as_int();
	return next > current_offset ? next : 0;
}

} // namespace commons
