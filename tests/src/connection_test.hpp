#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <barrier>
#include <boost/ut.hpp>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <future>
#include <latch>
#include <memory>
#include <optional>
#include <pqrs/signal_slot.hpp>
#include <thread>
#include <utility>

namespace pqrs::signal_slot::test {
template <typename Signal, typename Handler>
concept connectable = requires(Signal& source, Handler&& handler) {
  source.connect(std::forward<Handler>(handler));
};

struct connect_receiver {
  void on_change();
  [[nodiscard]] int value() const;
  int data;
};

static_assert(connectable<signal<void(connect_receiver&)>, decltype(&connect_receiver::on_change)>);
static_assert(!connectable<signal<void(connect_receiver&)>, decltype(&connect_receiver::value)>);
static_assert(!connectable<signal<void(connect_receiver&)>, decltype(&connect_receiver::data)>);
static_assert(connectable<signal<void()>, decltype([] {})>);
static_assert(!connectable<signal<void()>, decltype([] {
                             return 1;
                           })>);
static_assert(!connectable<signal<void()>, decltype([](int) {})>);

inline void run_connection_test() {
  using namespace boost::ut;
  using namespace boost::ut::literals;

  "connection lifetime"_test = [] {
    signal<void()> changed;
    unsigned int calls = 0;
    expect(changed.empty());
    auto primary = changed.connect([&] {
      ++calls;
    });
    {
      auto scoped = changed.connect([&] {
        ++calls;
      });
      expect(scoped.connected());
      expect(changed() == 2);
      scoped = changed.connect([&] {
        calls += 10;
      });
      expect(changed() == 2);
      expect(calls == 13);
    }
    expect(primary.connected());
    expect(changed() == 1);
    expect(calls == 14);

    auto explicit_connection = changed.connect([] {});
    changed.unsafe_disconnect_all_slots();
    expect(!explicit_connection.connected());
    explicit_connection.unsafe_disconnect();
    expect(changed.empty());
    expect(changed() == 0);
    explicit_connection = changed.connect([] {});
    expect(changed() == 1);
  };

  "moving a scoped connection keeps the subscription connected"_test = [] {
    signal<void()> changed;
    unsigned int calls = 0;
    std::optional<scoped_connection> moved;
    {
      auto scoped = changed.connect([&] {
        ++calls;
      });
      moved.emplace(std::move(scoped));
      expect(!scoped.connected());
    }

    expect(moved->connected());
    expect(changed() == 1);
    expect(calls == 1);
    moved.reset();
    expect(changed() == 0);
  };

  "scoped connection teardown waits after explicit disconnection"_test = [] {
    const auto verify_wait = [](auto tear_down) {
      using namespace std::chrono_literals;

      signal<void()> changed;
      std::latch entered{1};
      std::latch resume{1};
      std::latch destruction_started{1};
      std::promise<void> destroyed;
      auto destruction = destroyed.get_future();
      std::optional<scoped_connection> scoped;
      scoped.emplace(changed.connect([&] {
        scoped->unsafe_disconnect();
        entered.count_down();
        resume.wait();
      }));

      std::jthread emitter([&] {
        changed();
      });
      entered.wait();
      std::jthread destroyer([&] {
        destruction_started.count_down();
        tear_down(scoped);
        destroyed.set_value();
      });
      destruction_started.wait();
      const auto destroyed_while_running = destruction.wait_for(250ms);
      resume.count_down();
      emitter.join();
      destroyer.join();

      expect(destroyed_while_running == std::future_status::timeout);
      expect(changed.empty());
    };

    verify_wait([](auto& scoped) {
      scoped.reset();
    });
    verify_wait([](auto& scoped) {
      scoped->reset();
    });
  };

  "self-disconnection can run concurrently with reset"_test = [] {
    signal<void()> changed;
    std::barrier start{2};
    scoped_connection subscription;
    for (int i = 0; i < 20; ++i) {
      subscription = changed.connect([&] {
        start.arrive_and_wait();
        subscription.unsafe_disconnect();
      });

      std::jthread emitter([&] {
        changed();
      });
      start.arrive_and_wait();
      subscription.reset();
      emitter.join();

      expect(!subscription.connected());
      expect(changed.empty());
    }
  };

  "move assignment waits for the outgoing callback and its captures"_test = [] {
    using namespace std::chrono_literals;

    signal<void()> outgoing;
    signal<void()> incoming;
    std::latch callback_entered{1};
    std::latch resume_callback{1};
    std::promise<void> capture_destruction_started;
    auto capture_destruction = capture_destruction_started.get_future();
    std::latch resume_capture_destruction{1};
    std::promise<void> assignment_finished;
    auto completion = assignment_finished.get_future();
    scoped_connection destination;
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      capture_destruction_started.set_value();
      resume_capture_destruction.wait();
    });
    destination = outgoing.connect([&, capture] {
      callback_entered.count_down();
      resume_callback.wait();
      destination.unsafe_disconnect();
    });
    capture.reset();
    auto source = incoming.connect([] {});

    std::jthread emitter([&] {
      outgoing();
    });
    callback_entered.wait();
    std::jthread assigner([&] {
      destination = std::move(source);
      assignment_finished.set_value();
    });

    // Wait for the assignment to disconnect the old subscription before resuming its callback.
    const auto deadline = std::chrono::steady_clock::now() + 1s;
    while (!outgoing.empty() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    const auto disconnected_while_running = outgoing.empty();
    const auto incoming_while_waiting = incoming();
    const auto assignment_while_running = completion.wait_for(250ms);
    resume_callback.count_down();

    const auto destruction_started = capture_destruction.wait_for(1s);
    const auto assignment_during_destruction = completion.wait_for(250ms);
    resume_capture_destruction.count_down();
    emitter.join();
    assigner.join();

    expect(disconnected_while_running);
    expect(incoming_while_waiting == 1);
    expect(assignment_while_running == std::future_status::timeout);
    expect(destruction_started == std::future_status::ready);
    expect(assignment_during_destruction == std::future_status::timeout);
    expect(outgoing.empty());
    expect(!source.connected());
    expect(destination.connected());
    expect(incoming() == 1);
    destination.reset();
    expect(incoming.empty());
  };

  "reset destroys captures while a later callback is running"_test = [] {
    using namespace std::chrono_literals;

    signal<void()> changed;
    std::latch later_entered{1};
    std::latch resume_later{1};
    std::weak_ptr<int> capture;
    scoped_connection first;
    {
      auto resource = std::make_shared<int>(42);
      capture = resource;
      first = changed.connect([resource] {});
    }
    auto later = changed.connect([&] {
      later_entered.count_down();
      resume_later.wait();
    });

    std::jthread emitter([&] {
      changed();
    });
    later_entered.wait();
    std::promise<bool> reset_finished;
    auto completion = reset_finished.get_future();
    std::jthread resetter([&] {
      first.reset();
      reset_finished.set_value(capture.expired());
    });
    const auto reset_while_later_running = completion.wait_for(1s);
    resume_later.count_down();
    resetter.join();
    emitter.join();

    expect(reset_while_later_running == std::future_status::ready);
    expect(completion.get());
  };

  "reset waits when another thread is destroying captures"_test = [] {
    using namespace std::chrono_literals;

    signal<void()> changed;
    std::latch cleanup_entered{1};
    std::latch resume_cleanup{1};
    std::latch reset_started{1};
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      cleanup_entered.count_down();
      resume_cleanup.wait();
    });
    auto subscription = changed.connect([capture] {});
    capture.reset();

    std::jthread disconnecter([&] {
      changed.unsafe_disconnect_all_slots();
    });
    cleanup_entered.wait();
    std::promise<void> reset_finished;
    auto completion = reset_finished.get_future();
    std::jthread resetter([&] {
      reset_started.count_down();
      subscription.reset();
      reset_finished.set_value();
    });
    reset_started.wait();
    const auto reset_while_cleanup_running = completion.wait_for(250ms);
    resume_cleanup.count_down();
    resetter.join();
    disconnecter.join();

    expect(reset_while_cleanup_running == std::future_status::timeout);
  };

  "group reset disconnects every subscription before waiting"_test = [] {
    using namespace std::chrono_literals;

    signal<void()> first;
    signal<void()> second;
    std::latch entered{1};
    std::latch resume{1};
    std::promise<void> second_disconnected;
    auto disconnection = second_disconnected.get_future();
    std::promise<void> reset_finished;
    auto completion = reset_finished.get_future();

    {
      scoped_connections subscriptions;
      subscriptions.add(first.connect([&] {
        entered.count_down();
        resume.wait();
      }));
      auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
        second_disconnected.set_value();
      });
      subscriptions.add(second.connect([capture] {}));
      capture.reset();

      std::jthread emitter([&] {
        first();
      });
      entered.wait();
      std::jthread resetter([&] {
        subscriptions.reset();
        reset_finished.set_value();
      });
      const auto disconnected_while_running = disconnection.wait_for(1s);
      const auto reset_while_running = completion.wait_for(0ms);
      resume.count_down();
      emitter.join();
      resetter.join();

      expect(disconnected_while_running == std::future_status::ready);
      expect(reset_while_running == std::future_status::timeout);
      expect(first.empty());
      expect(second.empty());

      subscriptions.add(second.connect([] {}));
      expect(second() == 1);
    }
    expect(second.empty());
  };

  "concurrent group reset waits for earlier capture destruction"_test = [] {
    using namespace std::chrono_literals;

    signal<void()> changed;
    scoped_connections subscriptions;
    std::latch first_cleanup_entered{1};
    std::latch resume_first_cleanup{1};
    std::promise<void> second_cleanup;
    auto second_cleanup_finished = second_cleanup.get_future();
    std::promise<void> second_reset;
    auto second_reset_finished = second_reset.get_future();

    auto first_capture = std::shared_ptr<void>(nullptr, [&](void*) {
      first_cleanup_entered.count_down();
      resume_first_cleanup.wait();
    });
    subscriptions.add(changed.connect([first_capture] {}));
    first_capture.reset();

    std::jthread first([&] {
      subscriptions.reset();
    });
    first_cleanup_entered.wait();

    auto second_capture = std::shared_ptr<void>(nullptr, [&](void*) {
      second_cleanup.set_value();
    });
    subscriptions.add(changed.connect([second_capture] {}));
    second_capture.reset();

    std::jthread second([&] {
      subscriptions.reset();
      second_reset.set_value();
    });
    const auto cleanup_before_release = second_cleanup_finished.wait_for(1s);
    const auto reset_before_release = second_reset_finished.wait_for(250ms);
    resume_first_cleanup.count_down();
    first.join();
    second.join();

    expect(cleanup_before_release == std::future_status::ready);
    expect(reset_before_release == std::future_status::timeout);
    expect(changed.empty());
  };

  "group reset disables later subscriptions before destroying captures"_test = [] {
    signal<void()> first;
    signal<void()> second;
    std::size_t reentrant_invocations = 1;
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      reentrant_invocations = second();
    });

    scoped_connections subscriptions;
    subscriptions.add(first.connect([capture] {}));
    subscriptions.add(second.connect([] {}));
    capture.reset();

    subscriptions.reset();
    expect(reentrant_invocations == 0);
    expect(first.empty());
    expect(second.empty());
  };

  "group reset allows a capture destructor to add a new subscription"_test = [] {
    signal<void()> changed;
    scoped_connections subscriptions;
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      subscriptions.add(changed.connect([] {}));
    });
    subscriptions.add(changed.connect([capture] {}));
    capture.reset();

    subscriptions.reset();
    expect(changed() == 1);
    subscriptions.reset();
    expect(changed.empty());
  };

  "empty callbacks are rejected during connection"_test = [] {
    signal<void()> changed;
    void (*function_pointer)() = nullptr;
    auto null_function = changed.connect(function_pointer);
    auto empty_function = changed.connect(std::function<void()>{});
    expect(!null_function.connected());
    expect(!empty_function.connected());
    expect(changed.empty());
    null_function.unsafe_disconnect();
    empty_function.unsafe_disconnect();

    unsigned int calls = 0;
    auto connected = changed.connect(std::function<void()>([&] {
      ++calls;
    }));
    expect(connected.connected());
    expect(changed() == 1);
    expect(calls == 1);
    connected.unsafe_disconnect();

    auto function = changed.connect(+[] {});
    expect(function.connected());
    expect(changed() == 1);

    struct observer final {
      void on_change() const {
      }
    };
    signal<void(const observer&)> observed;
    void (observer::*member_pointer)() const = nullptr;
    auto null_member = observed.connect(member_pointer);
    expect(!null_member.connected());
    expect(observed.empty());
    null_member.unsafe_disconnect();
    auto member = observed.connect(&observer::on_change);
    expect(member.connected());
    expect(observed(observer{}) == 1);
  };

// As of 2026-12-07, execution is unverified on GitHub Actions (macos-latest).
// The local arm64 check used macOS 27.2.1 (26B131), Xcode 27.2 (27B52),
// macOS SDK 27.2, Apple Clang 21.0.0 (clang-2100.4.1.1), and libc++
// (_LIBCPP_VERSION=220106). In C++23 mode, <functional> did not define
// __cpp_lib_move_only_function. Keep this test so it runs automatically
// when a future CI toolchain provides std::move_only_function.
#if defined(__cpp_lib_move_only_function)
  "move_only_function callbacks are checked for a target"_test = [] {
    signal<void()> changed;
    auto empty = changed.connect(std::move_only_function<void()>{});
    auto empty_qualified = changed.connect(std::move_only_function<void() const & noexcept>{});
    expect(!empty.connected());
    expect(!empty_qualified.connected());
    expect(changed.empty());
    empty.unsafe_disconnect();
    empty_qualified.unsafe_disconnect();

    int calls = 0;
    auto subscription = changed.connect(std::move_only_function<void()>([&] {
      ++calls;
    }));
    expect(subscription.connected());
    expect(changed() == 1);
    expect(calls == 1);
  };
#endif

  "a handler can destroy the publisher while being connected"_test = [] {
    struct handler final {
      explicit handler(std::unique_ptr<signal<void()>>& publisher) noexcept
          : publisher(publisher) {
      }

      handler(handler&& other) noexcept
          : publisher(other.publisher) {
        publisher.reset();
      }

      void operator()() const {
        std::abort();
      }

      std::unique_ptr<signal<void()>>& publisher;
    };

    auto changed = std::make_unique<signal<void()>>();
    auto earlier = changed->connect([] {
      std::abort();
    });
    auto later = changed->connect(handler(changed));
    expect(!changed);
    expect(!earlier.connected());
    expect(!later.connected());
  };

  "destruction of captures can reenter subscription management"_test = [] {
    signal<void()> changed;
    scoped_connection replacement;
    auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
      expect(changed.empty());
      replacement = changed.connect([] {});
    });
    auto subscription = changed.connect([capture] {});
    capture.reset();
    subscription.unsafe_disconnect();
    expect(changed() == 1);

    auto owner = std::make_unique<signal<void()>>();
    auto* publisher = owner.get();
    auto late_capture = std::shared_ptr<void>(nullptr, [&](void*) {
      publisher->unsafe_disconnect_all_slots();
      expect(!publisher->connect([] {}).connected());
    });
    auto late_subscription = owner->connect([late_capture] {});
    late_capture.reset();
    owner.reset();
    expect(!late_subscription.connected());
  };

  "disconnection does not wait for running handler"_test = [] {
    signal<void()> changed;
    std::latch entered{1};
    std::latch release{1};
    auto first = changed.connect([&] {
      entered.count_down();
      release.wait();
    });
    auto later = changed.connect([] {
      std::abort();
    });

    std::size_t invoked = 0;
    std::jthread worker([&] {
      invoked = changed();
    });
    entered.wait();
    first.unsafe_disconnect();
    later.unsafe_disconnect();
    expect(changed.empty());
    release.count_down();
    worker.join();
    expect(invoked == 1);
  };
}
} // namespace pqrs::signal_slot::test
