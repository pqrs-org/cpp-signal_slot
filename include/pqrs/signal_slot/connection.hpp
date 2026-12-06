#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <atomic>
#include <memory>
#include <utility>

namespace pqrs::signal_slot {
namespace detail {
struct connection_state {
  virtual ~connection_state() = default;
  virtual void disconnect() noexcept = 0;

  std::atomic<bool> connected{true};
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

  explicit connection(std::weak_ptr<detail::connection_state> state) noexcept
      : state_(std::move(state)) {
  }

  std::weak_ptr<detail::connection_state> state_;
};

class scoped_connection final {
public:
  scoped_connection() noexcept = default;

  scoped_connection(connection subscription) noexcept
      : subscription_(std::move(subscription)) {
  }

  scoped_connection(scoped_connection&&) noexcept = default;

  scoped_connection& operator=(scoped_connection&& other) noexcept {
    if (this != &other) {
      reset(std::move(other.subscription_));
    }
    return *this;
  }

  ~scoped_connection() {
    disconnect();
  }

  [[nodiscard]] bool connected() const noexcept {
    return subscription_.connected();
  }

  void disconnect() const noexcept {
    subscription_.disconnect();
  }

  void reset(connection subscription = {}) noexcept {
    auto previous = std::exchange(subscription_, std::move(subscription));
    previous.disconnect();
  }

  [[nodiscard]] connection release() noexcept {
    return std::move(subscription_);
  }

private:
  connection subscription_;
};
} // namespace pqrs::signal_slot
