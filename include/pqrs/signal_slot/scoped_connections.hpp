#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <mutex>
#include <pqrs/signal_slot/scoped_connection.hpp>
#include <utility>
#include <vector>

namespace pqrs::signal_slot {
// Owns subscriptions as a group. Reset and destruction disable all
// subscriptions before waiting for their callbacks and destroying their captures.
// Calling reset or destruction from a callback or its handler's destruction
// calls std::abort().
class scoped_connections final {
public:
  scoped_connections() = default;
  scoped_connections(const scoped_connections&) = delete;
  scoped_connections& operator=(const scoped_connections&) = delete;

  ~scoped_connections() {
    {
      std::lock_guard lock(mutex_);
      closing_ = true;
    }
    reset();
  }

  void add(scoped_connection subscription) {
    std::lock_guard lock(mutex_);
    if (!closing_) {
      subscriptions_.push_back(std::move(subscription));
    }
  }

  void reset() noexcept {
    reset_batch batch;
    {
      std::lock_guard lock(mutex_);
      abort_if_active_on_this_thread(subscriptions_);
      for (auto pending = pending_; pending; pending = pending->next) {
        abort_if_active_on_this_thread(pending->subscriptions);
      }
      batch.subscriptions.swap(subscriptions_);
      // Keep detached connections visible to callers checking for self-reset.
      batch.next = pending_;
      pending_ = &batch;
    }

    // Removing a slot can destroy its captures and emit another signal.
    for (const auto& subscription : batch.subscriptions) {
      subscription.disable();
    }
    for (const auto& subscription : batch.subscriptions) {
      subscription.disconnect();
    }
    for (auto& subscription : batch.subscriptions) {
      subscription.reset();
    }

    std::lock_guard lock(mutex_);
    auto link = &pending_;
    while (*link != &batch) {
      link = &(*link)->next;
    }
    *link = batch.next;
  }

private:
  struct reset_batch final {
    std::vector<scoped_connection> subscriptions;
    reset_batch* next{nullptr};
  };

  static void abort_if_active_on_this_thread(const std::vector<scoped_connection>& subscriptions) noexcept {
    for (const auto& subscription : subscriptions) {
      subscription.abort_if_active_on_this_thread();
    }
  }

  std::mutex mutex_;
  std::vector<scoped_connection> subscriptions_;
  reset_batch* pending_{nullptr};
  bool closing_{false};
};
} // namespace pqrs::signal_slot
