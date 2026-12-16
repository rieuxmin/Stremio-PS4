#include "profiles.h"

#include "../platform/platform.h"

namespace profiles {
namespace {

const Profile MAIN_PROFILE{ "owner", "Main", 0 };
const std::vector<Profile> PROFILES{ MAIN_PROFILE };

void remove_legacy_file(const char *name) {
	const std::string path = platform::data_dir() + name;
	std::string contents;
	if (platform::read_file(path, contents) && !platform::remove_file(path)) {
		platform::log("profiles: failed to remove legacy %s", name);
	}
}

} // namespace

void init() {
	remove_legacy_file("profiles.json");
	remove_legacy_file("profiles.json.tmp");
	remove_legacy_file("age_ratings_cache.json");
	remove_legacy_file("age_ratings_cache.json.tmp");
}

int revision() {
	return 0;
}

const std::vector<Profile> &all() {
	return PROFILES;
}

const Profile &active() {
	return MAIN_PROFILE;
}

bool kids_mode() {
	return false;
}

int kids_max_age() {
	return 10;
}

bool uses_local_watch_state() {
	return false;
}

const LibraryItem *progress(const std::string &) {
	return nullptr;
}

void save_progress(const LibraryItem &) {}

std::vector<const LibraryItem *> continue_watching() {
	return {};
}

const LibraryItem *saved_library_item(const std::string &) {
	return nullptr;
}

std::vector<const LibraryItem *> saved_library_items() {
	return {};
}

void save_library_item(const LibraryItem &) {}

void remove_library_item(const std::string &) {}

} // namespace profiles
