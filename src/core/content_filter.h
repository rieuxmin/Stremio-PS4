#pragma once

#include "models.h"

#include <string>
#include <vector>

namespace content_filter {

enum class Verdict {
	ALLOWED,
	BLOCKED,
	UNVERIFIED,
};

// Maps MPAA, TV Parental Guidelines, BBFC, FSK, ACB, CNC, and age-plus strings
// to a minimum audience age (7 = Little Kids / G / TV-Y / TV-Y7, 10 = Kids / PG / TV-PG,
// 13 = PG-13 / TV-14, 16 = 16+, 18 = R / TV-MA / NC-17). Returns -1 if unrated/unknown.
int parse_age_rating(const std::string &raw);

// Human-readable normalized label (e.g. "TV-Y7", "PG", "R") or "" if unrated.
std::string normalize_rating_label(const std::string &raw);

// Strict fail-closed Kids Mode evaluation. Combines explicit `meta.rated` /
// scanned `cached_rated` + genres + mature title/description keywords.
Verdict evaluate_meta(const MetaItem &meta, const std::string &cached_rated = "",
		const std::vector<std::string> &cached_genres = {}, int max_age = 10);

Verdict evaluate_library_item(const LibraryItem &item, const std::string &cached_rated = "",
		const std::vector<std::string> &cached_genres = {}, int max_age = 10);

bool allow_in_kids_mode(const MetaItem &meta, const std::string &cached_rated = "",
		const std::vector<std::string> &cached_genres = {}, int max_age = 10);

bool allow_library_in_kids_mode(const LibraryItem &item, const std::string &cached_rated = "",
		const std::vector<std::string> &cached_genres = {}, int max_age = 10);

bool is_kids_safe_genre(const std::string &genre, int max_age = 10);
bool is_kids_safe_addon(const Addon &addon);
bool is_kids_safe_catalog_name(const std::string &name);

} // namespace content_filter
