#pragma once

#include "models.h"

#include <string>
#include <vector>

namespace profiles {

struct Profile {
	std::string id;
	std::string name;
	int avatar = 0;
};

// Kept as a read-only main-profile identity for existing Stremio call sites.
void init();
int revision();
const std::vector<Profile> &all();
const Profile &active();

bool kids_mode();
int kids_max_age();

// The main profile always uses the account's Stremio library and watch state.
bool uses_local_watch_state();
const LibraryItem *progress(const std::string &meta_id);
void save_progress(const LibraryItem &item);
std::vector<const LibraryItem *> continue_watching();
const LibraryItem *saved_library_item(const std::string &meta_id);
std::vector<const LibraryItem *> saved_library_items();
void save_library_item(const LibraryItem &item);
void remove_library_item(const std::string &meta_id);

} // namespace profiles
