#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <pqrs/gsl.hpp>
#include <pqrs/signal_slot/scoped_connection.hpp>
#include <type_traits>
#include <utility>
#include <vector>

namespace pqrs::signal_slot {
namespace detail {
template <typename Handler>
[[nodiscard]] bool is_empty_handler(const Handler& handler) noexcept {
  if constexpr (std::is_pointer_v<Handler> || std::is_member_pointer_v<Handler>) {
    return handler == nullptr;
  }
  return false;
}

template <typename Signature>
[[nodiscard]] bool is_empty_handler(const std::function<Signature>& handler) noexcept {
  return !handler;
}

#if defined(__cpp_lib_move_only_function)
template <typename Signature>
[[nodiscard]] bool is_empty_handler(const std::move_only_function<Signature>& handler) noexcept {
  return !handler;
}
#endif
} // namespace detail

// Delivers synchronously on the calling thread in registration order.
// Each signal serializes emissions. Callbacks may emit recursively on the same
// thread, and subscription operations can run concurrently with delivery.
// Avoid circular waits between threads during delivery. For example, if two
// callbacks on different threads synchronously emit each other's active
// signals, both threads deadlock.
template <typename... Args>
class signal<void(Args...)> final {
  static_assert(((!std::is_rvalue_reference_v<Args> &&
                  (std::is_reference_v<Args> || std::copy_constructible<Args>)) &&
                 ...),
                "Multicast arguments must be lvalue references or copyable values");

  struct state;

  struct slot_base : detail::connection_state {
    explicit slot_base(std::weak_ptr<state> owner)
        : owner_(std::move(owner)) {
    }

    void disconnect() noexcept override {
      if (mark_disconnected()) {
        if (auto owner = owner_.lock()) {
          // The caller retains this slot until after unlocking.
          std::lock_guard lock(owner->mutex);
          std::erase_if(owner->slots, [this](const auto& slot) { return std::addressof(*slot) == this; });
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
          handler_(std::make_unique<stored_handler>(*this->lifetime, std::forward<Function>(function))) {
    }

    void invoke(const Args&... args) override {
      std::invoke(*handler_->function, static_cast<Args>(args)...);
    }

    void destroy_handler() noexcept override {
      // Release the invocation lock before running user capture destructors.
      auto removed = [&] {
        std::lock_guard lock(this->invocation_mutex_);
        return std::move(handler_);
      }();
    }

  private:
    struct stored_handler final {
      template <typename Function>
      stored_handler(detail::handler_lifetime& lifetime, Function&& function)
          : lifetime(lifetime),
            function(std::in_place, std::forward<Function>(function)) {
      }

      ~stored_handler() {
        lifetime.begin_destruction();
        function.reset();
        lifetime.finish_destruction();
      }

      detail::handler_lifetime& lifetime;
      std::optional<Handler> function;
    };

    std::unique_ptr<stored_handler> handler_;
  };

  using slot_list = std::vector<not_null_shared_ptr_t<slot_base>>;

  struct state final {
    std::mutex mutex;
    std::recursive_mutex emission_mutex;
    slot_list slots;
    bool closed{false};
  };

public:
  signal() = default;
  signal(const signal&) = delete;
  signal& operator=(const signal&) = delete;

  ~signal() {
    disconnect_slots(true);
  }

  // Keep the returned handle for as long as the subscription should remain
  // active. Null function and member pointers and empty std::function or
  // std::move_only_function objects yield a disconnected handle.
  template <typename Handler>
    requires std::constructible_from<std::decay_t<Handler>, Handler> &&
             std::invocable<std::decay_t<Handler>&, Args...>
  [[nodiscard]] scoped_connection connect(Handler&& handler) {
    if (detail::is_empty_handler(handler)) {
      return {};
    }

    // Copying or moving a handler can destroy the publisher before registration.
    auto owner = state_;
    auto subscription = std::make_shared<slot<std::decay_t<Handler>>>(pqrs::make_weak(owner), std::forward<Handler>(handler));
    std::lock_guard lock(owner->mutex);
    if (owner->closed) {
      return {};
    }
    owner->slots.push_back(subscription);
    return scoped_connection(connection(subscription));
  }

  [[nodiscard]] bool empty() const {
    std::lock_guard lock(state_->mutex);
    return std::ranges::none_of(state_->slots, [](const auto& slot) {
      return slot->connected();
    });
  }

  // Disconnects every subscription. Selected callbacks may still finish.
  // Keep objects those callbacks borrow alive until they have finished.
  void unsafe_disconnect_all_slots() noexcept {
    disconnect_slots(false);
  }

  // Return the number of handlers invoked. Callbacks connected during
  // delivery take part in subsequent emissions. A disconnected callback is
  // skipped if delivery has not selected it. Callback exceptions propagate.
  // The emission owns value arguments, and each invoked slot receives its
  // own copy. Keep explicitly referenced arguments alive until it returns.
  std::size_t operator()(Args... args) const {
    // Keep the emission mutex alive if a callback destroys the publisher.
    auto owner = state_;
    // Release the emission lock before destroying any remaining handler captures.
    slot_list snapshot;
    std::lock_guard emission_lock(owner->emission_mutex);
    {
      std::lock_guard lock(owner->mutex);
      snapshot = owner->slots;
    }

    std::size_t invoked = 0;
    for (const auto& slot : snapshot) {
      detail::connection_state::invocation invocation(*slot);
      if (slot->connected()) {
        slot->invoke(args...);
        ++invoked;
      }
    }
    return invoked;
  }

private:
  void disconnect_slots(bool close) noexcept {
    // Callback captures can perform subscription operations during destruction.
    slot_list disconnected;
    {
      std::lock_guard lock(state_->mutex);
      state_->closed |= close;
      for (const auto& slot : state_->slots) {
        slot->mark_disconnected();
      }
      disconnected.swap(state_->slots);
    }
  }

  const not_null_shared_ptr_t<state> state_ = std::make_shared<state>();
};
} // namespace pqrs::signal_slot
