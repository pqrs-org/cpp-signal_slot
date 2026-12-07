#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <mutex>
#include <pqrs/signal_slot/connection.hpp>
#include <utility>

namespace pqrs::signal_slot {
// Destruction and reset disconnect the subscription, wait for its callback
// to finish, and destroy the handler and its captures before returning.
// Calling either from that callback or its handler's destruction calls
// std::abort(). Avoid circular waits involving callbacks or capture destructors.
// Destroy or reset the connection before destroying objects the callback borrows.
class scoped_connection final {
public:
  scoped_connection() noexcept = default;

  scoped_connection(connection subscription) noexcept
      : subscription_(std::move(subscription)) {
  }

  scoped_connection(scoped_connection&& other) noexcept
      : subscription_(other.release()) {
  }

  scoped_connection& operator=(scoped_connection&& other) noexcept {
    if (this != &other) {
      reset(std::move(other));
    }
    return *this;
  }

  ~scoped_connection() {
    snapshot().disconnect_and_wait();
  }

  [[nodiscard]] bool connected() const noexcept {
    return snapshot().connected();
  }

  // Normally, let the destructor disconnect and wait for the callback.
  // Use this only when you deliberately need to disconnect without waiting,
  // such as from the callback itself. A selected callback may still run.
  // Destroying objects it borrows before it finishes can cause use-after-free.
  // Before destroying those objects, reset or destroy this connection from
  // outside its callback.
  void unsafe_disconnect() const noexcept {
    snapshot().unsafe_disconnect();
  }

  // Install the replacement after the previous handler has been destroyed.
  void reset(scoped_connection replacement = {}) noexcept {
    auto next = replacement.release();
    for (;;) {
      auto previous = snapshot();
      // Keep the retiring subscription visible to callbacks until teardown ends.
      previous.disconnect_and_wait();
      std::lock_guard lock(mutex_);
      if (subscription_.lifetime_ == previous.lifetime_) {
        subscription_ = std::move(next);
        return;
      }
    }
  }

  // Transfers control to an explicit connection. Its destructor leaves the
  // subscription active, and unsafe_disconnect() can return while a callback runs.
  [[nodiscard]] connection release() noexcept {
    std::lock_guard lock(mutex_);
    return std::move(subscription_);
  }

private:
  friend class scoped_connections;

  [[nodiscard]] connection snapshot() const noexcept {
    std::lock_guard lock(mutex_);
    return subscription_;
  }

  void abort_if_active_on_this_thread() const noexcept {
    snapshot().abort_if_active_on_this_thread();
  }

  void disable() const noexcept {
    if (auto subscription = snapshot(); subscription.lifetime_) {
      subscription.lifetime_->disable();
    }
  }

  mutable std::mutex mutex_;
  connection subscription_;
};
} // namespace pqrs::signal_slot
