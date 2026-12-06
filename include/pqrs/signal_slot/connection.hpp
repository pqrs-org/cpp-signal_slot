#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <atomic>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <utility>

namespace pqrs::signal_slot {
namespace detail {
struct connection_state {
  virtual ~connection_state() = default;
  virtual void disconnect() noexcept = 0;

  class invocation final {
  public:
    explicit invocation(connection_state& state)
        : state_(state),
          lock_(state.invocation_mutex_),
          previous_(std::exchange(current_, this)) {
    }

    ~invocation() {
      current_ = previous_;
    }

    [[nodiscard]] static bool includes(const connection_state& state) noexcept {
      for (auto active = current_; active; active = active->previous_) {
        if (&active->state_ == &state) {
          return true;
        }
      }
      return false;
    }

  private:
    inline static thread_local const invocation* current_ = nullptr;
    connection_state& state_;
    std::lock_guard<std::recursive_mutex> lock_;
    const invocation* const previous_;
  };

  void abort_if_invoking_on_this_thread() const noexcept {
    if (invocation::includes(*this)) {
      std::abort();
    }
  }

  void disconnect_and_wait() noexcept {
    abort_if_invoking_on_this_thread();
    disconnect();
    std::lock_guard lock(invocation_mutex_);
  }

  std::atomic<bool> connected{true};

private:
  std::recursive_mutex invocation_mutex_;
};
} // namespace detail

template <typename Signature>
class signal;

class connection final {
public:
  connection() noexcept = default;
  connection(connection&&) noexcept = default;
  connection& operator=(connection&&) noexcept = default;

  [[nodiscard]] bool connected() const noexcept {
    if (auto state = state_.lock()) {
      return state->connected.load();
    }
    return false;
  }

  // Idempotent. A handler already selected for invocation may finish.
  // Destroying this handle leaves the subscription in place.
  void disconnect() const noexcept {
    if (auto state = state_.lock()) {
      state->disconnect();
    }
  }

private:
  template <typename>
  friend class signal;
  friend class scoped_connection;

  explicit connection(std::weak_ptr<detail::connection_state> state) noexcept
      : state_(std::move(state)) {
  }

  std::weak_ptr<detail::connection_state> state_;
};
} // namespace pqrs::signal_slot
