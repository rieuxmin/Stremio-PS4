#include "stremio.h"

#include "content_filter.h"
#include "profiles.h"
#include "../net/http.h"
#include "../net/urls.h"
#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <set>

namespace {

const char *API_URL = "https://api.strem.io/api/";
const char *LINK_API_URL = "https://link.stremio.com/api/v2/";
const char *LIBRARY_COLLECTION = "libraryItem";
const size_t CATALOG_PREVIEW_SIZE = 100;
const int NOTIFICATION_ITEMS_COUNT = 100;
const size_t BOARD_ROW_SIZE = 30;
const double LINK_POLL_SECONDS = 3.0;
const double LINK_CODE_TTL_SECONDS = 300.0;

std::string session_path() {
	return platform::data_dir() + "session.json";
}

std::string local_addons_path() {
	return platform::data_dir() + "custom_addons.json";
}

// Parses JSON on the worker thread (libraries can be several MB).
void parse_on_worker(http::Response &res) {
	if (!res.error.empty()) {
		std::string().swap(res.body);
		return;
	}
	std::string err;
	auto json = std::make_shared<Json>(Json::parse(res.body, &err));
	std::string().swap(res.body);
	if (!err.empty()) {
		res.error = "invalid JSON (" + err + ")";
		return;
	}
	res.payload = json;
}

std::string capitalize(const std::string &s) {
	if (s.empty()) return s;
	std::string out = s;
	out[0] = (char)toupper((unsigned char)out[0]);
	return out;
}

bool is_deferred_torbox_catalog(const std::string &type, const std::string &catalog_name) {
	return type == "other" &&
			(catalog_name == "TorBox Torrents" || catalog_name == "TorBox WebDL");
}

std::string trim(const std::string &s) {
	const size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return "";
	const size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

std::vector<std::string> split_comma_names(const std::string &s) {
	std::vector<std::string> out;
	if (s.empty() || s == "N/A") return out;
	size_t start = 0;
	while (start < s.size()) {
		size_t end = s.find(',', start);
		if (end == std::string::npos) end = s.size();
		std::string item = trim(s.substr(start, end - start));
		// Strip trailing parenthetical notes like "Frank Herbert (novel)"
		const size_t paren = item.find(" (");
		if (paren != std::string::npos) item = trim(item.substr(0, paren));
		if (!item.empty() && item != "N/A" && std::find(out.begin(), out.end(), item) == out.end()) {
			out.push_back(item);
		}
		start = end + 1;
	}
	return out;
}

// Curated popular Stremio community add-ons shown at the top of the Community catalog
// so users can install essential streaming, rating, catalog, and subtitle add-ons in 1 click.
Json build_featured_community_addons() {
	static const char *FEATURED_JSON = R"JSON([
		{
			"transportUrl": "https://torrentio.strem.fun/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "com.stremio.torrentio.addon",
				"version": "0.0.15",
				"name": "Torrentio",
				"description": "Provides torrent streams from scraped torrent providers (YTS, EZTV, RARBG, 1337x, ThePirateBay, KickassTorrents, TorrentGalaxy, MagnetDL, HorribleSubs, NyaaSi).",
				"logo": "https://torrentio.strem.fun/images/logo_v1.png",
				"resources": ["stream"],
				"types": ["movie", "series", "anime"],
				"idPrefixes": ["tt", "kitsu"]
			}
		},
		{
			"transportUrl": "https://7a82163c306e-rottentomatoes.baby-beamup.club/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "org.rottentomatoes",
				"version": "1.0.2",
				"name": "Rotten Tomatoes Catalogs",
				"description": "Certified Fresh and popular movies & TV series curated from Rotten Tomatoes.",
				"logo": "https://www.rottentomatoes.com/assets/pizza-pie/images/favicon.ico",
				"resources": ["catalog"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"],
				"catalogs": [
					{"type": "movie", "id": "rt-movies-popular", "name": "Rotten Tomatoes Popular"},
					{"type": "series", "id": "rt-series-popular", "name": "Rotten Tomatoes TV"}
				]
			}
		},
		{
			"transportUrl": "https://1fe84bc728af-imdb-catalogs.baby-beamup.club/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "org.imdbcatalogs",
				"version": "0.0.5",
				"name": "IMDb Catalogs",
				"description": "IMDb Movie and Series lists organized by theme, keywords, and top ratings.",
				"logo": "https://londonfeministfilmfestival.files.wordpress.com/2017/05/imdb-logo.png",
				"resources": ["catalog"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"],
				"catalogs": [
					{"type": "movie", "id": "imdb-movie-catalog", "name": "IMDb Lists"},
					{"type": "series", "id": "imdb-series-catalog", "name": "IMDb Lists"}
				]
			}
		},
		{
			"transportUrl": "https://7a82163c306e-stremio-netflix-catalog-addon.baby-beamup.club/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "pw.ers.netflix-catalog",
				"version": "1.0.0",
				"name": "Streaming Catalogs (Netflix, HBO, Disney+, Prime, Apple TV+)",
				"description": "Trending movies and series from Netflix, HBO Max, Disney+, Amazon Prime Video, and Apple TV+.",
				"resources": ["catalog"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"],
				"catalogs": [
					{"type": "movie", "id": "nfx", "name": "Netflix"},
					{"type": "series", "id": "nfx", "name": "Netflix"},
					{"type": "movie", "id": "hbm", "name": "Max"},
					{"type": "series", "id": "hbm", "name": "Max"},
					{"type": "movie", "id": "dnp", "name": "Disney+"},
					{"type": "series", "id": "dnp", "name": "Disney+"},
					{"type": "movie", "id": "amp", "name": "Prime Video"},
					{"type": "series", "id": "amp", "name": "Prime Video"}
				]
			}
		},
		{
			"transportUrl": "https://opensubtitlesv3-pro.dexter21767.com/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "org.stremio.opensubtitlesv3pro",
				"version": "1.1.0",
				"name": "OpenSubtitles v3 PRO",
				"description": "Multi-language movie and episode subtitles powered by OpenSubtitles.",
				"resources": ["subtitles"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"]
			}
		},
		{
			"transportUrl": "https://848b3516657c-usatv.baby-beamup.club/manifest.json",
			"transportName": "http",
			"manifest": {
				"id": "org.stremio.usatv",
				"version": "1.4.0",
				"name": "USA TV & Live IPTV Channels",
				"description": "Live TV channels across News, Sports, Entertainment, Movies, Documentary, and Science.",
				"resources": ["catalog", "meta", "stream"],
				"types": ["tv"],
				"idPrefixes": ["usatv", "livetv"],
				"catalogs": [
					{"type": "tv", "id": "usatv-channels", "name": "USA Live TV"}
				]
			}
		}
	])JSON";
	return Json::parse(FEATURED_JSON);
}

struct BuiltinLiveChannel {
	const char *id;
	const char *name;
	const char *genre;
	const char *description;
	const char *poster;
	const char *stream_url;
};

static const BuiltinLiveChannel BUILTIN_LIVE_CHANNELS[] = {
	{
		"livetv:nasa_public",
		"NASA TV Public HD",
		"Science",
		"24/7 live coverage of International Space Station missions, rocket launches, spacewalks, and Earth views from orbit.",
		"https://images.unsplash.com/photo-1446776811953-b23d57bd21aa?w=600&q=80",
		"https://ntv1.akamaized.net/hls/live/2014075/NASA-NTV1-HLS/master.m3u8"
	},
	{
		"livetv:redbull_tv",
		"Red Bull TV Live",
		"Sports",
		"Live global sports events, Formula 1 & motorsport features, mountain biking, snowboarding, surfing, and adventure documentaries.",
		"https://images.unsplash.com/photo-1517649763962-0c623066013b?w=600&q=80",
		"https://rbmn-live.akamaized.net/hls/live/590964/BoRB-AT/master.m3u8"
	},
	{
		"livetv:aljazeera_en",
		"Al Jazeera English HD",
		"News",
		"24-hour live international breaking news, investigative documentaries, and global current affairs coverage.",
		"https://images.unsplash.com/photo-1495020689067-958852a7765e?w=600&q=80",
		"https://live-hls-web-aje.getaj.net/AJE/index.m3u8"
	},
	{
		"livetv:dw_english",
		"DW English (Deutsche Welle)",
		"News",
		"Live international news, European & world affairs, business analysis, science, and culture from Deutsche Welle.",
		"https://images.unsplash.com/photo-1504711434969-e33886168f5c?w=600&q=80",
		"https://dwamdstream102.akamaized.net/hls/live/2015525/dwstream102/index.m3u8"
	},
	{
		"livetv:france24_en",
		"France 24 English HD",
		"News",
		"24/7 international news channel broadcasting live world headlines, debates, business, and cultural reports.",
		"https://images.unsplash.com/photo-1526778548025-fa2f459cd5c1?w=600&q=80",
		"https://stream.france24.com/hls/live/2037179/F24_EN_HI_HLS/master.m3u8"
	},
	{
		"livetv:nhk_world",
		"NHK World Japan HD",
		"Documentary",
		"Live English-language broadcast from Japan featuring Asian news, technology, travel documentaries, and Japanese culture.",
		"https://images.unsplash.com/photo-1493976040374-85c8e12f0c0e?w=600&q=80",
		"https://nhkwlive-ojp.akamaized.net/hls/live/2003459/nhkwlive-ojp-en/index.m3u8"
	},
	{
		"livetv:cbs_news",
		"CBS News 24/7 Live",
		"News",
		"Live 24/7 US and global breaking news, live press briefings, and special reports from CBS News.",
		"https://images.unsplash.com/photo-1585829365295-ab7cd400c167?w=600&q=80",
		"https://cbsn-us.cbsnstream.cbsnews.com/out/v1/55a8648e8f134e82a470f83d562deeca/master.m3u8"
	},
	{
		"livetv:nasa_media",
		"NASA TV Media Channel",
		"Science",
		"Live mission control feeds, press conferences, satellite earth observations, and deep-space astronomy broadcasts.",
		"https://images.unsplash.com/photo-1451187580459-43490279c0fa?w=600&q=80",
		"https://ntv2.akamaized.net/hls/live/2013923/NASA-NTV2-HLS/master.m3u8"
	}
};
constexpr size_t BUILTIN_LIVE_CHANNEL_COUNT = sizeof(BUILTIN_LIVE_CHANNELS) / sizeof(BUILTIN_LIVE_CHANNELS[0]);

MetaItem make_builtin_live_meta(const BuiltinLiveChannel &ch) {
	MetaItem m;
	m.id = ch.id;
	m.type = "tv";
	m.name = ch.name;
	m.description = ch.description;
	m.poster = ch.poster;
	m.background = ch.poster;
	m.release_info = std::string("LIVE \xC2\xB7 ") + ch.genre;
	m.genres.push_back(ch.genre);
	m.genres.push_back("Live TV");
	return m;
}

Json build_featured_official_addons() {
	static const char *OFFICIAL_JSON = R"JSON([
		{
			"transportUrl": "https://v3-cinemeta.strem.io/manifest.json",
			"transportName": "http",
			"flags": {"official": true, "protected": true},
			"manifest": {
				"id": "com.linvo.cinemeta",
				"version": "3.0.13",
				"name": "Cinemeta",
				"description": "The official Stremio add-on for movie and series catalogs, metadata, seasons, and episodes.",
				"resources": ["catalog", "meta"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"]
			}
		},
		{
			"transportUrl": "https://opensubtitles-v3.strem.io/manifest.json",
			"transportName": "http",
			"flags": {"official": true, "protected": false},
			"manifest": {
				"id": "org.stremio.opensubtitlesv3",
				"version": "1.0.0",
				"name": "OpenSubtitles v3",
				"description": "Official Stremio OpenSubtitles v3 add-on for multi-language movie and TV show subtitles.",
				"resources": ["subtitles"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"]
			}
		},
		{
			"transportUrl": "https://watchhub.strem.io/manifest.json",
			"transportName": "http",
			"flags": {"official": true, "protected": false},
			"manifest": {
				"id": "org.stremio.watchhub",
				"version": "1.0.0",
				"name": "WatchHub",
				"description": "Official Stremio add-on showing where movies and series are streaming legally.",
				"resources": ["stream"],
				"types": ["movie", "series"],
				"idPrefixes": ["tt"]
			}
		},
		{
			"transportUrl": "https://v3-channels.strem.io/manifest.json",
			"transportName": "http",
			"flags": {"official": true, "protected": false},
			"manifest": {
				"id": "com.linvo.stremiochannels",
				"version": "2.0.2",
				"name": "YouTube",
				"description": "Official Stremio add-on for YouTube channels and creators.",
				"resources": ["catalog", "meta", "stream"],
				"types": ["channel"],
				"idPrefixes": ["UC", "yt_id:"]
			}
		},
		{
			"transportUrl": "https://caching.stremio.net/publicdomainmovies.now.sh/manifest.json",
			"transportName": "http",
			"flags": {"official": true, "protected": false},
			"manifest": {
				"id": "org.publicdomainmovies",
				"version": "1.0.1",
				"name": "Public Domain Movies",
				"description": "Official Stremio add-on for classic free public-domain movies.",
				"resources": ["catalog", "meta", "stream"],
				"types": ["movie"],
				"idPrefixes": ["tt"]
			}
		}
	])JSON";
	return Json::parse(OFFICIAL_JSON);
}

Addon parse_addon_entry(const Json &d, bool force_official = false) {
	if (!d.is_object()) return Addon();
	if (d["manifestUrl"].is_string() && d["manifest"].is_object()) {
		Json desc = Json::object();
		desc.set("transportUrl", d["manifestUrl"].as_string())
				.set("transportName", "http")
				.set("manifest", d["manifest"]);
		if (force_official) {
			Json flags = Json::object();
			flags.set("official", true).set("protected", false);
			desc.set("flags", flags);
		}
		return Addon::from_json(desc);
	}
	Addon a = Addon::from_json(d);
	if (force_official) a.is_official = true;
	return a;
}

void merge_addons_into(std::vector<Addon> &dest, const Json &arr, bool force_official = false) {
	for (const Json &d : arr.elements()) {
		Addon a = parse_addon_entry(d, force_official);
		if (a.id.empty() || a.transport_url.empty()) continue;
		bool exists = false;
		for (const Addon &existing : dest) {
			if (existing.id == a.id || existing.transport_url == a.transport_url) {
				exists = true;
				break;
			}
		}
		if (!exists) dest.push_back(std::move(a));
	}
}

} // namespace

Stremio &stremio() {
	static Stremio instance;
	return instance;
}

// --- plumbing -------------------------------------------------------------------

void Stremio::fetch_json(const std::string &url, std::function<void(bool, const Json &, const std::string &)> cb, int priority) {
	http::get(
			url,
			[cb](http::Response &res) {
				if (!res.error.empty()) return cb(false, Json(), res.error);
				auto json = std::static_pointer_cast<Json>(res.payload);
				if (!json) return cb(false, Json(), "HTTP " + std::to_string(res.status));
				cb(true, *json, "");
			},
			parse_on_worker,
			priority);
}

// APIResult envelope: {"result": ...} or {"error": {message, code}}.
static void unwrap(http::Response &res, const std::function<void(bool, const Json &, const std::string &)> &cb) {
	if (!res.error.empty()) return cb(false, Json(), res.error);
	auto json = std::static_pointer_cast<Json>(res.payload);
	if (!json || !json->is_object()) return cb(false, Json(), "unexpected response (HTTP " + std::to_string(res.status) + ")");
	if (json->has("error")) {
		const Json &e = (*json)["error"];
		return cb(false, Json(), e.is_object() ? e["message"].as_string("unknown error") : e.dump());
	}
	if (json->has("result")) return cb(true, (*json)["result"], "");
	cb(false, Json(), "malformed response");
}

void Stremio::call_api(const std::string &method, const Json &body, ApiCallback cb) {
	http::Request req;
	req.method = "POST";
	req.url = std::string(API_URL) + method;
	req.headers.push_back("Content-Type: application/json");
	req.body = body.dump();
	req.priority = 2;
	http::send(req, [cb](http::Response &res) { unwrap(res, cb); }, parse_on_worker);
}

void Stremio::call_link_api(const std::string &method, const std::string &query, ApiCallback cb) {
	http::get(std::string(LINK_API_URL) + method + "?" + query, [cb](http::Response &res) { unwrap(res, cb); },
			parse_on_worker, 2);
}

// --- session ----------------------------------------------------------------------

void Stremio::init() {
	std::string text;
	if (platform::read_file(session_path(), text)) {
		Json s = Json::parse(text);
		if (s["authKey"].is_string()) {
			auth_key_ = s["authKey"].as_string();
			user_ = s["user"];
		}
	}
	platform::log("session: %s", logged_in() ? "signed in" : "signed out");
}

#if defined(STREMIO_DEV)
// Development builds: a sample session that never talks to an account.
void Stremio::start_demo() {
	demo_ = true;
	auth_key_ = "demo";
	user_ = Json::object();
	user_.set("email", "demo@example.com");
	auth_rev++;
	platform::log("demo mode (no account)");
}
#endif

void Stremio::save_session() {
	if (demo_) return;
	Json s = Json::object();
	s.set("authKey", auth_key_).set("user", user_);
	platform::write_file(session_path(), s.dump());
}

void Stremio::apply_auth(const Json &result) {
	auth_key_ = result["authKey"].as_string();
	user_ = result["user"];
	save_session();
	auth_rev++;
}

void Stremio::logout() {
	stop_link_login();
	if (logged_in() && !demo_) {
		Json body = Json::object(); // best effort: invalidate the key server-side
		body.set("type", "Logout").set("authKey", auth_key_);
		call_api("logout", body, [](bool, const Json &, const std::string &) {});
	}
	auth_key_.clear();
	user_ = Json();
	gen_++;
	board_gen_++;
	search_gen_++;
	pending_library_writes_.clear();
	library_.clear();
	library_loaded_ = false;
	addons_.clear();
	addons_loaded_ = false;
	notifications_.clear();
	calendar_episodes_.clear();
	board_.clear();
	ratings_cache_.clear();
	discover_raw_cache_.clear();
	if (!demo_) platform::remove_file(session_path());
	demo_ = false;
	auth_rev++;
	library_rev++;
	board_rev++;
	calendar_rev++;
	kids_scan_rev++;
}

// --- link (QR) login ----------------------------------------------------------------

void Stremio::start_link_login() {
	stop_link_login();
	const int gen = link_gen_;
	link_.active = true;
	link_.status = "Getting a code\xE2\x80\xA6";
	link_polling_ = true; // request in flight: update() must not restart it
	call_link_api("create", "type=Create", [this, gen](bool ok, const Json &result, const std::string &error) {
		if (gen != link_gen_) return;
		link_polling_ = false;
		platform::log("link create: %s", ok ? result["code"].as_string("?").c_str() : error.c_str());
		if (!ok || !result["code"].is_string()) {
			link_.status = ok ? "Unexpected link response" : error;
			link_.error = true;
			link_poll_in_ = 5; // retry
			link_.code.clear();
			return;
		}
		link_.code = result["code"].as_string();
		link_.link = result["link"].as_string("");
		link_.qr_url = result["qrcode"].as_string("");
		link_.status = "Waiting for you to approve the sign-in\xE2\x80\xA6";
		link_.error = false;
		link_age_ = 0;
		link_poll_in_ = LINK_POLL_SECONDS;
	});
}

void Stremio::stop_link_login() {
	link_gen_++;
	link_ = LinkLogin();
	link_polling_ = false;
}

void Stremio::update(double dt) {
	retry_library_writes();
	if (!link_.active) return;
	link_age_ += dt;
	link_poll_in_ -= dt;
	if (link_poll_in_ > 0 || link_polling_) return;
	if (link_.code.empty() || link_age_ > LINK_CODE_TTL_SECONDS) {
		start_link_login(); // first code failed, or this one expired
		return;
	}
	poll_link();
}

void Stremio::poll_link() {
	const int gen = link_gen_;
	link_polling_ = true;
	call_link_api("read", "type=Read&code=" + uri_encode(link_.code), [this, gen](bool ok, const Json &result, const std::string &) {
		if (gen != link_gen_) return;
		link_polling_ = false;
		link_poll_in_ = LINK_POLL_SECONDS;
		// Until the code is approved, `read` answers with an error: keep polling.
		if (!ok || !result["authKey"].is_string()) return;
		const std::string token = result["authKey"].as_string();
		stop_link_login();
		link_.status = "Signing in\xE2\x80\xA6";
		Json body = Json::object();
		body.set("type", "LoginWithToken").set("token", token);
		call_api("loginWithToken", body, [this](bool ok2, const Json &auth, const std::string &error) {
			if (!ok2 || !auth["authKey"].is_string()) {
				platform::log("loginWithToken failed: %s", error.c_str());
				start_link_login();
				link_.status = "Sign-in failed: " + error;
				link_.error = true;
				return;
			}
			apply_auth(auth);
			platform::log("signed in as %s", user_email().c_str());
		});
	});
}

// --- data ---------------------------------------------------------------------------

#if defined(STREMIO_DEV)
// Sample library for demo mode: in-progress items and a series watched long
// ago (so the real Cinemeta add-on reports new episodes for it).
static const char *DEMO_LIBRARY = R"([
 {"_id":"tt0903747","name":"Breaking Bad","type":"series","poster":"https://images.metahub.space/poster/medium/tt0903747/img","removed":false,"temp":false,"_mtime":"2026-10-05T20:00:00.000Z","state":{"video_id":"tt0903747:2:5","timeOffset":1200000,"duration":2820000,"lastWatched":"2026-10-05T20:00:00.000Z"}},
 {"_id":"tt15239678","name":"Dune: Part Two","type":"movie","poster":"https://images.metahub.space/poster/medium/tt15239678/img","removed":false,"temp":false,"_mtime":"2026-10-04T20:00:00.000Z","state":{"video_id":"tt15239678","timeOffset":5400000,"duration":9960000,"lastWatched":"2026-10-04T20:00:00.000Z"}},
 {"_id":"tt14452776","name":"The Bear","type":"series","poster":"https://images.metahub.space/poster/medium/tt14452776/img","removed":false,"temp":false,"_mtime":"2026-10-03T20:00:00.000Z","state":{"video_id":"tt14452776:2:3","timeOffset":0,"duration":0,"lastWatched":"2023-07-01T00:00:00.000Z"}}
])";
#endif

void Stremio::refresh() {
	if (!logged_in()) return;
#if defined(STREMIO_DEV)
	if (demo_) {
		pending_syncs_ = 1;
		library_.clear();
		const Json demo = Json::parse(DEMO_LIBRARY); // keep alive for the loop
		for (const Json &d : demo.elements()) {
			LibraryItem item = LibraryItem::from_json(d);
			library_[item.id] = item;
		}
		library_loaded_ = true;
		library_rev++;
		addons_.clear();
		add_extra_addons({ "https://v3-cinemeta.strem.io/manifest.json" }, [this] {
			load_local_addons();
			addons_loaded_ = true;
			addons_rev++;
			after_sync();
		});
		return;
	}
#endif
	pending_syncs_ = 2;
	sync_library();
	sync_addons();
}

void Stremio::sync_library() {
	const int gen = gen_;
	const double started = platform::now();
	Json body = Json::object();
	body.set("authKey", auth_key_).set("collection", LIBRARY_COLLECTION).set("ids", Json::array()).set("all", true);
	call_api("datastoreGet", body, [this, gen, started](bool ok, const Json &result, const std::string &error) {
		if (gen != gen_) return;
		platform::log("startup sync: library %.1f ms", (platform::now() - started) * 1000.0);
		if (!ok) {
			library_error_ = error;
			platform::log("library sync failed: %s", error.c_str());
			// The API answers a revoked key with "Session does not exist".
			std::string e = error;
			for (char &c : e) c = (char)tolower((unsigned char)c);
			if (e.find("session") != std::string::npos || e.find("authkey") != std::string::npos) {
				logout(); // the key was revoked
				return;
			}
		} else {
			library_.clear();
			for (const Json &d : result.elements()) {
				if (d.is_object()) {
					LibraryItem item = LibraryItem::from_json(d);
					library_[item.id] = item;
				}
			}
			library_error_.clear();
			platform::log("library: %zu items", library_.size());
		}
		library_loaded_ = true;
		library_rev++;
		after_sync();
	});
}

void Stremio::sync_addons() {
	const int gen = gen_;
	const double started = platform::now();
	Json body = Json::object();
	body.set("type", "AddonCollectionGet").set("authKey", auth_key_).set("update", true);
	call_api("addonCollectionGet", body, [this, gen, started](bool ok, const Json &result, const std::string &error) {
		if (gen != gen_) return;
		platform::log("startup sync: add-ons %.1f ms", (platform::now() - started) * 1000.0);
		if (!ok) {
			addons_error_ = error;
			platform::log("add-ons sync failed: %s", error.c_str());
		} else {
			addons_.clear();
			for (const Json &d : result["addons"].elements()) {
				if (d.is_object()) addons_.push_back(Addon::from_json(d));
			}
			addons_error_.clear();
		}
		load_local_addons();
		platform::log("add-ons available: %zu", addons_.size());
		auto done = [this, gen] {
			if (gen != gen_) return;
			addons_loaded_ = true;
			addons_rev++;
			after_sync();
		};
#if defined(STREMIO_DEV)
		add_extra_addons({}, done);
#else
		done();
#endif
	});
}

void Stremio::load_local_addons() {
	std::string text;
	if (!platform::read_file(local_addons_path(), text)) return;
	Json arr = Json::parse(text);
	if (!arr.is_array()) return;
	for (const Json &d : arr.elements()) {
		if (!d.is_object()) continue;
		Addon a = Addon::from_json(d);
		if (!a.id.empty() && !is_addon_installed(a)) {
			addons_.push_back(a);
		}
	}
}

void Stremio::save_local_addons() {
	Json arr = Json::array();
	for (const Addon &a : addons_) {
		arr.push(a.to_descriptor_json());
	}
	platform::write_file(local_addons_path(), arr.dump());
}

void Stremio::push_addons(AddonActionCallback cb) {
	save_local_addons();
	if (demo_ || !logged_in()) {
		if (cb) cb(true, "");
		return;
	}
	if (!addons_loaded_ || !addons_error_.empty()) {
		if (cb) cb(false, "account add-ons have not been synced");
		return;
	}
	Json arr = Json::array();
	for (const Addon &a : addons_) {
		arr.push(a.to_descriptor_json());
	}
	Json body = Json::object();
	body.set("type", "AddonCollectionSet").set("authKey", auth_key_).set("addons", arr);
	call_api("addonCollectionSet", body, [cb](bool ok, const Json &, const std::string &error) {
		if (!ok) platform::log("addonCollectionSet failed: %s", error.c_str());
		if (cb) cb(ok, error);
	});
}

bool Stremio::is_addon_installed(const Addon &addon) const {
	for (const Addon &a : addons_) {
		if (!addon.id.empty() && a.id == addon.id) return true;
		if (!addon.transport_url.empty() && a.transport_url == addon.transport_url) return true;
	}
	return false;
}

void Stremio::install_addon(const Addon &addon, AddonActionCallback cb) {
	if (is_addon_installed(addon)) {
		if (cb) cb(false, addon.name + " is already installed");
		return;
	}
	// If the community catalog descriptor only had a partial manifest, fetch the live manifest first
	if (!addon.transport_url.empty() && addon.resources.elements().empty() && addon.catalogs.empty()) {
		install_addon_url(addon.transport_url, cb);
		return;
	}
	addons_.push_back(addon);
	addons_rev++;
	load_board();
	push_addons([addon, cb](bool ok, const std::string &err) {
		if (cb) cb(true, ok ? ("Installed " + addon.name) : ("Installed " + addon.name + " (local; account sync: " + err + ")"));
	});
}

void Stremio::install_addon_url(const std::string &manifest_url, AddonActionCallback cb) {
	std::string url = trim(manifest_url);
	if (url.rfind("stremio://", 0) == 0) {
		url = "https://" + url.substr(10);
	}
	if (url.empty()) {
		if (cb) cb(false, "Enter a manifest.json URL");
		return;
	}
	const int gen = gen_;
	fetch_json(url, [this, gen, url, cb](bool ok, const Json &manifest, const std::string &error) {
		if (gen != gen_) return;
		if (!ok || !manifest.is_object() || !manifest["id"].is_string()) {
			if (cb) cb(false, "Couldn't load add-on manifest: " + (error.empty() ? "invalid manifest.json" : error));
			return;
		}
		Json d = Json::object();
		d.set("transportUrl", url).set("transportName", "http").set("manifest", manifest);
		Json flags = Json::object();
		flags.set("official", false).set("protected", false);
		d.set("flags", flags);
		Addon addon = Addon::from_json(d);
		if (is_addon_installed(addon)) {
			if (cb) cb(false, addon.name + " is already installed");
			return;
		}
		addons_.push_back(addon);
		addons_rev++;
		load_board();
		push_addons([addon, cb](bool ok2, const std::string &err) {
			if (cb) cb(true, ok2 ? ("Installed " + addon.name) : ("Installed " + addon.name + " (local; account sync: " + err + ")"));
		});
	});
}

void Stremio::uninstall_addon(const Addon &addon, AddonActionCallback cb) {
	if (addon.is_protected || addon.id == "com.linvo.cinemeta") {
		if (cb) cb(false, addon.name + " is a protected core add-on and cannot be removed");
		return;
	}
	auto it = std::remove_if(addons_.begin(), addons_.end(), [&](const Addon &a) {
		return (!addon.id.empty() && a.id == addon.id) || (!addon.transport_url.empty() && a.transport_url == addon.transport_url);
	});
	if (it == addons_.end()) {
		if (cb) cb(false, addon.name + " is not installed");
		return;
	}
	addons_.erase(it, addons_.end());
	addons_rev++;
	load_board();
	push_addons([addon, cb](bool ok, const std::string &err) {
		if (cb) cb(true, ok ? ("Uninstalled " + addon.name) : ("Uninstalled " + addon.name + " locally (account sync: " + err + ")"));
	});
}

void Stremio::fetch_official_addons() {
	if (official_addons_loading_) return;
	official_addons_loading_ = true;
	const int gen = gen_;

	if (official_addons_.empty()) {
		merge_addons_into(official_addons_, build_featured_official_addons(), true);
		for (const Addon &a : addons_) {
			if (a.is_official || a.is_protected) {
				bool exists = false;
				for (const Addon &ex : official_addons_) {
					if (ex.id == a.id || ex.transport_url == a.transport_url) { exists = true; break; }
				}
				if (!exists) official_addons_.push_back(a);
			}
		}
		community_addons_rev++;
	}

	fetch_json("https://v3-cinemeta.strem.io/addon_catalog/all/official.json",
			[this, gen](bool ok, const Json &json, const std::string &) {
				if (gen != gen_) return;
				if (ok && json["addons"].is_array()) {
					merge_addons_into(official_addons_, json["addons"], true);
				}
				official_addons_loading_ = false;
				community_addons_rev++;
				platform::log("official add-ons loaded: %zu", official_addons_.size());
			});
}

void Stremio::fetch_community_addons() {
	if (community_addons_loading_) return;
	community_addons_loading_ = true;
	community_addons_error_.clear();
	const int gen = gen_;

	if (community_addons_.empty()) {
		merge_addons_into(community_addons_, build_featured_community_addons(), false);
		community_addons_rev++;
	}

	fetch_json("https://v3-cinemeta.strem.io/addon_catalog/all/community.json",
			[this, gen](bool ok, const Json &json, const std::string &error) {
				if (gen != gen_) return;
				if (ok && json["addons"].is_array()) {
					merge_addons_into(community_addons_, json["addons"], false);
				} else if (!ok && community_addons_error_.empty()) {
					community_addons_error_ = error;
				}
				community_addons_loading_ = false;
				community_addons_loaded_ = true;
				community_addons_rev++;
				platform::log("community add-ons loaded: %zu", community_addons_.size());
			});
}

void Stremio::fetch_stremio_addons_net() {
	if (stremio_addons_net_loading_) return;
	stremio_addons_net_loading_ = true;
	stremio_addons_net_error_.clear();
	const int gen = gen_;

	std::vector<std::string> urls;
	urls.push_back("https://stremio-addons.net/api/v0/addons?sort=popular&limit=100");
	urls.push_back("https://stremio-addons.net/api/v0/addons?sort=featured&limit=60");

	// Also query any installed addon_catalog add-on (e.g. stremio-addons.net catalog add-on installed in user's account)
	for (const Addon &a : addons_) {
		const Json &m = a.raw["manifest"].is_object() ? a.raw["manifest"] : a.raw;
		for (const Json &ac : m["addonCatalogs"].elements()) {
			const std::string t = ac["type"].as_string("all");
			const std::string id = ac["id"].as_string("");
			if (!id.empty()) {
				const std::string u = a.resource_url("addon_catalog", t, id);
				if (!u.empty() && std::find(urls.begin(), urls.end(), u) == urls.end()) {
					urls.push_back(u);
				}
			}
		}
	}

	auto remaining = std::make_shared<int>((int)urls.size());
	for (const std::string &u : urls) {
		fetch_json(u, [this, gen, remaining](bool ok, const Json &json, const std::string &error) {
			if (gen != gen_) return;
			if (ok) {
				if (json["addons"].is_array()) {
					merge_addons_into(stremio_addons_net_, json["addons"], false);
				} else if (json.is_array()) {
					merge_addons_into(stremio_addons_net_, json, false);
				}
				community_addons_rev++;
			} else if (stremio_addons_net_error_.empty()) {
				stremio_addons_net_error_ = error;
			}
			if (--*remaining == 0) {
				stremio_addons_net_loading_ = false;
				community_addons_rev++;
				platform::log("stremio-addons.net add-ons loaded: %zu", stremio_addons_net_.size());
			}
		});
	}
}

#if defined(STREMIO_DEV)
// Fetches `urls` plus the add-ons in STREMIO_PS4_DEMO_ADDONS (comma-separated
// manifest URLs), used on top of the account's but never saved to it, and
// appends them to addons_ in that order, then calls `done`.
void Stremio::add_extra_addons(std::vector<std::string> urls, std::function<void()> done) {
	if (const char *env = getenv("STREMIO_PS4_DEMO_ADDONS")) {
		const std::string list = env;
		for (size_t start = 0; start < list.size();) {
			size_t end = list.find(',', start);
			if (end == std::string::npos) end = list.size();
			std::string u = list.substr(start, end - start);
			u.erase(0, u.find_first_not_of(' '));
			u.erase(u.find_last_not_of(' ') + 1);
			if (!u.empty()) urls.push_back(u);
			start = end + 1;
		}
	}
	if (urls.empty()) {
		done();
		return;
	}
	auto remaining = std::make_shared<int>((int)urls.size());
	auto loaded = std::make_shared<std::vector<std::pair<size_t, Addon>>>();
	for (size_t i = 0; i < urls.size(); i++) {
		const std::string url = urls[i];
		fetch_json(url, [this, url, i, remaining, loaded, done](bool ok, const Json &manifest, const std::string &error) {
			if (ok) {
				Json d = Json::object();
				d.set("transportUrl", url).set("manifest", manifest);
				loaded->push_back({ i, Addon::from_json(d) });
				platform::log("extra add-on: %s", urls::for_log(url).c_str());
			} else {
				platform::log("extra add-on %s failed: %s", urls::for_log(url).c_str(), error.c_str());
				if (demo_) addons_error_ = error;
			}
			if (--*remaining > 0) return;
			std::sort(loaded->begin(), loaded->end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			for (auto &entry : *loaded) addons_.push_back(entry.second);
			done();
		});
	}
}
#endif

void Stremio::after_sync() {
	if (--pending_syncs_ > 0) return;
	load_board();
	pull_notifications();
	if (profiles::kids_mode()) queue_kids_scan_library();
}

// --- Continue watching ----------------------------------------------------------------

int Stremio::notification_count(const std::string &meta_id) const {
	auto it = notifications_.find(meta_id);
	return it == notifications_.end() ? 0 : it->second.count;
}

int64_t Stremio::cw_time(const LibraryItem &item) const {
	auto it = notifications_.find(item.id);
	return (it != notifications_.end() && it->second.count > 0) ? it->second.newest : item.mtime;
}

std::vector<const LibraryItem *> Stremio::continue_watching() const {
	const bool kids = profiles::kids_mode();
	const int max_age = profiles::kids_max_age();
	auto allowed_item = [&](const LibraryItem *item) {
		if (!item) return false;
		if (!kids) return true;
		return content_filter::allow_library_in_kids_mode(
				*item, kids_rated_for(item->id), kids_genres_for(item->id), max_age);
	};

	if (profiles::uses_local_watch_state()) {
		std::vector<const LibraryItem *> local = profiles::continue_watching();
		if (kids) {
			local.erase(std::remove_if(local.begin(), local.end(),
					[&](const LibraryItem *it) { return !allowed_item(it); }), local.end());
		}
		if (local.size() > CATALOG_PREVIEW_SIZE) local.resize(CATALOG_PREVIEW_SIZE);
		return local;
	}
	std::vector<const LibraryItem *> items;
	for (const auto &kv : library_) {
		const LibraryItem &item = kv.second;
		if (!item.is_live() && (item.is_in_continue_watching() || notification_count(item.id) > 0) &&
				allowed_item(&item)) {
			items.push_back(&item);
		}
	}
	std::sort(items.begin(), items.end(), [this](const LibraryItem *a, const LibraryItem *b) { return cw_time(*a) > cw_time(*b); });
	if (items.size() > CATALOG_PREVIEW_SIZE) items.resize(CATALOG_PREVIEW_SIZE);
	return items;
}

void Stremio::dismiss_from_continue_watching(const std::string &id) {
	const LibraryItem *stored = profiles::uses_local_watch_state()
			? profiles::progress(id)
			: library_item(id);
	if (!stored) return;
	LibraryItem item = *stored;
	item.time_offset = 0;
	if (item.temp) {
		item.removed = true;
		item.temp = false;
	}
	notifications_.erase(id);
	notifications_rev++;
	if (profiles::uses_local_watch_state()) {
		profiles::save_progress(item);
		library_rev++;
	} else {
		push_library_item(item);
	}
}

// --- Notifications: port of models/ctx/update_notifications.rs -------------------------

void Stremio::update_calendar_from_meta(const MetaItem &meta) {
	if (meta.id.empty() || meta.videos.empty()) return;
	// Remove previous entries for this series
	calendar_episodes_.erase(
			std::remove_if(calendar_episodes_.begin(), calendar_episodes_.end(),
					[&](const CalendarEpisode &e) { return e.meta_id == meta.id; }),
			calendar_episodes_.end());

	const int64_t now = std::max<int64_t>(platform::unix_time(), 1793779200LL);
	// Never include ended series (e.g. Archer 2009–2023) in the Upcoming & Recent Calendar
	if (meta.is_ended_series(now)) {
		calendar_rev++;
		return;
	}

	// If every dated episode in this series aired more than 120 days ago and none are in the future,
	// the series is not currently airing and does not belong in the Upcoming & Recent Calendar.
	const int64_t min_window = now - 30LL * 86400LL;  // 30 days ago (recently aired)
	const int64_t max_window = now + 180LL * 86400LL; // 180 days ahead (upcoming)

	for (const Video &v : meta.videos) {
		if (v.season <= 0) continue; // skip specials
		if (v.released <= 0 || v.released_date.empty()) continue;
		if (v.released < min_window || v.released > max_window) continue;
		CalendarEpisode ce;
		ce.meta_id = meta.id;
		ce.series_name = meta.name;
		ce.poster = meta.poster.empty() ? ("https://images.metahub.space/poster/medium/" + meta.id + "/img") : meta.poster;
		ce.thumbnail = v.thumbnail;
		ce.video_id = v.id;
		ce.episode_title = v.title.empty() ? ("Episode " + std::to_string(v.episode)) : v.title;
		ce.season = v.season;
		ce.episode = v.episode;
		ce.released = v.released;
		ce.released_date = v.released_date;
		ce.is_today = (std::llabs(v.released - now) < 43200LL);
		ce.is_upcoming = (!ce.is_today && v.released > now);
		calendar_episodes_.push_back(std::move(ce));
	}

	// Sort upcoming soonest first, followed by recently aired newest first
	std::sort(calendar_episodes_.begin(), calendar_episodes_.end(), [now](const CalendarEpisode &a, const CalendarEpisode &b) {
		const bool a_up = a.released >= now - 43200LL;
		const bool b_up = b.released >= now - 43200LL;
		if (a_up != b_up) return a_up > b_up;
		if (a_up) return a.released < b.released;
		return a.released > b.released;
	});
	calendar_rev++;
}

std::vector<CalendarEpisode> Stremio::calendar_episodes() const {
	if (!profiles::kids_mode()) return calendar_episodes_;
	const int max_age = profiles::kids_max_age();
	std::vector<CalendarEpisode> filtered;
	filtered.reserve(calendar_episodes_.size());
	for (const CalendarEpisode &ce : calendar_episodes_) {
		LibraryItem tmp;
		tmp.id = ce.meta_id;
		tmp.name = ce.series_name;
		tmp.type = "series";
		if (const LibraryItem *li = library_item(ce.meta_id)) tmp.rated = li->rated;
		if (content_filter::allow_library_in_kids_mode(
				tmp, kids_rated_for(ce.meta_id), kids_genres_for(ce.meta_id), max_age)) {
			filtered.push_back(ce);
		}
	}
	return filtered;
}

bool Stremio::is_watched(const std::string &meta_id, const std::string &video_id) const {
	const LibraryItem *item = profiles::uses_local_watch_state()
			? profiles::progress(meta_id)
			: library_item(meta_id);
	if (!item) return false;
	if (!video_id.empty()) {
		if (item->watched_videos.count(video_id) > 0) return true;
		if (item->video_id == video_id && item->flagged_watched > 0) return true;
		return false;
	}
	return item->flagged_watched > 0 || item->times_watched > 0 || !item->watched_videos.empty();
}

void Stremio::set_watched(const MetaItem &meta, const std::string &video_id, bool watched) {
	if (meta.id.empty()) return;
	LibraryItem item;
	const LibraryItem *profile_item = profiles::uses_local_watch_state() ? profiles::progress(meta.id) : nullptr;
	const LibraryItem *existing = profiles::uses_local_watch_state()
			? profile_item
			: library_item(meta.id);
	if (existing) {
		item = *existing;
		if (!meta.name.empty()) item.name = meta.name;
		if (!meta.type.empty()) item.type = meta.type;
		if (!meta.poster.empty()) item.poster = meta.poster;
	} else {
		item = LibraryItem::from_meta(meta, platform::unix_time());
	}
	const std::string vid = video_id.empty() ? meta.id : video_id;
	if (watched) {
		item.watched_videos.insert(vid);
		item.flagged_watched = 1;
		if (item.times_watched == 0) item.times_watched = 1;
		if (item.video_id == vid) item.time_offset = 0;
		item.last_watched = platform::unix_time();
	} else {
		item.watched_videos.erase(vid);
		if (item.video_id == vid || video_id.empty()) {
			item.flagged_watched = 0;
			item.time_offset = 0;
		}
		if (video_id.empty()) {
			item.watched_videos.clear();
			item.times_watched = 0;
		}
	}
	if (profiles::uses_local_watch_state()) {
		profiles::save_progress(item);
		library_rev++;
	} else {
		push_library_item(item);
	}
}

bool Stremio::toggle_watched(const MetaItem &meta, const std::string &video_id) {
	const bool now_watched = !is_watched(meta.id, video_id);
	set_watched(meta, video_id, now_watched);
	return now_watched;
}

void Stremio::pull_notifications() {
	std::vector<const LibraryItem *> pull;
	for (const auto &kv : library_) {
		if (kv.second.should_pull_notifications()) pull.push_back(&kv.second);
	}
	std::sort(pull.begin(), pull.end(), [](const LibraryItem *a, const LibraryItem *b) { return a->mtime > b->mtime; });
	if (pull.empty()) return;

	// AggrRequest::CatalogsFiltered over `lastVideosIds` catalogs.
	auto results = std::make_shared<std::map<std::string, MetaItem>>();
	auto remaining = std::make_shared<int>(0);
	std::vector<std::string> urls;
	for (const Addon &addon : addons_) {
		for (const Catalog &cat : addon.catalogs) {
			if (!cat.are_extra_names_supported({ "lastVideosIds" })) continue;
			std::vector<std::string> ids;
			for (const LibraryItem *item : pull) {
				if (cat.type == item->type && addon.catalog_resource_supports(item->id, item->type) &&
						addon.manifest_supports(item->id, item->type)) {
					ids.push_back(item->id);
				}
			}
			if (ids.empty()) continue;
			const ExtraProp *prop = cat.extra_prop("lastVideosIds");
			const size_t limit = (size_t)std::min(prop ? prop->options_limit : 1, NOTIFICATION_ITEMS_COUNT);
			if (ids.size() > limit) ids.resize(limit);
			std::sort(ids.begin(), ids.end()); // stable order improves add-on caching
			std::string joined;
			for (size_t i = 0; i < ids.size(); i++) joined += (i ? "," : "") + ids[i];
			const std::string url = addon.resource_url("catalog", cat.type, cat.id, { { "lastVideosIds", joined } });
			if (!url.empty()) urls.push_back(url);
		}
	}
	*remaining = (int)urls.size();
	const int gen = gen_;
	struct WarmSeries {
		std::string id, name, poster;
	};
	auto warm_list = std::make_shared<std::vector<WarmSeries>>();
	for (const LibraryItem *item : pull) {
		if (item && item->type == "series") {
			warm_list->push_back({ item->id, item->name, item->poster });
			if (warm_list->size() >= 8) break;
		}
	}
	auto warm_calendar = [this, gen, warm_list](const std::map<std::string, MetaItem> &already) {
		if (gen != gen_) return;
		size_t warmed = 0;
		for (const WarmSeries &ws : *warm_list) {
			if (already.count(ws.id)) continue;
			if (warmed++ >= 4) break;
			request_meta(
					"series", ws.id,
					[this, ws](bool ok, const MetaItem &m, const std::string &) {
						if (!ok || m.videos.empty()) return;
						MetaItem copy = m;
						if (copy.name.empty()) copy.name = ws.name;
						if (copy.poster.empty()) copy.poster = ws.poster;
						update_calendar_from_meta(copy);
					},
					-2);
		}
	};
	if (urls.empty()) {
		warm_calendar(*results);
		return;
	}
	for (const std::string &url : urls) {
		fetch_json(
				url,
				[this, gen, results, remaining, warm_calendar](bool ok, const Json &json, const std::string &) {
					if (gen != gen_) return;
					std::vector<MetaItem> metas;
					if (ok && metas_from_response(json, metas)) {
						for (MetaItem &m : metas) {
							if (!m.videos.empty() && !results->count(m.id)) (*results)[m.id] = m;
						}
					}
					if (--*remaining > 0) return;
					// Videos released after the item was last watched (and not in the future).
					const int64_t now = platform::unix_time();
					notifications_.clear();
					for (const auto &kv : library_) {
						const LibraryItem &item = kv.second;
						auto it = results->find(item.id);
						if (!item.should_pull_notifications() || it == results->end()) continue;
						if (it->second.name.empty()) it->second.name = item.name;
						if (it->second.poster.empty()) it->second.poster = item.poster;
						update_calendar_from_meta(it->second);
						if (item.last_watched == 0) continue;
						Notif n;
						std::vector<std::string> seen;
						for (const Video &v : it->second.videos) {
							if (v.released > 0 && item.last_watched < v.released && v.released <= now &&
									std::find(seen.begin(), seen.end(), v.id) == seen.end()) {
								seen.push_back(v.id);
								n.count++;
								n.newest = std::max(n.newest, v.released);
							}
						}
						if (n.count > 0) notifications_[item.id] = n;
					}
					platform::log("notifications: %zu items with new episodes", notifications_.size());
					notifications_rev++;
					warm_calendar(*results);
				},
				-2);
	}
}

// --- Kids Mode Age-Rating Scanner & Filtering -------------------------------------------

std::string Stremio::kids_rated_for(const std::string &id) const {
	auto rc = ratings_cache_.find(id);
	if (rc != ratings_cache_.end() && !rc->second.rated.empty()) return rc->second.rated;
	return "";
}

std::vector<std::string> Stremio::kids_genres_for(const std::string &id) const {
	return {};
}

bool Stremio::is_allowed_for_active_profile(const MetaItem &meta) const {
	if (!profiles::kids_mode()) return true;
	return content_filter::allow_in_kids_mode(
			meta, kids_rated_for(meta.id), kids_genres_for(meta.id), profiles::kids_max_age());
}

void Stremio::queue_kids_scan(const std::vector<MetaItem> &items) {
	(void)items;
}

void Stremio::queue_kids_scan_library() {
}

// --- Board: port of models/catalogs_with_extra.rs with no extra --------------------------

void Stremio::load_board() {
	board_.clear();
	std::vector<BoardRow> deferred_torbox_rows;
	for (const Addon &addon : addons_) {
		for (const Catalog &cat : addon.catalogs) {
			if (!cat.are_extra_names_supported({})) continue;
			const std::string url = addon.resource_url("catalog", cat.type, cat.id);
			if (url.empty()) continue;
			BoardRow row;
			const std::string type_lbl = (cat.type == "tv") ? "Live TV" : capitalize(cat.type);
			row.title = (cat.name.empty() ? cat.id : cat.name) + " - " + type_lbl;
			row.url = url;
			if (is_deferred_torbox_catalog(cat.type, cat.name)) {
				deferred_torbox_rows.push_back(std::move(row));
			} else {
				board_.push_back(std::move(row));
			}
		}
	}
	board_.insert(board_.end(), std::make_move_iterator(deferred_torbox_rows.begin()),
			std::make_move_iterator(deferred_torbox_rows.end()));
	// Built-in Live TV Channels row on the Home Board.
	{
		BoardRow live_row;
		live_row.title = "Live TV Channels - Live TV";
		live_row.loading = false;
		for (size_t i = 0; i < BUILTIN_LIVE_CHANNEL_COUNT; i++) {
			MetaItem ch = make_builtin_live_meta(BUILTIN_LIVE_CHANNELS[i]);
			live_row.items.push_back(std::move(ch));
		}
		if (!live_row.items.empty()) board_.push_back(std::move(live_row));
	}
	board_rev++;
	platform::log("board: loading %zu rows", board_.size());
	const int gen = gen_;
	const int bgen = ++board_gen_;
	fetch_rows(board_, board_rev, [this, gen, bgen] { return gen == gen_ && bgen == board_gen_; });
}

void Stremio::fetch_rows(std::vector<BoardRow> &rows, int &rev, std::function<bool()> current,
		const std::string &person_filter) {
	const double started = platform::now();
	auto first_board_result = std::make_shared<bool>(false);
	const bool is_board = &rows == &board_;
	for (size_t i = 0; i < rows.size(); i++) {
		if (rows[i].url.empty()) continue;
		const std::string row_url = rows[i].url;
		fetch_json(row_url, [this, &rows, &rev, current, row_url, person_filter, started, first_board_result, is_board](bool ok, const Json &json, const std::string &error) {
			if (!current()) return;
			// Find row by URL (since person filmography rows may be inserted at the front)
			BoardRow *target = nullptr;
			for (BoardRow &r : rows) {
				if (r.url == row_url) {
					target = &r;
					break;
				}
			}
			if (!target) return;
			target->loading = false;
			std::vector<MetaItem> metas;
			if (ok && metas_from_response(json, metas)) {
				if (!person_filter.empty()) {
					std::vector<MetaItem> filtered;
					for (MetaItem &m : metas) {
						if (m.involves_person(person_filter)) {
							const std::string role = m.person_role(person_filter);
							if (!role.empty()) {
								m.release_info = m.release_info.empty() ? role : (m.release_info + " \xC2\xB7 " + role);
							}
							filtered.push_back(std::move(m));
						}
					}
					metas = std::move(filtered);
				}
				if (metas.size() > BOARD_ROW_SIZE) metas.resize(BOARD_ROW_SIZE);
				if (profiles::kids_mode()) queue_kids_scan(metas);
				target->items = std::move(metas);
				if (is_board && !target->items.empty() && !*first_board_result) {
					*first_board_result = true;
					platform::log("startup sync: first catalog with items %.1f ms after board requests",
							(platform::now() - started) * 1000.0);
				}
			} else {
				target->error = ok ? "unexpected catalog response" : error;
			}
			rev++;
		}, 1);
	}
}

// --- Discover (models/catalog_with_filters.rs) ------------------------------------------

namespace {

// A catalog belongs in Discover when it either needs no extras, or its only
// required extra is a filter with selectable options (e.g. Cinemeta's "Year"
// catalog, where `genre` is required and holds the list of years).
bool is_discover_catalog(const Addon &addon, const Catalog &cat, DiscoverCatalog &out) {
	if (cat.type.empty() || addon.resource_url("catalog", cat.type, cat.id).empty()) return false;
	std::string filter_name;
	bool filter_required = false;
	std::vector<std::string> filter_options;
	for (const ExtraProp &e : cat.extra) {
		if (e.name == "search" || e.name == "lastVideosIds" || e.name == "calendarVideosIds") {
			if (e.is_required) return false;
			continue;
		}
		if (e.name == "skip") {
			if (e.is_required) return false;
			continue;
		}
		if (!e.options.empty() && filter_name.empty()) {
			filter_name = e.name;
			filter_required = e.is_required;
			filter_options = e.options;
		} else if (e.is_required) {
			return false;
		}
	}
	out = DiscoverCatalog();
	out.addon_id = addon.id;
	out.addon_name = addon.name;
	out.type = cat.type;
	out.id = cat.id;
	out.name = cat.name.empty() ? (addon.name.empty() ? cat.id : addon.name) : cat.name;
	out.filter_name = filter_name;
	out.filter_required = filter_required;
	out.filter_options = std::move(filter_options);
	out.supports_skip = cat.extra_prop("skip") != nullptr;
	return true;
}

} // namespace

std::vector<std::string> Stremio::discover_types() const {
	const bool kids = profiles::kids_mode();
	std::vector<std::string> types;
	for (const Addon &addon : addons_) {
		if (kids && !content_filter::is_kids_safe_addon(addon)) continue;
		for (const Catalog &cat : addon.catalogs) {
			if (kids && (cat.type == "tv" || cat.type == "channel" || !content_filter::is_kids_safe_catalog_name(cat.name))) {
				continue;
			}
			DiscoverCatalog dc;
			if (!is_discover_catalog(addon, cat, dc)) continue;
			if (std::find(types.begin(), types.end(), dc.type) == types.end()) types.push_back(dc.type);
		}
	}
	if (std::find(types.begin(), types.end(), "tv") == types.end()) {
		types.push_back("tv");
	}
	auto rank = [](const std::string &t) { return t == "movie" ? 0 : t == "series" ? 1 : t == "tv" ? 2 : 3; };
	std::stable_sort(types.begin(), types.end(), [&](const std::string &a, const std::string &b) {
		return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
	});
	return types;
}

std::vector<DiscoverCatalog> Stremio::discover_catalogs(const std::string &type) const {
	const bool kids = profiles::kids_mode();
	const int max_age = profiles::kids_max_age();
	auto filter_cat_options = [&](DiscoverCatalog &dc) {
		if (!kids || dc.filter_options.empty()) return;
		std::vector<std::string> safe;
		for (const std::string &opt : dc.filter_options) {
			if (content_filter::is_kids_safe_genre(opt, max_age)) safe.push_back(opt);
		}
		dc.filter_options = std::move(safe);
	};

	std::vector<DiscoverCatalog> out;
	for (const Addon &addon : addons_) {
		if (kids && !content_filter::is_kids_safe_addon(addon)) continue;
		for (const Catalog &cat : addon.catalogs) {
			if (!type.empty() && cat.type != type) continue;
			if (kids && (cat.type == "tv" || cat.type == "channel" || !content_filter::is_kids_safe_catalog_name(cat.name))) {
				continue;
			}
			DiscoverCatalog dc;
			if (is_discover_catalog(addon, cat, dc)) {
				filter_cat_options(dc);
				out.push_back(std::move(dc));
			}
		}
	}
	if (type == "tv") {
		DiscoverCatalog dc;
		dc.addon_id = "builtin.livetv";
		dc.addon_name = "Live TV Channels";
		dc.type = "tv";
		dc.id = "livetv_featured";
		dc.name = kids ? "Kids Science Live TV" : "24/7 Live TV Channels";
		dc.filter_name = "";
		dc.filter_required = false;
		dc.filter_options = kids ? std::vector<std::string>{ "Science" }
				: std::vector<std::string>{ "News", "Science", "Sports", "Documentary" };
		dc.supports_skip = false;
		out.push_back(std::move(dc));
	}
	if (type == "movie" || type == "series") {
		struct BuiltinSource {
			const char *id;
			const char *name;
		};
		static const BuiltinSource SOURCES[] = {
			{ "atp", "Apple TV+" },
			{ "dnp", "Disney+" },
			{ "hbm", "HBO Max" },
			{ "hlu", "Hulu" },
			{ "nfx", "Netflix" },
			{ "pmp", "Paramount+" },
			{ "pcp", "Peacock" },
			{ "amp", "Prime Video" },
		};
		static const std::vector<std::string> DEFAULT_GENRES = {
			"Action", "Adventure", "Animation", "Biography", "Comedy", "Crime",
			"Documentary", "Drama", "Family", "Fantasy", "History", "Horror",
			"Music", "Mystery", "Romance", "Sci-Fi", "Sport", "Thriller", "War", "Western"
		};
		for (const BuiltinSource &src : SOURCES) {
			bool already = false;
			for (const DiscoverCatalog &existing : out) {
				if (existing.id == src.id || existing.name == src.name ||
						(std::string(src.id) == "hbm" && existing.name == "Max")) {
					already = true;
					break;
				}
			}
			if (!already) {
				DiscoverCatalog dc;
				dc.addon_id = "builtin.streaming";
				dc.addon_name = "Streaming Catalogs";
				dc.type = type;
				dc.id = src.id;
				dc.name = src.name;
				dc.filter_name = ""; // filtered client-side when a genre is chosen
				dc.filter_required = false;
				dc.filter_options = DEFAULT_GENRES;
				filter_cat_options(dc);
				dc.supports_skip = true;
				out.push_back(std::move(dc));
			}
		}
	}
	std::stable_partition(out.begin(), out.end(), [](const DiscoverCatalog &cat) {
		return !is_deferred_torbox_catalog(cat.type, cat.name);
	});
	return out;
}

void Stremio::fetch_discover(const DiscoverCatalog &cat, const std::string &filter_value, int skip, DiscoverCallback cb) {
	const bool kids = profiles::kids_mode();
	auto finish_with = [&](std::vector<MetaItem> metas) {
		if (kids) {
			queue_kids_scan(metas);
			metas.erase(std::remove_if(metas.begin(), metas.end(),
					[&](const MetaItem &m) { return !is_allowed_for_active_profile(m); }), metas.end());
		}
		cb(true, metas, "");
	};

	if (cat.addon_id == "builtin.livetv") {
		std::vector<MetaItem> metas;
		for (size_t i = 0; i < BUILTIN_LIVE_CHANNEL_COUNT; i++) {
			const BuiltinLiveChannel &ch = BUILTIN_LIVE_CHANNELS[i];
			if (!filter_value.empty() && filter_value != ch.genre) continue;
			metas.push_back(make_builtin_live_meta(ch));
		}
		finish_with(std::move(metas));
		return;
	}
	std::string url;
	const bool client_genre_filter = (cat.filter_name.empty() && !filter_value.empty());
	if (cat.addon_id == "builtin.streaming") {
		url = "https://7a82163c306e-stremio-netflix-catalog-addon.baby-beamup.club/catalog/" + cat.type + "/" + cat.id;
		if (skip > 0 && cat.supports_skip) {
			url += "/skip=" + std::to_string(skip);
		}
		url += ".json";
	} else {
		const Addon *matched = nullptr;
		for (const Addon &addon : addons_) {
			if (addon.id == cat.addon_id && !addon.resource_url("catalog", cat.type, cat.id).empty()) {
				matched = &addon;
				break;
			}
		}
		if (!matched) {
			std::vector<MetaItem> empty;
			cb(false, empty, "Add-on not available");
			return;
		}
		std::vector<std::pair<std::string, std::string>> extra;
		if (!cat.filter_name.empty() && !filter_value.empty()) {
			extra.push_back({ cat.filter_name, filter_value });
		} else if (cat.filter_required && !cat.filter_options.empty()) {
			extra.push_back({ cat.filter_name, cat.filter_options[0] });
		}
		if (skip > 0 && cat.supports_skip) {
			extra.push_back({ "skip", std::to_string(skip) });
		}
		url = matched->resource_url("catalog", cat.type, cat.id, extra);
	}
	if (url.empty()) {
		std::vector<MetaItem> empty;
		cb(false, empty, "Unsupported catalog URL");
		return;
	}
	const std::string cache_key = url + "|" + (client_genre_filter ? filter_value : "");
	auto cached_it = discover_raw_cache_.find(cache_key);
	if (cached_it != discover_raw_cache_.end()) {
		finish_with(cached_it->second);
		return;
	}

	const int gen = gen_;
	fetch_json(url, [this, gen, cb, client_genre_filter, filter_value, cache_key](bool ok, const Json &json, const std::string &error) {
		if (gen != gen_) return;
		std::vector<MetaItem> metas;
		if (ok && metas_from_response(json, metas)) {
			if (client_genre_filter && !filter_value.empty()) {
				std::string want = filter_value;
				for (char &c : want) c = (char)tolower((unsigned char)c);
				std::vector<MetaItem> filtered;
				for (MetaItem &m : metas) {
					bool match = false;
					for (const std::string &g : m.genres) {
						std::string gl = g;
						for (char &c : gl) c = (char)tolower((unsigned char)c);
						if (gl.find(want) != std::string::npos || want.find(gl) != std::string::npos) {
							match = true;
							break;
						}
					}
					if (match) filtered.push_back(std::move(m));
				}
				// If items had genre tags, use filtered list; if catalog omitted genre tags on preview items, keep all
				if (!filtered.empty()) metas = std::move(filtered);
			}
			if (discover_raw_cache_.size() >= 16 && discover_raw_cache_.find(cache_key) == discover_raw_cache_.end()) {
				discover_raw_cache_.erase(discover_raw_cache_.begin());
			}
			discover_raw_cache_[cache_key] = metas;
			if (profiles::kids_mode()) {
				queue_kids_scan(metas);
				metas.erase(std::remove_if(metas.begin(), metas.end(),
						[&](const MetaItem &m) { return !is_allowed_for_active_profile(m); }), metas.end());
			}
			cb(true, metas, "");
		} else {
			cb(false, metas, ok ? "unexpected catalog response" : error);
		}
	}, 1);
}

// --- Search & Actor / Director Filmography --------------------------------------

void Stremio::set_search_person_only(bool person_only) {
	if (search_person_only_ == person_only) return;
	search_person_only_ = person_only;
	if (!search_query_.empty()) {
		const std::string q = search_query_;
		search_query_.clear();
		search(q);
	}
}

void Stremio::search_person(const std::string &person_name) {
	search_person_only_ = true;
	search_query_.clear();
	search(person_name);
}

std::vector<BoardRow> Stremio::search_results() const {
	std::vector<BoardRow> out;
	for (const BoardRow &row : search_) {
		if (!row.loading && row.error.empty() && row.items.empty() && !row.is_person_row) continue;
		out.push_back(row);
	}
	return out;
}

void Stremio::search(const std::string &query) {
	search_query_ = query;
	search_.clear();
	const int gen = ++search_gen_;
	search_rev++;
	const std::string trimmed_q = trim(query);
	if (trimmed_q.empty()) return;

	// Normalize long or punctuation-heavy titles (e.g. colons, hyphens, subtitles, years)
	// so catalog search endpoints respond quickly and reliably.
	auto normalize_for_catalog = [](const std::string &raw) -> std::string {
		std::string cleaned;
		cleaned.reserve(raw.size());
		bool last_space = true;
		for (size_t i = 0; i < raw.size(); i++) {
			unsigned char c = (unsigned char)raw[i];
			if (c == ':' || c == ';' || c == '-' || c == '/' || c == '\\' || c == '|' || c == '!' || c == '?') {
				if (!last_space) {
					cleaned += ' ';
					last_space = true;
				}
			} else if (c == '\'' || c == '"' || c == '(' || c == ')' || c == '[' || c == ']') {
				continue;
			} else if (std::isspace(c)) {
				if (!last_space) {
					cleaned += ' ';
					last_space = true;
				}
			} else {
				cleaned += (char)c;
				last_space = false;
			}
		}
		cleaned = trim(cleaned);
		// Cinemeta's search router slows down significantly on >48 char queries;
		// cap at a clean word boundary around 48 chars if needed.
		if (cleaned.size() > 48) {
			size_t cut = cleaned.rfind(' ', 48);
			if (cut != std::string::npos && cut >= 16) {
				cleaned = trim(cleaned.substr(0, cut));
			} else {
				cleaned = trim(cleaned.substr(0, 48));
			}
		}
		return cleaned.empty() ? raw : cleaned;
	};

	const std::string catalog_query = (trimmed_q.size() > 32 || trimmed_q.find(':') != std::string::npos)
			? normalize_for_catalog(trimmed_q)
			: trimmed_q;

	// 1. Instant 0ms local matches from already-loaded Library & Home Board items
	if (!search_person_only_) {
		std::string q_low = trimmed_q;
		for (char &c : q_low) c = (char)tolower((unsigned char)c);
		std::string cq_low = catalog_query;
		for (char &c : cq_low) c = (char)tolower((unsigned char)c);

		BoardRow instant_row;
		instant_row.title = "Top Matches - Movies & Series";
		instant_row.loading = true; // stays true briefly until fast IMDb suggestion merges in
		std::set<std::string> seen_ids;
		auto try_add_local = [&](const MetaItem &m) {
			if (m.id.empty() || m.name.empty() || seen_ids.count(m.id)) return;
			std::string n_low = m.name;
			for (char &c : n_low) c = (char)tolower((unsigned char)c);
			std::string n_norm = normalize_for_catalog(n_low);
			if (n_low.find(q_low) != std::string::npos ||
					(!cq_low.empty() && n_norm.find(cq_low) != std::string::npos) ||
					(q_low.size() >= 12 && q_low.find(n_low) != std::string::npos && n_low.size() >= 6)) {
				seen_ids.insert(m.id);
				instant_row.items.push_back(m);
			}
		};
		auto add_library_item = [&](const LibraryItem &li) {
			if (li.removed) return;
			MetaItem m;
			m.id = li.id;
			m.type = li.type;
			m.name = li.name;
			m.poster = li.poster;
			m.rated = li.rated;
			try_add_local(m);
		};
		if (profiles::uses_local_watch_state()) {
			for (const LibraryItem *li : profiles::saved_library_items()) {
				if (li) add_library_item(*li);
			}
			for (const LibraryItem *li : profiles::continue_watching()) {
				if (li) add_library_item(*li);
			}
		} else {
			for (const auto &kv : library_) {
				add_library_item(kv.second);
			}
		}
		for (const BoardRow &br : board_) {
			for (const MetaItem &m : br.items) {
				try_add_local(m);
			}
		}
		if (profiles::kids_mode()) queue_kids_scan(instant_row.items);
		search_.push_back(std::move(instant_row));
		search_rev++;
	}

	// 2. Fast-path IMDb title + person suggestion lookup (~100ms, handles very long titles & punctuation)
	fetch_person_filmography(trimmed_q, gen);

	// 3. Prioritize official Cinemeta catalogs first, then other search-capable add-ons (deduplicated)
	const bool kids = profiles::kids_mode();
	std::set<std::string> seen_urls;
	for (int pass = 0; pass < 2; pass++) {
		for (const Addon &addon : addons_) {
			if (kids && !content_filter::is_kids_safe_addon(addon)) continue;
			const bool is_cinemeta = (addon.id == "com.linvo.cinemeta" || addon.transport_url.find("cinemeta") != std::string::npos);
			if ((pass == 0) != is_cinemeta) continue;
			for (const Catalog &cat : addon.catalogs) {
				if (!cat.are_extra_names_supported({ "search" })) continue;
				if (kids && (cat.type == "tv" || cat.type == "channel" || !content_filter::is_kids_safe_catalog_name(cat.name))) {
					continue;
				}
				const std::string url = addon.resource_url("catalog", cat.type, cat.id, { { "search", catalog_query } });
				if (url.empty() || seen_urls.count(url)) continue;
				seen_urls.insert(url);
				BoardRow row;
				const std::string type_lbl = (cat.type == "tv") ? "Live TV" : capitalize(cat.type);
				row.title = (cat.name.empty() ? addon.name : cat.name) + " - " + type_lbl;
				row.url = url;
				search_.push_back(row);
			}
		}
	}
	fetch_rows(search_, search_rev, [this, gen] { return gen == search_gen_; },
			search_person_only_ ? trimmed_q : "");
}

void Stremio::fetch_person_filmography(const std::string &query, int gen) {
	const std::string trimmed = trim(query);
	if (trimmed.size() < 2) return;

	// IMDb's suggestion router uses the first alphanumeric lowercase character as the bucket path
	char bucket = 'x';
	for (char c : trimmed) {
		if (std::isalnum((unsigned char)c)) {
			bucket = (char)std::tolower((unsigned char)c);
			break;
		}
	}
	// Cap suggestion query at 60 chars so URL stays compact and fast
	const std::string sg_query = trimmed.size() > 60 ? trim(trimmed.substr(0, 60)) : trimmed;
	const std::string sg_url = std::string("https://v3.sg.media-imdb.com/suggestion/") + bucket + "/" + uri_encode(sg_query) + ".json";
	fetch_json(sg_url, [this, gen, trimmed](bool ok, const Json &sg, const std::string &) {
		if (gen != search_gen_) return;
		if (!ok || !sg["d"].is_array()) {
			// Mark Top Matches row as finished loading if it was waiting
			for (BoardRow &r : search_) {
				if (r.url.empty() && r.title == "Top Matches - Movies & Series") {
					r.loading = false;
					break;
				}
			}
			search_rev++;
			return;
		}

		// Extract direct Movie & TV Series matches from IMDb Suggestion (instant ~100ms response, great for long titles!)
		if (!search_person_only_) {
			BoardRow *top_row = nullptr;
			for (BoardRow &r : search_) {
				if (r.url.empty() && r.title == "Top Matches - Movies & Series") {
					top_row = &r;
					break;
				}
			}
			std::vector<MetaItem> fast_titles;
			for (const Json &entry : sg["d"].elements()) {
				const std::string id = entry["id"].as_string("");
				const std::string title = entry["l"].as_string("");
				if (id.compare(0, 2, "tt") != 0 || title.empty()) continue;
				const std::string qid = entry["qid"].as_string("");
				// Skip video games or individual episodes
				if (qid == "videoGame" || qid == "tvEpisode" || qid == "podcastEpisode") continue;
				MetaItem m;
				m.id = id;
				m.imdb_id = id;
				m.name = title;
				m.type = (qid.find("Series") != std::string::npos || qid.find("series") != std::string::npos || qid == "tvMiniSeries")
						? "series"
						: "movie";
				if (entry["y"].is_number()) {
					m.release_info = std::to_string((int)entry["y"].as_int());
				}
				const std::string img = entry["i"]["imageUrl"].as_string("");
				m.poster = !img.empty() ? img : ("https://images.metahub.space/poster/medium/" + id + "/img");
				m.background = "https://images.metahub.space/background/medium/" + id + "/img";
				fast_titles.push_back(std::move(m));
			}
			if (top_row) {
				top_row->loading = false;
				if (profiles::kids_mode()) queue_kids_scan(fast_titles);
				for (MetaItem &ft : fast_titles) {
					bool exists = false;
					for (const MetaItem &ex : top_row->items) {
						if (ex.id == ft.id) { exists = true; break; }
					}
					if (!exists) top_row->items.push_back(std::move(ft));
				}
				search_rev++;
			}
		}

		std::string nm_id, person_name;
		int idx = 0;
		for (const Json &entry : sg["d"].elements()) {
			// Only trigger heavy Wikidata filmography lookup if a person is in the top 3 matches (or person-only mode)
			if (!search_person_only_ && idx >= 3) break;
			idx++;
			const std::string id = entry["id"].as_string("");
			if (id.compare(0, 2, "nm") == 0) {
				nm_id = id;
				person_name = entry["l"].as_string(trimmed);
				break;
			}
		}
		if (nm_id.empty()) return;

		const std::string wd_url = "https://www.wikidata.org/w/api.php?action=query&list=search&format=json&srsearch=haswbstatement:P345=" + uri_encode(nm_id);
		fetch_json(wd_url, [this, gen, person_name](bool ok2, const Json &wd, const std::string &) {
			if (gen != search_gen_ || !ok2) return;
			const auto &search_arr = wd["query"]["search"].elements();
			if (search_arr.empty()) return;
			const std::string qid = search_arr[0]["title"].as_string("");
			if (qid.empty() || qid[0] != 'Q') return;

			const std::string sparql =
				"SELECT ?imdb ?workLabel (YEAR(?date) AS ?year) ?prop ?sitelinks ?type WHERE { "
				"VALUES ?prop { wdt:P161 wdt:P57 wdt:P58 wdt:P162 } "
				"?work ?prop wd:" + qid + "; wdt:P345 ?imdb. "
				"FILTER(STRSTARTS(?imdb, \"tt\")) "
				"OPTIONAL { ?work wdt:P577 ?date } "
				"OPTIONAL { ?work wikibase:sitelinks ?sitelinks } "
				"OPTIONAL { ?work wdt:P31 ?type } "
				"SERVICE wikibase:label { bd:serviceParam wikibase:language \"en\". } "
				"}";
			const std::string sp_url = "https://query.wikidata.org/sparql?format=json&query=" + uri_encode(sparql);
			fetch_json(sp_url, [this, gen, person_name](bool ok3, const Json &sp, const std::string &) {
				if (gen != search_gen_ || !ok3 || !sp["results"]["bindings"].is_array()) return;

				struct WorkEntry {
					std::string imdb;
					std::string title;
					std::string year;
					int sitelinks = 0;
					bool is_series = false;
					bool acted = false;
					bool directed = false;
					bool wrote = false;
					bool produced = false;
				};
				std::map<std::string, WorkEntry> works;

				for (const Json &b : sp["results"]["bindings"].elements()) {
					const std::string tt = b["imdb"]["value"].as_string("");
					if (tt.compare(0, 2, "tt") != 0) continue;
					WorkEntry &w = works[tt];
					w.imdb = tt;
					const std::string lbl = b["workLabel"]["value"].as_string("");
					if (!lbl.empty() && (w.title.empty() || w.title == tt)) w.title = lbl;
					const std::string yr = b["year"]["value"].as_string("");
					if (!yr.empty() && (w.year.empty() || yr < w.year)) w.year = yr;
					const int sl = atoi(b["sitelinks"]["value"].as_string("0").c_str());
					if (sl > w.sitelinks) w.sitelinks = sl;
					const std::string type_uri = b["type"]["value"].as_string("");
					if (type_uri.find("Q5398426") != std::string::npos ||
						type_uri.find("Q1259759") != std::string::npos ||
						type_uri.find("Q581714") != std::string::npos) {
						w.is_series = true;
					}
					const std::string prop = b["prop"]["value"].as_string("");
					if (prop.rfind("P161") != std::string::npos) w.acted = true;
					else if (prop.rfind("P57") != std::string::npos) w.directed = true;
					else if (prop.rfind("P58") != std::string::npos) w.wrote = true;
					else if (prop.rfind("P162") != std::string::npos) w.produced = true;
				}

				std::vector<WorkEntry> sorted;
				sorted.reserve(works.size());
				for (auto &kv : works) {
					// Skip untranslated Q-ID labels
					if (kv.second.title.empty() || (kv.second.title[0] == 'Q' && kv.second.title.size() > 1 && isdigit((unsigned char)kv.second.title[1]))) {
						continue;
					}
					sorted.push_back(std::move(kv.second));
				}
				std::sort(sorted.begin(), sorted.end(), [](const WorkEntry &a, const WorkEntry &b) {
					if (a.sitelinks != b.sitelinks) return a.sitelinks > b.sitelinks;
					return a.year > b.year;
				});

				BoardRow acted_row;
				acted_row.title = person_name + " \xE2\x80\x94 Acted In";
				acted_row.loading = false;
				acted_row.is_person_row = true;

				BoardRow crew_row;
				crew_row.title = person_name + " \xE2\x80\x94 Directed & Written";
				crew_row.loading = false;
				crew_row.is_person_row = true;

				for (const WorkEntry &w : sorted) {
					MetaItem m;
					m.id = w.imdb;
					m.imdb_id = w.imdb;
					m.name = w.title;
					m.type = w.is_series ? "series" : "movie";
					m.poster = "https://images.metahub.space/poster/medium/" + w.imdb + "/img";
					m.background = "https://images.metahub.space/background/medium/" + w.imdb + "/img";

					if (w.acted && acted_row.items.size() < 40) {
						MetaItem ma = m;
						ma.release_info = w.year.empty() ? "Cast" : (w.year + " \xC2\xB7 Cast");
						ma.cast.push_back(person_name);
						acted_row.items.push_back(std::move(ma));
					}
					if ((w.directed || w.wrote || w.produced) && crew_row.items.size() < 40) {
						MetaItem mc = m;
						std::string role;
						if (w.directed) role = "Director";
						if (w.wrote) role += (role.empty() ? "" : ", ") + std::string("Writer");
						if (w.produced && role.empty()) role = "Producer";
						mc.release_info = w.year.empty() ? role : (w.year + " \xC2\xB7 " + role);
						if (w.directed) mc.directors.push_back(person_name);
						if (w.wrote) mc.writers.push_back(person_name);
						crew_row.items.push_back(std::move(mc));
					}
				}

				if (profiles::kids_mode()) {
					queue_kids_scan(acted_row.items);
					queue_kids_scan(crew_row.items);
				}
				// Insert person rows at the top of search_
				std::vector<BoardRow> top_rows;
				if (!crew_row.items.empty() && crew_row.items.size() >= acted_row.items.size()) {
					top_rows.push_back(std::move(crew_row));
					if (!acted_row.items.empty()) top_rows.push_back(std::move(acted_row));
				} else {
					if (!acted_row.items.empty()) top_rows.push_back(std::move(acted_row));
					if (!crew_row.items.empty()) top_rows.push_back(std::move(crew_row));
				}
				if (!top_rows.empty()) {
					search_.insert(search_.begin(), top_rows.begin(), top_rows.end());
					search_rev++;
				}
			});
		});
	});
}

// --- Meta details, ratings & streams (models/meta_details.rs) --------------------------

const LibraryItem *Stremio::library_item(const std::string &id) const {
	if (profiles::uses_local_watch_state()) {
		if (const LibraryItem *saved = profiles::saved_library_item(id)) return saved;
		if (const LibraryItem *local = profiles::progress(id)) return local;
		return nullptr;
	}
	auto it = library_.find(id);
	return it == library_.end() ? nullptr : &it->second;
}

std::vector<const LibraryItem *> Stremio::library(const std::string &type, LibrarySort sort) const {
	const bool kids = profiles::kids_mode();
	const int max_age = profiles::kids_max_age();
	auto allowed_li = [&](const LibraryItem &item) {
		if (!kids) return true;
		return content_filter::allow_library_in_kids_mode(
				item, kids_rated_for(item.id), kids_genres_for(item.id), max_age);
	};

	std::vector<const LibraryItem *> items;
	if (profiles::uses_local_watch_state()) {
		for (const LibraryItem *item : profiles::saved_library_items()) {
			if ((type.empty() || item->type == type) && allowed_li(*item)) items.push_back(item);
		}
	} else {
		for (const auto &kv : library_) {
			if (!kv.second.removed && (type.empty() || kv.second.type == type) && allowed_li(kv.second)) {
				items.push_back(&kv.second);
			}
		}
	}
	auto lower = [](std::string s) {
		for (char &c : s) c = (char)tolower((unsigned char)c);
		return s;
	};
	std::map<const LibraryItem *, std::string> names; // sort keys, lowercased once
	for (const LibraryItem *item : items) names[item] = lower(item->name);
	std::stable_sort(items.begin(), items.end(), [&](const LibraryItem *a, const LibraryItem *b) {
		switch (sort) {
		case LibrarySort::LAST_WATCHED:
			if (a->last_watched != b->last_watched) return a->last_watched > b->last_watched;
			break;
		case LibrarySort::TIMES_WATCHED:
			if (a->times_watched != b->times_watched) return a->times_watched > b->times_watched;
			break;
		case LibrarySort::NAME:
			break;
		}
		return names[a] < names[b];
	});
	return items;
}

std::vector<std::string> Stremio::library_types() const {
	const bool kids = profiles::kids_mode();
	const int max_age = profiles::kids_max_age();
	auto allowed_li = [&](const LibraryItem &item) {
		if (!kids) return true;
		return content_filter::allow_library_in_kids_mode(
				item, kids_rated_for(item.id), kids_genres_for(item.id), max_age);
	};

	std::vector<std::string> types;
	if (profiles::uses_local_watch_state()) {
		for (const LibraryItem *item : profiles::saved_library_items()) {
			if (!item->type.empty() && allowed_li(*item) &&
					std::find(types.begin(), types.end(), item->type) == types.end()) {
				types.push_back(item->type);
			}
		}
	} else {
		for (const auto &kv : library_) {
			const LibraryItem &item = kv.second;
			if (!item.removed && !item.type.empty() && allowed_li(item) &&
					std::find(types.begin(), types.end(), item.type) == types.end()) {
				types.push_back(item.type);
			}
		}
	}
	auto rank = [](const std::string &t) { return t == "movie" ? 0 : t == "series" ? 1 : t == "tv" ? 2 : 3; };
	std::sort(types.begin(), types.end(), [&](const std::string &a, const std::string &b) {
		return rank(a) != rank(b) ? rank(a) < rank(b) : a < b;
	});
	return types;
}

bool Stremio::in_library(const std::string &id) const {
	if (profiles::uses_local_watch_state()) return profiles::saved_library_item(id) != nullptr;
	auto it = library_.find(id);
	return it != library_.end() && !it->second.removed;
}

void Stremio::add_to_library(const MetaItem &meta) {
	LibraryItem item;
	if (profiles::uses_local_watch_state()) {
		if (const LibraryItem *existing = profiles::saved_library_item(meta.id)) {
			item = *existing;
		} else if (const LibraryItem *progress = profiles::progress(meta.id)) {
			item = *progress;
		} else {
			item = LibraryItem::from_meta(meta, platform::unix_time());
		}
		if (!meta.name.empty()) item.name = meta.name;
		if (!meta.type.empty()) item.type = meta.type;
		if (!meta.poster.empty()) item.poster = meta.poster;
		item.removed = false;
		item.temp = false;
		profiles::save_library_item(item);
		library_rev++;
		return;
	}
	auto existing_item = library_.find(meta.id);
	if (existing_item != library_.end()) { // LibraryItem::from((meta, item)): keeps the shared library item
		const LibraryItem *existing = &existing_item->second;
		item = *existing;
		if (!meta.name.empty()) item.name = meta.name;
		if (!meta.type.empty()) item.type = meta.type;
		if (!meta.poster.empty()) item.poster = meta.poster;
	} else {
		item = LibraryItem::from_meta(meta, platform::unix_time());
	}
	item.removed = false;
	item.temp = false;
	push_library_item(item);
}

void Stremio::remove_from_library(const std::string &id) {
	if (profiles::uses_local_watch_state()) {
		if (!profiles::saved_library_item(id)) return;
		profiles::remove_library_item(id);
		library_rev++;
		return;
	}
	auto existing = library_.find(id);
	if (existing == library_.end() || existing->second.removed) return;
	LibraryItem item = existing->second;
	item.removed = true;
	push_library_item(item);
}

void Stremio::remove_from_library_bulk(const std::vector<std::string> &ids) {
	if (ids.empty()) return;
	if (profiles::uses_local_watch_state()) {
		int count = 0;
		for (const std::string &id : ids) {
			if (profiles::saved_library_item(id)) {
				profiles::remove_library_item(id);
				count++;
			}
		}
		if (count > 0) library_rev++;
		return;
	}
	const int64_t now = platform::unix_time();
	Json changes = Json::array();
	int count = 0;
	for (const std::string &id : ids) {
		auto it = library_.find(id);
		if (it == library_.end() || it->second.removed) continue;
		it->second.removed = true;
		it->second.mtime = now;
		changes.push(it->second.to_json());
		count++;
	}
	if (count == 0) return;
	library_rev++;
	if (demo_ || !logged_in()) return;
	Json body = Json::object();
	body.set("authKey", auth_key_).set("collection", LIBRARY_COLLECTION).set("changes", changes);
	call_api("datastorePut", body, [count](bool ok, const Json &, const std::string &error) {
		if (!ok) platform::log("couldn't remove %d library items: %s", count, error.c_str());
	});
}

int Stremio::clear_library(const std::string &type_filter) {
	std::vector<std::string> ids;
	if (profiles::uses_local_watch_state()) {
		for (const LibraryItem *item : profiles::saved_library_items()) {
			if (item && !item->removed && (type_filter.empty() || item->type == type_filter)) {
				ids.push_back(item->id);
			}
		}
	} else {
		for (const auto &kv : library_) {
			const LibraryItem &item = kv.second;
			if (!item.removed && (type_filter.empty() || item.type == type_filter)) {
				ids.push_back(item.id);
			}
		}
	}
	remove_from_library_bulk(ids);
	return (int)ids.size();
}

void Stremio::request_meta(const std::string &type, const std::string &id, MetaCallback cb, int priority) {
	for (size_t i = 0; i < BUILTIN_LIVE_CHANNEL_COUNT; i++) {
		if (id == BUILTIN_LIVE_CHANNELS[i].id) {
			cb(true, make_builtin_live_meta(BUILTIN_LIVE_CHANNELS[i]), "");
			return;
		}
	}
	auto candidates = std::make_shared<std::vector<std::string>>();
	for (const Addon &addon : addons_) {
		if (addon.is_resource_supported("meta", type, id)) {
			const std::string url = addon.resource_url("meta", type, id);
			if (!url.empty()) candidates->push_back(url);
		}
	}
	// Fallback to official Cinemeta if no installed add-on matched
	if (candidates->empty() && id.compare(0, 2, "tt") == 0) {
		candidates->push_back("https://v3-cinemeta.strem.io/meta/" + uri_encode(type) + "/" + uri_encode(id) + ".json");
	}
	// Try add-ons in order until one answers with a meta.
	auto attempt = std::make_shared<std::function<void(size_t, std::string)>>();
	const int gen = gen_;
	*attempt = [this, candidates, attempt, cb, gen, priority](size_t i, std::string last_error) {
		if (i >= candidates->size()) {
			*attempt = nullptr;
			cb(false, MetaItem(), last_error.empty() ? "No add-on can show details for this title" : last_error);
			return;
		}
		fetch_json(
				(*candidates)[i],
				[this, candidates, attempt, cb, gen, i](bool ok, const Json &json, const std::string &error) {
					if (gen != gen_) {
						*attempt = nullptr;
						return;
					}
					if (ok && json["meta"].is_object()) {
						*attempt = nullptr;
						MetaItem meta = MetaItem::from_json(json["meta"]);
						if (in_library(meta.id) && !meta.videos.empty()) {
							update_calendar_from_meta(meta);
						}
						cb(true, meta, "");
					} else {
						(*attempt)(i + 1, ok ? "unexpected meta response" : error);
					}
				},
				priority);
	};
	(*attempt)(0, "");
}

void Stremio::request_ratings(const std::string &imdb_id, RatingsCallback cb) {
	if (imdb_id.compare(0, 2, "tt") != 0) {
		cb(false, RatingsInfo());
		return;
	}
	auto cached = ratings_cache_.find(imdb_id);
	if (cached != ratings_cache_.end() && !cached->second.trailer_url.empty() && !cached->second.similar.empty()) {
		cb(true, cached->second);
		return;
	}
	const int gen = gen_;
	// 1. Fetch direct MP4 trailer URL, Directors/Producers/Writers/Cast with headshots, + "More Like This" from IMDb GraphQL
	http::Request gql;
	gql.method = "POST";
	gql.url = "https://api.graphql.imdb.com/";
	gql.headers = {
		"Content-Type: application/json",
		"Accept: application/json",
		"x-imdb-client-name: imdb-web-next"
	};
	gql.body = "{\"query\":\"{ title(id: \\\"" + imdb_id + "\\\") { "
			"certificate { rating } "
			"primaryVideos(first: 8) { edges { node { contentType { displayName { value } } playbackURLs { displayName { value } videoMimeType url } } } } "
			"directors: credits(first: 6, filter: { categories: [\\\"director\\\"] }) { edges { node { name { nameText { text } primaryImage { url } } } } } "
			"producers: credits(first: 6, filter: { categories: [\\\"producer\\\"] }) { edges { node { name { nameText { text } primaryImage { url } } } } } "
			"writers: credits(first: 6, filter: { categories: [\\\"writer\\\"] }) { edges { node { name { nameText { text } primaryImage { url } } } } } "
			"cast: credits(first: 10, filter: { categories: [\\\"actor\\\", \\\"actress\\\", \\\"self\\\"] }) { edges { node { name { nameText { text } primaryImage { url } } ... on Cast { characters { name } } } } } "
			"moreLikeThisTitles(first: 14) { edges { node { id titleText { text } titleType { id } releaseYear { year } ratingsSummary { aggregateRating } primaryImage { url } } } } "
			"} }\"}";
	http::send(
			gql,
			[this, gen, imdb_id, cb](http::Response &res) {
				if (gen != gen_ || !res.ok() || !res.payload) return;
				const Json &j = *std::static_pointer_cast<Json>(res.payload);
				const Json &title_obj = j["data"]["title"];
				const std::string gql_cert = title_obj["certificate"]["rating"].as_string("");
				const Json &edges = title_obj["primaryVideos"]["edges"];
				std::string best_url;
				int best_score = -1;
				for (const Json &edge : edges.elements()) {
					const Json &node = edge["node"];
					std::string ctype = node["contentType"]["displayName"]["value"].as_string("");
					for (char &c : ctype) c = (char)tolower((unsigned char)c);
					const int type_bonus = ctype.find("trailer") != std::string::npos ? 100
							: (ctype.find("teaser") != std::string::npos ? 50 : 10);
					for (const Json &p : node["playbackURLs"].elements()) {
						const std::string mime = p["videoMimeType"].as_string("");
						const std::string u = p["url"].as_string("");
						if (mime != "MP4" || u.compare(0, 4, "http") != 0) continue;
						const std::string qname = p["displayName"]["value"].as_string("");
						const int qscore = qname.find("1080") != std::string::npos ? 40
								: (qname.find("720") != std::string::npos ? 30
								: (qname.find("480") != std::string::npos ? 20 : 10));
						const int score = type_bonus + qscore;
						if (score > best_score) {
							best_score = score;
							best_url = u;
						}
					}
				}

				auto thumb_url = [](const std::string &raw) -> std::string {
					if (raw.empty()) return "";
					const size_t v1 = raw.rfind("_V1_");
					if (v1 != std::string::npos) {
						const size_t dot = raw.rfind('.');
						if (dot != std::string::npos && dot > v1) {
							return raw.substr(0, v1 + 4) + "UX180_CR0,0,180,180_AL_" + raw.substr(dot);
						}
					}
					return raw;
				};

				auto parse_credit_group = [&](const Json &conn, const std::string &default_role,
						std::vector<PersonCredit> &out_credits, std::vector<std::string> &out_names, size_t limit) {
					for (const Json &edge : conn["edges"].elements()) {
						const Json &node = edge["node"];
						const std::string nm = node["name"]["nameText"]["text"].as_string("");
						if (nm.empty()) continue;
						const std::string img = thumb_url(node["name"]["primaryImage"]["url"].as_string(""));
						std::string role = default_role;
						for (const Json &ch : node["characters"].elements()) {
							const std::string ch_name = ch["name"].as_string("");
							if (!ch_name.empty()) {
								role = "as " + ch_name;
								break;
							}
						}
						if (std::find(out_names.begin(), out_names.end(), nm) == out_names.end()) {
							out_names.push_back(nm);
						}
						bool exists = false;
						for (PersonCredit &pc : out_credits) {
							if (pc.name == nm) {
								if (pc.photo.empty() && !img.empty()) pc.photo = img;
								if (!role.empty()) pc.role = role;
								exists = true;
								break;
							}
						}
						if (!exists && out_credits.size() < limit) {
							out_credits.push_back({ nm, role, img });
						}
					}
				};

				if (ratings_cache_.size() >= 48 && ratings_cache_.find(imdb_id) == ratings_cache_.end()) {
					ratings_cache_.erase(ratings_cache_.begin());
				}
				RatingsInfo &cache_entry = ratings_cache_[imdb_id];
				const std::string gql_norm = content_filter::normalize_rating_label(gql_cert);
				if (cache_entry.rated.empty() && !gql_norm.empty()) cache_entry.rated = gql_norm;
				parse_credit_group(title_obj["directors"], "Director", cache_entry.director_credits, cache_entry.directors, 8);
				parse_credit_group(title_obj["producers"], "Producer", cache_entry.producer_credits, cache_entry.producers, 8);
				parse_credit_group(title_obj["writers"], "Writer", cache_entry.writer_credits, cache_entry.writers, 8);
				parse_credit_group(title_obj["cast"], "Main Cast", cache_entry.cast_credits, cache_entry.cast, 10);

				std::vector<MetaItem> sim_list;
				for (const Json &edge : title_obj["moreLikeThisTitles"]["edges"].elements()) {
					const Json &node = edge["node"];
					const std::string sid = node["id"].as_string("");
					const std::string sname = node["titleText"]["text"].as_string("");
					if (sid.empty() || sname.empty() || sid == imdb_id) continue;
					MetaItem m;
					m.id = sid;
					m.imdb_id = sid;
					m.name = sname;
					const std::string ttype = node["titleType"]["id"].as_string("");
					m.type = (ttype.find("Series") != std::string::npos || ttype.find("series") != std::string::npos || ttype == "tvEpisode")
							? "series"
							: "movie";
					if (node["releaseYear"]["year"].is_number()) {
						m.release_info = std::to_string((int)node["releaseYear"]["year"].as_int());
					}
					if (node["ratingsSummary"]["aggregateRating"].is_number()) {
						char rbuf[16];
						const double rval = node["ratingsSummary"]["aggregateRating"].as_number();
						if (rval > 0.0) {
							snprintf(rbuf, sizeof(rbuf), "%.1f", rval);
							m.imdb_rating = rbuf;
						}
					}
					m.poster = thumb_url(node["primaryImage"]["url"].as_string(""));
					if (m.poster.empty()) {
						m.poster = "https://images.metahub.space/poster/medium/" + sid + "/img";
					}
					m.background = "https://images.metahub.space/background/medium/" + sid + "/img";
					sim_list.push_back(std::move(m));
				}

				bool updated = (!cache_entry.director_credits.empty() || !cache_entry.producer_credits.empty() ||
						!cache_entry.writer_credits.empty() || !cache_entry.cast_credits.empty() || !cache_entry.rated.empty());
				if (!best_url.empty()) {
					cache_entry.trailer_url = best_url;
					updated = true;
				}
				if (!sim_list.empty()) {
					if (profiles::kids_mode()) queue_kids_scan(sim_list);
					cache_entry.similar = std::move(sim_list);
					updated = true;
				}
				if (updated) {
					cb(true, cache_entry);
				}
			},
			parse_on_worker);

	auto cached_after = ratings_cache_.find(imdb_id);
	if (cached_after != ratings_cache_.end() && !cached_after->second.imdb_rating.empty()) {
		cb(true, cached_after->second);
		return;
	}
	const std::string url = "https://www.omdbapi.com/?i=" + uri_encode(imdb_id) + "&plot=full&apikey=trilogy";
	fetch_json(url, [this, gen, imdb_id, cb](bool ok, const Json &j, const std::string &) {
		if (gen != gen_) return;
		if (!ok || !j.is_object() || j["Response"].as_string("") == "False") {
			auto prev = ratings_cache_.find(imdb_id);
			if (prev != ratings_cache_.end() &&
					(!prev->second.trailer_url.empty() || !prev->second.similar.empty() || !prev->second.cast_credits.empty())) {
				cb(true, prev->second);
			} else {
				cb(false, RatingsInfo());
			}
			return;
		}
		auto prev = ratings_cache_.find(imdb_id);
		RatingsInfo info = (prev != ratings_cache_.end()) ? prev->second : RatingsInfo();
		const std::string imdb_r = j["imdbRating"].as_string("");
		if (!imdb_r.empty() && imdb_r != "N/A") info.imdb_rating = imdb_r;
		const std::string mc = j["Metascore"].as_string("");
		if (!mc.empty() && mc != "N/A") info.metacritic = mc + "/100";
		for (const Json &r : j["Ratings"].elements()) {
			const std::string src = r["Source"].as_string("");
			const std::string val = r["Value"].as_string("");
			if (val.empty() || val == "N/A") continue;
			if (src == "Rotten Tomatoes") info.rotten_tomatoes = val;
			else if (src == "Metacritic") info.metacritic = val;
			else if (src == "Internet Movie Database" && info.imdb_rating.empty()) info.imdb_rating = val;
		}
		const std::string rated = j["Rated"].as_string("");
		if (!rated.empty() && rated != "N/A" && rated != "Not Rated" && rated != "Unrated") info.rated = rated;
		const std::string runtime = j["Runtime"].as_string("");
		if (!runtime.empty() && runtime != "N/A") info.runtime = runtime;
		const std::string plot = j["Plot"].as_string("");
		if (!plot.empty() && plot != "N/A") info.full_plot = plot;
		const std::string awards = j["Awards"].as_string("");
		if (!awards.empty() && awards != "N/A") info.awards = awards;
		const std::string box = j["BoxOffice"].as_string("");
		if (!box.empty() && box != "N/A") info.box_office = box;

		for (const std::string &nm : split_comma_names(j["Actors"].as_string(""))) {
			if (std::find(info.cast.begin(), info.cast.end(), nm) == info.cast.end()) info.cast.push_back(nm);
			bool has_c = false;
			for (const PersonCredit &pc : info.cast_credits) if (pc.name == nm) { has_c = true; break; }
			if (!has_c && info.cast_credits.size() < 10) info.cast_credits.push_back({ nm, "Main Cast", "" });
		}
		for (const std::string &nm : split_comma_names(j["Director"].as_string(""))) {
			if (std::find(info.directors.begin(), info.directors.end(), nm) == info.directors.end()) info.directors.push_back(nm);
			bool has_d = false;
			for (const PersonCredit &pc : info.director_credits) if (pc.name == nm) { has_d = true; break; }
			if (!has_d && info.director_credits.size() < 8) info.director_credits.push_back({ nm, "Director", "" });
		}
		for (const std::string &nm : split_comma_names(j["Writer"].as_string(""))) {
			if (std::find(info.writers.begin(), info.writers.end(), nm) == info.writers.end()) info.writers.push_back(nm);
			bool has_w = false;
			for (const PersonCredit &pc : info.writer_credits) if (pc.name == nm) { has_w = true; break; }
			if (!has_w && info.writer_credits.size() < 8) info.writer_credits.push_back({ nm, "Writer", "" });
		}

		if (ratings_cache_.size() >= 48 && ratings_cache_.find(imdb_id) == ratings_cache_.end()) {
			ratings_cache_.erase(ratings_cache_.begin());
		}
		ratings_cache_[imdb_id] = info;
		cb(true, info);
	});
}

std::vector<MetaItem> Stremio::recommendations_for(const MetaItem &current) const {
	std::vector<MetaItem> out;
	std::set<std::string> seen;
	if (!current.id.empty()) seen.insert(current.id);
	if (!current.imdb_id.empty()) seen.insert(current.imdb_id);

	const bool kids = profiles::kids_mode();
	auto push_unique = [&](MetaItem m) {
		if (m.id.empty() || m.name.empty() || seen.count(m.id)) return;
		if (kids && !is_allowed_for_active_profile(m)) return;
		seen.insert(m.id);
		out.push_back(std::move(m));
	};

	// 1. Gather user watch-history signals (recently watched titles and their cached similar items)
	std::vector<const LibraryItem *> watched = continue_watching();
	auto add_watched = [&](const LibraryItem &li) {
		if (li.removed || (li.times_watched <= 0 && li.time_offset <= 0 && li.last_watched <= 0)) return;
		if (kids && !content_filter::allow_library_in_kids_mode(
				li, kids_rated_for(li.id), kids_genres_for(li.id), profiles::kids_max_age())) {
			return;
		}
		for (const LibraryItem *existing : watched) {
			if (existing && existing->id == li.id) return;
		}
		watched.push_back(&li);
	};
	if (profiles::uses_local_watch_state()) {
		for (const LibraryItem *li : profiles::saved_library_items()) {
			if (li) add_watched(*li);
		}
	} else {
		for (const auto &kv : library_) {
			add_watched(kv.second);
		}
	}

	// Interleave top viewer recommendations for `current` (what other people watch)
	// with recommendations from what the user has watched (`ratings_cache_` of watched items)
	std::vector<MetaItem> from_history;
	for (const LibraryItem *w : watched) {
		if (!w || w->id == current.id) continue;
		auto it = ratings_cache_.find(w->id);
		if (it != ratings_cache_.end()) {
			for (const MetaItem &sim : it->second.similar) {
				// Prefer same media type or matching style
				if (sim.id != current.id && (!kids || is_allowed_for_active_profile(sim))) {
					MetaItem copy = sim;
					if (!w->name.empty() && copy.release_info.find("Watched") == std::string::npos) {
						copy.release_info = (copy.release_info.empty() ? "" : (copy.release_info + " \xC2\xB7 ")) + "From your watch history";
					}
					from_history.push_back(std::move(copy));
				}
			}
		}
	}

	// Also score catalog board items against `current` genres/cast/directors AND user watch history
	struct ScoredMeta {
		MetaItem item;
		int score = 0;
	};
	std::vector<ScoredMeta> board_matches;
	for (const BoardRow &row : board_) {
		for (const MetaItem &cand : row.items) {
			if (cand.id.empty() || cand.id == current.id || seen.count(cand.id)) continue;
			if (kids && !is_allowed_for_active_profile(cand)) continue;
			int score = 0;
			if (cand.type == current.type) score += 2;
			for (const std::string &g : current.genres) {
				if (std::find(cand.genres.begin(), cand.genres.end(), g) != cand.genres.end()) score += 4;
			}
			for (const std::string &d : current.directors) {
				if (cand.involves_person(d)) score += 6;
			}
			for (const std::string &c : current.cast) {
				if (cand.involves_person(c)) score += 5;
			}
			// Boost if not yet watched in library or if similar to watched library types
			for (const LibraryItem *w : watched) {
				if (w && w->type == cand.type) { score += 1; break; }
			}
			if (score >= 4) {
				board_matches.push_back({ cand, score });
			}
		}
	}
	std::stable_sort(board_matches.begin(), board_matches.end(), [](const ScoredMeta &a, const ScoredMeta &b) {
		return a.score > b.score;
	});

	// Blend:
	// - First 2 from `current.similar` (what other people watch)
	// - Then 1 from `from_history` (based on what the user has watched)
	// - Repeat, then fill with top `board_matches` up to 16 items
	size_t idx_sim = 0, idx_hist = 0, idx_board = 0;
	while (out.size() < 16 && (idx_sim < current.similar.size() || idx_hist < from_history.size() || idx_board < board_matches.size())) {
		for (int k = 0; k < 2 && idx_sim < current.similar.size() && out.size() < 16; k++) {
			push_unique(current.similar[idx_sim++]);
		}
		if (idx_hist < from_history.size() && out.size() < 16) {
			push_unique(from_history[idx_hist++]);
		}
		if (idx_board < board_matches.size() && out.size() < 16) {
			push_unique(board_matches[idx_board++].item);
		}
	}
	return out;
}

void Stremio::request_streams(const std::string &type, const std::string &video_id, StreamsCallback on_addon,
		std::function<void()> on_done) {
	for (size_t i = 0; i < BUILTIN_LIVE_CHANNEL_COUNT; i++) {
		if (video_id == BUILTIN_LIVE_CHANNELS[i].id) {
			StreamItem s;
			s.source = StreamItem::URL;
			s.addon_name = "Live TV Direct";
			s.name = "LIVE HD";
			s.description = std::string(BUILTIN_LIVE_CHANNELS[i].name) + " \xC2\xB7 24/7 Live Broadcast (HLS)";
			s.url = BUILTIN_LIVE_CHANNELS[i].stream_url;
			std::vector<StreamItem> list{ s };
			on_addon("Live TV Direct", list, "");
			on_done();
			return;
		}
	}
	std::vector<const Addon *> pending;
	const bool kids = profiles::kids_mode();
	for (const Addon &addon : addons_) {
		if (kids && !content_filter::is_kids_safe_addon(addon)) continue;
		if (addon.is_resource_supported("stream", type, video_id) && !addon.resource_url("stream", type, video_id).empty()) {
			pending.push_back(&addon);
		}
	}
	if (pending.empty()) {
		on_done();
		return;
	}
	auto remaining = std::make_shared<int>((int)pending.size());
	const int gen = gen_;
	for (const Addon *addon : pending) {
		const std::string name = addon->name;
		fetch_json(addon->resource_url("stream", type, video_id), [this, gen, name, remaining, on_addon, on_done](bool ok, const Json &json, const std::string &error) {
			if (gen != gen_) return;
			std::vector<StreamItem> streams;
			std::string err = error;
			if (ok && json["streams"].is_array()) {
				for (const Json &st : json["streams"].elements()) {
					if (st.is_object()) {
						StreamItem item = StreamItem::from_json(st, name);
						if (item.is_compatible()) {
							streams.push_back(item);
						}
					}
				}
			} else if (ok) {
				err = "unexpected streams response";
			}
			on_addon(name, streams, err);
			if (--*remaining == 0) on_done();
		}, 2);
	}
}

void Stremio::request_subtitles(const std::string &type, const std::string &video_id, const StreamItem *stream,
		SubtitlesCallback on_addon) {
	std::vector<std::pair<std::string, std::string>> extra;
	if (stream) {
		if (!stream->filename.empty()) extra.push_back({ "filename", stream->filename });
		if (stream->video_size > 0) extra.push_back({ "videoSize", std::to_string(stream->video_size) });
		if (!stream->video_hash.empty()) extra.push_back({ "videoHash", stream->video_hash });
	}
	const int gen = gen_;
	for (const Addon &addon : addons_) {
		if (!addon.is_resource_supported("subtitles", type, video_id)) continue;
		const std::string url = addon.resource_url("subtitles", type, video_id, extra);
		if (url.empty()) continue;
		const std::string name = addon.name;
		fetch_json(
				url,
				[this, gen, name, on_addon](bool ok, const Json &json, const std::string &) {
					if (gen != gen_ || !ok || !json["subtitles"].is_array()) return;
					std::vector<SubtitleItem> subs;
					for (const Json &j : json["subtitles"].elements()) {
						if (j.is_object() && j["url"].is_string()) subs.push_back(SubtitleItem::from_json(j, name));
					}
					on_addon(subs);
				},
				2);
	}
}

// --- Player session: library parts of models/player.rs ----------------------------------

namespace {
const double PUSH_TO_LIBRARY_EVERY_SECONDS = 90.0; // PUSH_TO_LIBRARY_EVERY
const double WATCHED_THRESHOLD_COEF = 0.7;
} // namespace

int64_t Stremio::player_start(const std::string &meta_id, const std::string &video_id, const MetaItem *meta) {
	const bool local_watch_state = profiles::uses_local_watch_state();
	const LibraryItem *existing = local_watch_state
			? profiles::progress(meta_id)
			: library_item(meta_id);
	if (existing) {
		player_item_ = *existing;
		if (meta) {
			if (!meta->name.empty()) player_item_.name = meta->name;
			if (!meta->type.empty()) player_item_.type = meta->type;
			if (!meta->poster.empty()) player_item_.poster = meta->poster;
		}
	} else if (meta) {
		player_item_ = LibraryItem::from_meta(*meta, platform::unix_time());
	} else if (local_watch_state && library_item(meta_id)) {
		player_item_ = *library_item(meta_id);
		player_item_.time_offset = 0;
		player_item_.duration = 0;
		player_item_.time_watched = 0;
		player_item_.overall_time_watched = 0;
		player_item_.times_watched = 0;
		player_item_.flagged_watched = 0;
		player_item_.watched_videos.clear();
	} else {
		player_active_ = false;
		return 0;
	}
	player_active_ = true;
	player_video_id_ = video_id;
	player_has_meta_ = meta != nullptr;
	if (meta) player_meta_ = *meta;
	player_last_push_ = platform::now();
	player_first_progress_saved_ = false;

	const int64_t resume_ms = (player_item_.video_id == video_id && player_item_.time_offset > 0)
			? player_item_.time_offset
			: 0;

	// Immediately update player_item_ and local library_ map to reflect the newly started episode
	if (!player_item_.is_live() && !video_id.empty() && player_item_.video_id != video_id) {
		player_item_.video_id = video_id;
		player_item_.overall_time_watched += player_item_.time_watched;
		player_item_.time_watched = 0;
		player_item_.time_offset = 0;
		player_item_.flagged_watched = player_item_.watched_videos.count(video_id) > 0 ? 1 : 0;
	}
	player_item_.last_watched = platform::unix_time();
	player_item_.mtime = player_item_.last_watched;
	if (local_watch_state) profiles::save_progress(player_item_);
	else library_[player_item_.id] = player_item_;
	library_rev++;

	return resume_ms;
}

int64_t Stremio::get_resume_time_ms(const std::string &meta_id, const std::string &video_id) const {
	const LibraryItem *existing = profiles::uses_local_watch_state()
			? profiles::progress(meta_id)
			: library_item(meta_id);
	if (existing && existing->video_id == video_id && existing->time_offset > 0) {
		return existing->time_offset;
	}
	return 0;
}

// ActionPlayer::TimeChanged
void Stremio::player_time_changed(int64_t time_ms, int64_t duration_ms) {
	if (!player_active_) return;
	LibraryItem &item = player_item_;
	const std::string video_id = item.is_live() ? item.id : player_video_id_;
	item.last_watched = platform::unix_time();
	if (item.video_id != video_id) {
		// A different video (e.g. the next episode) restarts the per-video counters.
		item.video_id = video_id;
		item.overall_time_watched += item.time_watched;
		item.time_watched = 0;
		item.flagged_watched = item.watched_videos.count(video_id) > 0 ? 1 : 0;
	} else {
		const int64_t watched = std::max<int64_t>(0, time_ms - item.time_offset);
		item.time_watched += watched;
		item.overall_time_watched += watched;
	}
	if (time_ms > item.time_offset) {
		item.time_offset = time_ms;
		item.duration = duration_ms;
	}
	// Mark watched if cumulative time_watched > 70% OR playback reached >= 85% of duration
	// (so episodes where the user skipped recap/intro or seeked forward are still marked watched!)
	if (!item.is_live() && item.duration > 0 &&
			(item.time_watched > item.duration * WATCHED_THRESHOLD_COEF || time_ms > item.duration * 0.85)) {
		if (item.flagged_watched == 0) {
			item.flagged_watched = 1;
			item.times_watched++;
		}
		if (!video_id.empty()) item.watched_videos.insert(video_id);
	}
	if (item.temp && item.times_watched == 0) item.removed = true;
	if (item.removed) item.temp = true;
	// Keep in-memory library_[item.id] always up to date so DetailsScreen sees live progress immediately
	item.mtime = item.last_watched;
	if (!profiles::uses_local_watch_state()) library_[item.id] = item;
	player_push_throttled();
}

// ActionPlayer::Seek: moves the offset but doesn't count as watching.
void Stremio::player_seeked(int64_t time_ms, int64_t duration_ms) {
	if (!player_active_) return;
	player_item_.last_watched = platform::unix_time();
	player_item_.time_offset = time_ms;
	player_item_.duration = duration_ms;
	if (!player_item_.is_live() && duration_ms > 0 && time_ms > duration_ms * 0.85) {
		player_item_.flagged_watched = 1;
		if (!player_video_id_.empty()) player_item_.watched_videos.insert(player_video_id_);
	}
	player_item_.mtime = player_item_.last_watched;
	if (!profiles::uses_local_watch_state()) library_[player_item_.id] = player_item_;
	player_push_throttled();
}

// Action::Unload: final state, including moving past the credits to the next
// episode (item_state_update), always pushed.
void Stremio::player_stop() {
	if (!player_active_) return;
	LibraryItem &item = player_item_;
	if (item.is_live()) {
		item.time_offset = 0;
		item.video_id = item.id;
	} else {
		if (item.duration > 0 && (item.time_offset > item.duration * 0.85 || item.flagged_watched > 0)) {
			if (item.flagged_watched == 0) {
				item.flagged_watched = 1;
				item.times_watched++;
			}
			if (!player_video_id_.empty()) item.watched_videos.insert(player_video_id_);
			if (item.time_offset > item.duration * 0.85) {
				item.time_offset = 0;
				const Video *next = player_has_meta_ ? player_meta_.next_video(player_video_id_, platform::unix_time()) : nullptr;
				if (next) { // LibraryItem::advance_to_video
					item.video_id = next->id;
					item.overall_time_watched += item.time_watched;
					item.time_watched = 0;
					item.flagged_watched = item.watched_videos.count(next->id) > 0 ? 1 : 0;
					item.time_offset = 1;
				}
			}
		}
	}
	if (profiles::uses_local_watch_state()) {
		profiles::save_progress(item);
		library_rev++;
	} else {
		push_library_item(item);
	}
	player_active_ = false;
}

void Stremio::player_push_throttled() {
	if (!player_first_progress_saved_ || platform::now() - player_last_push_ >= PUSH_TO_LIBRARY_EVERY_SECONDS) {
		player_last_push_ = platform::now();
		player_first_progress_saved_ = true;
		if (profiles::uses_local_watch_state()) {
			profiles::save_progress(player_item_);
			library_rev++;
		} else {
			push_library_item(player_item_);
		}
	}
}

// Internal::UpdateLibraryItem + push_items_to_api (DatastoreCommand::Put).
void Stremio::push_library_item(LibraryItem item) {
	item.mtime = platform::unix_time();
	library_[item.id] = item;
	library_rev++;
	if (demo_ || !logged_in()) return; // demo mode never writes to an account
	PendingLibraryWrite &pending = pending_library_writes_[item.id];
	pending.item = std::move(item);
	pending.sequence = ++next_library_write_sequence_;
	if (pending.sequence == 0) pending.sequence = ++next_library_write_sequence_;
	pending.attempts = 0;
	pending.retry_at = platform::now();
	if (!pending.in_flight) send_library_write(pending.item.id, pending.sequence);
}

void Stremio::send_library_write(const std::string &id, uint64_t sequence) {
	auto it = pending_library_writes_.find(id);
	if (it == pending_library_writes_.end() || it->second.sequence != sequence ||
			it->second.in_flight || !logged_in() || demo_) return;
	it->second.in_flight = true;
	const int gen = gen_;
	Json changes = Json::array();
	changes.push(it->second.item.to_json());
	Json body = Json::object();
	body.set("authKey", auth_key_).set("collection", LIBRARY_COLLECTION).set("changes", changes);
	call_api("datastorePut", body, [this, gen, id, sequence](bool ok, const Json &, const std::string &error) {
		if (gen != gen_) return;
		auto current = pending_library_writes_.find(id);
		if (current == pending_library_writes_.end()) return;
		current->second.in_flight = false;
		if (current->second.sequence != sequence) {
			current->second.attempts = 0;
			current->second.retry_at = platform::now();
			send_library_write(id, current->second.sequence);
			return;
		}
		if (ok) {
			pending_library_writes_.erase(current);
			return;
		}
		current->second.attempts++;
		const unsigned shift = std::min(current->second.attempts - 1, 6u);
		const double delay = std::min(300.0, 5.0 * (1u << shift));
		current->second.retry_at = platform::now() + delay;
		platform::log("couldn't save watch progress for %s: %s; retrying in %.0f seconds",
				id.c_str(), error.c_str(), delay);
	});
}

void Stremio::retry_library_writes() {
	if (!logged_in() || demo_) return;
	const double now = platform::now();
	std::vector<std::pair<std::string, uint64_t>> due;
	for (const auto &entry : pending_library_writes_) {
		if (!entry.second.in_flight && entry.second.retry_at <= now) {
			due.emplace_back(entry.first, entry.second.sequence);
		}
	}
	for (const auto &entry : due) send_library_write(entry.first, entry.second);
}
