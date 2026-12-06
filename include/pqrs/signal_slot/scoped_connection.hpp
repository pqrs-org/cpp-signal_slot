#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <pqrs/signal_slot/connection.hpp>
#include <utility>

namespace pqrs::signal_slot {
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
