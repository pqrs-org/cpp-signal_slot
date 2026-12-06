#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <pqrs/signal_slot/connection.hpp>
#include <utility>

namespace pqrs::signal_slot {
// Destruction and replacement disconnect the subscription and wait for its
// running callbacks to finish. Doing either from its own callback calls
// std::abort(). Avoid circular waits between threads during callback delivery.
// Destroy or reset the connection before destroying objects the callback borrows.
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
    subscription_.disconnect_and_wait();
  }

  [[nodiscard]] bool connected() const noexcept {
    return subscription_.connected();
  }

  // Can be called from a callback. Destruction or reset still waits later.
  void disconnect() const noexcept {
    subscription_.disconnect();
  }

  void reset(connection subscription = {}) noexcept {
    auto previous = std::exchange(subscription_, std::move(subscription));
    previous.disconnect_and_wait();
  }

  // Transfers control of the subscription to the returned connection.
  [[nodiscard]] connection release() noexcept {
    return std::move(subscription_);
  }

private:
  connection subscription_;
};
} // namespace pqrs::signal_slot
