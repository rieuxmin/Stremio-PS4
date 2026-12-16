#pragma once

namespace http {
namespace ps4_policy {

inline bool redirect_configuration_allows_request(bool allow_redirects, int result) {
	return allow_redirects || result >= 0;
}

} // namespace ps4_policy
} // namespace http
