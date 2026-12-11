#pragma once

// (C) Copyright Takayama Fumihiko 2026.
// Distributed under the Boost Software License, Version 1.0.
// (See https://www.boost.org/LICENSE_1_0.txt)

#include <boost/ut.hpp>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <future>
#include <latch>
#include <memory>
#include <pqrs/signal_slot.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pqrs::signal_slot::test {
inline void run_delivery_test() {
  using namespace boost::ut;
  using namespace boost::ut::literals;

  "changes to subscriptions during delivery"_test = [] {
    signal<void(int)> changed;
    scoped_connection later;
    scoped_connection added_during_delivery;
    std::vector<int> calls;

    auto first = changed.connect([&](int value) {
      calls.push_back(value);
      later.unsafe_disconnect();
      if (value == 1) {
        added_during_delivery = changed.connect([&](int next) {
          calls.push_back(next * 10);
        });
      }
    });
    later = changed.connect([&](int) {
      std::abort();
    });

    expect(changed(1) == 1);
    expect(!later.connected());
    expect(changed(2) == 2);
    expect(calls == std::vector{1, 2, 20});
  };

  "mutable and move only handlers"_test = [] {
    signal<void(std::string, int&)> changed;
    std::vector<std::string> messages;
    auto first = changed.connect([counter = std::make_unique<int>(0), &messages](std::string message, int& count) {
      count += ++*counter;
      messages.push_back(std::move(message));
    });
    auto second = changed.connect([count = 0, &messages](std::string message, int& total) mutable {
      total += ++count;
      messages.push_back(std::move(message));
    });

    int total = 0;
    expect(changed("first", total) == 2);
    expect(changed("second", total) == 2);
    expect(total == 6);
    expect(messages == std::vector<std::string>{"first", "first", "second", "second"});
  };

  "value arguments are copied for the emission and each invoked slot"_test = [] {
    struct argument final {
      explicit argument(unsigned int& copies)
          : copies(copies) {
      }

      argument(const argument& other) noexcept
          : copies(other.copies) {
        ++copies;
      }

      argument(argument&& other)
          : copies(other.copies) {
        throw std::runtime_error("unexpected move of a value argument");
      }

      unsigned int& copies;
    };

    unsigned int copies = 0;
    const argument value(copies);
    signal<void(argument)> changed;

    expect(changed(value) == 0);
    expect(copies == 1);

    auto first = changed.connect([](argument) {});
    copies = 0;
    expect(changed(value) == 1);
    expect(copies == 2);

    auto second = changed.connect([](argument) {});
    copies = 0;
    expect(changed(value) == 2);
    expect(copies == 3);

    copies = 0;
    expect(changed(argument(copies)) == 2);
    expect(copies == 2);

    struct receiver {
      void receive(argument) {
        ++calls;
      }

      unsigned int calls{0};
    };
    struct derived_receiver final : receiver {};

    const auto verify_member = [&]<typename Receiver>(Receiver&& target) {
      signal<void(Receiver, argument)> member_changed;
      auto subscription = member_changed.connect(&receiver::receive);
      copies = 0;
      expect(member_changed(std::forward<Receiver>(target), value) == 1);
      expect(copies == 2);
    };

    derived_receiver object;
    verify_member(object);
    verify_member(std::ref(object));
    verify_member(&object);
    expect(object.calls == 3);

    auto pointer = std::make_unique<receiver>();
    verify_member(pointer);
    expect(pointer->calls == 1);
  };

  "delivery keeps value arguments alive after the source is destroyed"_test = [] {
    signal<void(std::string)> changed;
    const std::string expected(128, 'x');
    auto source = std::make_unique<std::string>(expected);
    std::string received;

    auto first = changed.connect([&](const std::string&) {
      source.reset();
    });
    auto second = changed.connect([&](std::string value) {
      received = std::move(value);
    });

    expect(changed(*source) == 2);
    expect(!source);
    expect(received == expected);
  };

  "concurrent emissions of the same signal are serialized"_test = [] {
    using namespace std::chrono_literals;

    signal<void(int)> changed;
    std::latch first_entered{1};
    std::latch release_first{1};
    std::latch second_started{1};
    std::promise<void> second_entered;
    auto second_entry = second_entered.get_future();

    auto first_slot = changed.connect([&](int value) {
      if (value == 2) {
        second_entered.set_value();
      }
    });
    auto second_slot = changed.connect([&](int value) {
      if (value == 1) {
        first_entered.count_down();
        release_first.wait();
      }
    });

    std::size_t first_invoked = 0;
    std::size_t second_invoked = 0;
    std::jthread first([&] {
      first_invoked = changed(1);
    });
    first_entered.wait();
    std::jthread second([&] {
      second_started.count_down();
      second_invoked = changed(2);
    });
    second_started.wait();
    const auto second_entry_before_release = second_entry.wait_for(250ms);
    release_first.count_down();
    first.join();
    second.join();

    expect(second_entry_before_release == std::future_status::timeout);
    expect(first_invoked == 2);
    expect(second_invoked == 2);
  };

  "recursive delivery and disconnection"_test = [] {
    signal<void(int)> changed;
    std::vector<int> calls;
    scoped_connection second;
    auto first = changed.connect([&](int value) {
      calls.push_back(value);
      if (value == 1) {
        expect(changed(2) == 2);
        second.unsafe_disconnect();
        second = changed.connect([&](int next) {
          calls.push_back(next * 100);
        });
        expect(changed(3) == 2);
        expect(changed(4) == 2);
        second.unsafe_disconnect();
        expect(changed(5) == 1);
        changed.unsafe_disconnect_all_slots();
        expect(changed(6) == 0);
      }
    });
    second = changed.connect([&](int value) {
      calls.push_back(value * 10);
    });
    expect(changed(1) == 1);
    expect(calls == std::vector{1, 2, 20, 3, 300, 4, 400, 5});
    expect(!first.connected());
    expect(changed.empty());
  };

  "recursive delivery releases captures after the outer emission unlocks"_test = [] {
    using namespace std::chrono_literals;

    signal<void(int)> changed;
    std::jthread emitter;
    std::latch emitter_started{1};
    std::promise<void> emission_finished;
    auto completion = emission_finished.get_future();
    auto completion_during_cleanup = std::future_status::timeout;
    // Tearing down the handle must wait until the outer emission releases its snapshot.
    scoped_connection nested;

    auto outer = changed.connect([&](int value) {
      if (value != 0) {
        return;
      }

      auto capture = std::shared_ptr<void>(nullptr, [&](void*) {
        emitter = std::jthread([&] {
          emitter_started.count_down();
          changed(2);
          emission_finished.set_value();
        });
        emitter_started.wait();
        completion_during_cleanup = completion.wait_for(1s);
      });
      std::weak_ptr<void> captured = capture;
      nested = changed.connect([capture, &changed](int) {
        changed.unsafe_disconnect_all_slots();
      });
      capture.reset();

      expect(changed(1) == 2);
      expect(!nested.connected());
      expect(!captured.expired());
    });

    expect(changed(0) == 1);
    emitter.join();
    expect(completion_during_cleanup == std::future_status::ready);
    expect(changed.empty());
  };

  "publisher can be destroyed by a callback"_test = [] {
    auto changed = std::make_unique<signal<void()>>();
    auto first = changed->connect([&] {
      changed.reset();
    });
    auto later = changed->connect([] {
      std::abort();
    });
    expect((*changed)() == 1);
    expect(!first.connected());
    expect(!later.connected());
  };

  "callback exceptions propagate"_test = [] {
    signal<void()> changed;
    auto throwing = changed.connect([] {
      throw std::runtime_error("handler error");
    });
    unsigned int calls = 0;
    auto counting = changed.connect([&] {
      ++calls;
    });
    expect(throws<std::runtime_error>([&] {
      changed();
    }));
    expect(calls == 0);
    throwing.unsafe_disconnect();
    expect(changed() == 1);
    expect(calls == 1);
  };
}
} // namespace pqrs::signal_slot::test
