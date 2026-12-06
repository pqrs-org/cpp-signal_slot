#pragma once

// pqrs::signal_slot v0.0.0

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <type_traits>
#include <utility>
#include <vector>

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

// Delivers synchronously on the calling thread in registration order.
// Serialize emissions of each signal. Callbacks may emit recursively, and
// subscription operations can run concurrently with delivery.
template <typename... Args>
class signal<void(Args...)> final {
  static_assert(((!std::is_rvalue_reference_v<Args> &&
                  (std::is_reference_v<Args> || std::copy_constructible<Args>)) &&
                 ...),
                "Multicast arguments must be lvalue references or copyable values");

  struct state;

  struct slot_base : detail::connection_state {
    explicit slot_base(std::weak_ptr<state> owner) noexcept
        : owner_(std::move(owner)) {
    }

    void disconnect() noexcept override {
      if (connected.exchange(false)) {
        if (auto owner = owner_.lock()) {
          // connection::disconnect retains this slot until after unlocking.
          std::lock_guard lock(owner->mutex);
          std::erase_if(owner->slots, [this](const auto& slot) { return slot.get() == this; });
        }
      }
    }

    virtual void invoke(const Args&... args) = 0;

  private:
    std::weak_ptr<state> owner_;
  };

  template <typename Handler>
  struct slot final : slot_base {
    template <typename Function>
    slot(std::weak_ptr<state> owner, Function&& function)
        : slot_base(std::move(owner)),
          handler_(std::forward<Function>(function)) {
    }

    void invoke(const Args&... args) override {
      std::invoke(handler_, static_cast<Args>(args)...);
    }

  private:
    Handler handler_;
  };

  struct state final {
    std::mutex mutex;
    std::vector<std::shared_ptr<slot_base>> slots;
    bool closed{false};
  };

public:
  signal() = default;
  signal(const signal&) = delete;
  signal& operator=(const signal&) = delete;

  ~signal() {
    disconnect_slots(true);
  }

  template <typename Handler>
    requires std::constructible_from<std::decay_t<Handler>, Handler> &&
             std::invocable<std::decay_t<Handler>&, Args...>
  connection connect(Handler&& handler) {
    auto subscription = std::make_shared<slot<std::decay_t<Handler>>>(state_, std::forward<Handler>(handler));
    std::lock_guard lock(state_->mutex);
    if (state_->closed) {
      return {};
    }
    state_->slots.push_back(subscription);
    return connection(subscription);
  }

  [[nodiscard]] bool empty() const {
    std::lock_guard lock(state_->mutex);
    return std::ranges::none_of(state_->slots, [](const auto& slot) {
      return slot->connected.load();
    });
  }

  void disconnect_all_slots() noexcept {
    disconnect_slots(false);
  }

  // Return the number of handlers invoked. Callbacks connected during
  // delivery take part in subsequent emissions. A disconnected callback is
  // skipped if delivery has not selected it. Callback exceptions propagate.
  // The emission owns value arguments, and each invoked slot receives its
  // own copy. Keep explicitly referenced arguments alive until it returns.
  std::size_t operator()(Args... args) const {
    std::vector<std::shared_ptr<slot_base>> snapshot;
    {
      std::lock_guard lock(state_->mutex);
      snapshot = state_->slots;
    }

    // A callback can destroy the publisher. Only the snapshot is used here.
    std::size_t invoked = 0;
    for (const auto& slot : snapshot) {
      if (slot->connected.load()) {
        slot->invoke(args...);
        ++invoked;
      }
    }
    return invoked;
  }

private:
  void disconnect_slots(bool close) noexcept {
    // Callback captures can perform subscription operations during destruction.
    std::vector<std::shared_ptr<slot_base>> disconnected;
    {
      std::lock_guard lock(state_->mutex);
      state_->closed |= close;
      for (const auto& slot : state_->slots) {
        slot->connected.store(false);
      }
      disconnected.swap(state_->slots);
    }
  }

  const std::shared_ptr<state> state_ = std::make_shared<state>();
};
} // namespace pqrs::signal_slot
