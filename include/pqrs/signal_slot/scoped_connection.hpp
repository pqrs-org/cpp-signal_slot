#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <memory>
#include <mutex>
#include <pqrs/signal_slot/detail/connection.hpp>
#include <utility>

namespace pqrs::signal_slot {
template <typename Signature>
class signal;

// Destruction and reset disconnect the subscription, wait for its callback
// to finish, and destroy the handler and its captures before returning.
// Calling either from that callback or its handler's destruction calls
// std::abort(). Avoid circular waits involving callbacks or capture destructors.
// Destroy or reset the connection before destroying objects the callback borrows.
class scoped_connection final {
public:
  scoped_connection() noexcept = default;

  scoped_connection(scoped_connection&& other) noexcept
      : subscription_(other.take_subscription()) {
  }

  // The incoming subscription can already receive callbacks while this handle
  // still refers to the outgoing subscription during teardown. An incoming
  // callback can use this handle to disconnect itself only after assignment
  // completes.
  scoped_connection& operator=(scoped_connection&& other) noexcept {
    if (this != &other) {
      replace(other.take_subscription());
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
  // This does not wait for callback completion and can be called from the
  // callback itself. A selected callback may still run.
  // The handler and its captures may be destroyed synchronously on the calling
  // thread. Release any locks their destructors may need before calling this.
  // Before destroying those objects, reset or destroy this connection from
  // outside its callback.
  void unsafe_disconnect() const noexcept {
    snapshot().unsafe_disconnect();
  }

  void reset() noexcept {
    replace({});
  }

private:
  template <typename>
  friend class signal;
  friend class scoped_connections;

  explicit scoped_connection(const std::shared_ptr<detail::connection_state>& state) noexcept
      : subscription_(state) {
  }

  [[nodiscard]] detail::connection take_subscription() noexcept {
    std::lock_guard lock(mutex_);
    return std::move(subscription_);
  }

  void replace(detail::connection next) noexcept {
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

  [[nodiscard]] detail::connection snapshot() const noexcept {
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
  detail::connection subscription_;
};
} // namespace pqrs::signal_slot
