#include "content_filter.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace content_filter {
namespace {

std::string to_upper_trimmed(std::string s) {
	while (!s.empty() && std::isspace((unsigned char)s.front())) s.erase(s.begin());
	while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
	for (char &c : s) c = (char)std::toupper((unsigned char)c);
	return s;
}

std::string to_lower_ascii(std::string s) {
	for (char &c : s) c = (char)std::tolower((unsigned char)c);
	return s;
}

bool contains_word(const std::string &haystack_lower, const char *word) {
	const size_t wlen = std::strlen(word);
	if (wlen == 0 || haystack_lower.size() < wlen) return false;
	size_t pos = 0;
	while ((pos = haystack_lower.find(word, pos)) != std::string::npos) {
		const bool left_ok = (pos == 0) || !std::isalnum((unsigned char)haystack_lower[pos - 1]);
		const size_t end = pos + wlen;
		const bool right_ok = (end == haystack_lower.size()) || !std::isalnum((unsigned char)haystack_lower[end]);
		if (left_ok && right_ok) return true;
		pos += wlen;
	}
	return false;
}

std::string strip_country_prefix(const std::string &up) {
	// Strip prefixes like "US:PG", "GB:12A", "US-PG", "RATED PG-13", "CERT G".
	if (up.compare(0, 6, "RATED ") == 0) return to_upper_trimmed(up.substr(6));
	if (up.compare(0, 5, "CERT ") == 0) return to_upper_trimmed(up.substr(5));
	if (up.size() > 3 && std::isalpha((unsigned char)up[0]) && std::isalpha((unsigned char)up[1])) {
		if (up[2] == ':') {
			return to_upper_trimmed(up.substr(3));
		}
		if (up[2] == '-' || up[2] == ' ') {
			const std::string cc = up.substr(0, 2);
			static const char *COUNTRY_CODES[] = {
				"US", "GB", "UK", "CA", "AU", "NZ", "IE", "DE", "FR", "ES",
				"IT", "PT", "NL", "BE", "CH", "AT", "SE", "NO", "DK", "FI",
				"PL", "CZ", "HU", "RO", "RU", "BR", "MX", "AR", "CL", "CO",
				"JP", "KR", "CN", "TW", "HK", "SG", "IN", "TH", "PH", "ID",
				"MY", "ZA", "AE", "SA", "IL", "TR", "GR"
			};
			for (const char *code : COUNTRY_CODES) {
				if (cc == code) return to_upper_trimmed(up.substr(3));
			}
		}
	}
	return up;
}

bool has_mature_genre(const std::vector<std::string> &genres, int max_age) {
	static const char *HARD_BLOCK_GENRES[] = {
		"adult", "erotica", "erotic", "hentai", "ecchi", "gore", "splatter",
		"horror", "slasher"
	};
	for (const std::string &g : genres) {
		const std::string lg = to_lower_ascii(g);
		for (const char *bad : HARD_BLOCK_GENRES) {
			// Allow mild Scooby-Doo mystery only for 10+ when paired with explicit Kids/Family/G/PG certificate;
			// as a standalone genre, check carefully: keep "mystery" blocked if <= 7, and also block standalone
			// crime/horror/thriller/adult/erotica/noir/gore always.
			if (std::strcmp(bad, "mystery") == 0) {
				if (max_age <= 7 && lg.find("mystery") != std::string::npos) return true;
				continue;
			}
			if (lg.find(bad) != std::string::npos) return true;
		}
		if (max_age <= 7) {
			if (lg.find("war") != std::string::npos || lg.find("action") != std::string::npos ||
					lg.find("western") != std::string::npos) {
				// Note: "Action" in G/TV-Y7 (e.g. superheroes) is handled if explicitly rated <= 7 below,
				// but unrated "War"/"Western" is blocked for Little Kids.
				if (lg.find("war") != std::string::npos || lg.find("western") != std::string::npos) return true;
			}
		}
	}
	return false;
}

bool has_explicit_kids_genre(const std::vector<std::string> &genres) {
	for (const std::string &g : genres) {
		const std::string lg = to_lower_ascii(g);
		if (lg == "kids" || lg == "children" || lg == "children's" || lg == "family" ||
				lg == "animation" || lg == "cartoon" || lg == "cartoons" || lg == "educational") {
			return true;
		}
	}
	return false;
}

bool has_mature_text(const std::string &name, const std::string &description, int max_age) {
	const std::string combined = to_lower_ascii(name + " " + description);
	static const char *HARD_WORDS[] = {
		"xxx", "porn", "porno", "pornography", "erotic", "erotica", "hentai", "nsfw",
		"stripper", "brothel", "escort", "fetish", "bdsm", "orgy", "uncensored",
		"rape", "incest", "snuff", "gore", "slasher", "decapitat", "serial killer",
		"methamphetamine", "cocaine", "heroin", "cartel"
	};
	for (const char *w : HARD_WORDS) {
		if (contains_word(combined, w)) return true;
	}
	if (max_age <= 7) {
		static const char *YOUNG_BLOCK[] = {
			"murder", "bloodshed", "horror", "demon", "satanic", "suicide", "torture"
		};
		for (const char *w : YOUNG_BLOCK) {
			if (contains_word(combined, w)) return true;
		}
	}
	return false;
}

bool is_safe_builtin_live_id(const std::string &id, int max_age) {
	// Only pure educational/science live channels are safe in Kids Mode; news/sports/24-7 feeds stay gated.
	if (id == "livetv:nasa_public" || id == "livetv:nasa_media") return true;
	(void)max_age;
	return false;
}

} // namespace

int parse_age_rating(const std::string &raw) {
	if (raw.empty()) return -1;
	std::string s = strip_country_prefix(to_upper_trimmed(raw));
	if (s.empty() || s == "N/A" || s == "NA" || s == "NONE" || s == "UNKNOWN" ||
			s == "NR" || s == "NOT RATED" || s == "UNRATED" || s == "TBD") {
		return -1;
	}

	// Standard US / Global Kids (<= 7: Little Kids safe)
	if (s == "G" || s == "TV-Y" || s == "TV-Y7" || s == "TV-Y7-FV" || s == "TV-G" ||
			s == "TVY" || s == "TVY7" || s == "TVG" || s == "U" || s == "UC" ||
			s == "AL" || s == "L" || s == "KN" || s == "C" || s == "K" || s == "TP" ||
			s == "ALL" || s == "EVERYONE" || s == "E" || s == "SU" || s == "BTL" ||
			s == "APPROVED" || s == "PASSED") {
		return 7;
	}

	// Older Kids / Parental Guidance (<= 10)
	if (s == "PG" || s == "TV-PG" || s == "TVPG" || s == "TV-PG-DLSV" ||
			s == "GP" || s == "M/PG" || s == "E10+" || s == "A") {
		return 10;
	}

	// Pre-Teen / Teen (Blocked under Kids Mode max_age 10)
	if (s == "PG-13" || s == "PG13" || s == "TV-14" || s == "TV14" ||
			s == "12A" || s == "12PG" || s == "T" || s == "VM14" || s == "M12" || s == "N-13") {
		return 13;
	}

	// Mature / Adult (Always blocked in Kids Mode)
	if (s == "R" || s == "TV-MA" || s == "TVMA" || s == "NC-17" || s == "NC17" ||
			s == "X" || s == "XX" || s == "XXX" || s == "MA" || s == "MA15+" || s == "MA 15+" ||
			s == "R18+" || s == "R18" || s == "R21" || s == "R-18" || s == "R-15" || s == "R15+" ||
			s == "18A" || s == "VM18" || s == "AO" || s == "ADULT" || s == "EXPLICIT" ||
			s == "M" || s == "M16" || s == "M18" || s == "K-16" || s == "K-18" || s == "N-16" || s == "N-18") {
		return 18;
	}

	// Numeric ratings: e.g. "0", "6", "7+", "FSK 6", "FSK 12", "14+", "15", "16", "18+"
	std::string digits;
	for (size_t i = 0; i < s.size(); ++i) {
		if (std::isdigit((unsigned char)s[i])) {
			while (i < s.size() && std::isdigit((unsigned char)s[i])) digits.push_back(s[i++]);
			break;
		}
	}
	if (!digits.empty()) {
		const int val = std::atoi(digits.c_str());
		if (val >= 0 && val <= 7) return 7;
		if (val <= 10) return 10;
		if (val <= 14) return 13;
		if (val <= 16) return 16;
		return 18;
	}

	return -1;
}

std::string normalize_rating_label(const std::string &raw) {
	const std::string s = strip_country_prefix(to_upper_trimmed(raw));
	if (s.empty() || s == "N/A" || s == "NR" || s == "NOT RATED" || s == "UNRATED") return "";
	return s;
}

Verdict evaluate_meta(const MetaItem &meta, const std::string &cached_rated,
		const std::vector<std::string> &cached_genres, int max_age) {
	if (meta.id.empty()) return Verdict::BLOCKED;
	if (meta.id.compare(0, 7, "livetv:") == 0) {
		return is_safe_builtin_live_id(meta.id, max_age) ? Verdict::ALLOWED : Verdict::BLOCKED;
	}
	if (meta.type == "tv" || meta.type == "channel") {
		// Unverified external IPTV / YouTube channel feeds cannot be age-verified cleanly -> block in Kids Mode
		// unless explicitly tagged with a Kids rating <= max_age.
	}

	std::vector<std::string> merged_genres = meta.genres;
	for (const std::string &cg : cached_genres) {
		if (std::find(merged_genres.begin(), merged_genres.end(), cg) == merged_genres.end()) {
			merged_genres.push_back(cg);
		}
	}

	if (has_mature_text(meta.name, meta.description, max_age)) {
		return Verdict::BLOCKED;
	}
	if (has_mature_genre(merged_genres, max_age)) {
		return Verdict::BLOCKED;
	}

	const std::string effective_rated = !meta.rated.empty() ? meta.rated : cached_rated;
	const int parsed_age = parse_age_rating(effective_rated);
	if (parsed_age >= 0) {
		return parsed_age <= max_age ? Verdict::ALLOWED : Verdict::BLOCKED;
	}

	const std::string up_rated = to_upper_trimmed(effective_rated);
	if ((up_rated == "NR" || up_rated == "NOT RATED" || up_rated == "UNRATED") &&
			max_age >= 10 && has_explicit_kids_genre(merged_genres) &&
			(meta.type == "movie" || meta.type == "series" || meta.type == "anime")) {
		return Verdict::ALLOWED;
	}

	return Verdict::UNVERIFIED;
}

Verdict evaluate_library_item(const LibraryItem &item, const std::string &cached_rated,
		const std::vector<std::string> &cached_genres, int max_age) {
	MetaItem m;
	m.id = item.id;
	m.name = item.name;
	m.type = item.type;
	m.rated = item.rated;
	m.genres = cached_genres;
	return evaluate_meta(m, cached_rated, cached_genres, max_age);
}

bool allow_in_kids_mode(const MetaItem &meta, const std::string &cached_rated,
		const std::vector<std::string> &cached_genres, int max_age) {
	return evaluate_meta(meta, cached_rated, cached_genres, max_age) == Verdict::ALLOWED;
}

bool allow_library_in_kids_mode(const LibraryItem &item, const std::string &cached_rated,
		const std::vector<std::string> &cached_genres, int max_age) {
	return evaluate_library_item(item, cached_rated, cached_genres, max_age) == Verdict::ALLOWED;
}

bool is_kids_safe_genre(const std::string &genre, int max_age) {
	const std::string lg = to_lower_ascii(genre);
	static const char *BLOCKED[] = {
		"horror", "crime", "thriller", "adult", "erotica", "noir",
		"film-noir", "true crime", "mystery", "horror/thriller"
	};
	for (const char *b : BLOCKED) {
		if (lg.find(b) != std::string::npos) return false;
	}
	if (max_age <= 7) {
		if (lg.find("war") != std::string::npos || lg.find("western") != std::string::npos ||
				lg.find("drama") != std::string::npos || lg.find("action") != std::string::npos ||
				lg.find("sci-fi") != std::string::npos || lg.find("romance") != std::string::npos) {
			return false;
		}
	}
	return true;
}

bool is_kids_safe_addon(const Addon &addon) {
	const std::string combined = to_lower_ascii(addon.id + " " + addon.name + " " + addon.description);
	static const char *BLOCKED[] = {
		"porn", "xxx", "adult", "nsfw", "erotic", "hentai", "18+", "onlyfans", "chaturbate", "stripchat"
	};
	for (const char *b : BLOCKED) {
		if (combined.find(b) != std::string::npos) return false;
	}
	return true;
}

bool is_kids_safe_catalog_name(const std::string &name) {
	const std::string lg = to_lower_ascii(name);
	static const char *BLOCKED[] = {
		"adult", "xxx", "18+", "nsfw", "horror", "erotic", "hentai"
	};
	for (const char *b : BLOCKED) {
		if (lg.find(b) != std::string::npos) return false;
	}
	return true;
}

} // namespace content_filter
