#pragma once

namespace images {

enum class DownloadState { LOADING, READY, FAILED };

inline bool can_start_download(bool entry_exists, DownloadState state) {
	return !entry_exists || (state != DownloadState::LOADING && state != DownloadState::READY);
}

} // namespace images
