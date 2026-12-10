// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Neko AI

#pragma once

#include <type_traits>
#include <utility>
#include <version>

// Apple libc++ shipped with older Xcode releases does not provide
// std::stop_token or std::jthread. Keep the public API portable by exposing a
// small compatible surface and using the standard implementation when present.
#if !defined(AVANT_FORCE_PORTABLE_STOP) && defined(__cpp_lib_jthread) && \
    __cpp_lib_jthread >= 201911L

#include <stop_token>
#include <thread>

namespace avant {

using StopToken = std::stop_token;
using StopSource = std::stop_source;
using JThread = std::jthread;

template <typename F>
using StopCallback = std::stop_callback<F>;

template <typename F>
[[nodiscard]] auto make_stop_callback(StopToken token, F&& callback) {
  return StopCallback<std::decay_t<F>>(token, std::forward<F>(callback));
}

}  // namespace avant

#else

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace avant {
namespace detail {

struct StopState {
  std::atomic<bool> requested{false};
  std::mutex mutex;
  std::size_t next_id = 0;
  std::vector<std::pair<std::size_t, std::function<void()>>> callbacks;
};

}  // namespace detail

class StopToken {
 public:
  StopToken() = default;
  explicit StopToken(std::shared_ptr<detail::StopState> state)
      : state_(std::move(state)) {}

  [[nodiscard]] bool stop_requested() const noexcept {
    return state_ && state_->requested.load(std::memory_order_acquire);
  }

  [[nodiscard]] bool stop_possible() const noexcept {
    return static_cast<bool>(state_);
  }

 private:
  template <typename F>
  friend class StopCallback;

  std::shared_ptr<detail::StopState> state_;
};

class StopSource {
 public:
  StopSource() : state_(std::make_shared<detail::StopState>()) {}

  [[nodiscard]] StopToken get_token() const noexcept {
    return StopToken(state_);
  }

  bool request_stop() {
    if (!state_) {
      return false;
    }
    std::lock_guard lock(state_->mutex);
    if (state_->requested.exchange(true, std::memory_order_acq_rel)) {
      return false;
    }
    for (auto& entry : state_->callbacks) {
      entry.second();
    }
    state_->callbacks.clear();
    return true;
  }

  [[nodiscard]] bool stop_requested() const noexcept {
    return state_ && state_->requested.load(std::memory_order_acquire);
  }

  [[nodiscard]] bool stop_possible() const noexcept {
    return static_cast<bool>(state_);
  }

 private:
  std::shared_ptr<detail::StopState> state_;
};

template <typename F>
class StopCallback {
 public:
  StopCallback(StopToken token, F callback)
      : state_(std::move(token.state_)), callback_(std::move(callback)) {
    if (!state_) {
      return;
    }
    bool invoke_now = false;
    {
      std::lock_guard lock(state_->mutex);
      if (state_->requested.load(std::memory_order_acquire)) {
        invoke_now = true;
      } else {
        id_ = state_->next_id++;
        state_->callbacks.emplace_back(id_, [this] { callback_(); });
      }
    }
    if (invoke_now) {
      callback_();
    }
  }

  StopCallback(const StopCallback&) = delete;
  StopCallback& operator=(const StopCallback&) = delete;
  StopCallback(StopCallback&&) = delete;
  StopCallback& operator=(StopCallback&&) = delete;

  ~StopCallback() {
    if (!state_ || id_ == kNoCallback) {
      return;
    }
    std::lock_guard lock(state_->mutex);
    auto& callbacks = state_->callbacks;
    for (auto it = callbacks.begin(); it != callbacks.end(); ++it) {
      if (it->first == id_) {
        callbacks.erase(it);
        break;
      }
    }
  }

 private:
  static constexpr std::size_t kNoCallback = static_cast<std::size_t>(-1);

  std::shared_ptr<detail::StopState> state_;
  F callback_;
  std::size_t id_ = kNoCallback;
};

template <typename F>
[[nodiscard]] auto make_stop_callback(StopToken token, F&& callback) {
  return StopCallback<std::decay_t<F>>(token, std::forward<F>(callback));
}

class JThread {
 public:
  JThread() = default;

  template <typename F>
  explicit JThread(F&& function) {
    start(std::forward<F>(function));
  }

  JThread(const JThread&) = delete;
  JThread& operator=(const JThread&) = delete;

  JThread(JThread&& other) noexcept
      : source_(std::move(other.source_)), thread_(std::move(other.thread_)) {}

  JThread& operator=(JThread&& other) noexcept {
    if (this != &other) {
      request_stop();
      join();
      source_ = std::move(other.source_);
      thread_ = std::move(other.thread_);
    }
    return *this;
  }

  ~JThread() {
    request_stop();
    join();
  }

  void request_stop() { source_.request_stop(); }

  void join() {
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  [[nodiscard]] bool joinable() const noexcept { return thread_.joinable(); }

 private:
  template <typename F>
  void start(F&& function) {
    const StopToken token = source_.get_token();
    thread_ = std::thread(
        [token, callable = std::forward<F>(function)]() mutable {
          std::invoke(callable, token);
        });
  }

  StopSource source_;
  std::thread thread_;
};

}  // namespace avant

#endif
