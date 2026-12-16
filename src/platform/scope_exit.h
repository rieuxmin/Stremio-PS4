#pragma once

#include <utility>

namespace util {

template <typename F>
class ScopeExit {
public:
	explicit ScopeExit(F fn) : fn_(std::move(fn)) {}
	ScopeExit(const ScopeExit &) = delete;
	ScopeExit &operator=(const ScopeExit &) = delete;
	~ScopeExit() { fn_(); }

private:
	F fn_;
};

template <typename F>
ScopeExit<F> scope_exit(F fn) {
	return ScopeExit<F>(std::move(fn));
}

} // namespace util
