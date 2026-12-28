#pragma once

#include <atomic>
#include <coroutine>
#include <exception>
#include <iostream>
#include <utility>
#include <type_traits>
#include <optional>
#include <memory>
#include <netkit/io/cancellation.hpp>

namespace netkit::io {

template<typename T = void>
class task;

template<typename T>
struct promise_return {
	std::optional<T> value;

	template<typename U>
	void return_value(U&& v) {
		value.emplace(std::forward<U>(v));
	}
};

template<>
struct promise_return<void> {
	void return_void() {}
};

template<typename T>
class task {
public:
	struct promise_type : promise_return<T> {
		std::exception_ptr exception;
		std::coroutine_handle<> continuation{};
		std::atomic<bool> handoff{false};
		std::shared_ptr<cancellation_token> cancellation_token_{};

		task get_return_object() {
			return task{
				handle_type::from_promise(*this)
			};
		}

		std::suspend_always initial_suspend() noexcept {
			return {};
		}

		auto final_suspend() noexcept {
			struct final_awaiter {
				bool await_ready() noexcept {
					return false;
				}

				void await_suspend(handle_type h) noexcept {
					auto _continuation = h.promise().continuation;

					if (h.promise().handoff.exchange(true, std::memory_order_acq_rel) && _continuation)
						_continuation.resume();
				}

				void await_resume() noexcept {}
			};

			return final_awaiter{};
		}

		void unhandled_exception() {
			exception = std::current_exception();
		}
	};

	using handle_type = std::coroutine_handle<promise_type>;

	class awaiter {
	public:
		explicit awaiter(handle_type h) : handle_(std::exchange(h, {})) {}

		[[nodiscard]] bool await_ready() const noexcept {
			return handle_.done();
		}

		bool await_suspend(std::coroutine_handle<> caller) noexcept {
			auto& promise = handle_.promise();
			promise.continuation = caller;
			handle_.resume();

			return !promise.handoff.exchange(true, std::memory_order_acq_rel);
		}

		auto await_resume() {
			if (handle_.promise().exception)
				std::rethrow_exception(
					handle_.promise().exception
				);

			if constexpr (std::is_void_v<T>) {
				handle_.destroy();
				handle_ = {};
			}
			else {
				auto value = std::move(
					*handle_.promise().value
				);

				handle_.destroy();
				handle_ = {};

				return value;
			}
		}
	private:
		handle_type handle_;
	};

	auto operator co_await() && {
		return awaiter{
			std::exchange(handle_, {})
		};
	}

	/**
	 * @brief Set the cancellation token for this task.
	 * @param token The cancellation token to use.
	 */
	void set_cancellation_token(std::shared_ptr<cancellation_token> token) noexcept {
		if (handle_) {
			handle_.promise().cancellation_token_ = token;
		}
	}

	/**
	 * @brief Get the cancellation token associated with this task.
	 * @return The cancellation token, or nullptr if not set.
	 */
	[[nodiscard]] std::shared_ptr<cancellation_token> get_cancellation_token() const noexcept {
		if (handle_) {
			return handle_.promise().cancellation_token_;
		}
		return nullptr;
	}

	/**
	 * @brief Check if cancellation has been requested for this task.
	 * @return true if cancellation was requested, false otherwise.
	 */
	[[nodiscard]] bool is_cancelled() const noexcept {
		auto token = get_cancellation_token();
		return token && token->is_cancelled();
	}

	/**
	 * @brief Request cancellation of this task.
	 */
	void cancel() noexcept {
		auto token = get_cancellation_token();
		if (token) {
			token->cancel();
		}
	}

	/**
	 * @brief Get the underlying coroutine handle if available.
	 * @return A generic coroutine handle, or an empty handle if not set.
	 * @internal Used for timeout implementation to enable forceful termination.
	 */
	[[nodiscard]] std::coroutine_handle<> get_handle_if_available() const noexcept {
		return handle_;
	}

	void resume() {
		if (handle_ && !handle_.done()) {
			handle_.resume();
		}
	}

	[[nodiscard]] bool done() const noexcept {
		return !handle_ || handle_.done();
	}

	task(task&& other) noexcept : handle_(std::exchange(other.handle_, {})) {}

	task& operator=(task&& other) noexcept {
		if (this != &other) {
			destroy();
			handle_ = std::exchange(other.handle_, {});
		}

		return *this;
	}

	~task() {
		destroy();
	}
private:
	explicit task(handle_type h) : handle_(h) {}

	void destroy() {
		if (handle_)
			handle_.destroy();
	}

	handle_type handle_;
};

}
