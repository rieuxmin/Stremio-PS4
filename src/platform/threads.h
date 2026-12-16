// Threads, mutexes and condition variables.
// PS4: kernel pthreads, so the stack size can be chosen (libSceHttp fails with
// ORBIS_HTTP_ERROR_INSUFFICIENT_STACKSIZE on small stacks; 1 MiB is proven).
// Desktop: the standard library.
#pragma once

#include <cstddef>
#include <memory>

#if defined(STREMIO_PS4)
#include <stdint.h>
#include <orbis/libkernel.h>
#else
#include <condition_variable>
#include <mutex>
#include <thread>
#endif

namespace threads {

#if defined(STREMIO_PS4)

class Mutex {
public:
	Mutex() { scePthreadMutexInit(&m_, nullptr, "stremio"); }
	~Mutex() { scePthreadMutexDestroy(&m_); }
	void lock() { scePthreadMutexLock(&m_); }
	void unlock() { scePthreadMutexUnlock(&m_); }
	OrbisPthreadMutex *native() { return &m_; }

private:
	OrbisPthreadMutex m_;
};

class CondVar {
public:
	CondVar() { scePthreadCondInit(&c_, nullptr, "stremio"); }
	~CondVar() { scePthreadCondDestroy(&c_); }
	void wait(Mutex &m) { scePthreadCondWait(&c_, m.native()); }
	void notify_one() { scePthreadCondSignal(&c_); }
	void notify_all() { scePthreadCondBroadcast(&c_); }

private:
	OrbisPthreadCond c_;
};

inline bool start(void *(*entry)(void *), void *arg, size_t stack_size, const char *name) {
	OrbisPthreadAttr attr;
	if (scePthreadAttrInit(&attr) != 0) return false;
	scePthreadAttrSetstacksize(&attr, stack_size);
	OrbisPthread thread;
	const int rc = scePthreadCreate(&thread, &attr, entry, arg, name);
	scePthreadAttrDestroy(&attr);
	if (rc == 0) {
		scePthreadDetach(thread);
	}
	return rc == 0;
}

#else

class Mutex {
public:
	void lock() { m_.lock(); }
	void unlock() { m_.unlock(); }
	std::mutex &native() { return m_; }

private:
	std::mutex m_;
};

class CondVar {
public:
	void wait(Mutex &m) {
		std::unique_lock<std::mutex> lock(m.native(), std::adopt_lock);
		c_.wait(lock);
		lock.release(); // the caller still owns the mutex
	}
	void notify_one() { c_.notify_one(); }
	void notify_all() { c_.notify_all(); }

private:
	std::condition_variable c_;
};

inline bool start(void *(*entry)(void *), void *arg, size_t /*stack_size*/, const char * /*name*/) {
	try {
		std::thread(entry, arg).detach();
		return true;
	} catch (...) {
		return false;
	}
}

#endif

class Lock {
public:
	explicit Lock(Mutex &m) : m_(m) { m_.lock(); }
	~Lock() { m_.unlock(); }

private:
	Mutex &m_;
};

// Joinable worker thread backed by a detached pthread + CondVar completion state
// on PS4 (avoids leaked unresolved kernel thread handles and busy-wait polling),
// and std::thread on desktop.
class Thread {
public:
	Thread() = default;
	~Thread() { join(); }
	Thread(const Thread &) = delete;
	Thread &operator=(const Thread &) = delete;
	Thread(Thread &&) noexcept = default;
	Thread &operator=(Thread &&other) noexcept {
		if (this != &other) {
			join();
			state_ = std::move(other.state_);
#if !defined(STREMIO_PS4)
			t_ = std::move(other.t_);
#endif
		}
		return *this;
	}

	bool start(void *(*entry)(void *), void *arg, size_t stack_size, const char *name) {
		join();
#if defined(STREMIO_PS4)
		std::shared_ptr<State> state;
		std::shared_ptr<State> *ctx = nullptr;
		try {
			state = std::make_shared<State>();
			ctx = new std::shared_ptr<State>(state);
		} catch (...) {
			return false;
		}
		state->entry = entry;
		state->arg = arg;
		OrbisPthreadAttr attr;
		if (scePthreadAttrInit(&attr) != 0) {
			delete ctx;
			return false;
		}
		scePthreadAttrSetstacksize(&attr, stack_size);
		OrbisPthread thread;
		const int rc = scePthreadCreate(&thread, &attr, &Thread::trampoline, ctx, name);
		scePthreadAttrDestroy(&attr);
		if (rc != 0) {
			delete ctx;
			return false;
		}
		scePthreadDetach(thread);
		state_ = std::move(state);
		return true;
#else
		(void)stack_size;
		(void)name;
		try {
			t_ = std::thread(entry, arg);
			return true;
		} catch (...) {
			return false;
		}
#endif
	}

	void join() {
#if defined(STREMIO_PS4)
		if (!state_) return;
		{
			Lock lock(state_->mutex);
			while (!state_->finished) state_->cv.wait(state_->mutex);
		}
		state_.reset();
#else
		if (t_.joinable()) t_.join();
#endif
	}

	bool joinable() const {
#if defined(STREMIO_PS4)
		return state_ != nullptr;
#else
		return t_.joinable();
#endif
	}

private:
#if defined(STREMIO_PS4)
	struct State {
		Mutex mutex;
		CondVar cv;
		bool finished = false;
		void *(*entry)(void *) = nullptr;
		void *arg = nullptr;
	};
	static void *trampoline(void *p) {
		std::shared_ptr<State> state;
		{
			std::unique_ptr<std::shared_ptr<State>> ctx(static_cast<std::shared_ptr<State> *>(p));
			state = *ctx;
		}
		struct DoneGuard {
			std::shared_ptr<State> &s;
			~DoneGuard() {
				Lock lock(s->mutex);
				s->finished = true;
				s->cv.notify_all();
			}
		} guard{ state };
		return state->entry(state->arg);
	}
	std::shared_ptr<State> state_;
#else
	struct State {};
	std::shared_ptr<State> state_;
	std::thread t_;
#endif
};

// Shared mutex for FFmpeg avcodec_open2 / avcodec_free_context across video decode and WebP image worker threads.
inline Mutex &codec_mutex() {
	static Mutex m;
	return m;
}

} // namespace threads
