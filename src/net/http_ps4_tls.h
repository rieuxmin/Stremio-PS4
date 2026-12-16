#pragma once

#include <cstdint>

namespace http {
namespace ps4_tls {

inline int32_t verification_callback_result(uint32_t verify_error) {
	return verify_error == 0 ? 0 : -1;
}

} // namespace ps4_tls
} // namespace http
