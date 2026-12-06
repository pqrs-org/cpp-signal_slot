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
} // namespace pqrs::signal_slot
