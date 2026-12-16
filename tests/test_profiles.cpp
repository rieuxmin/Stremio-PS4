#include "../src/core/profiles.h"
#include "fakes.h"
#include "test.h"

TEST(legacy_profiles_are_removed_and_main_account_is_preserved) {
	fake::reset();
	fake::files["/fake/profiles.json"] =
			R"({"active":"profile-2","pinSalt":"legacy-salt","pinHash":"legacy-hash","profiles":[)"
			R"({"id":"owner","name":"Main","avatar":0},)"
			R"({"id":"profile-2","name":"Kids","kids":true,"maxAge":7,"avatar":2}]})";
	fake::files["/fake/age_ratings_cache.json"] = R"({"ratings":{"tt1234567":"PG"}})";
	fake::files["/fake/profiles.json.tmp"] = "stale profile data";
	fake::files["/fake/age_ratings_cache.json.tmp"] = "stale age data";
	fake::files["/fake/session.json"] =
			R"({"authKey":"account-key","user":{"email":"viewer@example.com"}})";
	fake::files["/fake/custom_addons.json"] = "[]";

	profiles::init();

	CHECK_EQ(profiles::all().size(), (size_t)1);
	CHECK_EQ(profiles::active().id, "owner");
	CHECK_EQ(profiles::active().name, "Main");
	CHECK(!profiles::kids_mode());
	CHECK(!profiles::uses_local_watch_state());
	CHECK(fake::files.find("/fake/profiles.json") == fake::files.end());
	CHECK(fake::files.find("/fake/age_ratings_cache.json") == fake::files.end());
	CHECK(fake::files.find("/fake/profiles.json.tmp") == fake::files.end());
	CHECK(fake::files.find("/fake/age_ratings_cache.json.tmp") == fake::files.end());
	CHECK_EQ(fake::files["/fake/session.json"],
			R"({"authKey":"account-key","user":{"email":"viewer@example.com"}})");
	CHECK_EQ(fake::files["/fake/custom_addons.json"], "[]");
}

TEST(main_profile_uses_account_library_instead_of_local_profile_storage) {
	fake::reset();
	profiles::init();

	LibraryItem item;
	item.id = "tt1234567";
	profiles::save_progress(item);
	profiles::save_library_item(item);

	CHECK(profiles::progress(item.id) == nullptr);
	CHECK(profiles::saved_library_item(item.id) == nullptr);
	CHECK(profiles::continue_watching().empty());
	CHECK(profiles::saved_library_items().empty());
	CHECK(fake::files.find("/fake/profiles.json") == fake::files.end());
}
