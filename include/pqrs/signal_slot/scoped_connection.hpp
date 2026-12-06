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
      reset(std::move(other));
    }
    return *this;
  }

  ~scoped_connection() {
    if (auto state = subscription_.state_.lock()) {
      state->disconnect_and_wait();
    }
  }

  [[nodiscard]] bool connected() const noexcept {
    return subscription_.connected();
  }

  // Can be called from a callback. Destruction or reset still waits later.
  void disconnect() const noexcept {
    subscription_.disconnect();
  }

  void reset(scoped_connection replacement = {}) noexcept {
    scoped_connection previous(std::exchange(subscription_, std::move(replacement.subscription_)));
  }

  // Transfers control to an explicit connection. Its destructor leaves the
  // subscription active, and disconnect() can return while a callback runs.
  [[nodiscard]] connection release() noexcept {
    return std::move(subscription_);
  }

private:
  friend class scoped_connections;

  void abort_if_invoking_on_this_thread() const noexcept {
    if (auto state = subscription_.state_.lock()) {
      state->abort_if_invoking_on_this_thread();
    }
  }

  connection subscription_;
};
} // namespace pqrs::signal_slot
