#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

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
    closing_ = true;
    reset();
  }

  void add(scoped_connection subscription) {
    if (!closing_) {
      subscriptions_.push_back(std::move(subscription));
    }
  }

  void reset() noexcept {
    // Callback captures can reenter subscription management during teardown.
    auto subscriptions = std::exchange(subscriptions_, {});
    for (const auto& subscription : subscriptions) {
      subscription.abort_if_active_on_this_thread();
    }
    // Removing a slot can destroy its captures and emit another signal.
    for (const auto& subscription : subscriptions) {
      subscription.disable();
    }
    for (const auto& subscription : subscriptions) {
      subscription.disconnect();
    }
  }

private:
  std::vector<scoped_connection> subscriptions_;
  bool closing_{false};
};
} // namespace pqrs::signal_slot
