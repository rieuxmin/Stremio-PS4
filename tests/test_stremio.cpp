// The Stremio facade end to end against a fake API and fake add-ons: session,
// library and add-on sync, the board, new-episode notifications, Continue
// watching, search, and the player's watch-progress rules (stremio-core's
// player.rs: watched at 70%, past the credits at 90%, saved every 90 s).
#include "../src/core/stremio.h"
#include "../src/core/profiles.h"
#include "fakes.h"
#include "test.h"

#include <algorithm>

namespace {

const char *API = "https://api.strem.io/api/";

// "2026-10-14T00:00:00Z": "now" for these tests.
const int64_t NOW = 1791936000;

const char *LIBRARY = R"([
 {"_id":"tt1375666","name":"Inception","type":"movie","removed":false,"temp":false,"_mtime":"2026-10-03T00:00:00.000Z",
  "state":{"video_id":"tt1375666","timeOffset":1800000,"duration":8880000,"lastWatched":"2026-10-03T00:00:00.000Z"}},
 {"_id":"tt0903747","name":"Breaking Bad","type":"series","removed":false,"temp":false,"_mtime":"2026-10-01T00:00:00.000Z",
  "state":{"video_id":"tt0903747:2:5","timeOffset":0,"duration":0,"lastWatched":"2026-10-01T00:00:00.000Z"}},
 {"_id":"tt0000001","name":"Removed","type":"movie","removed":true,"temp":false,"_mtime":"2026-10-02T00:00:00.000Z",
  "state":{"video_id":"tt0000001","timeOffset":5000,"duration":10000}}
])";

const char *ADDONS = R"({"addons":[
 {"transportUrl":"https://meta.example/manifest.json","manifest":{"id":"meta","name":"Meta","types":["movie","series"],
  "idPrefixes":["tt"],"resources":["catalog","meta"],"catalogs":[
   {"type":"movie","id":"top","name":"Popular","extra":[{"name":"search"}]},
   {"type":"series","id":"top","name":"Popular","extra":[{"name":"search"}]},
   {"type":"series","id":"last-videos","extra":[{"name":"lastVideosIds","isRequired":true,"optionsLimit":100}]}]}},
 {"transportUrl":"https://streams.example/manifest.json","manifest":{"id":"streams","name":"Streams",
  "types":["movie","series"],"resources":["stream"],"catalogs":[]}}
]})";

const char *TORBOX_ADDONS = R"({"addons":[
 {"transportUrl":"https://first.example/manifest.json","manifest":{"id":"first","name":"First",
  "types":["movie"],"resources":["catalog"],"catalogs":[
   {"type":"movie","id":"first","name":"First Catalog"}]}},
 {"transportUrl":"https://torbox.example/manifest.json","manifest":{"id":"torbox","name":"TorBox",
  "types":["other"],"resources":["catalog"],"catalogs":[
   {"type":"other","id":"torrents","name":"TorBox Torrents"},
   {"type":"other","id":"webdl","name":"TorBox WebDL"}]}},
 {"transportUrl":"https://other.example/manifest.json","manifest":{"id":"other","name":"Other Add-on",
  "types":["other"],"resources":["catalog"],"catalogs":[
   {"type":"other","id":"other-first","name":"Other Catalog"},
   {"type":"other","id":"same-name","name":"TorBox Torrents"}]}}
]})";

const char *LAST_VIDEOS = R"({"metasDetailed":[{"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
 {"id":"tt0903747:2:5","season":2,"episode":5,"released":"2009-04-12T00:00:00Z"},
 {"id":"tt0903747:5:1","season":5,"episode":1,"released":"2026-10-05T00:00:00Z"},
 {"id":"tt0903747:5:2","season":5,"episode":2,"released":"2026-10-08T00:00:00Z"},
 {"id":"tt0903747:5:3","season":5,"episode":3,"released":"2027-01-01T00:00:00Z"}]}]})";

bool ends_with(const std::string &s, const std::string &tail) {
	return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// A metas response with one item per name.
std::string metas(const std::vector<std::string> &ids) {
	std::string out = "{\"metas\":[";
	for (size_t i = 0; i < ids.size(); i++) {
		out += (i ? "," : "") + std::string("{\"id\":\"") + ids[i] + "\",\"type\":\"movie\",\"name\":\"" + ids[i] + "\"}";
	}
	return out + "]}";
}

http::Response answer(const http::Request &r) {
	if (r.url == std::string(API) + "datastoreGet") return fake::api_result(LIBRARY);
	if (r.url == std::string(API) + "addonCollectionGet") return fake::api_result(ADDONS);
	if (r.url == std::string(API) + "datastorePut") return fake::api_result(R"({"success":true})");
	if (ends_with(r.url, "/catalog/movie/top.json")) return fake::json(metas({ "m1", "m2", "m3" }));
	if (ends_with(r.url, "/catalog/series/top.json")) return fake::json(metas({ "s1" }));
	if (r.url.find("/catalog/series/last-videos/lastVideosIds=") != std::string::npos) return fake::json(LAST_VIDEOS);
	const size_t search = r.url.find("/search=");
	if (search != std::string::npos) {
		const std::string q = r.url.substr(search + 8, r.url.size() - search - 8 - 5); // minus ".json"
		return fake::json(metas({ "result-" + q }));
	}
	return fake::json("not found", 404);
}

// A signed-in Stremio with the library and add-ons synced.
void signed_in(Stremio &s) {
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = answer;
	profiles::init();
	s.init();
	s.refresh();
	fake::settle();
}

int count_puts() {
	return (int)std::count_if(fake::requests.begin(), fake::requests.end(),
			[](const http::Request &r) { return ends_with(r.url, "/datastorePut"); });
}

Json last_put_item() {
	for (auto it = fake::requests.rbegin(); it != fake::requests.rend(); ++it) {
		if (ends_with(it->url, "/datastorePut")) return Json::parse(it->body)["changes"][0];
	}
	return Json();
}

} // namespace

TEST(stremio_session_sync_and_board) {
	Stremio s;
	signed_in(s);
	CHECK(s.logged_in());
	CHECK_EQ(s.user_email(), "me@example.com");
	CHECK(s.library_loaded());
	CHECK_EQ(s.library_error(), "");
	CHECK_EQ(s.addons_error(), "");
	// Board: catalogs that need no extra (not last-videos), in add-on order, plus built-in Live TV channels.
	CHECK_EQ(s.board().size(), (size_t)3);
	CHECK_EQ(s.board()[0].title, "Popular - Movie");
	CHECK_EQ(s.board()[0].items.size(), (size_t)3);
	CHECK(!s.board()[0].loading);
	CHECK_EQ(s.board()[1].title, "Popular - Series");
	CHECK_EQ(s.board()[2].title, "Live TV Channels - Live TV");
	// The API calls carry the auth key.
	CHECK(fake::requests[0].body.find("\"authKey\":\"key\"") != std::string::npos);
}

TEST(stremio_home_board_waits_for_startup_sync_before_catalog_fetch) {
	Stremio s;
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::files["/fake/profiles.json"] =
			R"({"active":"kids","profiles":[{"id":"kids","name":"Kids","kids":true,"maxAge":7}]})";
	fake::handler = answer;
	profiles::init();
	s.init();
	s.refresh();

	fake::settle_one(1); // Account add-ons arrive while datastoreGet is still pending.
	CHECK(fake::files.find("/fake/profiles.json") == fake::files.end());
	CHECK(fake::files.find("/fake/session.json") != fake::files.end());
	CHECK(fake::requests[1].body.find("\"authKey\":\"key\"") != std::string::npos);
	CHECK(!s.library_loaded());
	CHECK(s.board().empty());
	CHECK_EQ(fake::requests.size(), (size_t)2); // No catalog requests overlap datastoreGet.

	fake::settle_one(0); // datastoreGet completes; the sync barrier now starts board loading.
	CHECK(s.library_loaded());
	CHECK_EQ(s.board().size(), (size_t)3);
	CHECK(s.board()[0].loading);
	fake::settle();
	CHECK(!s.board()[0].loading);
	CHECK_EQ(s.board()[0].items.size(), (size_t)3);
}

TEST(stremio_startup_sync_can_finish_before_home_is_created) {
	Stremio s;
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::files["/fake/custom_addons.json"] = R"([
		{"transportUrl":"https://local.example/manifest.json","manifest":{"id":"local","name":"Local",
		 "types":["movie"],"resources":["stream"],"catalogs":[]}}
	])";
	fake::handler = answer;
	profiles::init();
	s.init();
	s.refresh();

	// Simulate font loading while the requests are already in flight.
	fake::now += 2.0;
	fake::settle_one(0);
	CHECK(s.library_loaded());
	CHECK(s.board().empty());
	fake::now += 3.0;
	fake::settle_one(0);
	CHECK_EQ(s.addons().size(), (size_t)3);
	if (s.addons().size() == 3) {
		CHECK_EQ(s.addons()[1].id, "streams");
		CHECK_EQ(s.addons()[2].id, "local");
	}
	CHECK_EQ(s.board().size(), (size_t)3);
	fake::now += 1.0;
	fake::settle();
	if (s.board().size() == 3) {
		CHECK_EQ(s.board()[0].items.size(), (size_t)3);
		CHECK_EQ(s.board()[1].items.size(), (size_t)1);
	}
}

TEST(stremio_recovers_local_addons_when_account_sync_fails) {
	Stremio s;
	fake::reset();
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	const std::string local = R"([
		{"transportUrl":"https://local.example/manifest.json","manifest":{"id":"local","name":"Local",
		 "types":["movie"],"resources":["stream"],"catalogs":[]}}
	])";
	fake::files["/fake/custom_addons.json"] = local;
	fake::handler = [](const http::Request &r) {
		if (r.url == std::string(API) + "addonCollectionGet") {
			http::Response res;
			res.error = "network unavailable";
			return res;
		}
		if (ends_with(r.url, "/stream/movie/tt1375666.json"))
			return fake::json(R"({"streams":[{"url":"https://media.example/video.mp4"}]})");
		return answer(r);
	};
	profiles::init();
	s.init();
	s.refresh();
	fake::settle();

	CHECK_EQ(s.addons_error(), "network unavailable");
	CHECK_EQ(s.addons().size(), (size_t)1);
	CHECK_EQ(fake::files["/fake/custom_addons.json"], local);
	size_t count = 0;
	bool done = false;
	s.request_streams("movie", "tt1375666",
			[&](const std::string &, std::vector<StreamItem> &items, const std::string &error) {
				CHECK(error.empty());
				count += items.size();
			}, [&]() { done = true; });
	fake::settle();
	CHECK(done);
	CHECK_EQ(count, (size_t)1);

	if (!s.addons().empty()) {
		const Addon addon = s.addons()[0];
		std::string message;
		s.uninstall_addon(addon, [&](bool ok, const std::string &msg) {
			CHECK(ok);
			message = msg;
		});
		CHECK(message.find("locally") != std::string::npos);
		CHECK(message.find("account sync") != std::string::npos);
		CHECK(std::none_of(fake::requests.begin(), fake::requests.end(), [](const http::Request &r) {
			return ends_with(r.url, "/addonCollectionSet");
		}));
	}
}

TEST(stremio_recovers_account_and_local_addons_after_retry) {
	Stremio s;
	fake::reset();
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::files["/fake/custom_addons.json"] = R"([
		{"transportUrl":"https://local.example/manifest.json","manifest":{"id":"local","name":"Local",
		 "types":["movie"],"resources":["stream"],"catalogs":[]}}
	])";
	bool fail_sync = true;
	fake::handler = [&](const http::Request &r) {
		if (fail_sync && r.url == std::string(API) + "addonCollectionGet") {
			http::Response res;
			res.error = "network unavailable";
			return res;
		}
		if (r.url == std::string(API) + "addonCollectionSet") return fake::api_result("{}");
		return answer(r);
	};
	profiles::init();
	s.init();
	s.refresh();
	fake::settle();
	CHECK_EQ(s.addons().size(), (size_t)1);
	fail_sync = false;
	s.refresh();
	fake::settle();
	CHECK(s.addons_error().empty());
	CHECK_EQ(s.addons().size(), (size_t)3);
	if (s.addons().size() == 3) CHECK_EQ(s.addons()[2].id, "local");
	const Addon new_addon = Addon::from_json(Json::parse(R"({
		"transportUrl":"https://new.example/manifest.json",
		"manifest":{"id":"new","name":"New","types":["movie"],"resources":["stream"]}
	})"));
	bool installed = false;
	s.install_addon(new_addon, [&](bool ok, const std::string &) { installed = ok; });
	fake::settle();
	CHECK(installed);
	CHECK(std::any_of(fake::requests.begin(), fake::requests.end(), [](const http::Request &r) {
		return ends_with(r.url, "/addonCollectionSet");
	}));
}

TEST(stremio_does_not_replace_account_addons_before_initial_sync) {
	Stremio s;
	fake::reset();
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = answer;
	profiles::init();
	s.init();
	s.refresh();
	const Addon addon = Addon::from_json(Json::parse(R"({
		"transportUrl":"https://local.example/manifest.json",
		"manifest":{"id":"local","name":"Local","types":["movie"],"resources":["stream"]}
	})"));
	std::string message;
	s.install_addon(addon, [&](bool ok, const std::string &msg) {
		CHECK(ok);
		message = msg;
	});
	CHECK(message.find("local; account sync") != std::string::npos);
	CHECK(std::none_of(fake::requests.begin(), fake::requests.end(), [](const http::Request &r) {
		return ends_with(r.url, "/addonCollectionSet");
	}));
	fake::settle();
	CHECK_EQ(s.addons().size(), (size_t)3);
}

TEST(stremio_home_board_keeps_catalog_errors_visible) {
	Stremio s;
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = [](const http::Request &r) {
		if (ends_with(r.url, "/catalog/movie/top.json")) return fake::json("{");
		return answer(r);
	};
	profiles::init();
	s.init();
	s.refresh();
	fake::settle();

	const std::vector<BoardRow> rows = s.board();
	auto it = std::find_if(rows.begin(), rows.end(), [](const BoardRow &row) {
		return row.title == "Popular - Movie";
	});
	CHECK(it != rows.end());
	if (it != rows.end()) {
		CHECK(!it->loading);
		CHECK(!it->error.empty());
	}
}

TEST(stremio_torbox_other_catalogs_follow_other_addon_content) {
	Stremio s;
	fake::reset();
	fake::unix_time = NOW;
	fake::files["/fake/session.json"] = R"({"authKey":"key","user":{"email":"me@example.com"}})";
	fake::handler = [](const http::Request &r) {
		if (r.url == std::string(API) + "datastoreGet") return fake::api_result(LIBRARY);
		if (r.url == std::string(API) + "addonCollectionGet") return fake::api_result(TORBOX_ADDONS);
		if (r.url.find("/catalog/") != std::string::npos) return fake::json(metas({ "catalog-item" }));
		if (ends_with(r.url, "/datastorePut")) return fake::api_result(R"({"success":true})");
		return fake::json("not found", 404);
	};
	profiles::init();
	s.init();
	s.refresh();
	fake::settle();

	const std::vector<BoardRow> &rows = s.board();
	CHECK_EQ(rows.size(), (size_t)6);
	if (rows.size() == 6) {
		CHECK_EQ(rows[0].title, "First Catalog - Movie");
		CHECK_EQ(rows[1].title, "Other Catalog - Other");
		CHECK_EQ(rows[2].title, "TorBox Torrents - Other");
		CHECK(rows[2].url.find("torbox.example") != std::string::npos);
		CHECK_EQ(rows[3].title, "TorBox WebDL - Other");
		CHECK_EQ(rows[4].title, "TorBox Torrents - Other");
		CHECK(rows[4].url.find("other.example") != std::string::npos);
		CHECK_EQ(rows[5].title, "Live TV Channels - Live TV");
		CHECK(!rows[3].loading && rows[3].error.empty());
		CHECK_EQ(rows[3].items.size(), (size_t)1);
	}

	const std::vector<DiscoverCatalog> catalogs = s.discover_catalogs("other");
	CHECK_EQ(catalogs.size(), (size_t)4);
	if (catalogs.size() == 4) {
		CHECK_EQ(catalogs[0].addon_id, "other");
		CHECK_EQ(catalogs[0].id, "other-first");
		CHECK_EQ(catalogs[1].addon_id, "torbox");
		CHECK_EQ(catalogs[1].id, "torrents");
		CHECK_EQ(catalogs[2].addon_id, "torbox");
		CHECK_EQ(catalogs[2].id, "webdl");
		CHECK_EQ(catalogs[3].addon_id, "other");
		CHECK_EQ(catalogs[3].id, "same-name");

		bool fetched = false;
		s.fetch_discover(catalogs[2], "", 0, [&](bool ok, std::vector<MetaItem> &items, const std::string &) {
			fetched = true;
			CHECK(ok);
			CHECK_EQ(items.size(), (size_t)1);
			if (!items.empty()) CHECK_EQ(items[0].id, "catalog-item");
		});
		fake::settle();
		CHECK(fetched);
	}
}

TEST(stremio_notifications_and_continue_watching) {
	Stremio s;
	signed_in(s);
	// Only series are pulled, and only for lastVideosIds catalogs.
	bool pulled = false;
	for (const http::Request &r : fake::requests) {
		if (r.url.find("lastVideosIds=") == std::string::npos) continue;
		pulled = true;
		CHECK(r.url.find("tt0903747") != std::string::npos);
		CHECK(r.url.find("tt1375666") == std::string::npos);
	}
	CHECK(pulled);
	// Released after it was last watched and not in the future: 5x01, 5x02.
	CHECK_EQ(s.notification_count("tt0903747"), 2);
	CHECK_EQ(s.notification_count("tt1375666"), 0);

	// In progress + new episodes, newest first (new episode 2026-10-08 beats
	// the movie watched 2026-10-03); removed items are left out.
	const std::vector<const LibraryItem *> cw = s.continue_watching();
	CHECK_EQ(cw.size(), (size_t)2);
	if (cw.size() == 2) {
		CHECK_EQ(cw[0]->id, "tt0903747");
		CHECK_EQ(cw[1]->id, "tt1375666");
	}
}

TEST(stremio_revoked_session_signs_out) {
	Stremio s;
	fake::reset();
	fake::files["/fake/session.json"] = R"({"authKey":"old","user":{"email":"me@example.com"}})";
	fake::handler = [](const http::Request &r) {
		// The API's real answer for a revoked key.
		if (ends_with(r.url, "/datastoreGet")) return fake::json(R"({"error":{"code":1,"message":"Session does not exist"}})");
		return answer(r);
	};
	s.init();
	CHECK(s.logged_in());
	s.refresh();
	fake::settle();
	CHECK(!s.logged_in());
	CHECK(!fake::files.count("/fake/session.json"));
}

TEST(stremio_player_resume_watched_and_credits) {
	Stremio s;
	signed_in(s);
	const int64_t D = 8880000;
	CHECK_EQ(s.player_start("tt1375666", "tt1375666", nullptr), (int64_t)1800000); // resume

	// The first progress checkpoint is immediate; later checkpoints are throttled to 90 s.
	const int puts = count_puts();
	s.player_time_changed(1801000, D);
	CHECK_EQ(count_puts(), puts + 1);
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)1801000);
	fake::settle();
	fake::now += 91;
	s.player_time_changed(1802000, D);
	CHECK_EQ(count_puts(), puts + 2);
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)1802000);
	fake::settle();

	// Watching past 70% of the duration marks it watched (once).
	for (int64_t t = 1802000; t <= 8100000; t += 60000) s.player_time_changed(t, D);
	s.player_time_changed(8150000, D);
	// Stopping past 90% (the credits) resets the position.
	s.player_stop();
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->times_watched, 1);
		CHECK_EQ(item->flagged_watched, 1);
		CHECK_EQ(item->time_offset, (int64_t)0);
		CHECK(!item->is_in_continue_watching());
	}
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)0); // always pushed on stop
}

TEST(stremio_player_watch_progress_retries_failed_writes) {
	Stremio s;
	signed_in(s);
	int failed_puts = 0;
	fake::handler = [&failed_puts](const http::Request &r) {
		if (ends_with(r.url, "/datastorePut") && failed_puts++ == 0) {
			http::Response response;
			response.error = "temporary network error";
			return response;
		}
		return answer(r);
	};
	const int puts = count_puts();
	s.player_start("tt1375666", "tt1375666", nullptr);
	s.player_time_changed(2100000, 8880000);
	CHECK_EQ(count_puts(), puts + 1);
	fake::settle();
	CHECK_EQ(count_puts(), puts + 1);
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item != nullptr);
	if (item) CHECK_EQ(item->time_offset, (int64_t)2100000);

	fake::now += 5.1;
	s.update(0);
	fake::settle();
	CHECK_EQ(count_puts(), puts + 2);
	CHECK_EQ(last_put_item()["state"]["timeOffset"].as_int(), (int64_t)2100000);
}

TEST(stremio_player_seek_isnt_watching) {
	Stremio s;
	signed_in(s);
	const int64_t D = 8880000;
	s.player_start("tt1375666", "tt1375666", nullptr);
	s.player_seeked(7000000, D); // jumping ahead...
	s.player_time_changed(7001000, D);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->time_watched, (int64_t)1000); // ...doesn't count as watched time
		CHECK_EQ(item->times_watched, 0);
		CHECK_EQ(item->time_offset, (int64_t)7001000);
	}
}

TEST(stremio_player_credits_advance_to_next_episode) {
	Stremio s;
	signed_in(s);
	const MetaItem meta = MetaItem::from_json(Json::parse(R"({"id":"tt0903747","type":"series","name":"Breaking Bad","videos":[
		{"id":"tt0903747:2:5","season":2,"episode":5,"released":"2009-04-12T00:00:00Z"},
		{"id":"tt0903747:2:6","season":2,"episode":6,"released":"2009-04-19T00:00:00Z"}]})"));
	CHECK_EQ(s.player_start("tt0903747", "tt0903747:2:5", &meta), (int64_t)0);
	s.player_time_changed(2600000, 2700000);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt0903747");
	CHECK(item != nullptr);
	if (item) {
		CHECK_EQ(item->video_id, "tt0903747:2:6");
		CHECK_EQ(item->time_offset, (int64_t)1);
		CHECK(item->is_in_continue_watching());
		CHECK_EQ(item->time_watched, (int64_t)0);
	}
}

TEST(stremio_player_new_title_is_temporary) {
	Stremio s;
	signed_in(s);
	const MetaItem meta = MetaItem::from_json(Json::parse(R"({"id":"tt7777777","type":"movie","name":"New"})"));
	CHECK_EQ(s.player_start("tt7777777", "tt7777777", &meta), (int64_t)0);
	s.player_time_changed(60000, 6000000);
	s.player_stop();
	const LibraryItem *item = s.library_item("tt7777777");
	CHECK(item != nullptr);
	if (item) {
		CHECK(item->temp);
		CHECK(item->is_in_continue_watching()); // temporary items still show there
	}
	CHECK_EQ(last_put_item()["_id"].as_string(), "tt7777777");
}

TEST(stremio_search_drops_stale_answers) {
	Stremio s;
	signed_in(s);
	s.search("du"); // typing...
	s.search("dune");
	fake::settle(); // both answers arrive now; only the latest search's count
	CHECK_EQ(s.search_query(), "dune");
	CHECK_EQ(s.search_results().size(), (size_t)2); // the two searchable catalogs
	for (const BoardRow &row : s.search_results()) {
		CHECK(!row.loading);
		CHECK_EQ(row.items.size(), (size_t)1);
		if (!row.items.empty()) CHECK_EQ(row.items[0].id, "result-dune");
	}
	s.search("");
	CHECK(s.search_results().empty());
}

namespace {
std::vector<std::string> ids(const std::vector<const LibraryItem *> &items) {
	std::vector<std::string> out;
	for (const LibraryItem *item : items) out.push_back(item->id);
	return out;
}
} // namespace

TEST(stremio_library_filters_and_sorts) {
	Stremio s;
	signed_in(s);
	using Sort = Stremio::LibrarySort;
	// Removed items aren't in the library page.
	CHECK(ids(s.library("", Sort::LAST_WATCHED)) == std::vector<std::string>({ "tt1375666", "tt0903747" }));
	CHECK(ids(s.library("", Sort::NAME)) == std::vector<std::string>({ "tt0903747", "tt1375666" }));
	CHECK(ids(s.library("series", Sort::LAST_WATCHED)) == std::vector<std::string>({ "tt0903747" }));
	CHECK(s.library("channel", Sort::NAME).empty());
	CHECK(s.library_types() == std::vector<std::string>({ "movie", "series" }));
	CHECK(s.in_library("tt1375666"));
	CHECK(!s.in_library("tt0000001"));
	CHECK(!s.in_library("tt9999999"));
}

TEST(stremio_add_and_remove_from_library) {
	Stremio s;
	signed_in(s);
	const int puts = count_puts();
	const MetaItem meta = MetaItem::from_json(Json::parse(
			R"({"id":"tt7777777","type":"movie","name":"New","poster":"https://img.example/new.jpg"})"));
	s.add_to_library(meta);
	CHECK(s.in_library("tt7777777"));
	CHECK_EQ(count_puts(), puts + 1);
	Json put = last_put_item();
	CHECK_EQ(put["_id"].as_string(), "tt7777777");
	CHECK(!put["removed"].as_bool(true));
	CHECK(!put["temp"].as_bool(true));
	CHECK_EQ(put["poster"].as_string(), "https://img.example/new.jpg");
	// Just added counts as watched now: first in "Recent".
	CHECK_EQ(s.library("", Stremio::LibrarySort::LAST_WATCHED)[0]->id, "tt7777777");

	// Removing hides it from the library and Continue watching but keeps the
	// watch state, which re-adding brings back.
	s.remove_from_library("tt1375666");
	CHECK(!s.in_library("tt1375666"));
	CHECK(last_put_item()["removed"].as_bool(false));
	for (const LibraryItem *item : s.continue_watching()) CHECK(item->id != "tt1375666");
	s.add_to_library(MetaItem::from_json(Json::parse(R"({"id":"tt1375666","type":"movie","name":"Inception"})")));
	const LibraryItem *item = s.library_item("tt1375666");
	CHECK(item && !item->removed && item->time_offset == 1800000);
	// Removing something that isn't in the library sends nothing.
	const int before = count_puts();
	s.remove_from_library("tt0000001");
	CHECK_EQ(count_puts(), before);
}

TEST(stremio_discover_catalogs_and_filters) {
	Stremio s;
	signed_in(s);
	CHECK(s.discover_types() == std::vector<std::string>({ "movie", "series", "tv" }));
	const std::vector<DiscoverCatalog> movie_cats = s.discover_catalogs("movie");
	CHECK_EQ(movie_cats.size(), (size_t)9); // 1 from addon + 8 built-in streaming catalogs
	if (!movie_cats.empty()) {
		CHECK_EQ(movie_cats[0].id, "top");
		CHECK_EQ(movie_cats[0].name, "Popular");
		bool called = false;
		s.fetch_discover(movie_cats[0], "", 0, [&](bool ok, std::vector<MetaItem> &items, const std::string &) {
			called = true;
			CHECK(ok);
			CHECK_EQ(items.size(), (size_t)3);
		});
		fake::settle();
		CHECK(called);
	}
}

