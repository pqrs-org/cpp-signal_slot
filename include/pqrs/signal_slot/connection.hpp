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
          previously_invoking_(std::exchange(state.invoking_, true)) {
    }

    ~invocation() {
      state_.invoking_ = previously_invoking_;
    }

  private:
    connection_state& state_;
    std::lock_guard<std::recursive_mutex> lock_;
    const bool previously_invoking_;
  };

  void wait_until_idle() noexcept {
    std::lock_guard lock(invocation_mutex_);
    // After taking the recursive mutex, only this thread can be invoking.
    if (invoking_) {
      std::abort();
    }
  }

  std::atomic<bool> connected{true};

private:
  std::recursive_mutex invocation_mutex_;
  bool invoking_{false};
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

  void disconnect_and_wait() const noexcept {
    if (auto state = state_.lock()) {
      state->disconnect();
      state->wait_until_idle();
    }
  }

  explicit connection(std::weak_ptr<detail::connection_state> state) noexcept
      : state_(std::move(state)) {
  }

  std::weak_ptr<detail::connection_state> state_;
};
} // namespace pqrs::signal_slot
