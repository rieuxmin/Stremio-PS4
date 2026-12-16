#include "../src/net/http_ps4_tls.h"
#include "../src/net/http_ps4_policy.h"
#include "test.h"

TEST(ps4_tls_accepts_only_verified_certificates) {
	CHECK_EQ(http::ps4_tls::verification_callback_result(0), 0);
	CHECK_EQ(http::ps4_tls::verification_callback_result(0x04u), -1);
	CHECK_EQ(http::ps4_tls::verification_callback_result(0x08u), -1);
	CHECK_EQ(http::ps4_tls::verification_callback_result(0x10u), -1);
	CHECK_EQ(http::ps4_tls::verification_callback_result(0x20u), -1);
	CHECK_EQ(http::ps4_tls::verification_callback_result(0x2Cu), -1);
}

TEST(ps4_http_fails_closed_when_redirects_cannot_be_disabled) {
	CHECK(!http::ps4_policy::redirect_configuration_allows_request(false, -1));
	CHECK(!http::ps4_policy::redirect_configuration_allows_request(
			false, static_cast<int32_t>(0x80431022u)));
	CHECK(http::ps4_policy::redirect_configuration_allows_request(false, 0));
	CHECK(http::ps4_policy::redirect_configuration_allows_request(true, -1));
}
